#include "render/creature/pipeline/creature_pipeline_internal.h"
#include "render/creature/pipeline/deferred_poses.h"

namespace Render::Creature::Pipeline {

namespace creature_pipeline_detail {

void submit_rigged_creature(const CreatureRenderAssetHandle& handle,
                            CreatureLOD lod,
                            ArchetypeId archetype,
                            VariantId variant,
                            AnimationStateId state,
                            std::uint16_t clip_id,
                            std::uint8_t clip_variant,
                            std::uint32_t frame_in_clip,
                            std::shared_ptr<const Render::RoleColorPalette> role_colors,
                            std::uint16_t variant_bucket,
                            const QVector3D& base_color,
                            const QVector4D& wear_params,
                            const QMatrix4x4& world_from_unit,
                            const Render::Creature::Bpat::BpatBlob& blob,
                            std::uint32_t global_frame,
                            const ResolvedRequestPlayback& primary_playback,
                            const ResolvedRequestPlayback* full_body_blend,
                            const ResolvedRequestPlayback* upper_body_overlay,
                            const ResolvedTransition* transition,
                            float full_body_blend_weight,
                            float upper_body_overlay_weight,
                            std::uint32_t entity_id,
                            std::uint16_t instance_index,
                            float alpha,
                            CharacterMotion character_motion,
                            float eyelid_closure,
                            Render::GL::ISubmitter& out,
                            const CreatureSubmissionContext* submission) {
  const CreatureAsset* asset = handle.asset;
  if (lod == CreatureLOD::Culled || asset == nullptr || asset->spec == nullptr ||
      handle.bind_palette.empty()) {
    return;
  }
  auto& cache = rigged_cache_for(submission);

  const auto asset_key = rigged_asset_key(handle, lod, blob.species_id());
  const auto* entry = cache.require_rigged_asset(asset_key);
  if (entry == nullptr || entry->mesh == nullptr || entry->mesh->index_count() == 0U) {
    report_submit_cache_miss("rigged",
                             handle,
                             lod,
                             archetype,
                             variant,
                             state,
                             clip_id,
                             clip_variant,
                             frame_in_clip,
                             handle.attachment_set_id,
                             handle.attachments_hash);
    return;
  }

  const bool wants_layered_pose =
      (full_body_blend != nullptr && full_body_blend->valid() &&
       full_body_blend_weight > 0.0F) ||
      (upper_body_overlay != nullptr && upper_body_overlay->valid() &&
       upper_body_overlay_weight > 0.0F) ||
      (transition != nullptr && transition->active());
  const auto* skin_atlas = entry->skin_atlas.get();
  if (skin_atlas == nullptr) {
    return;
  }
  const bool frames_resident =
      skin_atlas->palette_block != nullptr && skin_atlas->frame_total != 0U &&
      global_frame < skin_atlas->frame_total &&
      primary_playback.next_global_frame < skin_atlas->frame_total;
  const bool use_resident_frames = frames_resident && !wants_layered_pose;

  const QMatrix4x4* frame_palette =
      frame_palette_for_global_frame(*entry, primary_playback.global_frame);
  if (frame_palette == nullptr) {
    return;
  }
  QMatrix4x4 const& draw_world = world_from_unit;

  const bool low_minimal =
      lod == CreatureLOD::Minimal &&
      Render::GraphicsSettings::instance().quality() == Render::GraphicsQuality::Low;
  const std::size_t geometry_level =
      submission != nullptr && (lod == CreatureLOD::Full || low_minimal)
          ? submission->reduced_geometry().level(draw_world, entry->height)
          : 0U;
  auto* const reduced_body = entry->reduced_mesh.at_level(geometry_level);

  auto cmd = make_rigged_cmd(reduced_body != nullptr ? reduced_body : entry->mesh.get(),
                             draw_world,
                             frame_palette,
                             skin_atlas->bone_count,
                             std::move(role_colors),
                             base_color,
                             wear_params,
                             material_id_for_species(handle.archetype->species),
                             alpha,
                             character_motion,
                             eyelid_closure);

  const bool skin_ubo_covers_frame = skin_atlas->palette_block != nullptr &&
                                     skin_atlas->frame_total != 0U &&
                                     global_frame < skin_atlas->frame_total;
  if (skin_ubo_covers_frame) {
    cmd.palette_block = skin_atlas->palette_block.get();
    cmd.palette_offset = static_cast<std::uint32_t>(
        static_cast<std::size_t>(global_frame) * skin_atlas->frame_stride_bytes);
    if (use_resident_frames) {
      cmd.palette_next_offset = static_cast<std::uint32_t>(
          static_cast<std::size_t>(primary_playback.next_global_frame) *
          skin_atlas->frame_stride_bytes);
      cmd.palette_lerp = std::clamp(primary_playback.frame_lerp, 0.0F, 1.0F);
      cmd.palette_frames_resident = true;
      cmd.bone_palette_next =
          frame_palette_for_global_frame(*entry, primary_playback.next_global_frame);
    }
  }

  const bool full_body_active = full_body_blend != nullptr &&
                                full_body_blend->valid() &&
                                full_body_blend_weight > 0.0F;
  const bool overlay_active = upper_body_overlay != nullptr &&
                              upper_body_overlay->valid() &&
                              upper_body_overlay_weight > 0.0F;
  const bool transition_active = transition != nullptr && transition->active();
  const bool layered = full_body_active || overlay_active || transition_active;
  const std::uint32_t lerp_bucket = frame_lerp_bucket(primary_playback.frame_lerp);
  const std::uint32_t bone_count = std::min<std::uint32_t>(
      skin_atlas->bone_count, Render::GL::RiggedCreatureCmd::k_max_owned_bones);
  auto& animation_diagnostics =
      Render::Profiling::CombatAnimationDiagnostics::instance();
  const bool record_body_pose =
      animation_diagnostics.enabled() || animation_diagnostics.logging_enabled();
  if (!use_resident_frames && (layered || lerp_bucket != 0U) &&
      can_compose_palette(blob, primary_playback.global_frame, bone_count)) {
    if (layered) {
      LayeredPose pose{.blob = &blob,
                       .blend_profile = asset->blend_profile,
                       .bone_count = bone_count,
                       .entity_id = entity_id,
                       .instance_index = instance_index,
                       .primary = primary_playback,
                       .palette = acquire_palette()};
      if (full_body_active) {
        pose.full_body = *full_body_blend;
        pose.full_body_weight = std::min(full_body_blend_weight, 1.0F);
      }
      if (overlay_active) {
        pose.overlay = *upper_body_overlay;
        pose.overlay_weight = std::min(upper_body_overlay_weight, 1.0F);
      }
      if (transition_active) {
        pose.transition = *transition;
      }
      attach_owned_palette(cmd, pose.palette, bone_count);
      auto* const deferred =
          submission != nullptr ? submission->deferred_poses() : nullptr;
      // Diagnostics read the pose back as soon as it is submitted.
      if (deferred != nullptr && !record_body_pose) {
        deferred->add(std::move(pose));
      } else {
        compose_palette(pose);
      }
    } else {
      const PaletteBlendKey key{.entry = entry,
                                .frame = primary_playback.global_frame,
                                .next_frame = primary_playback.next_global_frame,
                                .lerp_bucket = lerp_bucket};
      attach_owned_palette(
          cmd,
          blend_cache().get_or_compute(
              key,
              [&]() -> OwnedPalette {
                LocalPose pose{};
                (void)sample_local_pose(blob, primary_playback, bone_count, pose);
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
        entity_id,
        instance_index,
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
  for (std::size_t index = 0; index < entry->attachment_meshes.size(); ++index) {
    const auto& attachment_mesh = entry->attachment_meshes[index];
    if (attachment_mesh == nullptr || attachment_mesh->index_count() == 0U) {
      continue;
    }
    auto* const reduced =
        index < entry->reduced_attachment_meshes.size()
            ? entry->reduced_attachment_meshes[index].at_level(geometry_level)
            : nullptr;
    auto attachment_cmd = cmd;
    attachment_cmd.mesh = reduced != nullptr ? reduced : attachment_mesh.get();
    out.rigged(std::move(attachment_cmd));
  }
  out.rigged(std::move(cmd));
}

auto submit_snapshot_creature(
    const CreatureRenderAssetHandle& handle,
    CreatureLOD lod,
    Render::Creature::ArchetypeId archetype,
    Render::Creature::VariantId variant,
    Render::Creature::AnimationStateId state,
    std::uint16_t clip_id,
    std::uint8_t clip_variant,
    std::shared_ptr<const Render::RoleColorPalette> role_colors,
    std::uint16_t variant_bucket,
    const QVector3D& base_color,
    const QVector4D& wear_params,
    const QMatrix4x4& world_from_unit,
    const Render::Creature::Bpat::BpatBlob& blob,
    std::uint32_t global_frame,
    std::uint32_t frame_in_clip,
    std::uint32_t entity_id,
    std::uint16_t instance_index,
    float alpha,
    CharacterMotion character_motion,
    float eyelid_closure,
    Render::GL::ISubmitter& out,
    const CreatureSubmissionContext* submission,
    bool allow_bake_fallback) -> bool {
  const CreatureAsset* asset = handle.asset;
  if (lod == CreatureLOD::Culled || asset == nullptr || asset->spec == nullptr ||
      handle.bind_palette.empty()) {
    return false;
  }

  auto& animation_diagnostics =
      Render::Profiling::CombatAnimationDiagnostics::instance();
  const bool record_body_pose =
      animation_diagnostics.enabled() || animation_diagnostics.logging_enabled();
  if (record_body_pose && asset->body_pose_probe != nullptr) {

    struct BlobPose {
      const Render::Creature::Bpat::BpatBlob* blob;
      std::uint32_t global_frame;
    };
    const BlobPose pose_source{&blob, global_frame};
    auto const palette = blob.frame_palette_view(global_frame);
    asset->body_pose_probe(
        entity_id,
        instance_index,
        world_from_unit,
        static_cast<std::uint32_t>(palette.size()),
        [](const void* user, std::uint32_t bone) -> QVector3D {
          const auto* source = static_cast<const BlobPose*>(user);
          return source->blob->bone_global_matrix(source->global_frame, bone)
              .column(3)
              .toVector3D();
        },
        &pose_source);
  }

  if (submission == nullptr) {
    return false;
  }

  const auto key = make_snapshot_key(
      handle, archetype, variant, state, clip_id, clip_variant, frame_in_clip);

  if (!handle.has_static_attachments && has_prebaked_snapshot_mesh(*asset, lod)) {
    const auto* mesh_blob =
        Render::Creature::Snapshot::SnapshotMeshRegistry::instance().blob(
            asset->snapshot_mesh_species_id, lod);
    if (mesh_blob != nullptr) {
      std::uint32_t mesh_global_frame = 0U;
      if (mesh_blob->resolve_global_frame(clip_id, frame_in_clip, mesh_global_frame)) {
        const auto* snap = submission->snapshot_meshes().get_or_load(
            key, *mesh_blob, mesh_global_frame);
        if (snap != nullptr && snap->mesh != nullptr &&
            snap->mesh->index_count() != 0U) {
          auto cmd = make_rigged_cmd(snap->mesh.get(),
                                     world_from_unit,
                                     Render::GL::SnapshotMeshCache::identity_palette(),
                                     1U,
                                     role_colors,
                                     base_color,
                                     wear_params,
                                     material_id_for_species(handle.archetype->species),
                                     alpha,
                                     character_motion,
                                     eyelid_closure);
          cmd.palette_block = nullptr;
          cmd.palette_offset = 0U;

          out.rigged(std::move(cmd));
          return true;
        }
        report_submit_cache_miss("snapshot_load",
                                 handle,
                                 lod,
                                 archetype,
                                 variant,
                                 state,
                                 clip_id,
                                 clip_variant,
                                 frame_in_clip,
                                 handle.attachment_set_id,
                                 handle.attachments_hash);
      }
    }
  }

  if (!allow_bake_fallback) {
    return false;
  }

  auto& rigged_cache = submission->rigged_meshes();
  const auto* source = create_creature_render_asset(
      rigged_cache, handle, lod, blob, variant_bucket, false);
  if (source == nullptr || source->mesh == nullptr ||
      source->mesh->index_count() == 0U) {
    report_submit_cache_miss("snapshot_source_rigged",
                             handle,
                             lod,
                             archetype,
                             variant,
                             state,
                             clip_id,
                             clip_variant,
                             frame_in_clip,
                             handle.attachment_set_id,
                             handle.attachments_hash);
    return false;
  }

  if (source->skin_atlas == nullptr || source->skin_atlas->palettes.empty() ||
      source->skin_atlas->bone_count == 0 ||
      global_frame >= source->skin_atlas->frame_total) {
    return false;
  }

  const auto* snap =
      submission->snapshot_meshes().get_or_bake(key, *source, global_frame);
  if (snap == nullptr || snap->mesh == nullptr || snap->mesh->index_count() == 0U) {
    report_submit_cache_miss("snapshot_bake",
                             handle,
                             lod,
                             archetype,
                             variant,
                             state,
                             clip_id,
                             clip_variant,
                             frame_in_clip,
                             handle.attachment_set_id,
                             handle.attachments_hash);
    return false;
  }

  auto cmd = make_rigged_cmd(snap->mesh.get(),
                             world_from_unit,
                             Render::GL::SnapshotMeshCache::identity_palette(),
                             1U,
                             std::move(role_colors),
                             base_color,
                             wear_params,
                             material_id_for_species(handle.archetype->species),
                             alpha,
                             character_motion,
                             eyelid_closure);
  cmd.palette_block = nullptr;
  cmd.palette_offset = 0U;

  for (const auto& attachment_mesh : snap->attachment_meshes) {
    if (attachment_mesh == nullptr || attachment_mesh->index_count() == 0U) {
      continue;
    }
    auto attachment_cmd = cmd;
    attachment_cmd.mesh = attachment_mesh.get();
    out.rigged(std::move(attachment_cmd));
  }

  out.rigged(std::move(cmd));
  return true;
}

} // namespace creature_pipeline_detail

} // namespace Render::Creature::Pipeline
