#include "render/frame/draw_queue.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

namespace Render::GL {

void DrawQueue::clear() {
  m_items_high_water = std::max(m_items_high_water, m_items.size());
  m_prepared_high_water = std::max(m_prepared_high_water, m_prepared_batches.size());
  m_submission_bucket_high_water =
      std::max(m_submission_bucket_high_water, m_submission_bucket_spans.size());
  m_local_light_high_water = std::max(m_local_light_high_water, m_local_lights.size());
  m_items.clear();
  m_sort_entries.clear();
  m_prepared_batches.clear();
  m_low_priority_begin = 0;
  m_submission_bucket_spans.clear();
  m_submission_bucket_ordered = true;
  m_local_lights.clear();
  m_wakes.clear();
  m_type_counts.fill(0);
  m_static_batch = nullptr;
  m_loading_draws = {};
}

void DrawQueue::submit_local_light(const LocalLight& light) {
  if (m_local_lights.capacity() < m_local_light_high_water) {
    m_local_lights.reserve(m_local_light_high_water);
  }
  m_local_lights.push_back(light);
}

void DrawQueue::reserve_for_frame(std::size_t items_hint) {
  const std::size_t target = std::max(items_hint, m_items_high_water);
  if (target > m_items.capacity()) {
    m_items.reserve(target);
    m_sort_entries.reserve(target);
  }
  if (m_prepared_high_water > m_prepared_batches.capacity()) {
    m_prepared_batches.reserve(m_prepared_high_water);
  }
  if (m_submission_bucket_high_water > m_submission_bucket_spans.capacity()) {
    m_submission_bucket_spans.reserve(m_submission_bucket_high_water);
  }
}

void DrawQueue::sort_for_batching(const QVector3D& view_forward) {
  const std::size_t count = m_items.size();

  m_sort_entries.resize(count);
  m_prepared_batches.clear();

  for (const SubmissionBucketSpan& span : m_submission_bucket_spans) {
    fill_sort_entries(span, view_forward);
  }

  if (m_submission_bucket_ordered) {
    for (const SubmissionBucketSpan& span : m_submission_bucket_spans) {
      if (!span.preserves_append_order) {
        sort_entries(std::span(m_sort_entries).subspan(span.start, span.count));
      }
    }
  } else {
    sort_by_bucket();
  }
  build_prepared_batches();

  // The frame budget can defer only complete batches. Even a low-priority
  // batch head may have a critical instance behind it.
  m_low_priority_begin = m_prepared_batches.size();
  while (m_low_priority_begin > 0) {
    const auto& batch = m_prepared_batches[m_low_priority_begin - 1];
    for (std::size_t i = batch.end(); i > batch.start; --i) {
      if (extract_cmd_priority(get_sorted(i - 1)) < CommandPriority::Low) {
        return;
      }
    }
    --m_low_priority_begin;
  }
}

auto DrawQueue::can_batch_mesh(std::size_t sorted_idx_a,
                               std::size_t sorted_idx_b) const -> bool {
  if (sorted_idx_a >= m_items.size() || sorted_idx_b >= m_items.size()) {
    return false;
  }
  const auto& a = get_sorted(sorted_idx_a);
  const auto& b = get_sorted(sorted_idx_b);
  if (a.index() != MeshCmdIndex || b.index() != MeshCmdIndex) {
    return false;
  }
  const auto& mesh_a = std::get<MeshCmdIndex>(a);
  const auto& mesh_b = std::get<MeshCmdIndex>(b);
  return transparency_bucket(mesh_a.alpha) == transparency_bucket(mesh_b.alpha) &&
         mesh_a.mesh == mesh_b.mesh && mesh_a.shader == mesh_b.shader &&
         mesh_a.texture == mesh_b.texture && mesh_a.material_id == mesh_b.material_id;
}

void DrawQueue::fill_sort_entries(const SubmissionBucketSpan& span,
                                  const QVector3D& view_forward) {
  const auto pipeline = static_cast<SortPipeline>((span.bucket >> 8U) & 0xFFU);
  // Nothing but their turn tells these apart. There are thousands of them in a battle,
  // too many to look at each again.
  if (pipeline == SortPipeline::RiggedCreature ||
      pipeline == SortPipeline::GroundMarker) {
    const std::uint64_t key =
        compute_sort_entry(m_items[span.start], 0U, view_forward).key;
    for (std::size_t i = span.start; i < span.end(); ++i) {
      m_sort_entries[i] = {.key = key, .index = static_cast<std::uint32_t>(i)};
    }
    return;
  }
  for (std::size_t i = span.start; i < span.end(); ++i) {
    m_sort_entries[i] =
        compute_sort_entry(m_items[i], static_cast<std::uint32_t>(i), view_forward);
  }
}

void DrawQueue::sort_entries(std::span<SortEntry> entries) {
  if (!std::is_sorted(entries.begin(), entries.end())) {
    std::sort(entries.begin(), entries.end());
  }
}

// A battle hands over the men of a company, then its ring and its sign, then the next
// company: many stretches of a few kinds. Once those of a kind lie together, hardly
// anything is left to sort.
void DrawQueue::sort_by_bucket() {
  m_spans_by_bucket = m_submission_bucket_spans;
  std::sort(m_spans_by_bucket.begin(),
            m_spans_by_bucket.end(),
            [](const SubmissionBucketSpan& a, const SubmissionBucketSpan& b) {
              return std::tie(a.bucket, a.start) < std::tie(b.bucket, b.start);
            });
  m_entries_by_bucket.clear();
  m_entries_by_bucket.reserve(m_sort_entries.size());
  std::size_t first = 0;
  for (std::size_t i = 0; i < m_spans_by_bucket.size(); ++i) {
    const SubmissionBucketSpan& span = m_spans_by_bucket[i];
    const auto stretch = std::span(m_sort_entries).subspan(span.start, span.count);
    m_entries_by_bucket.insert(
        m_entries_by_bucket.end(), stretch.begin(), stretch.end());
    if (i + 1U == m_spans_by_bucket.size() ||
        m_spans_by_bucket[i + 1U].bucket != span.bucket) {
      sort_entries(std::span(m_entries_by_bucket).subspan(first));
      first = m_entries_by_bucket.size();
    }
  }
  std::swap(m_sort_entries, m_entries_by_bucket);
}

void DrawQueue::populate_sort_identity_prefix(const DrawCmd& cmd,
                                              SortIdentity& identity) const {
  const std::size_t type_index = cmd.index();
  identity.pass = type_index < k_render_pass_by_cmd_type.size()
                      ? k_render_pass_by_cmd_type[type_index]
                      : static_cast<std::uint8_t>(type_index);

  switch (draw_cmd_type(cmd)) {
  case DrawCmdType::Mesh: {
    const auto& mesh = std::get<MeshCmdIndex>(cmd);
    identity.transparency_bucket = transparency_bucket(mesh.alpha);
    identity.pipeline = static_cast<std::uint8_t>(
        identity.transparency_bucket ? SortPipeline::BlendedMesh : SortPipeline::Mesh);
    break;
  }
  case DrawCmdType::TerrainScatter: {
    const auto& deco = std::get<TerrainScatterCmdIndex>(cmd);
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::TerrainScatterGrass) +
                        static_cast<std::uint8_t>(deco.species);
    if (scatter_species_is_blended(deco.species)) {
      identity.pass = static_cast<std::uint8_t>(RenderPassOrder::Mesh);
      identity.transparency_bucket = 1U;
    }
    break;
  }
  case DrawCmdType::TerrainSurface:
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::TerrainSurface);
    break;
  case DrawCmdType::TerrainFeature: {
    const auto& feature = std::get<TerrainFeatureCmdIndex>(cmd);
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::TerrainFeatureWater) +
                        static_cast<std::uint8_t>(feature.kind);
    identity.transparency_bucket = transparency_bucket(feature.alpha);
    break;
  }
  case DrawCmdType::PrimitiveBatch: {
    const auto& prim = std::get<PrimitiveBatchCmdIndex>(cmd);
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::PrimitiveSphere) +
                        static_cast<std::uint8_t>(prim.type);
    break;
  }
  case DrawCmdType::DrawPart: {
    const auto& part = std::get<DrawPartCmdIndex>(cmd);
    identity.transparency_bucket = transparency_bucket(part.alpha);
    identity.pipeline = static_cast<std::uint8_t>(identity.transparency_bucket
                                                      ? SortPipeline::BlendedMesh
                                                      : SortPipeline::DrawPart);
    break;
  }
  case DrawCmdType::RiggedCreature:
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::RiggedCreature);
    break;
  case DrawCmdType::Cylinder: {
    const auto& cylinder = std::get<CylinderCmdIndex>(cmd);
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::Cylinder);
    identity.transparency_bucket = transparency_bucket(cylinder.alpha);
    break;
  }
  case DrawCmdType::FogBatch:
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::Fog);
    break;
  case DrawCmdType::RainBatch:
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::Rain);
    break;
  case DrawCmdType::EffectBatch:
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::Effect);
    break;
  case DrawCmdType::Grid:
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::Grid);
    break;
  case DrawCmdType::GroundMarker:
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::GroundMarker);
    identity.transparency_bucket = 1U;
    break;
  case DrawCmdType::ModeIndicator:
    identity.pipeline = static_cast<std::uint8_t>(SortPipeline::ModeIndicator);
    break;
  }
}

