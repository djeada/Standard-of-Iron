#include "render/creature/horse/prepare.h"

#include <QDebug>
#include <QMatrix4x4>
#include <QVector3D>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "animation/clip_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "render/creature/horse/horse_body_state.h"
#include "render/creature/horse/horse_clip_contact.h"
#include "render/creature/horse/horse_components.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/horse/horse_render_batch.h"
#include "render/creature/horse/horse_renderer_base.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/asset/veteran_regalia.h"
#include "render/creature/pipeline/corpse_sink.h"
#include "render/creature/pipeline/creature_prepared_state.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/quadruped/mount_scale.h"
#include "render/creature/quadruped/quadruped_prepare.h"
#include "render/creature/quadruped/render_stats.h"
#include "render/creature/quadruped/runtime_context.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"
#include "render/frame/terrain_contact.h"
#include "render/math/creature_math_utils.h"
#include "scene/camera.h"

namespace Render::Horse {

namespace {

constexpr auto k_horse_clips = Animation::horse_clip_table();
constexpr float k_ground_clearance_epsilon = 1.0e-5F;
constexpr float k_horse_max_ground_pitch_degrees = 22.0F;

auto default_full_horse_request_seed(const Render::GL::DrawContext& ctx) noexcept
    -> std::uint32_t {
  if (ctx.entity == nullptr) {
    return 0U;
  }
  return Render::Creature::stable_entity_seed(ctx.entity->get_id());
}

// The ground sample and the visible body must use the same clip and
// clock, including when a galloping horse begins to fall.
struct HorsePlayback {
  Render::Creature::AnimationStateId state;
  float phase;
};

auto playback_of(const Render::GL::HorseClipMoment& clip) noexcept -> HorsePlayback {
  return {Render::GL::horse_state_of(clip), clip.phase};
}

auto horse_playback(const Render::GL::AnimationInputs& anim,
                    const Render::GL::HorseMotionSample& motion) noexcept
    -> HorsePlayback {
  using State = Render::Creature::AnimationStateId;
  if (anim.is_dying) {
    return {State::Die, anim.death_progress};
  }
  if (anim.is_dead) {
    return {State::Dead, 1.0F};
  }
  return playback_of(motion.clip());
}

// How much of the gait it is leaving a horse still shows. A fall has the whole body.
auto outgoing_share(const Render::GL::AnimationInputs& anim,
                    const Render::GL::HorseMotionSample& motion) noexcept -> float {
  return anim.is_dying || anim.is_dead ? 0.0F : motion.outgoing_weight;
}

// How high the lowest hoof is over the model's origin.
auto horse_contact_y(const Render::GL::AnimationInputs& anim,
                     const Render::GL::HorseMotionSample& motion) noexcept -> float {
  auto const contact = [](const HorsePlayback& playback) {
    return Render::Creature::Pipeline::horse_clip_contact_y(
               k_horse_clips[Animation::state_index(playback.state)], playback.phase)
        .value_or(0.0F);
  };
  float const now = contact(horse_playback(anim, motion));
  float const share = outgoing_share(anim, motion);
  return share > 0.0F ? std::lerp(now, contact(playback_of(motion.outgoing)), share)
                      : now;
}

void ground_horse_model(const Game::Map::TerrainService& terrain,
                        QMatrix4x4& model,
                        float contact_y) noexcept {
  float const y_scale = model.mapVector(QVector3D(0.0F, 1.0F, 0.0F)).length();
  Render::Creature::Pipeline::ground_model_contact_to_surface(
      terrain, model, contact_y, y_scale);
  auto const grounded_origin = Render::Creature::Pipeline::model_world_origin(model);
  Render::Creature::Pipeline::set_model_world_y(
      model, grounded_origin.y() + k_ground_clearance_epsilon);
}

} // namespace

auto grounded_horse_world(const Render::GL::DrawContext& ctx,
                          const Render::GL::AnimationInputs& anim,
                          const Render::GL::HorseMotionSample& motion,
                          float support_elevation) noexcept -> QMatrix4x4 {
  QMatrix4x4 world = ctx.model;
  ground_horse_model(
      ctx.world_view.terrain_or_empty(), world, horse_contact_y(anim, motion));

  world(1, 3) += support_elevation;
  // A horse on a raised floor must not pitch into it following the hill below.
  if (std::abs(support_elevation) <= k_ground_clearance_epsilon) {
    Render::pitch_model_to_ground(
        world, ctx.world_view.terrain_or_empty(), k_horse_max_ground_pitch_degrees);
  }
  return world;
}

} // namespace Render::Horse

