#include "body_profile.h"

#include <algorithm>
#include <optional>

#include "core/commander_ride.h"
#include "core/component_commander.h"
#include "core/component_core.h"
#include "core/entity.h"
#include "core/own_feet.h"
#include "systems/navigation/led_ground.h"
#include "units/rigid_body.h"

namespace Game::Systems {

auto has_soft_body(const Engine::Core::UnitComponent& unit) -> bool {
  auto const type = unit.spawn_type;
  return Game::Units::is_troop_spawn(type) && !Game::Units::is_cavalry(type) &&
         !Game::Units::is_siege_engine_spawn(type) &&
         type != Game::Units::SpawnType::Elephant;
}

auto is_one_body(const Engine::Core::UnitComponent& unit) -> bool {
  return !Game::Units::is_troop_spawn(unit.spawn_type) ||
         Game::Units::standing_frame(unit.spawn_type).has_value();
}

auto body_profile_for(const Engine::Core::Entity& entity) -> BodyProfile {
  BodyProfile profile;
  if (auto const* movement = entity.get_component<Engine::Core::MovementComponent>();
      movement != nullptr) {

    profile.radius =
        std::min(movement->get_navigation_clearance(), k_person_body_radius);
    profile.passability = movement->get_can_enter_forest()
                              ? Pathfinding::Passability::Light
                              : Pathfinding::Passability::Heavy;
  }
  if (auto const* commander = entity.get_component<Engine::Core::CommanderComponent>();
      commander != nullptr) {
    profile.stops_at_building_facade = true;
  }
  auto const* transform = entity.get_component<Engine::Core::TransformComponent>();
  auto const feet = entity.registry() != nullptr
                        ? Engine::Core::own_feet(*entity.registry(), entity.get_id())
                        : std::nullopt;
  if (feet && transform != nullptr) {
    profile.radius = LedGround::k_body_radius;
    profile.feet =
        LedGround::surface_height(transform->position.x, transform->position.z) + *feet;
    // Up there it is the flanks and the feet of the animal that meet the street.
    if (auto const mount = Engine::Core::mount_under(entity)) {
      profile.radius = std::max(profile.radius, mount->half_width());
      profile.rider_lift = mount->lift(transform->scale.y);
      *profile.feet -= profile.rider_lift;
    }
  }
  return profile;
}

auto motor_profile_for(const Engine::Core::Entity& entity) -> BodyProfile {
  BodyProfile profile = body_profile_for(entity);
  profile.center_cell_only = true;
  return profile;
}

} // namespace Game::Systems
