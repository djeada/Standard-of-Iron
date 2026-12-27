#include "render/creature/humanoid/pipeline/humanoid_render_batch.h"

#include <QVector4D>

#include <algorithm>
#include <cstdint>
#include <utility>

#include "animation/ambient_pose_manifest.h"
#include "animation/attack_pose_manifest.h"
#include "animation/clip_manifest.h"
#include "render/creature/humanoid/humanoid_body_state.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_render_batch_support.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/profiling/frame_profile.h"

namespace Render::Creature::Pipeline {

namespace {

using BatchSupport::hash_combine;
using BatchSupport::hash_float;
using BatchSupport::hash_vec3;

[[nodiscard]] auto
hash_palette(const Render::GL::HumanoidPalette& p) noexcept -> std::uint64_t {
  std::uint64_t h = 0x84222325CBF29CE4ULL;
  h = hash_combine(h, hash_vec3(p.cloth));
  h = hash_combine(h, hash_vec3(p.skin));
  h = hash_combine(h, hash_vec3(p.leather));
  h = hash_combine(h, hash_vec3(p.leather_dark));
  h = hash_combine(h, hash_vec3(p.wood));
  h = hash_combine(h, hash_vec3(p.metal));
  h = hash_combine(h, hash_vec3(p.team_cloth));
  return h;
}

auto variant_hash(const Render::GL::HumanoidVariant& variant) noexcept
    -> std::uint64_t {
  std::uint64_t h = hash_palette(variant.palette);
  h = hash_combine(h, static_cast<std::uint64_t>(variant.facial_hair.style));
  h = hash_combine(h, hash_vec3(variant.facial_hair.color));
  h = hash_combine(h, hash_float(variant.facial_hair.length));
  h = hash_combine(h, hash_float(variant.facial_hair.thickness));
  h = hash_combine(h, hash_float(variant.facial_hair.coverage));
  h = hash_combine(h, hash_float(variant.facial_hair.greyness));
  h = hash_combine(h, hash_float(variant.muscularity));
  h = hash_combine(h, hash_float(variant.scarring));
  h = hash_combine(h, hash_float(variant.weathering));
  h = hash_combine(h, hash_float(variant.grime));
  h = hash_combine(h, hash_float(variant.bloodiness));
  h = hash_combine(h, hash_float(variant.pattern_seed));
  return h;
}

auto humanoid_role_color_cache() -> BatchSupport::RoleColorCache& {
  thread_local BatchSupport::RoleColorCache cache;
  return cache;
}

// A moving archer may play the shot on a layer above his stride.
auto bow_depth(const HumanoidAnimationSelection& selection) -> float {
  auto const shot = [](auto const& layer) {
    return Animation::is_humanoid_bow_shot_clip(
        layer.clip_id.value_or(Animation::k_unmapped_clip));
  };
  // During the handoff from carry the left hand is still reaching for
  // the string. Seat the arrow only once both arms belong to the shot.
  if (selection.transition.upper_body_weight > 0.005F) {
    return 0.0F;
  }
  auto const& upper = selection.upper_body_overlay;
  auto const& blend = selection.full_body_blend;
  if (upper.active() && shot(upper)) {
    return Animation::bow_nock_depth(upper.phase);
  }
  if (shot(selection)) {
    return Animation::bow_nock_depth(selection.phase);
  }
  if (blend.active() && shot(blend)) {
    return Animation::bow_nock_depth(blend.phase);
  }
  return selection.clip_id == Animation::k_humanoid_hold_bow_clip
             ? Animation::k_bow_ready_depth
             : 0.0F;
}

// Use the same attack and recoil clocks as the limbs. This is sampled from
// the published pose, so culling a row or seeking a replay needs no history.
void apply_character_motion(CreatureRenderRequest& req,
                            const CreatureGraphOutput& output,
                            const Render::GL::HumanoidAnimationContext& anim,
                            const HumanoidAnimationSelection& selection) {
  auto const& input = anim.inputs;
  auto const& gait = anim.gait;
  bool const fighting = input.keeps_weapon_ready() || input.is_attacking;
  bool const bone = req.creature_asset_id == k_skeleton_humanoid_asset;
  bool const full = output.lod == CreatureLOD::Full;
  bool const falling = input.is_dead || input.is_dying;
  float const travel =
      falling ? 0.0F
              : std::clamp(gait.locomotion_blend * (0.42F + 0.58F * gait.run_blend),
                           0.0F,
                           1.0F);
  FacialExpression expression = FacialExpression::None;
  float intensity = 0.0F;
  if (full && falling) {
    // The same closure channel lets the light die in a skull. Living bones
    // must never blink, even when standing in a motionless formation.
    req.eyelid_closure =
        input.is_dead
            ? 1.0F
            : std::clamp(input.death_progress * (bone ? 1.6F : 3.0F), 0.0F, 1.0F);
  } else if (full && !bone) {
    auto const seed = output.seed ^ (output.instance_index * 0x85EBCA6BU);
    req.eyelid_closure = Animation::humanoid_blink(input.time, seed);
    if (input.is_hit_reacting) {
      expression = FacialExpression::Flinch;
      float const t = std::clamp(input.hit_reaction_progress, 0.0F, 1.0F);
      float const wince =
          std::min(1.0F, 10.0F * t) * (1.0F - t * t * (3.0F - 2.0F * t));
      intensity = wince * std::clamp(input.hit_reaction_intensity, 0.55F, 1.0F);
      req.eyelid_closure =
          std::max(req.eyelid_closure, std::min(1.0F, intensity * 1.4F));
    } else if (input.is_routing) {
      expression = FacialExpression::Alarm;
      intensity = 0.82F + 0.18F * travel;
    } else if (input.is_attacking || input.is_casting) {
      expression = FacialExpression::Effort;
      float const swing =
          std::clamp(input.has_authored_action_phase ? input.authored_action_phase
                                                     : anim.attack_phase,
                     0.0F,
                     1.0F);
      intensity = 0.26F + 0.74F * (4.0F * swing * (1.0F - swing));
    } else if (input.keeps_weapon_ready() || input.is_in_hold_mode) {
      expression = FacialExpression::Focus;
      intensity = input.keeps_weapon_ready() ? 1.0F : 0.55F;
    } else if (input.is_healing) {
      expression = FacialExpression::Smile;
      intensity = 0.7F;
    } else if (travel > 0.02F || input.is_constructing) {
      expression = FacialExpression::Breath;
      intensity = std::max(travel, input.is_constructing ? 0.52F : 0.0F);
    } else {
      expression = FacialExpression::Rest;
      intensity = input.mouth_open;
    }
  }
  req.character_motion = CharacterMotion(fighting,
                                         expression,
                                         intensity,
                                         travel,
                                         travel > 0.0F ? gait.cycle_phase : 0.0F,
                                         falling ? 0.0F : bow_depth(selection));
}

constexpr std::uint32_t k_skin_variant_count = 6U;

auto soldier_skin_variant(const CreatureGraphOutput& output) noexcept -> float {
  if (output.instance_index == 0U) {
    return 0.0F;
  }
  std::uint32_t h =
      output.seed ^ (static_cast<std::uint32_t>(output.instance_index) * 0x9E3779B9U);
  h ^= h >> 16U;
  h *= 0x7FEB352DU;
  h ^= h >> 15U;
  return static_cast<float>(1U + h % k_skin_variant_count);
}

} // namespace

void add_humanoid(CreatureRenderBatch& batch,
                  const CreatureGraphOutput& output,
                  const Render::GL::HumanoidPose& pose,
                  const Render::GL::HumanoidVariant& variant,
                  const Render::GL::HumanoidAnimationContext& anim) {
  if (output.culled) {
    return;
  }

  auto const selection = output.humanoid_selection.has_value()
                             ? *output.humanoid_selection
                             : resolve_humanoid_animation_selection(
                                   output.spec, anim, output.seed, &variant);
  const auto* asset = CreatureAssetRegistry::instance().resolve(output.spec);
  if (asset == nullptr) {
    return;
  }

  if (output.pass_intent == RenderPassIntent::Shadow) {
    auto row = make_prepared_humanoid_row(output.spec,
                                          pose,
                                          variant,
                                          anim,
                                          output.world_matrix,
                                          output.seed,
                                          output.lod,
                                          output.entity_id,
                                          output.pass_intent);
    batch.add_row(std::move(row));
  }

  auto req = BatchSupport::build_request(
      output, selection.resolved_archetype, selection.state, selection.phase);
  req.creature_asset_id = asset->id;
  auto& reuse = batch.reuse_cache();
  const bool cached_asset =
      reuse.asset == asset->id && reuse.archetype == selection.resolved_archetype &&
      reuse.handle != Render::Creature::k_invalid_creature_render_asset_handle;
  if (cached_asset) {
    req.render_asset_handle = reuse.handle;
    if (output.pass_intent == RenderPassIntent::Main) {
      ++Render::Profiling::global_profile().render_asset_cache_hits;
    }
  } else {
    bool created_handle = false;
    auto& profile = Render::Profiling::global_profile();
    Render::Profiling::AccumulatorScope const scope(
        output.pass_intent == RenderPassIntent::Main
            ? &profile.render_asset_cache_lookup_us
            : nullptr);
    req.render_asset_handle =
        CreatureRenderAssetHandleRegistry::instance().get_or_create(
            asset->id, selection.resolved_archetype, &created_handle);
    if (output.pass_intent == RenderPassIntent::Main) {
      if (created_handle) {
        ++profile.render_asset_cache_misses;
      } else {
        ++profile.render_asset_cache_hits;
      }
    }
    reuse.asset = asset->id;
    reuse.archetype = selection.resolved_archetype;
    reuse.handle = req.render_asset_handle;
  }
  req.clip_variant = selection.clip_variant;
  req.clip_id = selection.clip_id.value_or(Animation::k_unmapped_clip);
  if (cached_asset && reuse.variant == &variant && reuse.role_colors != nullptr) {
    req.role_colors = reuse.role_colors;
    req.role_color_count = reuse.role_colors->count;
  } else {
    BatchSupport::populate_role_colors(
        humanoid_role_color_cache(), req, &variant, variant_hash(variant));
    reuse.variant = &variant;
    reuse.role_colors = req.role_colors;
  }
  req.wear_params = QVector4D(variant.weathering,
                              variant.grime,
                              variant.bloodiness,
                              variant.pattern_seed + soldier_skin_variant(output));
  apply_character_motion(req, output, anim, selection);
  req.full_body_blend.archetype = selection.full_body_blend.archetype;
  req.full_body_blend.state = selection.full_body_blend.state;
  req.full_body_blend.phase = selection.full_body_blend.phase;
  req.full_body_blend.weight = selection.full_body_blend.weight;
  req.full_body_blend.clip_variant = selection.full_body_blend.clip_variant;
  req.full_body_blend.clip_id =
      selection.full_body_blend.clip_id.value_or(Animation::k_unmapped_clip);
  req.full_body_blend.mode = selection.full_body_blend.mode;
  req.upper_body_overlay.archetype = selection.upper_body_overlay.archetype;
  req.upper_body_overlay.state = selection.upper_body_overlay.state;
  req.upper_body_overlay.phase = selection.upper_body_overlay.phase;
  req.upper_body_overlay.weight = selection.upper_body_overlay.weight;
  req.upper_body_overlay.clip_variant = selection.upper_body_overlay.clip_variant;
  req.upper_body_overlay.clip_id =
      selection.upper_body_overlay.clip_id.value_or(Animation::k_unmapped_clip);
  req.upper_body_overlay.mode = selection.upper_body_overlay.mode;
  req.upper_body_overlay.stride_blend = selection.upper_body_overlay.stride_blend;
  req.transition = selection.transition;
  batch.add_request(req);
}

void add_humanoid(CreatureRenderBatch& batch, const PreparedHumanoidBodyState& state) {
  add_humanoid(batch, state.graph, state.pose, state.variant, state.animation);
}

} // namespace Render::Creature::Pipeline