auto DrawQueue::compute_submission_bucket(const DrawCmd& cmd) const -> std::uint32_t {
  SortIdentity identity;
  populate_sort_identity_prefix(cmd, identity);
  return (static_cast<std::uint32_t>(identity.pass) << 16) |
         (static_cast<std::uint32_t>(identity.pipeline) << 8) |
         static_cast<std::uint32_t>(identity.transparency_bucket & 0x0FU);
}

auto DrawQueue::preserves_append_order(const DrawCmd& cmd) const -> bool {
  switch (draw_cmd_type(cmd)) {
  case DrawCmdType::TerrainScatter:
  case DrawCmdType::RainBatch:
  case DrawCmdType::TerrainSurface:
  case DrawCmdType::TerrainFeature:
  case DrawCmdType::PrimitiveBatch:
  case DrawCmdType::FogBatch:
  case DrawCmdType::GroundMarker:
  case DrawCmdType::Grid:
  case DrawCmdType::EffectBatch:
  case DrawCmdType::RiggedCreature:
    return true;
  case DrawCmdType::Mesh:
  case DrawCmdType::Cylinder:
  case DrawCmdType::DrawPart:
  case DrawCmdType::ModeIndicator:
    return false;
  }
  return false;
}

void DrawQueue::record_submission_bucket(const DrawCmd& cmd) {
  const std::uint32_t bucket = compute_submission_bucket(cmd);
  const bool append_ordered = preserves_append_order(cmd);
  const std::size_t index = m_items.size() - 1U;
  if (!m_submission_bucket_spans.empty()) {
    SubmissionBucketSpan& last = m_submission_bucket_spans.back();
    if (bucket < last.bucket) {
      m_submission_bucket_ordered = false;
    }
    if (bucket == last.bucket) {
      ++last.count;
      last.preserves_append_order = last.preserves_append_order && append_ordered;
      return;
    }
  }

  m_submission_bucket_spans.push_back(
      SubmissionBucketSpan{.bucket = bucket,
                           .start = index,
                           .count = 1U,
                           .preserves_append_order = append_ordered});
}