namespace Render::GL {

namespace {

auto horse_stats() noexcept -> HorseRenderStats& {
  return Render::Creature::Quadruped::current_quadruped_runtime_context().horse;
}

} // namespace

void HorseRendererBase::render(const DrawContext& ctx,
                               const AnimationInputs& anim,
                               const HumanoidAnimationContext& rider_ctx,
                               HorseProfile& profile,
                               const HorseMotionSample* shared_motion,
                               ISubmitter& out,
                               Render::Creature::CreatureLOD lod) const {

  const bool prewarming = ctx.template_prewarm;
  DrawContext const render_ctx =
      prewarming ? Render::Creature::Pipeline::make_runtime_prewarm_ctx(ctx) : ctx;

  Render::Creature::CreatureLOD effective_lod = lod;
  if (render_ctx.force_quadruped_lod) {
    effective_lod = render_ctx.forced_quadruped_lod;
  } else if (prewarming) {
    effective_lod = Render::Creature::CreatureLOD::Minimal;
  }

  ++horse_stats().total;

  if (effective_lod == Render::Creature::CreatureLOD::Culled) {
    ++horse_stats().skipped_lod;
    return;
  }

  ++horse_stats().rendered;
  switch (effective_lod) {
  case Render::Creature::CreatureLOD::Full:
    ++horse_stats().lod_full;
    break;
  case Render::Creature::CreatureLOD::Minimal:
    ++horse_stats().lod_minimal;
    break;
  case Render::Creature::CreatureLOD::Culled:
    break;
  }

  Render::Horse::HorsePreparation prep;
  Render::Horse::prepare_horse_render(visual_spec(),
                                      render_ctx,
                                      anim,
                                      rider_ctx,
                                      profile,
                                      shared_motion,
                                      effective_lod,
                                      prep);
  Render::Creature::Pipeline::submit_preparation(prep, out);
}

void HorseRendererBase::render(const DrawContext& ctx,
                               const AnimationInputs& anim,
                               const HumanoidAnimationContext& rider_ctx,
                               HorseProfile& profile,
                               const HorseMotionSample* shared_motion,
                               ISubmitter& out) const {
  render(ctx,
         anim,
         rider_ctx,
         profile,
         shared_motion,
         out,
         Render::Creature::CreatureLOD::Full);
}

} // namespace Render::GL

