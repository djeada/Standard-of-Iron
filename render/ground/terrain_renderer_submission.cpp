#include <QMatrix4x4>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/graphics_settings.h"
#include "render/ground/building_ground_cover.h"
#include "render/ground/ground_ecology.h"
#include "render/ground/shrine_corruption_field.h"
#include "render/ground/terrain_renderer.h"

namespace {

const QMatrix4x4 k_identity_matrix;

}

namespace Render::GL {

namespace {

constexpr int k_openness_directions = 6;
constexpr int k_openness_rings = 3;
constexpr float k_openness_radii[k_openness_rings] = {1.5F, 4.0F, 9.0F};
constexpr float k_openness_dir_x[k_openness_directions] = {
    1.0F, 0.5F, -0.5F, -1.0F, -0.5F, 0.5F};
constexpr float k_openness_dir_z[k_openness_directions] = {
    0.0F, 0.866F, 0.866F, 0.0F, -0.866F, -0.866F};
constexpr std::size_t k_terrain_field_channels = 4U;
using Render::Ground::k_cover_channels;

} // namespace

auto TerrainRenderer::building_cover_map() -> Render::Ground::BuildingCoverMap {
  m_cover_roads.clear();
  m_cover_gardens.clear();
  if (const auto* terrain = world().terrain(); terrain != nullptr) {
    for (const auto& road : terrain->road_segments()) {
      m_cover_roads.push_back(
          {road.start.x(), road.start.z(), road.end.x(), road.end.z(), road.width});
    }
    constexpr float k_garden_reach = 5.2F;
    for (const auto& prop : terrain->authored_world_props()) {
      using PropType = Game::Map::WorldProp::Type;
      if (prop.type != PropType::OliveTree && prop.type != PropType::CypressTree &&
          prop.type != PropType::PineTree && prop.type != PropType::PalmTree &&
          prop.type != PropType::Plant) {
        continue;
      }
      auto const [px, pz] = terrain->world_prop_world_xz(prop);
      m_cover_gardens.push_back(
          {px, pz, k_garden_reach * std::clamp(prop.scale, 0.7F, 1.4F)});
    }
  }
  return {m_width, m_height, m_tile_size, m_cover_roads, m_cover_gardens};
}

void TerrainRenderer::bake_cover_mask(const Render::Ground::CoverCells& cells) {
  const auto count =
      static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
  if (m_ecology == nullptr || m_ecology->width != m_width ||
      m_ecology->height != m_height) {
    const auto* terrain = world().terrain();
    const auto* height_map = terrain != nullptr ? terrain->get_height_map() : nullptr;
    if (height_map != nullptr && height_map->get_width() == m_width &&
        height_map->get_height() == m_height) {
      m_ecology =
          Render::Ground::shared_ground_ecology(terrain, *height_map, m_noise_seed);
    } else {
      m_ecology = std::make_shared<const Render::Ground::GroundEcologyField>(
          Render::Ground::build_ground_ecology(
              m_height_data,
              m_terrain_types,
              m_width,
              m_height,
              m_tile_size,
              Render::Ground::ecology_seed(m_noise_seed),
              nullptr));
    }
  }
  m_cover_data.resize(count * k_cover_channels, 0.0F);
  auto copy_layer = [&](const std::vector<float>& layer, std::size_t channel) {
    const bool present = layer.size() >= count;
    for (int z = cells.z0; z <= cells.z1; ++z) {
      for (int x = cells.x0; x <= cells.x1; ++x) {
        const std::size_t index =
            static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) +
            static_cast<std::size_t>(x);
        m_cover_data[index * k_cover_channels + channel] =
            present ? layer[index] : 0.0F;
      }
    }
  };
  copy_layer(m_ecology->forest, 0U);
  copy_layer(m_ecology->road_proximity, 1U);
  copy_layer(m_ecology->margin, 2U);
  // Farmland rides the margin channel below zero: scrub and plots never share
  // a cell, and a blend between either and open ground passes through nothing.
  if (m_ecology->farmland.size() >= count) {
    for (int z = cells.z0; z <= cells.z1; ++z) {
      for (int x = cells.x0; x <= cells.x1; ++x) {
        const std::size_t index =
            static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) +
            static_cast<std::size_t>(x);
        const float tilled = m_ecology->farmland[index];
        if (tilled > 0.01F) {
          m_cover_data[index * k_cover_channels + 2U] = -tilled;
        }
      }
    }
  }
  copy_layer(m_ecology->talus, 3U);
  Render::Ground::stamp_building_cover(
      building_cover_map(), m_building_footprints, m_cover_data, cells);
}

