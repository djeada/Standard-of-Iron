#include "render/ground/fog_renderer.h"

#include <QVector2D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "game/map/visibility_service.h"
#include "render/frame/frame_submitter.h"
#include "render/ground/visibility_mask_encoder.h"

namespace Render::GL {

namespace {

constexpr int k_chunk_cells = 14;
constexpr float k_fog_y = 0.62F;
constexpr float k_fog_alpha = 0.15F;
constexpr float k_reveal_seconds = 0.22F;
constexpr float k_soft_reveal_seconds = 0.55F;

constexpr float k_fog_epsilon = 0.004F;

const QVector3D k_fog_color{0.12F, 0.10F, 0.08F};

auto chunk_count(int cells) -> int {
  return (std::max(0, cells) + k_chunk_cells - 1) / k_chunk_cells;
}

} // namespace

void FogRenderer::set_soft_reveal_enabled(bool enabled) {
  m_soft_reveal_enabled = enabled;
}

void FogRenderer::clear_state() {
  m_cells.clear();
  m_fog_amount.clear();
  m_target_fog.clear();
  m_seen_amount.clear();
  m_instances.clear();
  m_mask_texels = {};
  m_mask_filter_rows.clear();
  m_instance_block.reset();
  m_mask_texture.reset();
  m_mask_texture_width = 0;
  m_mask_texture_height = 0;
  m_instances_dirty = false;
  m_patches_dirty = false;
  m_mask_dirty = {};
  m_dirty_regions = {};
  m_fading_cells.clear();
  m_fade_queued.clear();
  m_settled = true;
  m_last_time = -1.0F;
}

void FogRenderer::mark_mask_dirty(int x, int z) {
  m_mask_dirty.include(x, z, m_width, m_height);
  const int column = x * k_regions_per_axis / m_width;
  const int row = z * k_regions_per_axis / m_height;
  m_dirty_regions[row * k_regions_per_axis + column].include(x, z, m_width, m_height);
}

void FogRenderer::present(const Game::Map::VisibilityService::SnapshotPtr& visibility) {
  const bool hides_something = visibility != nullptr && visibility->initialized;
  set_enabled(hides_something);
  if (visibility == m_presented) {
    return;
  }
  m_presented = visibility;
  if (hides_something) {
    update_mask(visibility->width,
                visibility->height,
                visibility->tile_size,
                visibility->cells);
  } else {
    update_mask(0, 0, 1.0F, {});
  }
}

void FogRenderer::update_mask(int width,
                              int height,
                              float tile_size,
                              const std::vector<std::uint8_t>& cells) {
  const int new_width = std::max(0, width);
  const int new_height = std::max(0, height);
  const float new_tile_size = std::max(0.0001F, tile_size);
  const auto cell_count =
      static_cast<std::size_t>(new_width) * static_cast<std::size_t>(new_height);

  const bool geometry_changed = (new_width != m_width) || (new_height != m_height) ||
                                (new_tile_size != m_tile_size);

  m_width = new_width;
  m_height = new_height;
  m_tile_size = new_tile_size;

  if (cell_count == 0 || cells.size() != cell_count) {
    clear_state();
    return;
  }

  if (geometry_changed || m_target_fog.size() != cell_count) {
    m_cells.clear();
    m_dirty_regions = {};
    m_mask_dirty = {};
    m_fading_cells.clear();
    m_fade_queued.assign(cell_count, 0);
    m_target_fog.assign(cell_count, 1.0F);
    m_fog_amount.assign(cell_count, 1.0F);
    m_seen_amount.assign(cell_count, 0.0F);
    m_instance_block.reset();
    m_mask_texture.reset();
    m_mask_texture_width = 0;
    m_mask_texture_height = 0;
    m_last_time = -1.0F;
  }

  bool targets_changed = false;
  const auto row_bytes = static_cast<std::size_t>(m_width);
  const bool comparable = m_cells.size() == cell_count;
  for (int z = 0; z < m_height; ++z) {
    const std::size_t row = static_cast<std::size_t>(z) * row_bytes;
    // Scouts move the edge of what is seen; most rows of a map stay as they were.
    if (comparable &&
        std::memcmp(m_cells.data() + row, cells.data() + row, row_bytes) == 0) {
      continue;
    }
    for (int x = 0; x < m_width; ++x) {
      const std::size_t idx = row + static_cast<std::size_t>(x);
      const auto state = static_cast<Game::Map::VisibilityState>(cells[idx]);
      const float target = state == Game::Map::VisibilityState::Unseen ? 1.0F : 0.0F;
      const float seen = state == Game::Map::VisibilityState::Visible ? 1.0F : 0.0F;
      const bool target_moved = m_target_fog[idx] != target;
      const bool seen_moved = m_seen_amount[idx] != seen;
      if (!target_moved && !seen_moved) {
        continue;
      }
      if (target_moved) {
        m_target_fog[idx] = target;
        targets_changed = true;
        if (!geometry_changed && m_fade_queued[idx] == 0) {
          m_fading_cells.push_back(idx);
          m_fade_queued[idx] = 1;
        }
      }
      if (seen_moved) {
        m_seen_amount[idx] = seen;
      }
      if (!geometry_changed) {
        mark_mask_dirty(x, z);
      }
    }
  }
  m_cells = cells;

  if (geometry_changed) {

    m_fog_amount = m_target_fog;
    m_settled = true;
    m_patches_dirty = true;
    m_mask_dirty = Ground::MaskRegion::whole(m_width, m_height);
    rebuild_patches();
    return;
  }

  if (targets_changed) {
    m_settled = false;
    m_patches_dirty = true;
    rebuild_patches();
  }
}

void FogRenderer::advance_reveal(float dt_seconds) {
  if (m_settled || m_fog_amount.size() != m_target_fog.size()) {
    return;
  }

  const float duration =
      m_soft_reveal_enabled ? k_soft_reveal_seconds : k_reveal_seconds;
  const float step = std::clamp(dt_seconds / duration, 0.0F, 1.0F);

  std::size_t active = 0;
  for (const auto idx : m_fading_cells) {
    const float target = m_target_fog[idx];
    float& current = m_fog_amount[idx];
    if (current != target) {
      const float delta = target - current;
      if (std::abs(delta) <= k_fog_epsilon || step >= 1.0F) {
        current = target;
      } else {
        current += delta * step;
      }
      mark_mask_dirty(static_cast<int>(idx % static_cast<std::size_t>(m_width)),
                      static_cast<int>(idx / static_cast<std::size_t>(m_width)));
    }
    if (current != target) {
      m_fading_cells[active++] = idx;
    } else {
      m_fade_queued[idx] = 0;
    }
  }
  m_fading_cells.resize(active);
  m_settled = m_fading_cells.empty();

  if (m_settled) {
    m_patches_dirty = true;
    rebuild_patches();
  }
}

auto FogRenderer::fog_amount_at(int grid_x, int grid_z) const -> float {
  if (grid_x < 0 || grid_z < 0 || grid_x >= m_width || grid_z >= m_height) {
    return 1.0F;
  }
  const auto idx =
      static_cast<std::size_t>(grid_z) * static_cast<std::size_t>(m_width) +
      static_cast<std::size_t>(grid_x);
  if (idx >= m_fog_amount.size()) {
    return 1.0F;
  }
  return m_fog_amount[idx];
}

void FogRenderer::rebuild_patches() {
  m_instances.clear();
  m_patches_dirty = false;
  if (m_width <= 0 || m_height <= 0) {
    return;
  }

  const int chunks_x = chunk_count(m_width);
  const int chunks_z = chunk_count(m_height);
  m_instances.reserve(static_cast<std::size_t>(chunks_x) *
                      static_cast<std::size_t>(chunks_z));

  const float half_width = static_cast<float>(m_width) * 0.5F - 0.5F;
  const float half_height = static_cast<float>(m_height) * 0.5F - 0.5F;
  const float chunk_span = static_cast<float>(k_chunk_cells) * m_tile_size;

  for (int chunk_z = 0; chunk_z < chunks_z; ++chunk_z) {
    for (int chunk_x = 0; chunk_x < chunks_x; ++chunk_x) {
      const int start_x = chunk_x * k_chunk_cells;
      const int start_z = chunk_z * k_chunk_cells;
      const int end_x = std::min(start_x + k_chunk_cells, m_width);
      const int end_z = std::min(start_z + k_chunk_cells, m_height);

      bool has_fog = false;
      for (int z = std::max(0, start_z - 1);
           z < std::min(m_height, end_z + 1) && !has_fog;
           ++z) {
        for (int x = std::max(0, start_x - 1); x < std::min(m_width, end_x + 1); ++x) {
          if (m_fog_amount[static_cast<std::size_t>(z) *
                               static_cast<std::size_t>(m_width) +
                           static_cast<std::size_t>(x)] > k_fog_epsilon) {
            has_fog = true;
            break;
          }
        }
      }
      if (!has_fog) {
        continue;
      }

      const float center_cell_x =
          static_cast<float>(start_x) + static_cast<float>(k_chunk_cells - 1) * 0.5F;
      const float center_cell_z =
          static_cast<float>(start_z) + static_cast<float>(k_chunk_cells - 1) * 0.5F;

      FogInstance inst;
      inst.center = QVector3D((center_cell_x - half_width) * m_tile_size,
                              k_fog_y,
                              (center_cell_z - half_height) * m_tile_size);
      inst.size = chunk_span;
      inst.color = k_fog_color;
      inst.alpha = k_fog_alpha;
      m_instances.push_back(inst);
    }
  }

  m_instances_dirty = true;
}

void FogRenderer::upload_mask(FrameSubmitter& renderer) {
  (void)renderer;
  if (m_width <= 0 || m_height <= 0 || m_fog_amount.empty()) {
    return;
  }

  const bool size_changed =
      (m_mask_texture_width != m_width) || (m_mask_texture_height != m_height);
  if (!m_mask_texture || size_changed) {
    if (!m_mask_texture) {
      m_mask_texture = std::make_unique<TextureImage>();
    }
    m_mask_texture->reset(m_width, m_height, TextureImage::Format::Rgba8);
    m_mask_texture_width = m_width;
    m_mask_texture_height = m_height;
    m_mask_dirty = Ground::MaskRegion::whole(m_width, m_height);
  }

  if (m_mask_dirty.is_empty()) {
    return;
  }

  const auto area = [](const Ground::MaskRegion& region) {
    return static_cast<std::size_t>(region.width) *
           static_cast<std::size_t>(region.height);
  };
  std::size_t sparse_area = 0;
  for (const auto& region : m_dirty_regions) {
    sparse_area += area(region);
  }
  std::array<TextureImage::Patch, k_regions> patches{};
  std::size_t count = 0;
  const auto encode = [&](const Ground::MaskRegion& region) {
    if (region.is_empty()) {
      return;
    }
    auto& texels = m_mask_texels[count];
    Ground::encode_fog_mask_region(m_fog_amount,
                                   m_seen_amount,
                                   m_width,
                                   m_height,
                                   region,
                                   texels,
                                   m_mask_filter_rows);
    patches[count++] = {{region.x, region.z, region.width, region.height},
                        texels.data()};
  };
  // Each rectangle includes the blur halo, including across partition seams.
  // Avoid extra GL calls when the union is small or the front is continuous.
  const auto full_area = area(m_mask_dirty);
  if (!size_changed && sparse_area > 0 && full_area > 4096 &&
      sparse_area * 2 < full_area) {
    for (const auto& region : m_dirty_regions) {
      encode(region);
    }
  } else {
    encode(m_mask_dirty);
  }
  m_mask_texture->update_regions({patches.data(), count});
  m_mask_dirty = {};
  m_dirty_regions = {};
}

auto FogRenderer::prepare_mask(FrameSubmitter& renderer) -> FogMaskResources {
  if (!m_enabled || m_width <= 0 || m_height <= 0) {
    return {};
  }
  if (m_fog_amount.size() !=
      static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height)) {
    return {};
  }