auto DrawQueue::compute_sort_entry(const DrawCmd& cmd,
                                   std::uint32_t index,
                                   const QVector3D& view_forward) const -> SortEntry {
  SortIdentity identity;
  populate_sort_identity_prefix(cmd, identity);
  SortEntry entry{.index = index};
  if (identity.pipeline == static_cast<std::uint8_t>(SortPipeline::BlendedMesh)) {
    // Both command types blend into the same image. Leave resource keys
    // empty so equal depths retain submission order across materials.
    const auto& world = cmd.index() == MeshCmdIndex
                            ? std::get<MeshCmdIndex>(cmd).model
                            : std::get<DrawPartCmdIndex>(cmd).world;
    const float depth =
        QVector3D::dotProduct(view_forward, world.column(3).toVector3D());
    entry.key = identity.pack();
    entry.negative_depth = std::isfinite(depth) ? -depth : 0.0F;
    return entry;
  }
  auto& resources = entry.resources;

  switch (draw_cmd_type(cmd)) {
  case DrawCmdType::Mesh: {
    const auto& mesh = std::get<MeshCmdIndex>(cmd);
    identity.material = pack_12(sort_id(mesh.shader));
    identity.mesh = pack_16(sort_id(mesh.mesh));
    identity.texture = pack_12(sort_id(mesh.texture));
    resources = {ptr_value(mesh.shader),
                 ptr_value(mesh.mesh),
                 ptr_value(mesh.texture),
                 static_cast<std::uint32_t>(mesh.material_id)};
    break;
  }
  case DrawCmdType::FogBatch: {
    const auto& fog = std::get<FogBatchCmdIndex>(cmd);
    identity.mesh = pack_16(sort_id(fog.instance_block != nullptr
                                        ? static_cast<const void*>(fog.instance_block)
                                        : static_cast<const void*>(fog.instances)));
    resources = {
        ptr_value(fog.instance_block), ptr_value(fog.instances), fog.count, 0U};
    break;
  }
  case DrawCmdType::TerrainSurface:
    identity.material = pack_12(std::get<TerrainSurfaceCmdIndex>(cmd).sort_key);
    break;
  case DrawCmdType::PrimitiveBatch: {
    const auto& prim = std::get<PrimitiveBatchCmdIndex>(cmd);
    identity.mesh = pack_16(static_cast<std::uint32_t>(std::min<std::size_t>(
        prim.instance_count(), std::numeric_limits<std::uint16_t>::max())));
    resources = {prim.instance_count(), 0U, 0U, 0U};
    break;
  }
  case DrawCmdType::DrawPart: {
    const auto& part = std::get<DrawPartCmdIndex>(cmd);
    identity.material = pack_12(sort_id(part.material));
    identity.mesh = pack_16(sort_id(part.mesh));
    identity.texture = pack_12(sort_id(part.texture));
    identity.skeleton = part.palette.empty() ? 0U : 1U;
    resources = {ptr_value(part.material),
                 ptr_value(part.mesh),
                 ptr_value(part.texture),
                 static_cast<std::uint32_t>(part.material_id)};
    break;
  }
  case DrawCmdType::EffectBatch: {
    const auto& effect = std::get<EffectBatchCmdIndex>(cmd);
    identity.material = pack_12(static_cast<std::uint32_t>(effect.kind));
    break;
  }
  case DrawCmdType::ModeIndicator: {
    const auto& mode = std::get<ModeIndicatorCmdIndex>(cmd);
    identity.material = pack_12(static_cast<std::uint32_t>(mode.mode_type));
    break;
  }
  // CreatureFrame finds out which of them one call can draw.
  case DrawCmdType::RiggedCreature:
  // These are drawn in the order they are handed over: a road under the junction it
  // runs into, one piece of the same thing next to the other.
  case DrawCmdType::TerrainFeature:
  case DrawCmdType::TerrainScatter:
  case DrawCmdType::Grid:
  case DrawCmdType::GroundMarker:
  case DrawCmdType::Cylinder:
  case DrawCmdType::RainBatch:
    break;
  }

  entry.key = identity.pack();
  return entry;
}

