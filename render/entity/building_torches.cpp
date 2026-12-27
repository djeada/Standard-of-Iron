#include "render/entity/building_torches.h"

#include <QMatrix4x4>
#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "render/entity/ambient_visibility.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/fire_stand.h"
#include "render/entity/home_activity.h"
#include "render/entity/registry.h"
#include "render/frame/fire.h"
#include "render/frame/local_lighting.h"
#include "render/frame/submitter.h"

namespace Render::GL {
namespace {

constexpr float k_tau = 6.2831853F;
constexpr float k_lit_from_night = 0.08F;
constexpr float k_far_metres = 150.0F;

const QVector3D k_iron{0.20F, 0.19F, 0.18F};
const QVector3D k_brand{0.34F, 0.23F, 0.14F};

auto hash01(std::uint32_t value) -> float {
  value ^= value >> 16U;
  value *= 0x7feb352dU;
  value ^= value >> 15U;
  value *= 0x846ca68bU;
  value ^= value >> 16U;
  return static_cast<float>(value & 0xffffU) / 65536.0F;
}

auto smoothstep(float edge0, float edge1, float x) -> float {
  const float t = std::clamp((x - edge0) / std::max(edge1 - edge0, 1e-5F), 0.0F, 1.0F);
  return t * t * (3.0F - (2.0F * t));
}

struct Glow {
  float height;
  float reach;
  float strength;
};

// Flames on a foot this wide, and the light they throw. No two waver in step.
void burn(const DrawContext& ctx,
          ISubmitter& out,
          const RenderArchetypeFire& fire,
          const Glow& glow,
          std::uint32_t seed) {
  // Whitewash throws blue back almost whole: at full strength it turns into a white
  // glare.
  constexpr float k_soul_share = 0.34F;
  const float coverage = ambient_visibility(ctx.distance_sq, k_far_metres);
  const float time = ctx.animation_time;
  const float phase = hash01(seed) * k_tau;
  const QVector3D color = Fire::light(fire.soul);
  out.building_flame(fire.at, color, fire.radius, coverage, time + (phase * 7.0F));

  Render::LocalLight light;
  light.position = fire.at + QVector3D(0.0F, glow.height, 0.0F);
  light.color = color;
  light.radius = glow.reach;
  light.intensity = glow.strength * coverage * (fire.soul ? k_soul_share : 1.0F) *
                    (0.94F + (0.04F * std::sin((time * 6.7F) + phase)) +
                     (0.02F * std::sin((time * 11.3F) + (phase * 1.7F))));
  out.local_light(light);
}

auto night_of(const DrawContext& ctx) -> float {
  return ctx.home_activity != nullptr ? ctx.home_activity->night() : 0.0F;
}

auto owner_of(const DrawContext& ctx) -> std::uint32_t {
  return ctx.entity != nullptr ? static_cast<std::uint32_t>(ctx.entity->get_id()) : 0U;
}

} // namespace

void submit_archetype_fires(const DrawContext& ctx,
                            ISubmitter& out,
                            std::span<const RenderArchetypeFire> fires) {
  if (fires.empty() || ctx.template_prewarm ||
      ctx.distance_sq > k_far_metres * k_far_metres) {
    return;
  }
  const float night = night_of(ctx);
  const float world = ctx.model.mapVector(QVector3D(0.0F, 1.0F, 0.0F)).length();
  std::uint32_t seed = owner_of(ctx) * 131U;
  for (const RenderArchetypeFire& fire : fires) {
    const float radius = fire.radius * world;
    burn(ctx,
         out,
         {.at = ctx.model.map(fire.at),
          .radius = radius * (0.86F + (0.14F * night)),
          .soul = fire.soul},
         {.height = 2.6F * radius,
          .reach = 2.8F + (16.0F * radius),
          .strength = 0.30F + (0.95F * night)},
         ++seed);
  }
}

void submit_temple_incense(const DrawContext& ctx,
                           ISubmitter& out,
                           std::span<const QVector3D> vents) {
  if (vents.empty() || ctx.template_prewarm || ctx.entity == nullptr ||
      ctx.distance_sq > k_far_metres * k_far_metres) {
    return;
  }
  if (resolve_building_state(ctx) == BuildingState::Destroyed) {
    return;
  }
  const auto owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  std::uint32_t index = 0;
  for (const QVector3D& vent : vents) {
    ++index;
    out.hearth_smoke(ctx.model.map(vent),
                     QVector3D(0.74F, 0.73F, 0.78F),
                     0.30F,
                     0.34F * ambient_visibility(ctx.distance_sq, k_far_metres) *
                         (0.88F + 0.12F * std::sin(ctx.animation_time * 0.63F +
                                                   hash01(owner + index) * k_tau)),
                     ctx.animation_time * 0.55F + hash01(owner + index) * 50.0F);
  }
}

void submit_cookfire_smoke(const DrawContext& ctx,
                           ISubmitter& out,
                           std::span<const QVector3D> vents) {
  if (vents.empty() || ctx.template_prewarm || ctx.entity == nullptr ||
      ctx.distance_sq > k_far_metres * k_far_metres) {
    return;
  }
  if (resolve_building_state(ctx) != BuildingState::Normal) {
    return;
  }
  const auto owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  std::uint32_t index = 0;
  for (const QVector3D& vent : vents) {
    ++index;
    const float offset = hash01(owner * 31U + index) * 80.0F;
    const float breath =
        0.82F + 0.18F * std::sin(ctx.animation_time * 0.11F + offset * 0.37F);
    out.hearth_smoke(ctx.model.map(vent),
                     QVector3D(0.42F, 0.40F, 0.39F),
                     1.15F,
                     ambient_visibility(ctx.distance_sq, k_far_metres) * breath,
                     ctx.animation_time * 0.8F + offset);
  }
}

void submit_building_torches(const DrawContext& ctx,
                             ISubmitter& out,
                             std::span<const TorchMount> mounts) {
  if (mounts.empty() || ctx.template_prewarm) {
    return;
  }
  if (ctx.entity != nullptr &&
      resolve_building_state(ctx) == BuildingState::Destroyed) {
    return;
  }
  if (ctx.distance_sq > k_far_metres * k_far_metres) {
    return;
  }

  const float coverage = ambient_visibility(ctx.distance_sq, k_far_metres);
  const float lit =
      smoothstep(k_lit_from_night, k_lit_from_night + 0.25F, night_of(ctx));
  std::uint32_t seed = owner_of(ctx) * 2654435761U;
  for (const TorchMount& mount : mounts) {
    seed += 40503U;
    QVector3D outward = ctx.model.mapVector(mount.outward);
    outward.setY(0.0F);
    outward = outward.lengthSquared() < 1e-6F ? QVector3D(0.0F, 0.0F, 1.0F)
                                              : outward.normalized();
    // Its mirror image, which is how the stands of a fire are wound.
    QMatrix4x4 place;
    place.setColumn(0, QVector4D(-outward.z(), 0.0F, outward.x(), 0.0F));
    place.setColumn(2, QVector4D(outward, 0.0F));
    place.setColumn(3, QVector4D(ctx.model.map(mount.at), 1.0F));
    out.mesh(FireStand::sconce(),
             place,
             k_iron,
             nullptr,
             coverage,
             k_building_material_metal);
    out.mesh(FireStand::torch(),
             place,
             k_brand,
             nullptr,
             coverage,
             k_building_material_wood);
    if (lit > 0.0F) {
      burn(ctx,
           out,
           {.at = place.map(FireStand::k_torch_head),
            .radius = 0.074F * (0.45F + (0.55F * lit)),
            .soul = mount.soul},
           {.height = 0.12F, .reach = 3.8F, .strength = 1.05F * lit},
           seed);
    }
  }
}

} // namespace Render::GL
