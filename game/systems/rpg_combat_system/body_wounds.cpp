#include "body_wounds.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Game::Systems::RpgCombat {

namespace {

constexpr float k_degrees_to_radians = 0.017453292519943295F;
constexpr float k_radians_to_degrees = 57.29577951308232F;

constexpr float k_head_floor = 1.45F;
constexpr float k_leg_ceiling = 0.78F;
constexpr float k_arm_offset = 0.21F;

struct RegionRule {
  float damage_scale;
  float wounded_penalty;
};

// Indexed by BodyRegion.
constexpr std::array<RegionRule, Engine::Core::k_body_region_count> k_region_rules{{
    {.damage_scale = 1.35F, .wounded_penalty = 0.60F},
    {.damage_scale = 1.00F, .wounded_penalty = 0.70F},
    {.damage_scale = 0.85F, .wounded_penalty = 0.85F},
    {.damage_scale = 0.90F, .wounded_penalty = 0.82F},
}};

auto rule_for(Engine::Core::BodyRegion region) -> const RegionRule& {
  return k_region_rules[static_cast<std::size_t>(region)];
}

} // namespace

auto struck_region(const QVector3D& body_position,
                   float body_yaw_degrees,
                   std::optional<QVector3D> contact_point,
                   std::optional<Engine::Core::AttackDirection> swing,
                   float body_scale) -> Engine::Core::BodyRegion {
  using Engine::Core::AttackDirection;
  using Engine::Core::BodyRegion;
  if (!contact_point.has_value()) {
    return BodyRegion::Torso;
  }
  if (swing == AttackDirection::Overhead || swing == AttackDirection::HeavyOverhead) {
    return BodyRegion::Head;
  }
  // Measured on the authored 1.8 m figure, however large the body is drawn.
  QVector3D const offset =
      (*contact_point - body_position) / std::max(0.05F, body_scale);
  if (swing == AttackDirection::Thrust) {
    if (offset.y() >= k_head_floor) {
      return BodyRegion::Head;
    }
    if (offset.y() < k_leg_ceiling) {
      return BodyRegion::Legs;
    }
  }
  float const yaw = body_yaw_degrees * k_degrees_to_radians;
  float const across = offset.x() * std::cos(yaw) - offset.z() * std::sin(yaw);
  return std::abs(across) >= k_arm_offset ? BodyRegion::Arms : BodyRegion::Torso;
}

auto blow_bearing_degrees(const Engine::Core::TransformComponent& body,
                          float from_x,
                          float from_z) -> float {
  float const dx = from_x - body.position.x;
  float const dz = from_z - body.position.z;
  if (dx * dx + dz * dz <= 0.0001F) {
    return 0.0F;
  }
  float const yaw = body.rotation.y * k_degrees_to_radians;
  float const ahead = dx * std::sin(yaw) + dz * std::cos(yaw);
  float const right = dx * std::cos(yaw) - dz * std::sin(yaw);
  return std::atan2(right, ahead) * k_radians_to_degrees;
}

auto region_damage_scale(Engine::Core::BodyRegion region) -> float {
  return rule_for(region).damage_scale;
}

auto wound_share(const Engine::Core::Entity& fighter,
                 Engine::Core::BodyRegion region) -> float {
  auto const* rpg = fighter.get_component<Engine::Core::RpgHealthComponent>();
  auto const* unit = fighter.get_component<Engine::Core::UnitComponent>();
  if (rpg == nullptr || unit == nullptr || unit->max_health <= 0) {
    return 0.0F;
  }
  float const missing = 1.0F - static_cast<float>(std::max(0, unit->health)) /
                                   static_cast<float>(unit->max_health);
  return rpg->wound(region, missing);
}

auto wound_penalty(const Engine::Core::Entity& fighter,
                   Engine::Core::BodyRegion region) -> float {
  return wound_share(fighter, region) >= k_wound_threshold
             ? rule_for(region).wounded_penalty
             : 1.0F;
}

} // namespace Game::Systems::RpgCombat
