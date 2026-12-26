#include "app/commander/rally_placement.h"

#include "app/core/client_context.h"
#include "app/economy/production_manager.h"
#include "app/input/cursor_manager.h"
#include "app/input/viewport_state.h"
#include "game/command/command_queue.h"
#include "game/commander/commander_handoff.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/navigation/nav_grid.h"

namespace App::Core {
namespace {

using Engine::Core::CommanderComponent;
using Engine::Core::Entity;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;

auto eligible_commander(const Entity& commander,
                        int owner) -> const CommanderComponent* {
  const auto* unit = commander.get_component<UnitComponent>();
  if (unit == nullptr || unit->owner_id != owner || unit->health <= 0) {
    return nullptr;
  }
  const auto* data = commander.get_component<CommanderComponent>();
  return data != nullptr && !data->flag_rally_in_progress ? data : nullptr;
}

void submit_rally(Engine::Core::World& world,
                  const Entity& commander,
                  int owner,
                  const QVector3D& target) {
  Game::Command::submit(world,
                        Game::Command::Source::LocalPlayer,
                        owner,
                        Game::Command::UseCommanderAbility{
                            .commander = commander.get_id(),
                            .ability = Game::Command::CommanderAbility::FlagRally,
                            .target = target});
}

struct BarracksSelection {
  bool found = false;
  std::optional<QVector3D> preview;
};

// A selected barracks can receive orders even if it has no preview position.
// Prefer its existing rally, falling back to the building's own position.
auto selected_barracks(const ClientContext& context,
                       bool need_preview) -> BarracksSelection {
  BarracksSelection result;
  if (context.world == nullptr) {
    return result;
  }
  auto& session = Game::Session::session_for(*context.world);
  const auto point = [&](float x, float z) {
    return QVector3D(x, session.terrain().resolve_surface_world_y(x, z), z);
  };
  for (const auto id : session.selection().get_selected_units()) {
    const auto* unit = context.world->try_get<UnitComponent>(id);
    if (unit == nullptr || unit->owner_id != context.local_owner_id ||
        unit->spawn_type != Game::Units::SpawnType::Barracks) {
      continue;
    }
    result.found = true;
    if (!need_preview) {
      break;
    }
    const auto* production =
        context.world->try_get<Engine::Core::ProductionComponent>(id);
    if (production != nullptr && production->rally_set) {
      result.preview = point(production->rally_x, production->rally_z);
      break;
    }
    if (const auto* transform = context.world->try_get<TransformComponent>(id)) {
      result.preview = point(transform->position.x, transform->position.z);
      break;
    }
  }
  return result;
}

auto flag_hit(const ClientContext& context,
              QPointF screen) -> std::optional<QVector3D> {
  const auto* viewport = context.viewport;
  QVector3D hit;
  if (context.picking == nullptr || context.active_camera == nullptr ||
      viewport == nullptr ||
      !context.picking->screen_to_ground(
          screen, *context.active_camera, viewport->width, viewport->height, hit)) {
    return std::nullopt;
  }
  return hit;
}

} // namespace

auto RallyPlacement::mode() const -> CursorMode {
  return m_context.cursor ? m_context.cursor->mode() : CursorMode::Normal;
}

auto RallyPlacement::placing_flag() const -> bool {
  return mode() == CursorMode::PlaceCommanderRally;
}

void RallyPlacement::cancel(CursorMode expected) {
  clear();
  if (mode() == expected) {
    m_host.set_cursor_mode(CursorMode::Normal);
  }
}

void RallyPlacement::cancel_flag() {
  cancel(CursorMode::PlaceCommanderRally);
}

void RallyPlacement::cancel_barracks() {
  cancel(CursorMode::PlaceBarracksRally);
}

auto RallyPlacement::can_start(const Entity& commander) -> bool {
  const auto* data = commander.get_component<CommanderComponent>();
  return data != nullptr && !data->flag_rally_in_progress;
}

void RallyPlacement::begin_flag() {
  clear();
  m_host.set_cursor_mode(CursorMode::PlaceCommanderRally);
  const auto* viewport = m_context.viewport;
  if (viewport != nullptr && viewport->width > 0 && viewport->height > 0) {
    preview_flag({viewport->width * 0.5, viewport->height * 0.5});
  }
}

auto RallyPlacement::confirm_flag(Entity* commander, QPointF screen) -> FlagResult {
  if (!placing_flag()) {
    return FlagResult::NoChange;
  }
  if (m_context.world == nullptr || m_context.picking == nullptr ||
      m_context.active_camera == nullptr || m_context.viewport == nullptr) {
    m_host.set_cursor_mode(CursorMode::Normal);
    return FlagResult::NoChange;
  }
  const auto hit = flag_hit(m_context, screen);
  if (!hit) {
    return FlagResult::NoChange;
  }
  const int owner = m_context.local_owner_id;
  if (commander == nullptr || eligible_commander(*commander, owner) == nullptr) {
    return FlagResult::InvalidCommander;
  }
  submit_rally(*m_context.world, *commander, owner, *hit);
  return FlagResult::Submitted;
}

auto RallyPlacement::rally_at_feet(Engine::Core::World& world,
                                   Entity& commander,
                                   int owner) -> bool {
  const auto* data = eligible_commander(commander, owner);
  const auto* transform = commander.get_component<TransformComponent>();
  if (data == nullptr || transform == nullptr ||
      (data->fpv_controlled &&
       !Game::Commander::stands_on_the_ground(world, commander.get_id()))) {
    return false;
  }
  submit_rally(
      world, commander, owner, {transform->position.x, 0.0F, transform->position.z});
  return true;
}

void RallyPlacement::begin_barracks() {
  const auto selection = selected_barracks(m_context, true);
  if (!selection.found) {
    return;
  }
  clear();
  m_host.set_cursor_mode(CursorMode::PlaceBarracksRally);
  m_preview = selection.preview;
}

void RallyPlacement::confirm_barracks(QPointF screen) {
  if (mode() != CursorMode::PlaceBarracksRally) {
    return;
  }
  auto* production = m_context.production;
  if (selected_barracks(m_context, false).found && production != nullptr &&
      m_context.viewport != nullptr &&
      !production->set_rally_at_screen(
          screen.x(), screen.y(), m_context.local_owner_id, *m_context.viewport)) {
    return;
  }
  cancel_barracks();
}

void RallyPlacement::seed_from_selection() {
  if (const auto selection = selected_barracks(m_context, true); selection.preview) {
    m_preview = selection.preview;
  }
}

void RallyPlacement::preview_flag(QPointF screen) {
  if (const auto hit = flag_hit(m_context, screen)) {
    m_preview = Game::Systems::NavGrid::snap_to_walkable_ground(*hit);
  }
}

void RallyPlacement::update_preview(QPointF screen) {
  if (placing_flag()) {
    preview_flag(screen);
    return;
  }
  const auto* viewport = m_context.viewport;
  if (mode() != CursorMode::PlaceBarracksRally || viewport == nullptr ||
      m_context.picking == nullptr || m_context.active_camera == nullptr ||
      m_context.session == nullptr) {
    return;
  }
  QVector3D hit;
  if (m_context.picking->screen_to_surface(m_context.session->terrain(),
                                           screen,
                                           *m_context.active_camera,
                                           viewport->width,
                                           viewport->height,
                                           hit)) {
    m_preview = hit;
  }
}

} // namespace App::Core
