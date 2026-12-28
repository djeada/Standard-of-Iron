#include "render/entity/iron_dragon_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <utility>

#include "game/core/component_combat.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_presentation.h"
#include "game/core/entity.h"
#include "game/units/iron_dragon_geometry.h"
#include "render/creature/iron_dragon/rig.h"
#include "render/creature/iron_dragon/sculpt.h"
#include "render/entity/registry.h"
#include "render/frame/local_lighting.h"
#include "render/frame/role_color_palette.h"

namespace Render::GL {
namespace {
using namespace IronDragon;
namespace Dragon = Game::Units::IronDragonGeometry;

constexpr V k_cinder{1.F, .27F, .032F};
constexpr V k_ember{1.F, .68F, .135F};

// By role, in the order of iron_dragon/anatomy.h.
auto colours() -> const std::shared_ptr<const Render::RoleColorPalette>& {
  static auto const palette = std::make_shared<const Render::RoleColorPalette>(
      Render::RoleColorPalette{.colors = {V{.640F, .600F, .475F},
                                          V{.135F, .150F, .095F},
                                          V{.265F, .235F, .185F},
                                          V{.800F, .730F, .560F},
                                          V{1.30F, .480F, .070F}},
                               .count = static_cast<std::uint8_t>(Role::Count)});
  return palette;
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

// Out of a portal it comes flying from far off: small at first, in the middle of the
// gate.
auto place(const DrawContext& ctx) -> QMatrix4x4 {
  auto const* arrival =
      ctx.entity->registry()->try_get<Engine::Core::PortalArrivalComponent>(
          ctx.entity->get_id());
  if (arrival == nullptr) {
    return ctx.model;
  }
  constexpr float k_far_off = .10F;
  float const near = arrival->share_out() * arrival->share_out();
  V const middle{0, Dragon::k_flight_height, 0};
  auto at = ctx.model;
  at.translate(middle);
  at.scale(k_far_off + (1.F - k_far_off) * near);
  at.translate(-middle);
  return at;
}

void submit_dragon(const DrawContext& ctx, ISubmitter& out) {
  using namespace Engine::Core;
  if (!ctx.entity || !ctx.entity->registry()) {
    return;
  }
  if (ctx.force_quadruped_lod &&
      ctx.forced_quadruped_lod == Creature::CreatureLOD::Culled) {
    return;
  }
  auto const& registry = *ctx.entity->registry();
  auto const id = ctx.entity->get_id();
  auto const at = place(ctx);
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
    V const origin = at.map(V{0, Dragon::k_mouth_height, Dragon::k_mouth_forward});
    V const delta = mark + V{0, .85F, 0} - origin;
    aim_down = std::clamp(std::atan2(-delta.y(), std::hypot(delta.x(), delta.z())) *
                              180.F / std::numbers::pi_v<float>,
                          -10.F,
                          54.F);
  }
  auto const rig = articulate(p, pose ? pose->death_sink_progress : 0.F, aim_down);

  RiggedCreatureCmd body;
  body.mesh = &dragon_mesh();
  body.world = at;
  body.owned_bone_palette =
      std::make_shared<std::array<QMatrix4x4, RiggedCreatureCmd::k_max_owned_bones>>();
  std::copy(rig.bones.begin(), rig.bones.end(), body.owned_bone_palette->begin());
  body.bone_palette = body.owned_bone_palette->data();
  body.bone_count = static_cast<std::uint32_t>(k_bones);
  body.role_colors = colours();
  body.role_color_count = body.role_colors->count;
  body.material_id = k_dragon_material;
  body.alpha = ctx.alpha_multiplier;
  // The fire inside: how far it has risen, and the time it flickers by.
  body.wear_params = {p.heat * (1.F - f.death), f.time, 0.F, 0.F};
  out.rigged(std::move(body));

  if (p.heat > 0.F) {
    // It gathers between the jaws while the dragon draws breath, and pours out of them
    // at the release, where the shot takes over.
    float const flicker =
        1.F + .09F * std::sin(f.time * 43.F) + .055F * std::sin(f.time * 71.F);
    V const mouth = at.map(rig[Bone::Skull].map(k_throat));
    V const back = at.map(rig[Bone::Skull].map(k_throat - V{0, 0, .42F}));
    out.local_light(
        {mouth, k_cinder, 2.4F + p.flare, p.heat * (2.35F + p.flare) * flicker});
    constexpr int k_puffs = 4;
    for (int i = 0; i < k_puffs; ++i) {
      float const along = static_cast<float>(i) / (k_puffs - 1);
      float const size =
          (.07F + .08F * along) * p.heat + (.05F + .17F * along) * p.flare;
      out.fireball(back + (mouth - back) * (along * (.55F + .75F * p.flare)),
                   k_ember + (k_cinder - k_ember) * along,
                   size * flicker,
                   (.55F + .6F * p.flare) * p.heat,
                   f.time - .21F * static_cast<float>(i));
    }
  }
}
} // namespace

void register_iron_dragon_renderer(EntityRendererRegistry& registry) {
  registry.register_renderer("troops/iron_sepulcher/iron_dragon", submit_dragon);
  registry.register_renderer("iron_dragon", submit_dragon);
}

} // namespace Render::GL
