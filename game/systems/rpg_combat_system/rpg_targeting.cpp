#include "rpg_targeting.h"

#include <algorithm>
#include <cmath>

#include "../../units/spawn_type.h"
#include "../formation_combat_geometry.h"

namespace Game::Systems::RpgCombat {

namespace {

// A horse, an elephant or an engine is as wide as the room it takes on the
// field. A man on foot is narrower than the room his rank gives him.
auto hurt_radius(const Engine::Core::Entity& entity,
                 const Engine::Core::UnitComponent& unit,
                 float spacing_radius,
                 float scale) -> float {
  bool const on_foot = !Game::Units::is_cavalry(unit.spawn_type) &&
                       !Game::Units::is_siege_engine_spawn(unit.spawn_type) &&
                       !Game::Units::is_wildlife_spawn(unit.spawn_type) &&
                       !entity.has_component<Engine::Core::ElephantComponent>();
  return std::max(0.05F, on_foot ? k_hurt_body_radius * scale : spacing_radius);
}

} // namespace

auto live_soldier_targets(Engine::Core::Entity& entity) -> std::vector<SoldierTarget> {
  std::vector<SoldierTarget> result;
  auto* transform = entity.get_component<Engine::Core::TransformComponent>();
  auto* unit = entity.get_component<Engine::Core::UnitComponent>();
  if (transform == nullptr || unit == nullptr || unit->health <= 0) {
    return result;
  }

  auto const layout = FormationCombat::resolve_layout(entity);
  float const scale = std::max(0.05F, transform->scale.y);
  float const body_radius = hurt_radius(entity, *unit, layout.body_radius, scale);
  if (FormationCombat::has_formation_slots(entity)) {
    auto const anchors = FormationCombat::soldier_spatial_anchors(entity, layout);
    result.reserve(anchors.size());
    for (auto const& anchor : anchors) {
      result.push_back({
          .entity = &entity,
          .entity_id = entity.get_id(),
          .soldier_slot = anchor.slot_index,
          .position = {anchor.world_x, transform->position.y, anchor.world_z},
          .yaw_degrees = transform->rotation.y + anchor.local_yaw,
          .scale = scale,
          .body_radius = body_radius,
      });
    }
    return result;
  }

  result.push_back({
      .entity = &entity,
      .entity_id = entity.get_id(),
      .position = {transform->position.x, transform->position.y, transform->position.z},
      .yaw_degrees = transform->rotation.y,
      .scale = scale,
      .body_radius = body_radius,
  });
  return result;
}

auto resolve_soldier_target(Engine::Core::Entity& entity, std::uint16_t soldier_slot)
    -> std::optional<SoldierTarget> {
  auto targets = live_soldier_targets(entity);
  if (targets.empty()) {
    return std::nullopt;
  }
  if (soldier_slot == Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot) {
    return targets.front();
  }
  auto const found =
      std::find_if(targets.begin(), targets.end(), [soldier_slot](auto const& target) {
        return target.soldier_slot == soldier_slot;
      });
  return found != targets.end() ? std::optional<SoldierTarget>(*found)
                                : std::optional<SoldierTarget>(targets.front());
}

auto resolve_damage_carrier(Engine::Core::Entity& entity,
                            Engine::Core::EntityID opponent_id)
    -> std::optional<SoldierTarget> {
  auto const* presentation =
      entity.get_component<Engine::Core::FormationPresentationComponent>();
  if (presentation == nullptr || opponent_id == 0U) {
    return std::nullopt;
  }
  auto const carrier = std::find_if(presentation->soldiers.begin(),
                                    presentation->soldiers.end(),
                                    [opponent_id](auto const& soldier) {
                                      return soldier.alive && soldier.damage_carrier &&
                                             soldier.opponent_id == opponent_id;
                                    });
  if (carrier == presentation->soldiers.end()) {
    return std::nullopt;
  }
  return resolve_soldier_target(entity, carrier->slot_index);
}

auto hurt_body_contact_point(const SoldierTarget& target,
                             const QVector3D& from) noexcept -> QVector3D {
  float const radius = std::max(0.05F, target.body_radius);
  float const y =
      std::clamp(from.y(),
                 target.position.y() + k_hurt_body_min_height * target.scale,
                 target.position.y() + k_hurt_body_max_height * target.scale);
  QVector3D planar(
      from.x() - target.position.x(), 0.0F, from.z() - target.position.z());
  float const distance = planar.length();
  if (!std::isfinite(distance) || distance <= 0.0001F) {
    return {target.position.x(), y, target.position.z()};
  }
  planar *= std::min(distance, radius) / distance;
  return {target.position.x() + planar.x(), y, target.position.z() + planar.z()};
}

auto horizontal_distance(const QVector3D& lhs, const QVector3D& rhs) noexcept -> float {
  return std::hypot(rhs.x() - lhs.x(), rhs.z() - lhs.z());
}

auto target_in_melee_envelope(const Engine::Core::Entity& attacker,
                              const SoldierTarget& target,
                              float weapon_reach) -> bool {
  auto const* transform = attacker.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr || target.entity == nullptr) {
    return false;
  }
  QVector3D const origin(
      transform->position.x, transform->position.y, transform->position.z);
  return horizontal_distance(origin, target.position) <=
         std::max(0.0F, weapon_reach) + std::max(0.0F, target.body_radius);
}

} // namespace Game::Systems::RpgCombat