namespace Render::Horse {

void prepare_horse_render(const Render::Creature::Pipeline::UnitVisualSpec& spec,
                          const Render::GL::DrawContext& ctx,
                          const Render::GL::AnimationInputs& anim,
                          const Render::GL::HumanoidAnimationContext& rider_ctx,
                          Render::GL::HorseProfile& profile,
                          const Render::GL::HorseMotionSample* shared_motion,
                          Render::Creature::CreatureLOD lod,
                          HorsePreparation& out,
                          std::optional<std::uint32_t> request_seed,
                          const QMatrix4x4* shared_grounded_world) {
  if (lod == Render::Creature::CreatureLOD::Culled) {
    return;
  }
  using Render::GL::HorseMotionSample;
  using Render::GL::HorseVariant;
  HorseVariant v = profile.variant;
  if (const float promo = Render::equipment_progress(ctx.entity); promo > 0.0F) {
    constexpr QVector3D k_burnished_bronze{0.82F, 0.67F, 0.36F};
    constexpr QVector3D k_cordovan_saddle{0.34F, 0.16F, 0.10F};
    v.tack_color += (k_burnished_bronze - v.tack_color) * (0.60F * promo);
    v.saddle_color += (k_cordovan_saddle - v.saddle_color) * (0.35F * promo);
    if (ctx.entity != nullptr) {
      if (const auto* unit = ctx.entity->get_component<Engine::Core::UnitComponent>()) {
        const auto dye = Render::Humanoid::veteran_dye(unit->nation_id);
        v.blanket_color += (dye - v.blanket_color) * (0.55F * promo);
      }
    }
  }

  HorseMotionSample const motion =
      (shared_motion != nullptr)
          ? *shared_motion
          : evaluate_horse_motion(
                profile,
                anim,
                rider_ctx,
                Engine::Core::get_or_add_component<
                    Render::Creature::HorseAnimationStateComponent>(ctx.entity),
                Render::Creature::Quadruped::mount_model_scale(ctx.world, ctx.entity));
  Render::GL::DrawContext horse_ctx = ctx;
  horse_ctx.model =
      shared_grounded_world != nullptr
          ? *shared_grounded_world
          : grounded_horse_world(ctx, anim, motion, rider_ctx.support_elevation);

  namespace RCP = Render::Creature::Pipeline;
  namespace RCQ = Render::Creature::Quadruped;

  if (anim.death_sink_progress > 0.0F) {
    QMatrix4x4 sink;
    sink.translate(
        0.0F,
        RCP::corpse_sink_offset(RCP::CreatureKind::Horse, anim.death_sink_progress),
        0.0F);
    horse_ctx.model = sink * horse_ctx.model;
  }

  QVector3D const horse_world_pos = RCP::model_world_origin(horse_ctx.model);
  const float horse_y_scale =
      horse_ctx.model.mapVector(QVector3D(0.0F, 1.0F, 0.0F)).length();
  auto const playback = horse_playback(anim, motion);

  RCQ::QuadrupedRuntimeInput input{};
  input.ctx = &horse_ctx;
  input.anim = &anim;
  input.spec = &spec;
  input.kind = RCP::CreatureKind::Horse;
  input.lod = lod;
  input.animation = playback.state;
  input.phase = playback.phase;
  input.world = horse_ctx.model;
  input.seed = request_seed.value_or(default_full_horse_request_seed(ctx));
  float const hooves_y = horse_world_pos.y() - k_ground_clearance_epsilon +
                         horse_contact_y(anim, motion) * horse_y_scale;
  // Its shadow stays on the ground when it leaps.
  input.surface_world_y =
      motion.is_leaping ? ctx.world_view.terrain_or_empty().resolve_surface_world_y(
                              horse_world_pos.x(), horse_world_pos.z(), 0.0F, hooves_y)
                        : hooves_y;
  input.surface_height_valid = true;
  input.shadow_intensity_scale = ((anim.is_dying || anim.is_dead) ? 0.45F : 1.0F) *
                                 RCP::corpse_shadow_scale(anim.death_sink_progress);

  auto const body = RCQ::build_quadruped_body(input);

  RCP::PreparedHorseBodyState body_state;
  body_state.graph = body.graph;
  body_state.variant = v;
  body_state.animation_state = input.animation;
  body_state.phase = input.phase;
  // When the rider shares this transform, its seat follows both poses even
  // at minimal detail. Dropping the outgoing pose would separate the two.
  body_state.shared_saddle = shared_grounded_world != nullptr;
  if (lod == Render::Creature::CreatureLOD::Full || body_state.shared_saddle) {
    auto const leaving = playback_of(motion.outgoing);
    body_state.outgoing_state = leaving.state;
    body_state.outgoing_phase = leaving.phase;
    body_state.outgoing_weight = outgoing_share(anim, motion);
  }
  add_quadruped(out.bodies, body_state);

  RCQ::add_quadruped_shadow(input, body, out);
}

} // namespace Render::Horse
