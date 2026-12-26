#include "app/commander/commander_mode_coordinator.h"

#include "app/commander/commander_control_controller.h"
#include "game/command/command_system.h"
#include "game/commander/commander_handoff.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"

namespace App::Core {
namespace {

auto log_managed(Engine::Core::World* world) -> bool {
  return world != nullptr &&
         world->get_system<Game::Command::CommandSystem>() != nullptr &&
         Game::Session::SessionContext::for_world(*world) != nullptr;
}

} // namespace

auto to_string(CommanderModeState state) -> const char* {
  switch (state) {
  case CommanderModeState::Inactive:
    return "inactive";
  case CommanderModeState::Entering:
    return "entering";
  case CommanderModeState::Active:
    return "active";
  case CommanderModeState::Exiting:
    return "exiting";
  }
  return "inactive";
}

auto CommanderModeCoordinator::begin_enter() -> bool {
  if (m_state != CommanderModeState::Inactive) {
    return false;
  }
  m_state = CommanderModeState::Entering;
  return true;
}

auto CommanderModeCoordinator::begin_exit() -> bool {
  if (m_state != CommanderModeState::Active) {
    return false;
  }
  m_state = CommanderModeState::Exiting;
  return true;
}

void CommanderModeCoordinator::complete_transition() {
  switch (m_state) {
  case CommanderModeState::Entering:
    m_state = CommanderModeState::Active;
    break;
  case CommanderModeState::Exiting:
    m_state = CommanderModeState::Inactive;
    break;
  case CommanderModeState::Inactive:
  case CommanderModeState::Active:
    break;
  }
}

void CommanderModeCoordinator::abort_transition() {
  switch (m_state) {
  case CommanderModeState::Entering:
    m_state = CommanderModeState::Inactive;
    break;
  case CommanderModeState::Exiting:
    m_state = CommanderModeState::Active;
    break;
  case CommanderModeState::Inactive:
  case CommanderModeState::Active:
    break;
  }
}

void CommanderModeCoordinator::force_inactive() {
  m_state = CommanderModeState::Inactive;
}

auto CommanderModeCoordinator::store_rts_selection(
    const CommanderSelectionContext& context) const -> std::vector<Engine::Core::EntityID> {
  std::vector<Engine::Core::EntityID> ids;
  if (context.selection_controller != nullptr) {
    context.selection_controller->get_selected_unit_ids(ids);
  }
  return ids;
}

void CommanderModeCoordinator::select_controlled_commander(
    const CommanderSelectionContext& context) const {
  if (context.controlled_commander_id == 0 || context.selection_controller == nullptr) {
    return;
  }

  context.selection_controller->select_single_unit(context.controlled_commander_id,
                                                   context.local_owner_id);
}

auto CommanderModeCoordinator::restore_rts_selection(
    const CommanderSelectionContext& context) const -> bool {
  if (context.world == nullptr || context.saved_rts_selection_ids == nullptr) {
    return false;
  }

  auto& selection = Game::Session::session_for(*context.world).selection();
  selection.clear_selection();
  for (const auto id : *context.saved_rts_selection_ids) {
    auto* entity = context.world->get_entity(id);
    auto* unit = entity != nullptr
                     ? entity->get_component<Engine::Core::UnitComponent>()
                     : nullptr;
    if (unit == nullptr || unit->health <= 0 ||
        unit->owner_id != context.local_owner_id) {
      continue;
    }
    selection.select_unit(id);
  }

  return true;
}

auto CommanderModeCoordinator::enter_commander_control_mode(
    const CommanderModeContext& context) const -> CommanderModeEffects {
  CommanderModeEffects effects;
  if (context.is_spectator_mode || context.commander == nullptr ||
      context.commander_camera == nullptr || context.commander_control == nullptr) {
    return effects;
  }

  effects.entered = true;
  effects.controlled_commander_id = context.commander->get_id();

  if (!log_managed(context.world)) {
    Game::Commander::begin_control(*context.commander);
  }
  if (const auto* transform =
          context.commander->get_component<Engine::Core::TransformComponent>()) {
    effects.commander_view_yaw = transform->rotation.y;
  }

  return effects;
}

auto CommanderModeCoordinator::exit_commander_control_mode(
    const CommanderModeContext& context) const -> CommanderModeEffects {
  clear_controlled_commander_state(context);
  return {};
}

void CommanderModeCoordinator::clear_controlled_commander_state(
    const CommanderModeContext& context) const {
  clear_controlled_commander_state_impl(context.world, context.controlled_commander_id);
}

auto CommanderModeCoordinator::update_commander_control_mode(
    const CommanderUpdateContext& context) const -> CommanderUpdateEffects {
  const bool ready = context.world != nullptr && context.commander_camera != nullptr &&
                     context.commander_control != nullptr;
  return {.should_exit_commander_mode =
              !ready || !context.commander_control->update_simulation(
                            *context.world,
                            context.controlled_commander_id,
                            context.local_owner_id,
                            context.dt)};
}

auto CommanderModeCoordinator::restore_controlled_commander_direct_control_if_ready(
    const CommanderDirectControlContext& context) const
    -> CommanderDirectControlEffects {
  CommanderDirectControlEffects effects;
  if (!context.commander_mode_active || context.world == nullptr ||
      context.placing_commander_rally) {
    return effects;
  }

  auto* commander = context.world->get_entity(context.controlled_commander_id);
  if (commander == nullptr) {
    return effects;
  }
  const auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  const auto* commander_data =
      commander->get_component<Engine::Core::CommanderComponent>();
  if (unit == nullptr || commander_data == nullptr ||
      unit->health <= 0 || commander_data->fpv_controlled ||
      commander_data->flag_rally_in_progress) {
    return effects;
  }

  if (!log_managed(context.world)) {
    Game::Commander::resume_control(*commander);
  }
  effects.reset_commander_input = true;
  return effects;
}

void CommanderModeCoordinator::clear_controlled_commander_state_impl(
    Engine::Core::World* world, Engine::Core::EntityID controlled_commander_id) const {
  if (!log_managed(world)) {
    Game::Commander::end_control(world, controlled_commander_id);
  }
}

} // namespace App::Core
