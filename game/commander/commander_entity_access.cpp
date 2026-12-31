#include "game/commander/commander_entity_access.h"

#include "game/core/component.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/melee_intent_solver.h"
#include "game/systems/combat_system/combat_action_predicates.h"

namespace Game::Commander {

auto controlled_commander(Engine::Core::World& world,
                          Engine::Core::EntityID commander_id,
                          int local_owner_id) -> Engine::Core::Entity* {
  auto* entity = world.get_entity(commander_id);
  if (entity == nullptr) {
    return nullptr;
  }

  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  if (unit == nullptr || transform == nullptr || unit->health <= 0 ||
      unit->owner_id != local_owner_id ||
      entity->get_component<Engine::Core::CommanderComponent>() == nullptr) {
    return nullptr;
  }
  return entity;
}

auto body_allows_now(const Engine::Core::Entity& commander)
    -> Game::Systems::CombatActions::MeleeInterruption {
  return Game::Systems::CombatActions::interruption_now(
      commander.get_component<Engine::Core::RpgCommanderActionComponent>());
}

auto position_of(const Engine::Core::TransformComponent& transform) -> QVector3D {
  return {transform.position.x, transform.position.y, transform.position.z};
}

void cancel_current_attack(Engine::Core::Entity& commander) {
  Game::Systems::Combat::break_off_blow(commander);
  auto* registry = commander.registry();
  auto* combat =
      registry != nullptr
          ? registry->try_get<Engine::Core::CombatStateComponent>(commander.get_id())
          : nullptr;
  if (combat != nullptr) {
    combat->hit_pause_remaining = 0.0F;
  }
}

void cancel_held_bow_draw(Engine::Core::Entity& commander) {
  auto const* registry = commander.registry();
  if (registry == nullptr) {
    return;
  }
  if (const auto* aim =
          registry->try_get<Engine::Core::RpgCommanderAimComponent>(commander.get_id());
      aim != nullptr && aim->is_drawing()) {
    cancel_current_attack(commander);
  }
}

void restore_view_preferences(Engine::Core::World& world,
                              Engine::Core::EntityID commander_id,
                              std::optional<bool> close_camera,
                              std::optional<bool> bow_stance) {
  if (auto* data = world.try_get<Engine::Core::CommanderComponent>(commander_id);
      data != nullptr && close_camera.has_value()) {
    data->close_camera_mode = *close_camera;
  }
  if (!bow_stance.has_value()) {
    return;
  }
  auto* aim = world.try_get<Engine::Core::RpgCommanderAimComponent>(commander_id);
  if (aim == nullptr) {
    aim = world.emplace<Engine::Core::RpgCommanderAimComponent>(commander_id);
  }
  if (aim != nullptr) {
    aim->stance = *bow_stance ? Engine::Core::FpvWeaponStance::Bow
                              : Engine::Core::FpvWeaponStance::Melee;
    aim->stance_resolved = true;
  }
}

} // namespace Game::Commander
