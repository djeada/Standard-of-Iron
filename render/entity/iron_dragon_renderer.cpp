#include "render/entity/iron_dragon_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/core/component_combat.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_presentation.h"
#include "game/core/entity.h"
#include "game/units/iron_dragon_geometry.h"
#include "render/creature/iron_dragon/rig.h"
#include "render/entity/registry.h"
#include "render/frame/local_lighting.h"

namespace Render::GL {
namespace {
using namespace IronDragon;
namespace Dragon = Game::Units::IronDragonGeometry;

auto fire() -> Joint {
  Joint flare;
  Sculpt core, tongue, sparks;
  core.loft({{0, 0, .052F, .056F},
             {.31F, 0, .116F, .12F},
             {.55F, .025F, .143F, .137F},
             {.81F, -.015F, .069F, .07F},
             {1.08F, .021F, .006F, .01F}});
  for (int i = 0; i < 7; ++i) {
    float const angle = i * .898F;
    V const ray{std::cos(angle), std::sin(angle), 0};
    V const tip = ray * .16F + V{0, 0, .61F};
    tongue.taper({0, 0, .19F}, tip, .047F, .066F);
    tongue.taper(tip, ray * .14F + V{0, .07F, .86F + .29F * (i % 3)}, .069F);
    sparks.taper(ray * .27F + V{0, 0, .67F}, ray * .30F + V{0, .02F, .81F}, .018F);
  }
  core.attach(flare, {1.F, .87F, .34F});
  tongue.attach(flare, {1.F, .315F, .024F});
  sparks.attach(flare, {1.F, .73F, .095F});
  return flare;
}

auto flight(const DrawContext& ctx) -> Flight {
  using namespace Engine::Core;
  auto const& registry = *ctx.entity->registry();
  auto const id = ctx.entity->get_id();
  Flight f;
  f.time = ctx.animation_time + .391F * (id % 101U);
  if (auto const* unit = registry.try_get<UnitComponent>(id)) {
    f.wounded = unit->health * 3 < unit->max_health;
  }
  if (auto const* motion = registry.try_get<MotionPresentationComponent>(id)) {
    f.speed = motion->speed;
    if (auto const* transform = registry.try_get<TransformComponent>(id)) {
      if (transform->has_desired_yaw) {
        float const delta =
            std::remainder(transform->desired_yaw - transform->rotation.y, 360.F);
        f.turn = std::clamp(delta / 56.F, -1.F, 1.F);
      } else if (motion->has_velocity) {
        float const yaw = transform->rotation.y * std::numbers::pi_v<float> / 180.F;
        f.turn = std::clamp(
            (motion->velocity_x * std::cos(yaw) - motion->velocity_z * std::sin(yaw)) /
                3.F,
            -1.F,
            1.F);
      }
    }
  }
  auto const* pose = registry.try_get<CreaturePresentationComponent>(id);
  if (pose) {
    f.alert = pose->target_alive || pose->combat_active;
    f.flinch = pose->is_hit_reacting ? pose->hit_reaction_progress : 0.F;
    f.recoil_side = pose->hit_recoil_x;
    f.death = pose->is_dead ? 1.F : pose->is_dying ? pose->death_progress : 0.F;
    if (pose->snapshot_valid) {
      f.attack = pose->authored_action_running ? pose->authored_action_phase : 0.F;
      return f;
    }
  }
  if (auto const* action = registry.try_get<RpgCommanderActionComponent>(id);
      action && action->action_running) {
    f.attack = action->normalized_action_time;
  }
  return f;
}

void warn(ISubmitter& out, V centre, float radius, float phase, float opacity) {
  // The perimeter is the damage radius. A second ring runs inwards as the
  // monster inhales so the countdown is visible without relying on colour.
  GroundMarkerCmd rim;
  rim.center = centre;
  rim.outer_radius = radius;
  rim.thickness = .092F;
  rim.color = k_cinder;
  rim.alpha = .84F * opacity;
  out.ground_marker(rim);
  float const remaining = 1.F - phase / Dragon::k_breath_release;
  if (remaining > .055F) {
    auto inner = rim;
    inner.outer_radius *= remaining;
    inner.thickness = .046F;
    inner.color = k_ember;
    inner.alpha = .67F * opacity;
    out.ground_marker(inner);
  }
}

void submit_dragon(const DrawContext& ctx, ISubmitter& out) {
  using namespace Engine::Core;
  if (!ctx.entity || !ctx.entity->registry()) {
    return;
  }
  using Creature::CreatureLOD;
  if (ctx.force_quadruped_lod && ctx.forced_quadruped_lod == CreatureLOD::Culled) {
    return;
  }
  bool const full = ctx.force_quadruped_lod
                        ? ctx.forced_quadruped_lod == CreatureLOD::Full
                        : ctx.selected || ctx.hovered || ctx.distance_sq < 34.F * 34.F;
  auto const& dragon = skin(full);
  auto const& registry = *ctx.entity->registry();
  auto const id = ctx.entity->get_id();
  auto const f = flight(ctx);
  auto const p = sample(f);
  auto const* pose = registry.try_get<CreaturePresentationComponent>(id);
  auto const* breath = registry.try_get<SpecialAttackComponent>(id);
  float aim_down = 18.F;
  if (breath && breath->breath_target && f.death == 0.F && f.attack > 0.F) {
    V const mark = *breath->breath_target;
    if (f.attack < Dragon::k_breath_release) {
      warn(out, mark, breath->splash_radius, f.attack, ctx.alpha_multiplier);
    }
    V const origin =
        ctx.model.map(V{0, Dragon::k_mouth_height, Dragon::k_mouth_forward});
    V const delta = mark + V{0, .85F, 0} - origin;
    aim_down = std::clamp(std::atan2(-delta.y(), std::hypot(delta.x(), delta.z())) *
                              180.F / std::numbers::pi_v<float>,
                          -10.F,
                          54.F);
  }
  auto const rig = articulate(p, pose ? pose->death_sink_progress : 0.F, aim_down);

  auto draw = [&](const Joint& part, const QMatrix4x4& local, float intensity = 1.F) {
    auto const model = ctx.model * local;
    for (auto const& layer : part) {
      out.mesh(layer.mesh.get(),
               model,
               layer.colour * intensity,
               nullptr,
               ctx.alpha_multiplier,
               layer.material);
    }
  };
  draw(dragon.body, rig.body);
  draw(dragon.heart,
       rig.heart,
       (.81F + .05F * p.breathe + .14F * p.heat) * (1.F - .92F * f.death));
  for (unsigned i = 0; i < rig.legs.size(); ++i) {
    auto const& leg = dragon.legs[i];
    draw(leg.thigh, rig.legs[i].thigh);
    draw(leg.shank, rig.legs[i].shank);
    draw(leg.foot, rig.legs[i].foot);
  }
  for (unsigned i = 0; i < rig.wings.size(); ++i) {
    auto const& wing = dragon.wings[i];
    draw(wing.arm, rig.wings[i].arm);
    for (unsigned j = 0; j < wing.sails.size(); ++j) {
      draw(wing.sails[j], rig.wings[i].sails[j]);
    }
  }
  for (unsigned i = 0; i < rig.tail.size(); ++i) {
    draw(dragon.tail[i], rig.tail[i]);
  }
  for (unsigned i = 0; i < rig.neck.size(); ++i) {
    draw(dragon.neck[i], rig.neck[i]);
  }
  draw(dragon.head, rig.head);
  draw(dragon.mandible, rig.jaw);

  if (p.heat > 0) {
    static const Joint flare = fire();
    float const flicker = 1.F + .09F * std::sin(f.time * 43.F);
    V const mouth = ctx.model.map(rig.head.map(k_throat));
    out.local_light({mouth, k_cinder, 2.4F, p.heat * 2.35F * flicker});
    auto flame = rig.head;
    flame.translate(0, -.055F, .20F);
    flame.rotate(7.F * (1.F - p.lock), 1, 0, 0);
    flame.rotate(f.time * 255.F, 0, 0, 1);
    float const width = .46F * p.heat + .86F * p.flare;
    flame.scale(width, width, (.31F + 1.36F * p.flare) * flicker);
    draw(flare, flame);
  }
}
} // namespace

void register_iron_dragon_renderer(EntityRendererRegistry& registry) {
  registry.register_renderer("troops/iron_sepulcher/iron_dragon", submit_dragon);
  registry.register_renderer("iron_dragon", submit_dragon);
}

} // namespace Render::GL