void DrawQueue::build_prepared_batches() {
  m_prepared_batches.clear();
  const std::size_t count = m_sort_entries.size();
  std::size_t i = 0;
  while (i < count) {
    const DrawCmd& head = get_sorted(i);
    const DrawCmdType type = draw_cmd_type(head);
    PreparedBatchKind kind = PreparedBatchKind::Single;
    std::size_t end = i + 1;

    switch (type) {
    case DrawCmdType::Cylinder:
      while (end < count && get_sorted(end).index() == CylinderCmdIndex) {
        ++end;
      }
      if (end - i > 1U) {
        kind = PreparedBatchKind::CylinderInstanced;
      }
      break;
    case DrawCmdType::Mesh:
      while (end < count && can_batch_mesh(i, end)) {
        ++end;
      }
      if (end - i > 1U) {
        kind = PreparedBatchKind::MeshInstanced;
      }
      break;
    case DrawCmdType::DrawPart: {
      while (end < count && can_batch_draw_part(i, end)) {
        ++end;
      }
      constexpr std::size_t k_draw_part_min_run = 4;
      if (end - i >= k_draw_part_min_run) {
        kind = PreparedBatchKind::DrawPartInstanced;
      } else {
        end = i + 1;
      }
      break;
    }
    case DrawCmdType::RiggedCreature:
      while (end < count && get_sorted(end).index() == RiggedCreatureCmdIndex) {
        ++end;
      }
      if (end - i > 1U) {
        kind = PreparedBatchKind::RiggedCreatureInstanced;
      }
      break;
    case DrawCmdType::GroundMarker:
      while (end < count && get_sorted(end).index() == GroundMarkerCmdIndex) {
        ++end;
      }
      if (end - i > 1U) {
        kind = PreparedBatchKind::GroundMarkerInstanced;
      }
      break;
    case DrawCmdType::EffectBatch: {
      const auto& head_eff = std::get<EffectBatchCmdIndex>(head);
      while (end < count) {
        const DrawCmd& next_cmd = get_sorted(end);
        if (next_cmd.index() != EffectBatchCmdIndex) {
          break;
        }
        if (std::get<EffectBatchCmdIndex>(next_cmd).kind != head_eff.kind) {
          break;
        }
        ++end;
      }
      if (end - i > 1U) {
        kind = PreparedBatchKind::EffectInstanced;
      }
      break;
    }
    case DrawCmdType::ModeIndicator: {
      const auto& head_mode = std::get<ModeIndicatorCmdIndex>(head);
      while (end < count) {
        const DrawCmd& next_cmd = get_sorted(end);
        if (next_cmd.index() != ModeIndicatorCmdIndex) {
          break;
        }
        if (std::get<ModeIndicatorCmdIndex>(next_cmd).mode_type !=
            head_mode.mode_type) {
          break;
        }
        ++end;
      }
      if (end - i > 1U) {
        kind = PreparedBatchKind::ModeIndicatorInstanced;
      }
      break;
    }
    case DrawCmdType::TerrainSurface:
      while (end < count && can_batch_terrain_surface(i, end)) {
        ++end;
      }
      break;
    case DrawCmdType::TerrainFeature:
      while (end < count && can_batch_terrain_feature(i, end)) {
        ++end;
      }
      break;
    case DrawCmdType::TerrainScatter:
      while (end < count && can_batch_terrain_scatter(i, end)) {
        ++end;
      }
      break;
    case DrawCmdType::Grid:
    case DrawCmdType::FogBatch:
    case DrawCmdType::RainBatch:
    case DrawCmdType::PrimitiveBatch:
      break;
    }

    m_prepared_batches.push_back(
        PreparedBatch{.start = i, .count = end - i, .type = type, .kind = kind});
    i = end;
  }
}

