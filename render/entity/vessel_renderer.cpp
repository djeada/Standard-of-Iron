#include "render/entity/vessel_renderer.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>

#include "animation/clip_manifest.h"
#include "animation/pose_interpolation.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/vessel.h"
#include "game/core/world.h"
#include "game/systems/nation_id.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/dock_authoring.h"
#include "render/entity/dock_ship.h"
#include "render/entity/registry.h"
#include "render/entity/town_palette.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_context.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"

namespace Render::GL {
namespace {

namespace Vessels = Game::Visuals::Vessels;
using Engine::Core::VesselComponent;
using Vessels::Kind;

constexpr float k_turn = 2.0F * std::numbers::pi_v<float>;

struct NationVessels {
  std::array<std::array<const BuildingArchetypeSet*, 2>, Vessels::k_kinds.size()> hulls;
  const BuildingArchetypeSet* oar{nullptr};
};

auto vessels_of(bool punic) -> const NationVessels& {
  auto const load = [](const DockLook& look) {
    NationVessels vessels;
    for (auto const kind : Vessels::k_kinds) {
      for (bool const moored : {false, true}) {
        vessels.hulls[static_cast<std::size_t>(kind)][moored ? 1U : 0U] =
            &building_archetype_set(vessel_archetype_name(look, kind, moored));
      }
    }
    vessels.oar = &building_archetype_set(std::string(look.vessel_prefix) + "oar");
    return vessels;
  };
  static std::array<NationVessels, 2> const all{load(roman_dock_look()),
                                                load(carthage_dock_look())};
  return all[punic ? 1U : 0U];
}

auto vessel_in(const DrawContext& ctx) -> const VesselComponent* {
  return ctx.world != nullptr && ctx.entity != nullptr
             ? ctx.world->try_get<VesselComponent>(ctx.entity->get_id())
             : nullptr;
}

// The hull with its bow ahead, as the swell has it now. A small boat dances, a ship
// hardly stirs.
auto rocking(const DrawContext& ctx, const VesselComponent& vessel) -> QMatrix4x4 {
  bool const small = vessel.kind == Kind::Boat;
  float const at = (ctx.animation_time * (small ? 1.0F : 0.55F)) +
                   (static_cast<float>(ctx.entity->get_id() % 97U) * 0.71F);
  float const lively = (small ? 1.0F : 0.35F) * (1.0F + (0.5F * vessel.effort));
  QMatrix4x4 model = ctx.model;
  model.translate(0.0F, lively * 0.010F * std::sin(at * 1.3F), 0.0F);
  // The bow lifts a little with every pull.
  float const surge = vessel.effort * std::sin(vessel.stroke() * k_turn);
  model.rotate(
      (lively * 0.55F * std::sin(at * 0.9F)) - (0.7F * surge), 1.0F, 0.0F, 0.0F);
  model.rotate(lively * 1.5F * std::sin((at * 1.1F) + 1.7F), 0.0F, 0.0F, 1.0F);
  model.rotate(-90.0F, 0.0F, 1.0F, 0.0F);
  return model;
}

auto boat_deck(float x) -> float {
  auto const lines = Vessels::lines_of(Kind::Boat);
  return lines.deck(x / lines.half_length);
}

void draw(ISubmitter& out,
          const QMatrix4x4& model,
          const BuildingArchetypeSet& set,
          const TownPalette& palette) {
  RenderInstance instance;
  instance.archetype = &set.for_state(BuildingState::Normal);
  instance.world = model;
  instance.palette = palette;
  out.render_instance(instance);
}

// Where an oar points: how far round towards the bow its blade is, and how far down.
struct OarStance {
  float forward{0.0F};
  float down{0.0F};
};

auto oar_stance(const VesselComponent& vessel) -> OarStance {
  constexpr OarStance k_trailing{.forward = -80.0F, .down = 17.0F};
  constexpr float k_catch = 34.0F;
  constexpr float k_finish = -36.0F;
  constexpr float k_in_the_water = 25.0F;
  constexpr float k_over_it = 13.0F;
  constexpr float k_dips_within = 0.07F;
  using Animation::PoseInterpolation::smoothstep;
  float const phase = vessel.stroke();
  float const finish = Animation::k_humanoid_row_finish;
  bool const pulls = phase < finish;
  float const share =
      smoothstep(pulls ? phase / finish : (1.0F - phase) / (1.0F - finish));
  float const dipped =
      pulls ? smoothstep(std::min(phase, finish - phase) / k_dips_within) : 0.0F;
  OarStance const rowing{.forward = std::lerp(k_catch, k_finish, share),
                         .down = std::lerp(k_over_it, k_in_the_water, dipped)};
  float const effort = smoothstep(vessel.effort);
  return {.forward = std::lerp(k_trailing.forward, rowing.forward, effort),
          .down = std::lerp(k_trailing.down, rowing.down, effort)};
}

void draw_oars(ISubmitter& out,
               const QMatrix4x4& boat,
               const VesselComponent& vessel,
               const BuildingArchetypeSet& oar,
               const TownPalette& palette) {
  auto const lines = Vessels::lines_of(Kind::Boat);
  auto const stance = oar_stance(vessel);
  for (float const bench : Vessels::k_benches) {
    float const x = bench - Vessels::k_reach;
    float const t = x / lines.half_length;
    for (float const side : {-1.0F, 1.0F}) {
      QMatrix4x4 model = boat;
      model.translate(x, lines.rail(t) + 0.045F, side * lines.beam(t));
      model.rotate(
          side > 0.0F ? stance.forward : 180.0F - stance.forward, 0.0F, 1.0F, 0.0F);
      model.rotate(stance.down, 1.0F, 0.0F, 0.0F);
      draw(out, model, oar, palette);
    }
  }
}

// Two men on their benches, with their backs to the bow.
void draw_rowers(const DrawContext& ctx,
                 ISubmitter& out,
                 const QMatrix4x4& boat,
                 const VesselComponent& vessel,
                 bool punic) {
  constexpr float k_breath_seconds = 5.0F;
  auto const& rig = nation_civilian_rig(punic);
  if (!rig.valid()) {
    return;
  }
  auto const owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  begin_civilian_actors();
  std::uint16_t bench_index = 0;
  for (float const bench : Vessels::k_benches) {
    std::uint32_t const seed = ambient_hash((owner * 31U) + bench_index);
    float const breath = (ctx.animation_time / k_breath_seconds) +
                         (static_cast<float>(seed & 0xFFU) / 255.0F);
    QMatrix4x4 world = boat;
    world.translate(bench, boat_deck(bench), 0.0F);
    world.rotate(-90.0F, 0.0F, 1.0F, 0.0F);
    for (int const axis : {0, 1, 2}) {
      world.setColumn(axis,
                      QVector4D(world.column(axis).toVector3D().normalized(), 0.0F));
    }
    add_civilian_actor(ctx,
                       rig,
                       {.archetype = rig.idle,
                        .clip = Animation::k_humanoid_row_clip,
                        .phase = vessel.stroke(),
                        .world = world,
                        .owner_id = owner,
                        .instance = bench_index++,
                        .seed = seed,
                        .blend_clip = Animation::k_humanoid_row_rest_clip,
                        .blend_phase = breath - std::floor(breath),
                        .blend_weight = 1.0F - vessel.effort});
  }
  submit_civilian_actors(out);
}

// The water it parts, and the rings its blades leave where they came out.
void draw_wake(const DrawContext& ctx, ISubmitter& out, const VesselComponent& vessel) {
  constexpr float k_way_on = 0.4F;
  constexpr float k_flat_out = 5.0F;
  constexpr float k_lift = 0.04F;
  constexpr int k_rings = 5;
  constexpr QVector3D k_foam{0.72F, 0.82F, 0.86F};
  float const share =
      std::clamp((vessel.pace - k_way_on) / (k_flat_out - k_way_on), 0.0F, 1.0F);
  if (share <= 0.0F) {
    return;
  }
  auto const lines = Vessels::lines_of(Kind::Boat);
  float const run = vessel.rowed - std::floor(vessel.rowed);
  for (int ring = 0; ring < k_rings; ++ring) {
    // Each stays where it was made while the boat goes on, so it falls back from it.
    float const behind = static_cast<float>(ring) + run;
    float const age = behind / static_cast<float>(k_rings);
    for (float const side : {-1.0F, 1.0F}) {
      GroundMarkerCmd foam;
      foam.center = ctx.model.map(
          QVector3D(side * ((lines.half_beam * 0.55F) + (age * 0.42F)),
                    0.0F,
                    (lines.half_length * 0.45F) - (behind / Vessels::k_scale)));
      foam.center.setY(ctx.model(1, 3) + k_lift);
      foam.outer_radius = 0.32F + (0.55F * age);
      foam.thickness = 0.07F;
      foam.color = k_foam;
      foam.alpha = 0.30F * share * (1.0F - age);
      foam.priority = CommandPriority::Normal;
      out.ground_marker(foam);
    }
  }
}

void render_vessel(const DrawContext& ctx, ISubmitter& out) {
  auto const* vessel = vessel_in(ctx);
  if (vessel == nullptr) {
    return;
  }
  bool const punic = vessel->nation == Game::Systems::NationID::Carthage;
  auto const& vessels = vessels_of(punic);
  auto const seed = ambient_hash(static_cast<std::uint32_t>(ctx.entity->get_id()));
  auto const team = Render::team_color(vessel->owner_id);
  auto const palette = punic ? carthage_town_palette(team, seed, BuildingState::Normal)
                             : roman_town_palette(team, seed, BuildingState::Normal);
  auto const model = rocking(ctx, *vessel);
  draw(out,
       model,
       *vessels.hulls[static_cast<std::size_t>(vessel->kind)][vessel->moored ? 1U : 0U],
       palette);
  if (vessel->kind == Kind::Boat) {
    draw_oars(out, model, *vessel, *vessels.oar, palette);
    draw_rowers(ctx, out, model, *vessel, punic);
    draw_wake(ctx, out, *vessel);
  }
}

} // namespace

auto vessel_helm(const DrawContext& ctx) -> QVector3D {
  auto const* vessel = vessel_in(ctx);
  auto const model = vessel != nullptr ? rocking(ctx, *vessel) : ctx.model;
  return model.map(QVector3D(Vessels::k_helm, Vessels::helm_floor(), 0.0F));
}

void register_vessel_renderer(EntityRendererRegistry& registry) {
  // Their meshes have to be known before the level loads them.
  (void)vessels_of(false);
  registry.register_renderer(std::string(k_vessel_renderer), render_vessel);
}

} // namespace Render::GL
