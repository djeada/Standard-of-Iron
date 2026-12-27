#include "rpg_targeting.h"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "../../core/commander_flight.h"
#include "../../core/commander_ride.h"
#include "../../core/world.h"
#include "../../units/iron_dragon_geometry.h"
#include "../../units/spawn_type.h"
#include "../combat_actions/combat_action_definition.h"
#include "../combat_system/combat_utils.h"
#include "../combat_system/ridden_animal.h"
#include "../combat_system/target_rules.h"
#include "../formation_combat_geometry.h"
#include "commander_sight.h"

namespace Game::Systems::RpgCombat {

namespace {

// A horse, an elephant or an engine is as wide as the room it takes on the
// field. A man on foot is narrower than the room his rank gives him.
auto hurt_radius(const Engine::Core::Entity& entity,
                 const Engine::Core::UnitComponent& unit,
                 float spacing_radius,
                 float scale) -> float {
  if (auto const mount = Engine::Core::mount_under(entity)) {
    return std::max(mount->half_width(), k_hurt_body_radius * scale);
  }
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

  if (Game::Units::is_flying(unit->spawn_type)) {
    // Aim the bow at the torso. SoldierTarget positions normally refer to feet.
    namespace Dragon = Game::Units::IronDragonGeometry;
    result.push_back({
        .entity = &entity,
        .entity_id = entity.get_id(),
        .position = {transform->position.x,
                     transform->position.y + Dragon::flight_height(entity) -
                         k_hurt_body_chest_height,
                     transform->position.z},
        .yaw_degrees = transform->rotation.y,
        .body_radius = Dragon::k_body_radius,
    });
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
      .position = {transform->position.x,
                   Game::Commander::feet_height(
                       entity.get_component<Engine::Core::CommanderComponent>(),
                       *transform),
                   transform->position.z},
      .yaw_degrees = transform->rotation.y,
      .scale = scale,
      .body_radius = body_radius,
  });
  return result;
}

auto nearby_melee_foes(Engine::Core::World& world,
                       const Engine::Core::Entity& attacker,
                       const QVector3D& origin,
                       float radius) -> std::vector<SoldierTarget> {
  std::vector<SoldierTarget> foes;
  auto const* unit = attacker.get_component<Engine::Core::UnitComponent>();
  auto const* transform = attacker.get_component<Engine::Core::TransformComponent>();
  if (unit == nullptr || transform == nullptr || radius <= 0.0F) {
    return foes;
  }

  auto const distance_sq = [&](const SoldierTarget& body) {
    float const dx = body.position.x() - origin.x();
    float const dz = body.position.z() - origin.z();
    return dx * dx + dz * dz;
  };
  auto& spatial = world.spatial_index();
  spatial.refresh(world);
  spatial.for_each_in_radius(
      origin.x(),
      origin.z(),
      radius + k_formation_reach,
      [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (entry.id == attacker.get_id() || entry.health <= 0) {
          return;
        }
        auto* candidate = world.get_entity(entry.id);
        if (Combat::is_airborne(candidate) ||
            !Combat::may_attack(unit,
                                candidate,
                                {.intent = Combat::EngagementIntent::Ordered,
                                 .allow_buildings = false})) {
          return;
        }
        for (auto const& body : live_soldier_targets(*candidate)) {
          if (distance_sq(body) <= radius * radius &&
              std::abs(body.position.y() - transform->position.y) <= 1.5F &&
              Game::Commander::has_clear_sight(
                  world, origin, body.position, body.entity_id)) {
            foes.push_back(body);
          }
        }
      });
  // Entity iteration order must not decide who takes the last hit of a sweep.
  std::sort(foes.begin(), foes.end(), [&](const auto& a, const auto& b) {
    auto const key = [&](const auto& x) {
      return std::tuple(distance_sq(x), x.entity_id, x.soldier_slot);
    };
    return key(a) < key(b);
  });
  return foes;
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
  auto const body = resolve_soldier_target(entity, carrier->slot_index);
  return body && body->soldier_slot == carrier->slot_index ? body : std::nullopt;
}

auto incoming_strike(Engine::Core::Entity& attacker,
                     Engine::Core::EntityID defender) -> std::optional<IncomingStrike> {
  // What finds the animal under him is not his to parry.
  if (auto const mount = Engine::Core::mount_under(*attacker.registry(), defender);
      mount && Combat::finds_the_animal(*mount, &attacker, {})) {
    return std::nullopt;
  }
  auto const* action =
      attacker.get_component<Engine::Core::RpgCommanderActionComponent>();
  auto body = resolve_damage_carrier(attacker, defender);
  if (!body.has_value()) {
    auto const* aim = attacker.get_component<Engine::Core::AttackTargetComponent>();
    bool const aimed =
        action != nullptr && action->action_running && action->active_target_id != 0
            ? action->active_target_id == defender
            : aim != nullptr && aim->target_id == defender;
    if (!aimed) {
      return std::nullopt;
    }
    body = resolve_soldier_target(
        attacker, Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot);
  }
  if (!body.has_value()) {
    return std::nullopt;
  }
  auto const* blow = Game::Systems::CombatActions::running_blow(action);
  return IncomingStrike{*body, blow != nullptr && blow->damage.unblockable};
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