auto DrawQueue::can_batch_draw_part(std::size_t sorted_idx_a,
                                    std::size_t sorted_idx_b) const -> bool {
  if (sorted_idx_a >= m_items.size() || sorted_idx_b >= m_items.size()) {
    return false;
  }
  const auto& a = get_sorted(sorted_idx_a);
  const auto& b = get_sorted(sorted_idx_b);
  if (a.index() != DrawPartCmdIndex || b.index() != DrawPartCmdIndex) {
    return false;
  }
  const auto& part_a = std::get<DrawPartCmdIndex>(a);
  const auto& part_b = std::get<DrawPartCmdIndex>(b);
  if (part_a.alpha < k_opaque_threshold || part_b.alpha < k_opaque_threshold) {
    return false;
  }
  return part_a.mesh == part_b.mesh && part_a.material == part_b.material &&
         part_a.texture == part_b.texture && part_a.material_id == part_b.material_id &&
         part_a.priority == part_b.priority && part_a.palette.empty() &&
         part_b.palette.empty();
}

auto DrawQueue::can_batch_terrain_surface(std::size_t sorted_idx_a,
                                          std::size_t sorted_idx_b) const -> bool {
  if (sorted_idx_a >= m_items.size() || sorted_idx_b >= m_items.size()) {
    return false;
  }
  const auto& a = get_sorted(sorted_idx_a);
  const auto& b = get_sorted(sorted_idx_b);
  if (a.index() != TerrainSurfaceCmdIndex || b.index() != TerrainSurfaceCmdIndex) {
    return false;
  }
  const auto& surface_a = std::get<TerrainSurfaceCmdIndex>(a);
  const auto& surface_b = std::get<TerrainSurfaceCmdIndex>(b);
  return surface_a.mesh != nullptr && surface_b.mesh != nullptr &&
         surface_a.wireframe == surface_b.wireframe;
}

