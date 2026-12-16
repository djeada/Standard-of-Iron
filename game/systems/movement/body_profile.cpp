#include "body_profile.h"

#include <algorithm>

#include "core/component_commander.h"
#include "core/component_core.h"
#include "core/entity.h"
#include "systems/navigation/led_ground.h"

namespace Game::Systems {

auto has_soft_body(const Engine::Core::UnitComponent& unit) -> bool {
  auto const type = unit.spawn_type;
  return Game::Units::is_troop_spawn(type) && !Game::Units::is_cavalry(type) &&
         !Game::Units::is_siege_engine_spawn(type) &&
         type != Game::Units::SpawnType::Elephant;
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
    profile.radius = k_person_body_radius;
    profile.stops_at_building_facade = true;
    if (auto const* transform =
            entity.get_component<Engine::Core::TransformComponent>();
        commander->fpv_controlled && transform != nullptr) {
      profile.radius = LedGround::k_body_radius;
      profile.feet =
          LedGround::surface_height(transform->position.x, transform->position.z) +
          commander->jump_height_offset;
    }
  }
  return profile;
}

auto motor_profile_for(const Engine::Core::Entity& entity) -> BodyProfile {
  BodyProfile profile = body_profile_for(entity);
  if (!profile.stops_at_building_facade) {
    profile.radius = 0.0F;
  }
  return profile;
}

} // namespace Game::Systems
