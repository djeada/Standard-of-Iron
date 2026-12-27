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

struct Breath {
  Joint core, tongues, embers;
};

auto fire() -> Breath {
  Breath flare;
  Sculpt core, tongue, sparks;
  core.loft({{0, 0, .052F, .056F},
             {.23F, 0, .088F, .09F},
             {.44F, .014F, .135F, .144F},
             {.64F, -.02F, .111F, .13F},
             {.83F, .021F, .072F, .066F},
             {1.09F, .055F, .004F, .008F}});
  for (int i = 0; i < 7; ++i) {
    float const angle = i * .898F;
    V const ray{std::cos(angle), std::sin(angle), 0};
    V const swirl{-ray.y(), ray.x(), 0};
    float const length = .77F + .13F * ((i * 3) % 5);
    V const lip = ray * .162F + V{0, 0, .54F};
    tongue.curve(ray * .044F + V{0, 0, .18F},
                 lip - .096F * swirl - V{0, 0, .16F},
                 lip,
                 .019F,
                 .061F,
                 3,
                 5);
    tongue.curve(lip,
                 lip + .175F * swirl + V{0, .04F, .16F},
                 ray * .108F + V{0, .085F, length},
                 .061F,
                 .003F,
                 4,
                 5);
    V const spark = ray * (.22F + .04F * (i % 3)) + V{0, 0, length - .19F};
    sparks.taper(spark, spark + ray * .043F + V{0, .025F, .10F}, .015F, .002F, 5);
    sparks.bead(spark + V{0, .063F, .21F}, {.013F, .013F, .025F}, 5, 3);
  }
  core.attach(flare.core, {1.F, .95F, .65F});
  tongue.attach(flare.tongues, k_cinder);
  sparks.attach(flare.embers, k_ember);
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
    static const Breath flare = fire();
    float const flicker =
        1.F + .09F * std::sin(f.time * 43.F) + .055F * std::sin(f.time * 71.F);
    V const mouth = ctx.model.map(rig.head.map(k_throat));
    out.local_light(
        {mouth, k_cinder, 2.4F + p.flare, p.heat * (2.35F + p.flare) * flicker});

    // Keep the heat in the mouth during the inhale. At release, the outer
    // flames stretch past the hot core and the sparks peel off downstream.
    auto flame = rig.head;
    flame.translate(0, -.085F, .28F);
    flame.rotate(7.F * (1.F - p.lock), 1, 0, 0);
    float const width = .43F * p.heat + .92F * p.flare;
    float const reach = .26F + 1.53F * p.flare;
    auto core = flame;
    core.scale(width, width, reach * flicker);
    draw(flare.core, core);
    flame.rotate(19.F * std::sin(f.time * 24.F), 0, 0, 1);
    auto tongues = flame;
    tongues.scale(width * flicker, width * flicker, reach * (2.F - flicker));
    draw(flare.tongues, tongues);
    if (p.flare > 0.F) {
      flame.rotate(f.time * 310.F, 0, 0, 1);
      flame.scale(width, width, reach * 1.17F);
      draw(flare.embers, flame, p.flare);
    }
  }
}
} // namespace

void register_iron_dragon_renderer(EntityRendererRegistry& registry) {
  registry.register_renderer("troops/iron_sepulcher/iron_dragon", submit_dragon);
  registry.register_renderer("iron_dragon", submit_dragon);
}

} // namespace Render::GL