  const float now = renderer.get_animation_time();
  if (m_last_time >= 0.0F && now > m_last_time) {
    advance_reveal(now - m_last_time);
  }
  m_last_time = now;

  if (m_patches_dirty) {
    rebuild_patches();
  }

  upload_mask(renderer);
  if (m_mask_texture == nullptr) {
    return {};
  }

  FogMaskResources mask;
  mask.texture = m_mask_texture.get();
  mask.size = QVector2D(static_cast<float>(m_width), static_cast<float>(m_height));
  mask.tile_size = m_tile_size;
  mask.enabled = true;
  return mask;
}

void FogRenderer::submit(FrameSubmitter& renderer, const DrawResources* resources) {
  (void)resources;

  const FogMaskResources mask = prepare_mask(renderer);
  if (!mask.enabled) {
    return;
  }
  if (m_instances.empty()) {
    return;
  }

  upload_instances();
  renderer.fog_batch(m_instance_block.get(), m_instances.size(), mask);
}

void FogRenderer::upload_instances() {
  if (m_instances.empty()) {

    m_instances_dirty = false;
    return;
  }
  if (!m_instance_block) {
    m_instance_block = std::make_unique<InstanceBlock>();
    m_instance_block->set_usage(InstanceBlock::Usage::Dynamic);
    m_instances_dirty = true;
  }
  if (m_instances_dirty) {
    m_instance_block->assign(m_instances);
    m_instances_dirty = false;
  }
}

} // namespace Render::GL