// A building going up or coming down changes the ground round it and nowhere
// else. Rebaking the whole mask for it cost a city about 90 ms and a 10 MB
// upload on the render thread, once per building. The blocks that changed are
// rebaked one a frame: each is a fraction of a millisecond, and a texture that
// changed in one place since its last upload sends that place alone.
void TerrainRenderer::refresh_cover_texture(
    const Render::Ground::BuildingGroundSet& building_ground) {
  using Render::Ground::CoverCells;
  const CoverCells all{0, 0, m_width - 1, m_height - 1};
  if (building_ground.revision != m_building_ground_revision) {
    m_building_ground_revision = building_ground.revision;
    if (!m_cover_dirty) {
      const auto blocks = Render::Ground::changed_building_cover(
          building_cover_map(), m_building_footprints, building_ground.footprints);
      m_cover_pending.insert(m_cover_pending.end(), blocks.begin(), blocks.end());
    }
    m_building_footprints = building_ground.footprints;
  }
  std::size_t pending_cells = 0U;
  for (const auto& block : m_cover_pending) {
    pending_cells += block.count();
  }
  if (m_cover_dirty || pending_cells * 2U > all.count()) {
    bake_cover_mask(all);
    m_cover_texture.assign(m_cover_data.data());
    m_cover_dirty = false;
    m_cover_pending.clear();
    return;
  }
  if (m_cover_pending.empty()) {
    return;
  }
  const CoverCells changed = m_cover_pending.back();
  m_cover_pending.pop_back();
  bake_cover_mask(changed);
  const std::size_t row_floats =
      static_cast<std::size_t>(changed.width()) * k_cover_channels;
  m_cover_region_scratch.resize(row_floats *
                                static_cast<std::size_t>(changed.height()));
  for (int row = 0; row < changed.height(); ++row) {
    const std::size_t source = (static_cast<std::size_t>(changed.z0 + row) *
                                    static_cast<std::size_t>(m_width) +
                                static_cast<std::size_t>(changed.x0)) *
                               k_cover_channels;
    std::copy_n(
        m_cover_data.begin() + static_cast<std::ptrdiff_t>(source),
        row_floats,
        m_cover_region_scratch.begin() +
            static_cast<std::ptrdiff_t>(static_cast<std::size_t>(row) * row_floats));
  }
  m_cover_texture.update_region(
      {changed.x0, changed.z0, changed.width(), changed.height()},
      m_cover_region_scratch.data());
}

void TerrainRenderer::bake_terrain_fields() {
  const std::size_t texel_count =
      static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
  m_terrain_field_data.assign(texel_count * k_terrain_field_channels, 0.0F);

  const float world_per_texel = std::max(m_tile_size, 1e-6F);

  auto height_at = [this](int x, int z) -> float {
    const int cx = std::clamp(x, 0, m_width - 1);
    const int cz = std::clamp(z, 0, m_height - 1);
    return m_height_data[static_cast<std::size_t>(cz) *
                             static_cast<std::size_t>(m_width) +
                         static_cast<std::size_t>(cx)];
  };

  auto height_bilinear = [&](float x, float z) -> float {
    const float fx = std::floor(x);
    const float fz = std::floor(z);
    const auto ix = static_cast<int>(fx);
    const auto iz = static_cast<int>(fz);
    const float tx = x - fx;
    const float tz = z - fz;
    const float h00 = height_at(ix, iz);
    const float h10 = height_at(ix + 1, iz);
    const float h01 = height_at(ix, iz + 1);
    const float h11 = height_at(ix + 1, iz + 1);
    return (h00 * (1.0F - tx) + h10 * tx) * (1.0F - tz) +
           (h01 * (1.0F - tx) + h11 * tx) * tz;
  };

  for (int z = 0; z < m_height; ++z) {
    for (int x = 0; x < m_width; ++x) {
      const float center = height_at(x, z);

      const float left = height_at(x - 2, z);
      const float right = height_at(x + 2, z);
      const float down = height_at(x, z - 2);
      const float up = height_at(x, z + 2);
      const float span = 2.0F * world_per_texel;
      const float curve_x =
          (left + right - 2.0F * center) / std::max(span * span, 1e-5F);
      const float curve_z = (down + up - 2.0F * center) / std::max(span * span, 1e-5F);
      const float curvature = 0.5F * (curve_x + curve_z);

      float horizon_sum = 0.0F;
      for (int direction = 0; direction < k_openness_directions; ++direction) {
        float highest_tangent = 0.0F;
        for (int ring = 0; ring < k_openness_rings; ++ring) {
          const float step_x = k_openness_dir_x[direction] * k_openness_radii[ring];
          const float step_z = k_openness_dir_z[direction] * k_openness_radii[ring];
          const float reach = std::max(
              std::sqrt(step_x * step_x + step_z * step_z) * world_per_texel, 1e-3F);
          const float sampled = height_bilinear(static_cast<float>(x) + step_x,
                                                static_cast<float>(z) + step_z);
          highest_tangent = std::max(highest_tangent, (sampled - center) / reach);
        }
        horizon_sum +=
            highest_tangent / std::sqrt(highest_tangent * highest_tangent + 1.0F);
      }
      const float openness = std::clamp(
          1.0F - horizon_sum / static_cast<float>(k_openness_directions), 0.0F, 1.0F);

      const float slope_dx = (right - left) / (2.0F * span);
      const float slope_dz = (up - down) / (2.0F * span);

      const std::size_t slot =
          (static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width)) +
          static_cast<std::size_t>(x);
      const std::size_t base = slot * k_terrain_field_channels;
      m_terrain_field_data[base] = openness;
      m_terrain_field_data[base + 1U] = curvature;
      m_terrain_field_data[base + 2U] = -slope_dx;
      m_terrain_field_data[base + 3U] = -slope_dz;
    }
  }
}

