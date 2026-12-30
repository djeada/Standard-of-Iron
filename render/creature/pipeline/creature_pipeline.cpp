#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "render/creature/pipeline/creature_pipeline_internal.h"
#include "render/creature/pipeline/tracked_bone.h"

namespace Render::Creature::Pipeline {

namespace creature_pipeline_detail {

namespace {

// Up to this a floor counts as level.
constexpr float k_level_slope = 0.01F;

} // namespace

void report_submit_cache_miss(std::string_view path,
                              const CreatureRenderAssetHandle& handle,
                              CreatureLOD lod,
                              ArchetypeId archetype,
                              VariantId variant,
                              AnimationStateId state,
                              std::uint16_t clip_id,
                              std::uint8_t clip_variant,
                              std::uint32_t frame_in_clip,
                              std::uint32_t attachment_set_id,
                              std::uint64_t attachments_hash) {
  if (!runtime_bake_forbidden()) {
    return;
  }
  const auto asset_id = static_cast<std::uint32_t>(
      handle.asset != nullptr ? handle.asset->id : k_invalid_creature_asset);

  auto mix = [](std::uint64_t seed, std::uint64_t value) noexcept -> std::uint64_t {
    seed ^= value + 0x9E3779B97F4A7C15ULL + (seed << 6U) + (seed >> 2U);
    return seed;
  };
  std::uint64_t identity = std::hash<std::string_view>{}(path);
  identity = mix(identity, static_cast<std::uint64_t>(archetype));
  identity = mix(identity, asset_id);
  identity = mix(identity, static_cast<std::uint64_t>(lod));
  identity = mix(identity, static_cast<std::uint64_t>(state));
  identity = mix(identity, clip_id);
  identity = mix(identity, frame_in_clip);
  identity = mix(identity, static_cast<std::uint64_t>(variant));
  identity = mix(identity, clip_variant);
  identity = mix(identity, attachment_set_id);
  identity = mix(identity, attachments_hash);
  if (!note_runtime_bake_violation(RuntimeBakeOperation::CreatureSubmitMiss,
                                   identity)) {
    return;
  }

  const auto* descriptor =
      Render::Creature::ArchetypeRegistry::instance().get(archetype);
  std::ostringstream detail;
  detail << "path=" << path << " archetype=" << static_cast<std::uint32_t>(archetype)
         << " (" << (descriptor != nullptr ? descriptor->debug_name : std::string("?"))
         << ")" << " asset=" << asset_id << " lod=" << static_cast<int>(lod)
         << " state=" << static_cast<int>(state) << " clip=" << clip_id
         << " frame_in_clip=" << frame_in_clip
         << " variant=" << static_cast<std::uint32_t>(variant)
         << " clip_variant=" << static_cast<int>(clip_variant)
         << " attachment_set_id=" << attachment_set_id << " attachments_hash=0x"
         << std::hex << attachments_hash;
  log_runtime_bake_violation(RuntimeBakeOperation::CreatureSubmitMiss, detail.str());
}

auto rigged_cache_for(const CreatureSubmissionContext* submission)
    -> Render::GL::RiggedMeshCache& {
  return submission != nullptr ? submission->rigged_meshes()
                               : detached_rigged_mesh_cache();
}

auto material_id_for_species(CreatureKind species) noexcept -> std::int32_t {
  const SpeciesContract* contract = species_contract(species);
  return contract != nullptr ? contract->material_id : 0;
}

auto make_rigged_cmd(Render::GL::RiggedMesh* mesh,
                     const QMatrix4x4& world_from_unit,
                     const QMatrix4x4* bone_palette,
                     std::uint32_t bone_count,
                     std::shared_ptr<const Render::RoleColorPalette> role_colors,
                     const QVector3D& base_color,
                     const QVector4D& wear_params,
                     std::int32_t material_id,
                     float alpha,
                     CharacterMotion character_motion,
                     float eyelid_closure) -> Render::GL::RiggedCreatureCmd {
  Render::GL::RiggedCreatureCmd cmd{};
  cmd.mesh = mesh;
  cmd.world = world_from_unit;
  cmd.bone_count = bone_count;
  cmd.bone_palette = bone_palette;
  cmd.role_color_count = role_colors != nullptr ? role_colors->count : 0U;
  cmd.role_colors = std::move(role_colors);
  cmd.color = base_color;
  cmd.wear_params = wear_params;
  cmd.material_id = material_id;
  cmd.alpha = alpha;
  cmd.character_motion = character_motion;
  cmd.eyelid_closure = eyelid_closure;
  return cmd;
}

auto resolve_playback_handle(const CreatureRenderAssetHandle& primary_handle,
                             CreatureAssetId asset_id,
                             ArchetypeId archetype) noexcept
    -> const CreatureRenderAssetHandle* {
  if (archetype == k_invalid_archetype) {
    return nullptr;
  }
  if (primary_handle.archetype != nullptr &&
      primary_handle.archetype->id == archetype) {
    return &primary_handle;
  }
  auto const alt_handle_id =
      CreatureRenderAssetHandleRegistry::instance().get_or_create(asset_id, archetype);
  return CreatureRenderAssetHandleRegistry::instance().get(alt_handle_id);
}

auto resolve_request_playback(const CreatureRenderAssetHandle& primary_handle,
                              CreatureAssetId asset_id,
                              ArchetypeId archetype,
                              AnimationStateId state,
                              float phase,
                              std::uint8_t clip_variant,
                              std::uint16_t explicit_clip_id) noexcept
    -> ResolvedRequestPlayback {
  ResolvedRequestPlayback resolved{};
  resolved.archetype = archetype;
  resolved.state = state;
  resolved.clip_variant = clip_variant;
  resolved.handle = resolve_playback_handle(primary_handle, asset_id, archetype);
  if (resolved.handle == nullptr) {
    return resolved;
  }

  auto const state_index = static_cast<std::size_t>(state);
  if (state_index >= resolved.handle->playback.size()) {
    return resolved;
  }

  const CreatureClipPlaybackDesc& playback_desc =
      resolved.handle->playback[state_index];
  bool const has_explicit_clip = explicit_clip_id != Animation::k_unmapped_clip;
  std::uint8_t effective_clip_variant = has_explicit_clip ? 0U : clip_variant;
  std::uint16_t effective_clip_id =
      has_explicit_clip
          ? explicit_clip_id
          : ((clip_variant == 0U)
                 ? playback_desc.clip_id
                 : Render::Creature::ArchetypeRegistry::instance().resolve_bpat_clip(
                       archetype, state, clip_variant));

  ResolvedClipPlayback playback =
      (effective_clip_id == playback_desc.clip_id)
          ? resolve_bpat_playback(playback_desc.blob, playback_desc.clip_id, phase)
          : resolve_bpat_playback(
                resolved.handle->asset->bpat_species_id, effective_clip_id, phase);
  if (!has_explicit_clip && effective_clip_id != playback_desc.clip_id &&
      (playback.blob == nullptr ||
       !playback.blob->clip_is_variant_of(
           playback_desc.clip_id, effective_clip_id, effective_clip_variant))) {
    effective_clip_variant = 0U;
    effective_clip_id = playback_desc.clip_id;

    playback =
        playback_desc.blob != nullptr
            ? resolve_bpat_playback(playback_desc.blob, playback_desc.clip_id, phase)
            : resolve_bpat_playback(resolved.handle->asset->bpat_species_id,
                                    playback_desc.clip_id,
                                    phase);
  }
  if (playback.blob == nullptr) {
    return resolved;
  }

  resolved.blob = playback.blob;
  resolved.clip_id = effective_clip_id;
  resolved.clip_variant = effective_clip_variant;
  resolved.global_frame = playback.global_frame;
  resolved.frame_in_clip = playback.frame_in_clip;
  resolved.next_global_frame = playback.next_global_frame;
  resolved.next_frame_in_clip = playback.next_frame_in_clip;
  resolved.frame_lerp = playback.frame_lerp;
  return resolved;
}

auto weightiest_playback(const PlaybackLayers& layers) noexcept
    -> const ResolvedRequestPlayback& {
  if (layers.seated()) {
    return layers.overlay;
  }
  auto const& transition = layers.transition;
  float const outgoing =
      transition.active() ? std::clamp(transition.upper_body_weight, 0.0F, 1.0F) : 0.0F;
  auto const* weightiest = &layers.primary;
  float most = (1.0F - outgoing) * (1.0F - layers.full_body_weight);
  if (float const weight = (1.0F - outgoing) * layers.full_body_weight;
      layers.full_body_weight > 0.0F && weight >= most) {
    weightiest = &layers.full_body;
    most = weight;
  }
  for (std::size_t index = 0; index < transition.sources.size(); ++index) {
    float const weight = outgoing * transition.upper_shares[index];
    if (transition.sources[index].valid() && weight > most) {
      weightiest = &transition.sources[index];
      most = weight;
    }
  }
  return *weightiest;
}

void bump_lod_counters(CreatureLOD lod, SubmitStats& stats) {
  switch (lod) {
  case CreatureLOD::Full:
    ++stats.lod_full;
    break;
  case CreatureLOD::Minimal:
    ++stats.lod_minimal;
    break;
  case CreatureLOD::Culled:
    ++stats.lod_billboard;
    break;
  }
}

void publish_submit_stats(const SubmitStats& stats) noexcept {
  using Render::Profiling::AssetCounter;
  using Render::Profiling::count_asset;
  count_asset(AssetCounter::RiggedCacheHit, stats.rigged_cache_hits);
  count_asset(AssetCounter::RiggedCacheMiss, stats.rigged_cache_misses);
  count_asset(AssetCounter::SkinAtlasBuild, stats.skin_atlas_builds);
  count_asset(AssetCounter::SkinUboUpload, stats.skin_ubo_uploads);
  count_asset(AssetCounter::SkinUboBytes, stats.skin_ubo_bytes_uploaded);
}

} // namespace creature_pipeline_detail

using namespace creature_pipeline_detail;

void CreaturePipeline::place_requests(
    std::span<const Render::Creature::CreatureRenderRequest> requests,
    const Render::GL::DetailView& detail,
    PlacedRequests& placed) {
  placed.clear();
  placed.each.resize(requests.size());
  SubmitStats& stats = placed.stats;

  // Those who come together nearly always look the same.
  auto last_handle_id = Render::Creature::k_invalid_creature_render_asset_handle;
  const CreatureRenderAssetHandle* last_handle = nullptr;

  const auto place_one = [&](const Render::Creature::CreatureRenderRequest& req,
                             PlacedRequest& place) {
    // Its shadow is drawn with the others of its batch.
    if (req.pass == RenderPassIntent::Shadow) {
      return;
    }
    ++stats.entities_submitted;
    bump_lod_counters(req.lod, stats);

    auto handle_id = req.render_asset_handle;
    if (handle_id == Render::Creature::k_invalid_creature_render_asset_handle) {
      handle_id = CreatureRenderAssetHandleRegistry::instance().get_or_create(
          req.creature_asset_id, req.archetype);
    }
    if (handle_id != last_handle_id) {
      last_handle_id = handle_id;
      last_handle = CreatureRenderAssetHandleRegistry::instance().get(handle_id);
    }
    const CreatureRenderAssetHandle* const handle = last_handle;
    if (handle == nullptr || !handle->valid() || req.lod == CreatureLOD::Culled) {
      return;
    }

    PlaybackLayers& layers = place.layers;
    layers.primary = resolve_request_playback(*handle,
                                              req.creature_asset_id,
                                              req.archetype,
                                              req.state,
                                              req.phase,
                                              req.clip_variant,
                                              req.clip_id);
    layers.trunk_give_degrees = req.trunk_give_degrees;
    layers.trunk_turn_degrees = req.trunk_turn_degrees;
    auto const& primary = layers.primary;
    if (!primary.valid()) {
      return;
    }
    auto& full_body = layers.full_body;
    auto& overlay = layers.overlay;
    auto& transition = layers.transition;
    if (req.full_body_blend.active()) {
      full_body = resolve_request_playback(*handle,
                                           req.creature_asset_id,
                                           req.full_body_blend.archetype,
                                           req.full_body_blend.state,
                                           req.full_body_blend.phase,
                                           req.full_body_blend.clip_variant,
                                           req.full_body_blend.clip_id);
      layers.full_body_weight =
          full_body.valid() ? std::min(req.full_body_blend.weight, 1.0F) : 0.0F;
    }
    if (req.upper_body_overlay.active()) {
      overlay = resolve_request_playback(*handle,
                                         req.creature_asset_id,
                                         req.upper_body_overlay.archetype,
                                         req.upper_body_overlay.state,
                                         req.upper_body_overlay.phase,
                                         req.upper_body_overlay.clip_variant,
                                         req.upper_body_overlay.clip_id);
      overlay.overlay_mode = req.upper_body_overlay.mode;
      overlay.stride_blend = req.upper_body_overlay.stride_blend;
      layers.overlay_weight =
          overlay.valid() ? std::min(req.upper_body_overlay.weight, 1.0F) : 0.0F;
    }
    if (req.transition.active()) {
      for (std::size_t index = 0; index < req.transition.sources.size(); ++index) {
        auto const& source = req.transition.sources[index];
        if (source.clip_id == Animation::k_unmapped_clip) {
          continue;
        }
        transition.sources[index] = resolve_request_playback(*handle,
                                                             req.creature_asset_id,
                                                             req.transition.archetype,
                                                             source.state,
                                                             source.phase,
                                                             source.clip_variant,
                                                             source.clip_id);
        transition.upper_shares[index] = source.upper_body_share;
        transition.lower_shares[index] = source.lower_body_share;
      }
      transition.upper_body_weight = req.transition.upper_body_weight;
      transition.lower_body_weight = req.transition.lower_body_weight;
      transition.stride_weight = req.transition.stride_weight;
    }

    // Ground the clip that survives distance culling.
    if (layers.full_body_weight > 0.0F) {
      ++stats.full_body_blend_requests;
    }
    if (layers.overlay_weight > 0.0F) {
      ++stats.upper_body_overlay_requests;
    }
    if (transition.active()) {
      ++stats.transition_blend_requests;
    }

    if (req.lod == CreatureLOD::Minimal && handle->far_shows_one_clip &&
        !req.has_animated_attachment && layers.overlap()) {
      layers = PlaybackLayers{.primary = weightiest_playback(layers)};
      ++stats.far_blends_left_out;
    }

    place.handle = handle;
    place.world = req.world;
    QMatrix4x4& draw_world = place.world;
    if (!req.world_already_grounded) {
      float contact_y = contact_y_for_playback(primary);
      if (layers.full_body_weight > 0.0F) {
        contact_y = contact_y * (1.0F - layers.full_body_weight) +
                    contact_y_for_playback(full_body) * layers.full_body_weight;
      }
      if (transition.active()) {
        float outgoing_contact = 0.0F;
        float outgoing_share = 0.0F;
        for (std::size_t index = 0; index < transition.sources.size(); ++index) {
          if (transition.sources[index].valid()) {
            outgoing_contact += contact_y_for_playback(transition.sources[index]) *
                                transition.lower_shares[index];
            outgoing_share += transition.lower_shares[index];
          }
        }
        if (outgoing_share > 1.0e-4F) {
          float const outgoing_weight =
              std::clamp(transition.lower_body_weight, 0.0F, 1.0F);
          float const outgoing_ground = outgoing_contact / outgoing_share;
          transition.stride_ground_delta = outgoing_ground - contact_y;
          contact_y =
              contact_y * (1.0F - outgoing_weight) + outgoing_ground * outgoing_weight;
        }
      }
      if (std::abs(contact_y) > 1.0e-6F) {
        QMatrix4x4 adjusted = req.world;
        QVector3D origin = adjusted.column(3).toVector3D();
        // Frame contacts are stored in the skeleton's local units.
        origin.setY(origin.y() - contact_y * adjusted.column(1).toVector3D().length());
        adjusted.setColumn(3, QVector4D(origin, 1.0F));
        draw_world = adjusted;
      }
      if (!req.floor_normal.isNull() && !layers.seated() &&
          primary.blob->clip_supplies_ground_contact(primary.clip_id)) {
        // Transform the floor through the complete draw matrix, including
        // nonuniform scale, traversal lean and recoil. A point p is clear
        // when dot(floor, (p, 1)) >= 0 in the local skeleton.
        auto const projection = [&](int axis) {
          return QVector3D::dotProduct(req.floor_normal,
                                       draw_world.column(axis).toVector3D());
        };
        float const up = projection(1);
        if (up > 1.0e-4F) {
          layers.floor = QVector4D(projection(0) / up,
                                   1.0F,
                                   projection(2) / up,
                                   (draw_world(1, 3) - req.world(1, 3)) / up);
          float const slope = std::abs(layers.floor.x()) + std::abs(layers.floor.z());
          float const lifts = slope * k_stride_reach;
          layers.floor_slopes =
              slope > k_level_slope &&
              lifts > detail.allowed_error(draw_world.column(3).toVector3D(),
                                           k_stride_reach,
                                           draw_world.column(1).toVector3D().length());
        }
      }
    }
  };

  for (std::size_t i = 0; i < requests.size(); ++i) {
    place_one(requests[i], placed.each[i]);
  }
}

namespace {

void submit_one(const Render::Creature::CreatureRenderRequest& req,
                const PlacedRequest& placed,
                Render::GL::ISubmitter& out,
                const CreatureSubmissionContext* submission) {
  const CreatureRenderAssetHandle* const handle = placed.handle;
  const PlaybackLayers& layers = placed.layers;
  const ResolvedRequestPlayback& primary = layers.primary;
  const QMatrix4x4& draw_world = placed.world;

  resolve_bone_probe(req, draw_world, primary);
  if (auto const watched =
          req.instance_index == 0U ? watched_bone(req.entity_id) : std::nullopt) {
    auto const place_in = [&](const ResolvedRequestPlayback& playback) {
      return (draw_world * bone_global_at(playback, *watched)).column(3).toVector3D();
    };
    QVector3D place = place_in(primary);
    if (layers.overlay_weight > 0.0F &&
        overlay_bones(layers.overlay.overlay_mode, handle->asset->blend_profile)
            .contains(*watched)) {
      place = place * (1.0F - layers.overlay_weight) +
              place_in(layers.overlay) * layers.overlay_weight;
    }
    place_tracked_bone(req.entity_id, place);
  }

  std::optional<RuntimeBakeAllowScope> first_use_bake;
  if (bakes_on_first_use(primary.archetype)) {
    first_use_bake.emplace();
  }

  auto& asset_cache = rigged_cache_for(submission);
  const auto* entry = asset_cache.find_rigged_asset(
      rigged_asset_key(*handle, req.lod, primary.blob->species_id()));
  if (entry == nullptr) {
    entry = create_creature_render_asset(asset_cache,
                                         *handle,
                                         req.lod,
                                         *primary.blob,
                                         static_cast<std::uint16_t>(req.variant),
                                         submission != nullptr);
  }
  if (entry == nullptr || entry->mesh == nullptr || entry->mesh->index_count() == 0U) {
    report_submit_cache_miss("rigged",
                             *handle,
                             req.lod,
                             primary.archetype,
                             req.variant,
                             primary.state,
                             primary.clip_id,
                             primary.clip_variant,
                             primary.frame_in_clip,
                             handle->attachment_set_id,
                             handle->attachments_hash);
    return;
  }

  submit_rigged_creature(*handle, *entry, req, layers, draw_world, out, submission);
}

} // namespace

auto CreaturePipeline::submit_placed(
    std::span<const Render::Creature::CreatureRenderRequest> requests,
    const PlacedRequests& placed,
    Render::GL::ISubmitter& out) const -> SubmitStats {
  SubmitStats stats = placed.stats;
  if (requests.empty()) {
    return stats;
  }

  const CreatureSubmissionContext* submission = resolve_creature_submission(out);
  if (submission != nullptr) {
    submission->rigged_meshes().reset_frame_stats();
  }
  for (std::size_t i = 0; i < requests.size(); ++i) {
    if (placed.each[i].handle != nullptr) {
      submit_one(requests[i], placed.each[i], out, submission);
    }
  }

  if (submission != nullptr) {
    const auto& rs = submission->rigged_meshes().frame_stats();
    stats.rigged_cache_hits = rs.hits;
    stats.rigged_cache_misses = rs.misses;
    stats.rigged_cache_bakes = rs.bakes;
    stats.skin_atlas_builds = rs.skin_atlas_builds;
    stats.skin_ubo_uploads = rs.skin_ubo_uploads;
    stats.skin_ubo_bytes_uploaded = rs.skin_ubo_bytes_uploaded;
    publish_submit_stats(stats);
  }

  return stats;
}

auto CreaturePipeline::submit_requests(
    std::span<const Render::Creature::CreatureRenderRequest> requests,
    Render::GL::ISubmitter& out) const -> SubmitStats {
  thread_local PlacedRequests placed;
  const CreatureSubmissionContext* submission = resolve_creature_submission(out);
  place_requests(requests,
                 submission != nullptr ? submission->detail()
                                       : Render::GL::DetailView{},
                 placed);
  return submit_placed(requests, placed, out);
}

} // namespace Render::Creature::Pipeline
