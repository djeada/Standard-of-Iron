#include "render/entity/wildlife/wildlife_renderer.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "render/creature/pipeline/corpse_sink.h"
#include "render/creature/wildlife/sheep.h"
#include "render/creature/wildlife/wildlife_breed.h"
#include "render/creature/wildlife/wildlife_prepare.h"
#include "render/entity/registry.h"
#include "render/entity/wildlife/sheep_slapstick.h"
#include "render/entity/wildlife/wildlife_coats.h"

namespace Render::GL::Wildlife {

namespace {

using Clip = Render::Creature::AnimationStateId;
using Render::Creature::Pipeline::CreatureKind;

struct Style {
  CreatureKind kind;
  float top_speed;
  GaitThresholds thresholds;
  // The clip for each gait tier above standing.
  std::array<Clip, 3> gaits;
  float size_spread;
};

constexpr std::array k_styles{
    Style{CreatureKind::Sheep,
          3.4F,
          {0.02F, 0.30F, 0.62F},
          {Clip::Walk, Clip::WildlifeTrot, Clip::Run},
          0.10F},
    Style{CreatureKind::Wolf,
          4.6F,
          {0.02F, 0.32F, 0.55F},
          {Clip::Walk, Clip::WildlifeTrot, Clip::Run},
          0.08F},
    Style{CreatureKind::Monkey,
          4.2F,
          {0.02F, 0.34F, 0.34F},
          {Clip::Walk, Clip::Run, Clip::Run},
          0.26F},
};

constexpr auto style_of(CreatureKind kind) -> const Style& {
  return *std::find_if(k_styles.begin(), k_styles.end(), [kind](const Style& style) {
    return style.kind == kind;
  });
}

auto standing_clip(const DrawState& state) -> Clip {
  if (state.bite_progress >= 0.0F) {
    return Clip::AttackMelee;
  }
  if (state.flinch_progress >= 0.0F) {
    return Clip::WildlifeStartle;
  }
  if (state.alert) {
    return Clip::WildlifeTense;
  }
  switch (state.behavior) {
  case Game::Wildlife::Behavior::Rest:
    return Clip::WildlifeRest;
  case Game::Wildlife::Behavior::Call:
    return Clip::WildlifeCall;
  default:
    return state.grazing ? Clip::Hold : Clip::Idle;
  }
}

// Clips that play once follow the game's own timers, so they land when it says.
auto action_progress(const DrawState& state, Clip clip) -> float {
  switch (clip) {
  case Clip::AttackMelee:
    return state.bite_progress;
  case Clip::WildlifeStartle:
    return state.flinch_progress;
  default:
    return state.death_progress;
  }
}

auto size_scale(const Style& style, const DrawState& state) -> float {
  return 1.0F + (style.size_spread * (hash_unit_float(state.seed, 5U) - 0.5F));
}

auto placed(const DrawContext& ctx,
            const Style& style,
            const DrawState& state) -> DrawContext {
  DrawContext animal = ctx;
  QMatrix4x4 sink;
  sink.translate(
      0.0F,
      Render::Creature::Pipeline::corpse_sink_offset(style.kind, state.sink_progress),
      0.0F);
  animal.model = sink * ctx.model;
  animal.model.rotate(turn_lean(state), 0.0F, 0.0F, 1.0F);
  animal.model.scale(size_scale(style, state));
  return animal;
}

auto draw(const DrawContext& ctx,
          ISubmitter& out,
          const Style& style,
          DrawState state) -> WildlifeVariant {
  GaitTier const tier =
      resolve_gait_tier(state, gait_speed(state) / style.top_speed, style.thresholds);
  state.grazing = grazing_latched(state, tier != GaitTier::Stand);

  Render::Wildlife::WildlifeRenderInputs inputs;
  inputs.kind = style.kind;
  inputs.variant = wildlife_coat(style.kind, state.coat, state.seed);
  inputs.state = resolve_wildlife_clip(style.kind, state, tier);
  if (const auto* clip =
          Render::Wildlife::breed_assets(style.kind).breed->clip(inputs.state)) {
    inputs.phase = resolve_wildlife_phase(style.kind, state, *clip);
  }

  ClipTransition const transition =
      resolve_clip_transition(state, inputs.state, inputs.phase);
  inputs.outgoing_state = transition.outgoing;
  inputs.outgoing_phase = transition.phase;
  inputs.outgoing_weight = transition.weight;

  Render::Wildlife::submit_wildlife(placed(ctx, style, state), inputs, out);
  return inputs.variant;
}

void draw_sheep(const DrawContext& ctx, ISubmitter& out) {
  const Style& style = style_of(CreatureKind::Sheep);
  DrawState const state = resolve_draw_state(ctx, style.top_speed);
  SheepSlapstick const gag = plan_sheep_slapstick(state);
  DrawContext dizzy = ctx;
  dizzy.model = ctx.model * sheep_sway_matrix(gag);
  WildlifeVariant const coat = draw(dizzy, out, style, state);
  submit_sheep_slapstick(
      ctx.model,
      gag,
      state.time,
      state.seed,
      coat.roles[static_cast<std::size_t>(Render::Wildlife::SheepRole::WoolLight) - 1U],
      out);
}

template <CreatureKind k_kind>
void draw_animal(const DrawContext& ctx, ISubmitter& out) {
  const Style& style = style_of(k_kind);
  draw(ctx, out, style, resolve_draw_state(ctx, style.top_speed));
}

} // namespace

auto resolve_wildlife_phase(CreatureKind kind,
                            const DrawState& state,
                            const Render::Wildlife::Clip& clip) -> float {
  if (clip.gait != nullptr) {
    // Smaller macaques have shorter strides and take more steps to keep up.
    float const scale =
        kind == CreatureKind::Monkey ? size_scale(style_of(kind), state) : 1.0F;
    return gait_phase(state, Render::Wildlife::gait_advance(*clip.gait) * scale);
  }
  if (!clip.desc.loops) {
    return std::clamp(action_progress(state, clip.state), 0.0F, 1.0F);
  }
  if (kind != CreatureKind::Monkey || clip.state == Clip::Dead) {
    return ambient_phase(state, clip.state, clip.seconds());
  }
  // Even a whole troop coming to rest on one tick keeps individual rhythms.
  // The forage loop has two pickups. Start with either hand, never mid-reach.
  float const period =
      clip.seconds() * (0.90F + 0.20F * hash_unit_float(state.seed, 31U));
  float offset = hash_unit_float(state.seed, 37U);
  if (clip.state == Clip::Hold) {
    offset = offset < 0.5F ? 0.0F : 0.5F;
  } else if (clip.state == Clip::WildlifeCall) {
    offset = 0.0F;
  }
  float const phase = ambient_phase(state, clip.state, period) + offset;
  return phase - std::floor(phase);
}

auto resolve_wildlife_clip(CreatureKind kind,
                           const DrawState& state,
                           GaitTier tier) -> Clip {
  if (state.dead) {
    return Clip::Dead;
  }
  if (state.death_progress >= 0.0F) {
    return Clip::Die;
  }
  if (tier == GaitTier::Stand) {
    return standing_clip(state);
  }
  bool const creeping = kind == CreatureKind::Wolf && tier == GaitTier::Walk &&
                        state.behavior == Game::Wildlife::Behavior::Stalk;
  return creeping ? Clip::Hold
                  : style_of(kind).gaits[static_cast<std::size_t>(tier) - 1U];
}

void register_wildlife_renderers(EntityRendererRegistry& registry) {
  registry.register_renderer(std::string("wildlife/sheep"), &draw_sheep);
  registry.register_renderer(std::string("wildlife/wolf"),
                             &draw_animal<CreatureKind::Wolf>);
  registry.register_renderer(std::string("wildlife/monkey"),
                             &draw_animal<CreatureKind::Monkey>);
}

} // namespace Render::GL::Wildlife