auto TerrainRenderer::noise_request() const -> TerrainNoiseRequest {
  TerrainNoiseRequest request;
  request.width = m_width;
  request.height = m_height;
  request.tile_size = m_tile_size;
  request.noise_offset =
      m_chunks.empty() ? QVector2D(0.0F, 0.0F) : m_chunks.front().params.noise_offset;
  request.macro_noise_scale = m_biome_settings.terrain_macro_noise_scale;
  request.low_detail =
      Render::GraphicsSettings::instance().quality() == Render::GraphicsQuality::Low;
  request.revision = m_noise_revision;
  request.enabled = true;
  return request;
}

void TerrainRenderer::refresh_corruption_texture(
    const Render::Ground::BuildingGroundSet& building_ground,
    FrameSubmitter& renderer) {
  const bool fog_filter =
      renderer.static_world_visibility_filter_enabled() && world().has_visibility();
  const auto* vis = fog_filter ? world().visibility() : nullptr;
  const std::uint64_t vis_version =
      (vis != nullptr && vis->is_initialized())
          ? (vis->snapshot_ptr() != nullptr ? vis->snapshot_ptr()->version : 0U)
          : 0U;

  const bool inputs_changed =
      m_corruption_dirty ||
      building_ground.corruption_revision != m_corruption_revision ||
      vis_version != m_corruption_visibility_version ||
      fog_filter != m_corruption_filter_enabled;
  if (!inputs_changed) {
    return;
  }

  m_corruption_revision = building_ground.corruption_revision;
  m_corruption_visibility_version = vis_version;
  m_corruption_filter_enabled = fog_filter;

  const bool grid_changed = Render::Ground::update_perceived_corruption_grid(
      m_width,
      m_height,
      m_tile_size,
      building_ground.shrine_corruptions,
      building_ground.shrine_pulses,
      vis,
      fog_filter,
      m_perceived_corruption);
  if (m_corruption_dirty || grid_changed) {
    m_corruption_texture.assign(m_perceived_corruption.data());
    m_corruption_dirty = false;
  }
}

