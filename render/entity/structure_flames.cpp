#include "structure_flames.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <string>

#include "game/core/component.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/building_roof.h"
#include "game/units/spawn_type.h"
#include "render/entity/building_state.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"

namespace Render::GL {

namespace {

constexpr QVector3D k_flame_color{1.0F, 0.42F, 0.10F};
constexpr QVector3D k_fire_smoke{0.13F, 0.12F, 0.115F};
constexpr float k_golden_angle = 2.399963F;

// Never the same from one seed to the next, always the same for one seed.
auto scatter(int seed) -> float {
  float const value =
      std::sin((static_cast<float>(seed) * 12.9898F) + 4.137F) * 437.585F;
  return value - std::floor(value);
}

// A battered building has lost the top of its walls; a ruined one stands knee high.
auto standing_share(const Engine::Core::UnitComponent& unit) -> float {
  float const health = static_cast<float>(unit.health) /
                       static_cast<float>(std::max(1, unit.max_health));
  switch (get_building_state(health)) {
  case BuildingState::Normal:
    return 1.0F;
  case BuildingState::Damaged:
    return 0.84F;
  case BuildingState::Destroyed:
    return 0.34F;
  }
  return 1.0F;
}

} // namespace

void render_structure_flames(FrameSubmitter& renderer,
                             const Engine::Core::UnitComponent& unit,
                             const Engine::Core::TransformComponent& transform,
                             const Engine::Core::BuildingComponent* building,
                             float strength,
                             float animation_time) {
  using Registry = Game::Systems::BuildingCollisionRegistry;
  auto const& at = transform.position;
  auto lot = Registry::describe_building(
      std::string(Game::Units::spawn_type_name(unit.spawn_type)),
      at.x,
      at.z,
      transform.rotation.y,
      building);
  auto body = Game::Systems::body_box_of(lot);
  if (body.half_x <= 0.0F || body.half_z <= 0.0F) {
    body.half_x = lot.width * 0.5F;
    body.half_z = lot.depth * 0.5F;
    body.center_x = at.x;
    body.center_z = at.z;
  }

  float const area = 4.0F * body.half_x * body.half_z;
  int const flames = std::clamp(static_cast<int>(std::lround(area * 0.28F)), 3, 9);
  float const size = std::clamp(0.62F + (0.045F * std::sqrt(area)), 0.65F, 1.05F);
  float const standing = standing_share(unit);
  QVector3D heart;
  for (int flame = 0; flame < flames; ++flame) {
    int const seed =
        static_cast<int>(at.x * 7.0F) + (static_cast<int>(at.z) * 31) + (flame * 17);
    float const turn = static_cast<float>(flame) * k_golden_angle;
    float const out =
        std::sqrt((static_cast<float>(flame) + 0.5F) / static_cast<float>(flames));
    // Every third flame climbs a wall from the ground; the rest stand on the roof.
    bool const on_wall = flame % 3 == 2;
    float across = std::cos(turn) * out * 0.80F;
    float along = std::sin(turn) * out * 0.80F;
    if (on_wall) {
      float const edge = std::max(std::abs(across), std::abs(along));
      across *= 1.03F / std::max(edge, 0.01F);
      along *= 1.03F / std::max(edge, 0.01F);
    }
    auto const offset = body.out_of_body(across * body.half_x, along * body.half_z);
    float const x = body.center_x + offset.x;
    float const z = body.center_z + offset.z;
    float const roof =
        on_wall ? 0.0F : Game::Systems::building_roof_height(lot, x, z) * standing;
    QVector3D const foot(x, at.y + std::max(0.0F, roof - 0.12F), z);
    float const swell = 0.80F + (0.45F * scatter(seed));
    renderer.building_flame(foot,
                            k_flame_color,
                            size * swell,
                            strength,
                            animation_time + (scatter(seed + 5) * 40.0F));
    if (flame % 2 == 0) {
      renderer.hearth_smoke(foot + QVector3D(0.0F, size * 1.3F, 0.0F),
                            k_fire_smoke,
                            size * 1.7F,
                            1.9F * strength,
                            (animation_time * 1.6F) + (scatter(seed + 9) * 50.0F));
    }
    heart += foot;
  }
  heart /= static_cast<float>(flames);

  Render::LocalLight glow;
  glow.position = heart + QVector3D(0.0F, 0.9F, 0.0F);
  glow.color = QVector3D(1.0F, 0.44F, 0.14F);
  glow.radius =
      std::clamp(3.5F + (1.3F * std::max(body.half_x, body.half_z)), 4.0F, 9.0F);
  glow.intensity = strength * (0.95F + (0.12F * std::sin(animation_time * 11.0F)) +
                               (0.08F * std::sin(animation_time * 17.3F)));
  renderer.local_light(glow);
}

} // namespace Render::GL
