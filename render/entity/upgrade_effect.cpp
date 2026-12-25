#include "render/entity/upgrade_effect.h"

#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/core/wall_walk_geometry.h"
#include "render/frame/local_lighting.h"
#include "render/frame/submitter.h"
#include "render/geom/icon_glyph.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {
using Game::Units::SpawnType;
constexpr QVector3D k_gold{1.0F, 0.72F, 0.18F};
constexpr QVector3D k_highlight{1.0F, 0.95F, 0.70F};
constexpr QVector3D k_ink{0.12F, 0.055F, 0.025F};

auto ease(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

// One pair of gilded chevrons per formation. Keeping the two strokes in a
// single mesh lets the same outline work at distant camera positions.
auto insignia(bool outline) -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("promotion.chevrons", outline), [outline] {
        Render::Geom::GlyphBuilder glyph;
        const float width = outline ? 0.185F : 0.108F;
        const float x = outline ? 0.37F : 0.35F;
        for (const float y : {-0.03F, 0.22F}) {
          glyph.bar({-x, y - x * 0.6F}, {0, y}, width);
          glyph.bar({0, y}, {x, y - x * 0.6F}, width);
          glyph.disc({0, y}, width * 0.5F, 12);
        }
        return glyph.build();
      });
}

auto star() -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("promotion.spark"), [] {
        Render::Geom::GlyphBuilder glyph;
        glyph.quad({0, -0.5F}, {0.11F, 0}, {0, 0.5F}, {-0.11F, 0});
        glyph.quad({-0.36F, 0}, {0, -0.09F}, {0.36F, 0}, {0, 0.09F});
        return glyph.build();
      });
}

auto facing(const QMatrix4x4& view, const QVector3D& anchor, float size) -> QMatrix4x4 {
  QMatrix4x4 model;
  for (int i = 0; i < 3; ++i) {
    model.setColumn(i, QVector4D(view.row(i).toVector3D() * size, 0.0F));
  }
  model.setColumn(3, QVector4D(anchor, 1.0F));
  return model;
}

auto crown_height(SpawnType type, float radius) -> float {
  if (type == SpawnType::Elephant) {
    return 4.8F;
  }
  if (type == SpawnType::WallGate) {
    return Game::Systems::WallWalk::k_gatehouse.tower_top;
  }
  if (type == SpawnType::DefenseTower) {
    return 5.2F;
  }
  if (Game::Units::is_building_spawn(type)) {
    return std::clamp(radius, 3.2F, 5.0F);
  }
  return Game::Units::is_cavalry(type) ? 2.9F : 2.1F;
}
} // namespace

void submit_upgrade_effect(ISubmitter& out,
                           const QMatrix4x4& view,
                           const QVector3D& ground,
                           SpawnType type,
                           float radius,
                           float progress,
                           bool reduced_motion) {
  // A run of adjoining walls gets its new masonry without a field of markers.
  if (type == SpawnType::WallSegment || type == SpawnType::WallLadder ||
      progress <= 0.0F || progress >= 1.0F) {
    return;
  }
  const bool building = Game::Units::is_building_spawn(type);
  const float beat = building ? 0.55F : 0.30F;
  const float fade = ease(progress / 0.12F) * ease((1.0F - progress) / 0.30F);
  const float lift = reduced_motion ? 1.0F : ease(progress / (beat + 0.14F));
  const float height = crown_height(type, radius);
  const float flash =
      reduced_motion ? 0.0F : ease(1.0F - std::abs(progress - beat) / 0.20F);
  const QVector3D anchor = ground + QVector3D(0.0F, height + 0.65F * lift, 0.0F);
  const float footprint = std::clamp(radius, 1.0F, 6.0F);

  GroundMarkerCmd ring;
  ring.center = ground + QVector3D(0, 0.065F, 0);
  ring.outer_radius = footprint * (0.50F + 0.72F * lift);
  ring.thickness = 0.08F + 0.045F * flash;
  ring.color = k_gold;
  ring.alpha = 0.82F * fade;
  out.ground_marker(ring);

  // The new upper storey is the building's focal point. Reserve the floating
  // rank mark for troops and keep it facing the camera through a rotation.
  if (!building) {
    const float size = 1.05F + flash * 0.22F;
    auto model = facing(view, anchor, size);
    out.mesh(insignia(true), model, k_ink, nullptr, fade);
    model.translate(0.0F, 0.0F, 0.024F);
    out.mesh(
        insignia(false), model, k_gold + (k_highlight - k_gold) * flash, nullptr, fade);
  }
  if (reduced_motion) {
    return;
  }

  Render::LocalLight light;
  light.position = ground + QVector3D(0, height * (0.33F + 0.44F * lift), 0);
  light.radius = std::clamp(footprint * 1.8F, 3.4F, 7.0F);
  light.color = k_gold;
  light.intensity = fade * (0.40F + 0.55F * flash);
  out.local_light(light);

  // One outward fan of glints follows the equipment change or the lifting roof.
  // Stagger the peaks without random time offsets or an endless particle loop.
  constexpr int k_rays = 8;
  for (int ray = 0; ray < k_rays; ++ray) {
    const float phase =
        (progress - beat + 0.13F - static_cast<float>(ray % 3) * 0.05F) / 0.44F;
    if (phase <= 0.0F || phase >= 1.0F) {
      continue;
    }
    const float sparkle = std::sin(phase * std::numbers::pi_v<float>);
    const float a = static_cast<float>(ray) * 2.0F * std::numbers::pi_v<float> / k_rays;
    const float r = footprint * (0.66F + 0.48F * ease(phase));
    const auto point =
        ground +
        QVector3D(r * std::cos(a), height * (0.33F + phase * 0.69F), r * std::sin(a));
    auto model = facing(view, point, (building ? 0.46F : 0.29F) * sparkle);
    out.mesh(star(), model, ray % 2 == 0 ? k_highlight : k_gold, nullptr, sparkle);
  }
}

} // namespace Render::GL
