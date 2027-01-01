#include <cstdint>
#include <optional>

#include "render/creature/pipeline/creature_pipeline_internal.h"
#include "render/creature/pipeline/deferred_poses.h"

namespace Render::Creature::Pipeline {

namespace creature_pipeline_detail {

namespace {

// For how long he may be drawn in the same pose before anybody could tell.
auto longest_kept_pose_s(const Render::GL::DetailView& detail,
                         const QMatrix4x4& world) -> float {
  // Arms and legs move against the body at about this speed, in metres a second. A
  // blow is faster, but is over before the eye has found it.
  constexpr float k_limb_speed = 2.0F;
  return detail.allowed_error(world.column(3).toVector3D(),
                              k_stride_reach,
                              world.column(1).toVector3D().length()) /
         k_limb_speed;
}

} // namespace

void submit_rigged_creature(const CreatureRenderAssetHandle& handle,
                            const Render::GL::RiggedMeshEntry& entry,
                            const CreatureRenderRequest& req,
                            const PlaybackLayers& layers,
                            const QMatrix4x4& draw_world,
                            Render::GL::ISubmitter& out,
                            const CreatureSubmissionContext* submission) {
  const CreatureAsset* asset = handle.asset;
  if (req.lod == CreatureLOD::Culled || asset == nullptr || asset->spec == nullptr ||
      handle.bind_palette.empty()) {
    return;
  }
  auto const& primary = layers.primary;
  auto const& blob = *primary.blob;

  const auto* skin_atlas = entry.skin_atlas.get();
  if (skin_atlas == nullptr) {
    return;
  }
  const bool layered = layers.overlap() || layers.floor_slopes;
  const bool frame_resident = skin_atlas->palette_block != nullptr &&
                              primary.global_frame < skin_atlas->frame_total;
  const bool use_resident_frames =
      frame_resident && primary.next_global_frame < skin_atlas->frame_total && !layered;

  const QMatrix4x4* frame_palette =
      frame_palette_for_global_frame(entry, primary.global_frame);
  if (frame_palette == nullptr) {
    return;
  }

  auto cmd = make_rigged_cmd(entry.mesh.get(),
                             draw_world,
                             frame_palette,
                             skin_atlas->bone_count,
                             req.role_colors,
                             req.base_color,
                             req.wear_params,
                             material_id_for_species(handle.archetype->species),
                             req.alpha,
                             req.character_motion,
                             req.eyelid_closure);
  cmd.cuts = req.cuts;
  cmd.worn = entry.worn.get();
  cmd.from_afar = entry.from_afar.get();

  if (frame_resident) {
    cmd.palette_block = skin_atlas->palette_block.get();
    cmd.palette_offset =
        static_cast<std::uint32_t>(static_cast<std::size_t>(primary.global_frame) *
                                   skin_atlas->frame_stride_bytes);
    if (use_resident_frames) {
      cmd.palette_next_offset = static_cast<std::uint32_t>(
          static_cast<std::size_t>(primary.next_global_frame) *
          skin_atlas->frame_stride_bytes);
      cmd.palette_lerp = std::clamp(primary.frame_lerp, 0.0F, 1.0F);
      cmd.palette_frames_resident = true;
      cmd.bone_palette_next =
          frame_palette_for_global_frame(entry, primary.next_global_frame);
    }
  }

  const std::uint32_t lerp_bucket = frame_lerp_bucket(primary.frame_lerp);
  const std::uint32_t bone_count = std::min<std::uint32_t>(
      skin_atlas->bone_count, Render::GL::RiggedCreatureCmd::k_max_owned_bones);
  auto& animation_diagnostics =
      Render::Profiling::CombatAnimationDiagnostics::instance();
  const bool record_body_pose =
      animation_diagnostics.enabled() || animation_diagnostics.logging_enabled();
  if (!use_resident_frames && (layered || lerp_bucket != 0U) &&
      can_compose_palette(blob, primary.global_frame, bone_count)) {
    // Diagnostics read the pose back as soon as it is submitted.
    auto* const deferred = submission != nullptr && !record_body_pose
                               ? submission->deferred_poses()
                               : nullptr;
    const PoseOwner owner{.entity_id = req.entity_id,
                          .instance_index = req.instance_index,
                          .species = static_cast<std::uint8_t>(blob.species_id())};
    if (const auto kept =
            layered && deferred != nullptr
                ? deferred->keep(owner,
                                 longest_kept_pose_s(submission->detail(), draw_world))
                : std::nullopt) {
      attach_packed_pose(cmd, *kept, bone_count);
    } else if (layered) {
      LayeredPose pose{.blob = &blob,
                       .blend_profile = asset->blend_profile,
                       .bone_count = bone_count,
                       .owner = owner,
                       .layers = layers};
      if (deferred != nullptr) {
        attach_packed_pose(cmd, deferred->add(std::move(pose)), bone_count);
      } else {
        auto palette = acquire_palette();
        compose_palette(pose, *palette);
        attach_owned_palette(cmd, std::move(palette), bone_count);
      }
    } else {
      const PaletteBlendKey key{.entry = &entry,
                                .frame = primary.global_frame,
                                .next_frame = primary.next_global_frame,
                                .lerp_bucket = lerp_bucket};
      attach_owned_palette(
          cmd,
          blend_cache().get_or_compute(
              key,
              [&]() -> OwnedPalette {
                LocalPose pose{};
                (void)sample_local_pose(blob, primary, bone_count, pose);
                auto palette = acquire_palette();
                skin_palette_from_local_pose(blob, pose, bone_count, *palette);
                return palette;
              }),
          bone_count);
    }
  }
  if (record_body_pose && asset->body_pose_probe != nullptr &&
      cmd.bone_palette != nullptr) {

    struct PalettePose {
      const QMatrix4x4* palette;
      const QMatrix4x4* next;
      float lerp;
      std::span<const QMatrix4x4> bind;
    };
    const PalettePose pose_source{
        cmd.bone_palette, cmd.bone_palette_next, cmd.palette_lerp, handle.bind_palette};
    asset->body_pose_probe(
        req.entity_id,
        req.instance_index,
        draw_world,
        cmd.bone_count,
        [](const void* user, std::uint32_t bone) -> QVector3D {
          const auto* source = static_cast<const PalettePose*>(user);
          // Resident palettes interpolate in the vertex shader. Probe the
          // same position so normal subframe motion doesn't look like a skip.
          auto const bind = source->bind[bone].column(3);
          auto const current = source->palette[bone] * bind;
          if (source->next == nullptr || source->lerp <= 0.0F) {
            return current.toVector3D();
          }
          auto const next = source->next[bone] * bind;
          return (current + (next - current) * source->lerp).toVector3D();
        },
        &pose_source);
  }
  out.rigged(std::move(cmd));
}

} // namespace creature_pipeline_detail

} // namespace Render::Creature::Pipeline