auto TerrainRenderer::update_height_texture(
    const Render::Ground::BuildingGroundSet& building_ground,
    FrameSubmitter& renderer) -> TerrainSurfaceCmd::HeightResources {
  TerrainSurfaceCmd::HeightResources resources;
  if (m_width <= 0 || m_height <= 0 || m_height_data.empty()) {
    return resources;
  }

  const auto resize_if_needed = [this](TextureImage& image,
                                       TextureImage::Format format) -> bool {
    if (image.width() == m_width && image.height() == m_height &&
        image.format() == format) {
      return false;
    }
    image.reset(m_width, m_height, format);
    return true;
  };

  if (resize_if_needed(m_height_texture, TextureImage::Format::R32F)) {
    m_height_texture_dirty = true;
  }
  if (m_height_texture_dirty) {
    m_height_texture.assign(m_height_data.data());
    m_height_texture_dirty = false;
  }

  if (resize_if_needed(m_terrain_field_texture, TextureImage::Format::Rgba16F)) {
    m_terrain_fields_dirty = true;
  }
  if (m_terrain_fields_dirty) {
    bake_terrain_fields();
    m_terrain_field_texture.assign(m_terrain_field_data.data());
    m_terrain_fields_dirty = false;
  }

  if (resize_if_needed(m_cover_texture, TextureImage::Format::Rgba16F)) {
    m_cover_dirty = true;
  }
  refresh_cover_texture(building_ground);

  if (resize_if_needed(m_corruption_texture, TextureImage::Format::R32F)) {
    m_corruption_dirty = true;
  }
  refresh_corruption_texture(building_ground, renderer);

  resources.texture = &m_height_texture;
  resources.field_texture = &m_terrain_field_texture;
  resources.cover_texture = &m_cover_texture;
  resources.corruption_texture = &m_corruption_texture;
  resources.noise = noise_request();
  resources.noise_atlas_world_size =
      QVector2D(static_cast<float>(m_width) * m_tile_size,
                static_cast<float>(m_height) * m_tile_size);
  resources.texel_size = QVector2D(1.0F / static_cast<float>(m_width),
                                   1.0F / static_cast<float>(m_height));
  resources.uv_scale = QVector2D(1.0F / (std::max(1, m_width) * m_tile_size),
                                 1.0F / (std::max(1, m_height) * m_tile_size));
  resources.uv_offset = QVector2D(0.5F, 0.5F);
  resources.to_world = 1.0F;
  resources.enabled = true;
  return resources;
}

void TerrainRenderer::submit(FrameSubmitter& renderer, const DrawResources* resources) {
  if (m_chunks.empty()) {
    return;
  }

  Q_UNUSED(resources);

  TerrainSurfaceCmd::VisibilityResources visibility_resources;
  const TerrainSurfaceCmd::HeightResources height_resources =
      update_height_texture(renderer.building_ground(), renderer);
  renderer.set_terrain_height_resources(height_resources);
  renderer.set_ground_fog(m_ground_fog);
  if (renderer.static_world_visibility_filter_enabled()) {

    visibility_resources = renderer.visibility_mask();
  }

  for (std::size_t chunk_index = 0; chunk_index < m_chunks.size(); ++chunk_index) {
    const auto& chunk = m_chunks[chunk_index];
    if (!chunk.mesh) {
      continue;
    }

    constexpr float k_chunk_enter_margin = 2.0F;
    constexpr float k_chunk_keep_margin = 24.0F;
    if (m_chunk_visibility_cache.size() != m_chunks.size()) {
      m_chunk_visibility_cache.assign(m_chunks.size(), {});
    }
    auto& submission_cache = m_chunk_visibility_cache[chunk_index];
    const float cull_margin =
        submission_cache.was_submitted ? k_chunk_keep_margin : k_chunk_enter_margin;
    if (!renderer.submission_visibility().accepts_sphere(chunk.cull_center,
                                                         chunk.cull_radius +
                                                             cull_margin,
                                                         SubmissionFogMode::Ignore)) {
      submission_cache.was_submitted = false;
      continue;
    }
    submission_cache.was_submitted = true;

    constexpr float k_inverse_sqrt3 = 0.57735027F;
    TerrainSurfaceCmd cmd;
    cmd.mesh = chunk.mesh.get();
    cmd.model = k_identity_matrix;
    const float half_extent = chunk.cull_radius * k_inverse_sqrt3;
    cmd.aabb.min = chunk.cull_center - QVector3D(half_extent, half_extent, half_extent);
    cmd.aabb.max = chunk.cull_center + QVector3D(half_extent, half_extent, half_extent);
    cmd.params = chunk.params;
    cmd.height = height_resources;
    cmd.visibility = visibility_resources;
    cmd.params.light_direction = m_light_direction;
    cmd.sort_key = 0x0080U;
    cmd.depth_write = true;
    cmd.wireframe = m_wireframe;
    cmd.depth_bias = 0.0F;
    renderer.terrain_surface(cmd);
  }
}

} // namespace Render::GL