auto DrawQueue::can_batch_terrain_feature(std::size_t sorted_idx_a,
                                          std::size_t sorted_idx_b) const -> bool {
  if (sorted_idx_a >= m_items.size() || sorted_idx_b >= m_items.size()) {
    return false;
  }
  const auto& a = get_sorted(sorted_idx_a);
  const auto& b = get_sorted(sorted_idx_b);
  if (a.index() != TerrainFeatureCmdIndex || b.index() != TerrainFeatureCmdIndex) {
    return false;
  }
  const auto& feature_a = std::get<TerrainFeatureCmdIndex>(a);
  const auto& feature_b = std::get<TerrainFeatureCmdIndex>(b);
  return feature_a.mesh != nullptr && feature_b.mesh != nullptr &&
         feature_a.kind == feature_b.kind &&
         feature_a.road_surface_kind == feature_b.road_surface_kind &&
         transparency_bucket(feature_a.alpha) == transparency_bucket(feature_b.alpha) &&
         feature_a.visibility.texture == feature_b.visibility.texture &&
         feature_a.visibility.size == feature_b.visibility.size &&
         feature_a.visibility.tile_size == feature_b.visibility.tile_size &&
         feature_a.visibility.explored_alpha == feature_b.visibility.explored_alpha &&
         feature_a.visibility.enabled == feature_b.visibility.enabled;
}

auto DrawQueue::can_batch_terrain_scatter(std::size_t sorted_idx_a,
                                          std::size_t sorted_idx_b) const -> bool {
  const auto* const a = std::get_if<TerrainScatterCmd>(&get_sorted(sorted_idx_a));
  const auto* const b = std::get_if<TerrainScatterCmd>(&get_sorted(sorted_idx_b));
  return a != nullptr && b != nullptr && a->looks_like(*b);
}

auto DrawQueue::sort_id(const void* ptr) noexcept -> std::uint32_t {
  if (ptr == nullptr) {
    return 0;
  }
  const auto value = static_cast<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(ptr));
  return static_cast<std::uint32_t>(value ^ (value >> 16U) ^ (value >> 32U));
}

} // namespace Render::GL
