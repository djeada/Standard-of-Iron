#include "app/commander/commander_mode_coordinator.h"

#include <QPointF>

#include <algorithm>

#include "app/commander/commander_control_controller.h"
#include "app/economy/production_manager.h"
#include "game/command/command_queue.h"
#include "game/command/command_system.h"
#include "game/commander/commander_handoff.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"

namespace App::Core {
namespace {

auto log_managed(Engine::Core::World* world) -> bool {
  return world != nullptr &&
         world->get_system<Game::Command::CommandSystem>() != nullptr &&
         Game::Session::SessionContext::for_world(*world) != nullptr;
}

auto seed_barracks_rally_preview_impl(Engine::Core::World* world,
                                      int local_owner_id) -> std::optional<QVector3D> {
  if (world == nullptr) {
    return std::nullopt;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return std::nullopt;
  }

  auto& terrain = Game::Session::session_for(*world).terrain();
  for (auto const entity_id : selection_system->get_selected_units()) {
    auto* entity = world->get_entity(entity_id);
    if (entity == nullptr) {
      continue;
    }

    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if ((unit == nullptr) || unit->owner_id != local_owner_id ||
        unit->spawn_type != Game::Units::SpawnType::Barracks) {
      continue;
    }

    if (auto* production = entity->get_component<Engine::Core::ProductionComponent>();
        production != nullptr && production->rally_set) {
      return QVector3D(
          production->rally_x,
          terrain.resolve_surface_world_y(production->rally_x, production->rally_z),
          production->rally_z);
    }

    if (auto* transform = entity->get_component<Engine::Core::TransformComponent>()) {
      return QVector3D(
          transform->position.x,
          terrain.resolve_surface_world_y(transform->position.x, transform->position.z),
          transform->position.z);
    }
  }

  return std::nullopt;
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
    const CommanderSelectionContext& context) const -> CommanderSelectionEffects {
  CommanderSelectionEffects effects;
  if (context.selection_controller != nullptr) {
    context.selection_controller->get_selected_unit_ids(
        effects.saved_rts_selection_ids);
  }
  return effects;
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
    const CommanderSelectionContext& context) const -> CommanderSelectionEffects {
  CommanderSelectionEffects effects;
  effects.clear_saved_rts_selection_ids = true;

  if (context.world == nullptr || context.saved_rts_selection_ids == nullptr) {
    return effects;
  }

  auto* selection_system = &Game::Session::session_for(*context.world).selection();
  if (selection_system == nullptr) {
    return effects;
  }

  selection_system->clear_selection();
  for (const auto id : *context.saved_rts_selection_ids) {
    auto* entity = context.world->get_entity(id);
    auto* unit = entity != nullptr
                     ? entity->get_component<Engine::Core::UnitComponent>()
                     : nullptr;
    if (unit == nullptr || unit->health <= 0 ||
        unit->owner_id != context.local_owner_id) {
      continue;
    }
    selection_system->select_unit(id);
  }

  effects.sync_selection_flags = true;
  effects.emit_selected_units_changed = true;
  return effects;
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
  effects.save_follow_selection_snapshot = true;
  effects.saved_follow_selection_enabled = context.follow_selection_enabled;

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
  CommanderModeEffects effects;
  clear_controlled_commander_state_impl(context.world, context.controlled_commander_id);
  effects.controlled_commander_id = 0;
  if (context.rts_follow_selection_snapshot_valid) {
    effects.restored_follow_selection_enabled = context.rts_follow_selection_snapshot;
  }
  return effects;
}

void CommanderModeCoordinator::clear_controlled_commander_state(
    const CommanderModeContext& context) const {
  clear_controlled_commander_state_impl(context.world, context.controlled_commander_id);
}

auto CommanderModeCoordinator::begin_commander_flag_rally(
    const CommanderRallyContext& context) const -> CommanderRallyEffects {
  CommanderRallyEffects effects;
  if (context.world == nullptr) {
    return effects;
  }

  auto* commander = active_commander(context);
  if (commander == nullptr) {
    if (context.commander_mode_active) {
      effects.should_exit_commander_mode = true;
    }
    return effects;
  }

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  if (commander_data == nullptr || commander_data->flag_rally_in_progress) {
    return effects;
  }

  if (context.commander_mode_active) {
    effects.reset_commander_input = true;
  }
  effects.clear_rally_preview = true;
  effects.cursor_mode = CursorMode::PlaceCommanderRally;
  effects.seed_preview_from_view_center = true;
  return effects;
}

auto CommanderModeCoordinator::confirm_commander_flag_rally(
    const CommanderRallyContext& context) const -> CommanderRallyEffects {
  CommanderRallyEffects effects;
  if (context.cursor_mode != CursorMode::PlaceCommanderRally) {
    return effects;
  }

  if (context.world == nullptr || context.picking_service == nullptr ||
      context.camera == nullptr) {
    effects.cursor_mode = CursorMode::Normal;
    return effects;
  }

  QVector3D hit;
  if (!Game::Systems::PickingService::screen_to_ground(
          QPointF(context.screen_x, context.screen_y),
          *context.camera,
          context.viewport_width,
          context.viewport_height,
          hit)) {
    return effects;
  }

  auto* commander = active_commander(context);
  auto* unit = commander != nullptr
                   ? commander->get_component<Engine::Core::UnitComponent>()
                   : nullptr;
  auto* commander_data =
      commander != nullptr
          ? commander->get_component<Engine::Core::CommanderComponent>()
          : nullptr;
  if (commander == nullptr || unit == nullptr || commander_data == nullptr ||
      commander_data->flag_rally_in_progress ||
      unit->owner_id != context.local_owner_id || unit->health <= 0) {
    effects.clear_rally_preview = true;
    effects.cursor_mode = CursorMode::Normal;
    return effects;
  }

  if (context.commander_mode_active) {
    effects.reset_commander_input = true;
  }
  Game::Command::submit(*context.world,
                        Game::Command::Source::LocalPlayer,
                        context.local_owner_id,
                        Game::Command::UseCommanderAbility{
                            .commander = commander->get_id(),
                            .ability = Game::Command::CommanderAbility::FlagRally,
                            .target = hit});

  effects.clear_rally_preview = true;
  effects.cursor_mode = CursorMode::Normal;
  return effects;
}

auto CommanderModeCoordinator::rally_where_the_commander_stands(
    const CommanderRallyContext& context) const -> CommanderRallyEffects {
  CommanderRallyEffects effects;
  auto* commander = active_commander(context);
  if (context.world == nullptr || commander == nullptr) {
    return effects;
  }
  auto const id = commander->get_id();
  auto* unit = context.world->try_get<Engine::Core::UnitComponent>(id);
  auto* commander_data = context.world->try_get<Engine::Core::CommanderComponent>(id);
  auto const* transform = context.world->try_get<Engine::Core::TransformComponent>(id);
  if (unit == nullptr || commander_data == nullptr || transform == nullptr ||
      commander_data->flag_rally_in_progress ||
      (commander_data->fpv_controlled &&
       !Game::Commander::stands_on_the_ground(*context.world, id)) ||
      unit->owner_id != context.local_owner_id || unit->health <= 0) {
    return effects;
  }

  if (context.commander_mode_active) {
    effects.reset_commander_input = true;
  }
  Game::Command::submit(
      *context.world,
      Game::Command::Source::LocalPlayer,
      context.local_owner_id,
      Game::Command::UseCommanderAbility{
          .commander = commander->get_id(),
          .ability = Game::Command::CommanderAbility::FlagRally,
          .target = QVector3D(transform->position.x, 0.0F, transform->position.z)});
  effects.clear_rally_preview = true;
  return effects;
}

auto CommanderModeCoordinator::cancel_commander_flag_rally(CursorMode cursor_mode) const
    -> CommanderRallyEffects {
  CommanderRallyEffects effects;
  effects.clear_rally_preview = true;
  if (cursor_mode == CursorMode::PlaceCommanderRally) {
    effects.cursor_mode = CursorMode::Normal;
  }
  return effects;
}

auto CommanderModeCoordinator::begin_barracks_rally_placement(
    const BarracksRallyContext& context) const -> BarracksRallyEffects {
  BarracksRallyEffects effects;
  if (!has_selected_local_barracks(context.world, context.local_owner_id)) {
    return effects;
  }

  effects.clear_rally_preview = true;
  effects.cursor_mode = CursorMode::PlaceBarracksRally;
  effects.rally_preview = seed_barracks_rally_preview_from_selection(context);
  return effects;
}

auto CommanderModeCoordinator::confirm_barracks_rally_placement(
    const BarracksRallyContext& context) const -> BarracksRallyEffects {
  BarracksRallyEffects effects;
  if (context.cursor_mode != CursorMode::PlaceBarracksRally) {
    return effects;
  }

  if (!has_selected_local_barracks(context.world, context.local_owner_id) ||
      context.production_manager == nullptr || context.viewport == nullptr) {
    effects.clear_rally_preview = true;
    effects.cursor_mode = CursorMode::Normal;
    return effects;
  }

  if (!context.production_manager->set_rally_at_screen(context.screen_x,
                                                       context.screen_y,
                                                       context.local_owner_id,
                                                       *context.viewport)) {
    return effects;
  }

  effects.clear_rally_preview = true;
  effects.cursor_mode = CursorMode::Normal;
  return effects;
}

auto CommanderModeCoordinator::cancel_barracks_rally_placement(
    CursorMode cursor_mode) const -> BarracksRallyEffects {
  BarracksRallyEffects effects;
  effects.clear_rally_preview = true;
  if (cursor_mode == CursorMode::PlaceBarracksRally) {
    effects.cursor_mode = CursorMode::Normal;
  }
  return effects;
}

auto CommanderModeCoordinator::seed_barracks_rally_preview_from_selection(
    const BarracksRallyContext& context) const -> std::optional<QVector3D> {
  return seed_barracks_rally_preview_impl(context.world, context.local_owner_id);
}

auto CommanderModeCoordinator::update_commander_control_mode(
    const CommanderUpdateContext& context) const -> CommanderUpdateEffects {
  CommanderUpdateEffects effects;
  if (context.world == nullptr || context.commander_camera == nullptr ||
      context.commander_control == nullptr) {
    effects.should_exit_commander_mode = true;
    return effects;
  }

  if (!context.commander_control->update_simulation(*context.world,
                                                    context.controlled_commander_id,
                                                    context.local_owner_id,
                                                    context.dt)) {
    effects.should_exit_commander_mode = true;
    return effects;
  }

  return effects;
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
  auto* unit = commander != nullptr
                   ? commander->get_component<Engine::Core::UnitComponent>()
                   : nullptr;
  auto* commander_data =
      commander != nullptr
          ? commander->get_component<Engine::Core::CommanderComponent>()
          : nullptr;
  if (commander == nullptr || unit == nullptr || commander_data == nullptr ||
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

auto CommanderModeCoordinator::active_commander(const CommanderRallyContext& context)
    -> Engine::Core::Entity* {
  return context.commander_mode_active ? context.controlled_commander
                                       : context.local_commander;
}

auto CommanderModeCoordinator::has_selected_local_barracks(Engine::Core::World* world,
                                                           int local_owner_id) -> bool {
  if (world == nullptr) {
    return false;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return false;
  }

  for (auto const entity_id : selection_system->get_selected_units()) {
    auto* entity = world->get_entity(entity_id);
    if (entity == nullptr) {
      continue;
    }

    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if ((unit != nullptr) && unit->owner_id == local_owner_id &&
        unit->spawn_type == Game::Units::SpawnType::Barracks) {
      return true;
    }
  }

  return false;
}

} // namespace App::Core
