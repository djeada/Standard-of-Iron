#include "app/viewmodels/orders_view_model.h"

#include <QVector3D>

#include <algorithm>
#include <optional>
#include <vector>

#include "app/core/client_context.h"
#include "app/economy/production_manager.h"
#include "app/input/cursor_manager.h"
#include "app/input/input_command_handler.h"
#include "app/orders/command_controller.h"
#include "app/orders/context_intent.h"
#include "app/orders/movement_utils.h"
#include "app/orders/rts_action_model.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/viewmodels/placement_view_model.h"
#include "game/core/component_commander.h"
#include "game/core/component_structures.h"
#include "game/core/presentation_coverage.h"
#include "game/core/world.h"
#include "game/render_bridge/picking_service.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/wall_walk_orders.h"
#include "scene/camera.h"

namespace App::ViewModels {

namespace {

constexpr int k_cursor_ground_snap_cells = 8;
} // namespace

namespace {

constexpr double k_drag_threshold_squared = 36.0;

} // namespace

OrdersViewModel::OrdersViewModel(const App::Core::ClientContext& context,
                                 App::Core::ClientHost& host,
                                 PlacementViewModel& placement,
                                 CommanderViewModel& commander,
                                 QObject* parent)
    : QObject(parent)
    , m_context(context)
    , m_host(host)
    , m_placement(placement)
    , m_commander(commander) {
  m_context_actions_subscription =
      Engine::Core::ScopedEventSubscription<Engine::Core::ContextActionsChangedEvent>(
          [this](const Engine::Core::ContextActionsChangedEvent&) {
            m_action_states_stale.store(true);
            if (m_context_actions_pending.exchange(true)) {
              return;
            }
            QMetaObject::invokeMethod(
                this,
                [this] {
                  m_context_actions_pending.store(false);
                  emit context_actions_changed();
                },
                Qt::QueuedConnection);
          });
}

void OrdersViewModel::on_click_select(qreal sx, qreal sy, bool additive) {
  if (m_context.window == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->on_click_select(
        sx, sy, additive, m_context.local_owner_id, *m_context.viewport);
  }
}

void OrdersViewModel::on_area_selected(
    qreal x1, qreal y1, qreal x2, qreal y2, bool additive) {
  if (m_context.window == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->on_area_selected(
        x1, y1, x2, y2, additive, m_context.local_owner_id, *m_context.viewport);
  }
}

void OrdersViewModel::select_all_troops() {
  Engine::Core::note_coverage(Engine::Core::CoverageEvent::SelectionChange);
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->select_all_troops(m_context.local_owner_id);
  }
}

auto OrdersViewModel::select_idle_builders() -> int {
  Engine::Core::note_coverage(Engine::Core::CoverageEvent::SelectionChange);
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input == nullptr) {
    return 0;
  }
  return m_context.input->select_idle_builders(m_context.local_owner_id);
}

void OrdersViewModel::select_all_of_type(const QString& unit_type) {
  Engine::Core::note_coverage(Engine::Core::CoverageEvent::SelectionChange);
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->select_all_units_of_type(unit_type, m_context.local_owner_id);
  }
}

void OrdersViewModel::select_unit_by_id(qulonglong unit_id) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->select_unit_by_id(static_cast<Engine::Core::EntityID>(unit_id),
                                       m_context.local_owner_id);
    Engine::Core::note_coverage(Engine::Core::CoverageEvent::SelectionChange);
  }
}

void OrdersViewModel::select_by_type(const QString& unit_type) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->select_selected_units_by_type(unit_type, m_context.local_owner_id);
  }
}

auto OrdersViewModel::assign_control_group(int group) -> int {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input == nullptr) {
    return 0;
  }
  return m_context.input->assign_control_group(group, m_context.local_owner_id);
}

auto OrdersViewModel::recall_control_group(int group, bool additive) -> bool {
  Engine::Core::note_coverage(Engine::Core::CoverageEvent::SelectionChange);
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input == nullptr) {
    return false;
  }
  return m_context.input->recall_control_group(
      group, additive, m_context.local_owner_id);
}

namespace {

struct OwnedPlace {
  Engine::Core::EntityID id{0};
  QVector3D position;
};

auto ground_position(Engine::Core::World& world,
                     Engine::Core::EntityID id) -> std::optional<QVector3D> {
  const auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
  if (transform == nullptr) {
    return std::nullopt;
  }
  return QVector3D(transform->position.x, 0.0F, transform->position.z);
}

auto owned_buildings_of_type(Engine::Core::World& world,
                             int owner_id,
                             const QString& building_type) -> std::vector<OwnedPlace> {
  Game::Units::SpawnType wanted{};
  if (!Game::Units::try_parse_spawn_type(building_type, wanted) ||
      !Game::Units::is_building_spawn(wanted)) {
    return {};
  }
  std::vector<OwnedPlace> found;
  for (auto* entity : world.get_units_owned_by(owner_id)) {
    const auto id = entity->get_id();
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    const auto position = ground_position(world, id);
    if (unit != nullptr && unit->spawn_type == wanted && unit->health > 0 &&
        position.has_value() && !Game::Systems::is_gold_vein_anchor(world, id)) {
      found.push_back({.id = id, .position = *position});
    }
  }
  std::sort(found.begin(), found.end(), [](const auto& lhs, const auto& rhs) {
    return lhs.id < rhs.id;
  });
  return found;
}

// Buildings whose panel queues troops or trades: everything with a production
// queue (barracks, temples, homes, stables...) plus the market and the
// mercenary camp.
auto owned_production_buildings(Engine::Core::World& world,
                                int owner_id) -> std::vector<OwnedPlace> {
  std::vector<OwnedPlace> found;
  for (auto* entity : world.get_units_owned_by(owner_id)) {
    const auto id = entity->get_id();
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (unit == nullptr || unit->health <= 0 ||
        !Game::Units::is_building_spawn(unit->spawn_type) ||
        Game::Systems::is_gold_vein_anchor(world, id)) {
      continue;
    }
    const bool trades = unit->spawn_type == Game::Units::SpawnType::Marketplace ||
                        unit->spawn_type == Game::Units::SpawnType::MercenaryCamp;
    if (!trades && !world.has<Engine::Core::ProductionComponent>(id)) {
      continue;
    }
    const auto position = ground_position(world, id);
    if (position.has_value()) {
      found.push_back({.id = id, .position = *position});
    }
  }
  std::sort(found.begin(), found.end(), [](const auto& lhs, const auto& rhs) {
    return lhs.id < rhs.id;
  });
  return found;
}

void look_at_ground(Render::GL::Camera& camera, const QVector3D& target) {
  const QVector3D offset = camera.get_position() - camera.get_target();
  camera.look_at(target + offset, target, camera.get_up_vector());
}

} // namespace

auto OrdersViewModel::owned_building_count(const QString& building_type) const -> int {
  if (m_context.world == nullptr) {
    return 0;
  }
  const auto frame_lock = m_host.try_lock_frame();
  if (!frame_lock.owns_lock()) {
    return -1;
  }
  return static_cast<int>(
      owned_buildings_of_type(*m_context.world, m_context.local_owner_id, building_type)
          .size());
}

auto OrdersViewModel::focus_owned_building(const QString& building_type) -> bool {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.world == nullptr || m_context.input == nullptr) {
    return false;
  }
  const auto buildings = owned_buildings_of_type(
      *m_context.world, m_context.local_owner_id, building_type);
  if (buildings.empty()) {
    return false;
  }
  auto next = buildings.front();
  for (const auto& candidate : buildings) {
    if (candidate.id > m_last_focused_building) {
      next = candidate;
      break;
    }
  }
  m_last_focused_building = next.id;
  m_context.input->select_unit_by_id(next.id, m_context.local_owner_id);
  if (auto* camera = m_context.active_camera) {
    look_at_ground(*camera, next.position);
  }
  return true;
}

auto OrdersViewModel::cycle_production_building(const QString& building_type) -> int {
  Engine::Core::note_coverage(Engine::Core::CoverageEvent::SelectionChange);
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.world == nullptr || m_context.input == nullptr) {
    return 0;
  }
  std::vector<OwnedPlace> buildings;
  if (!building_type.isEmpty()) {
    buildings = owned_buildings_of_type(
        *m_context.world, m_context.local_owner_id, building_type);
  } else {
    buildings = owned_production_buildings(*m_context.world, m_context.local_owner_id);
  }
  if (buildings.empty()) {
    return 0;
  }
  auto next = buildings.front();
  for (const auto& candidate : buildings) {
    if (candidate.id > m_last_focused_building) {
      next = candidate;
      break;
    }
  }
  m_last_focused_building = next.id;
  m_context.input->select_unit_by_id(next.id, m_context.local_owner_id);
  return static_cast<int>(buildings.size());
}

auto OrdersViewModel::look_at_army(int owner_id) -> bool {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  auto* camera = m_context.active_camera;
  if (m_context.world == nullptr || camera == nullptr) {
    return false;
  }
  auto& world = *m_context.world;
  std::optional<QVector3D> commander;
  std::optional<QVector3D> barracks;
  std::optional<QVector3D> troop;
  for (auto* entity : world.get_units_owned_by(owner_id)) {
    const auto id = entity->get_id();
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    const auto position = ground_position(world, id);
    if (unit == nullptr || unit->health <= 0 || !position.has_value()) {
      continue;
    }
    if (!commander.has_value() && world.has<Engine::Core::CommanderComponent>(id)) {
      commander = position;
    } else if (!barracks.has_value() &&
               unit->spawn_type == Game::Units::SpawnType::Barracks &&
               !Game::Systems::is_gold_vein_anchor(world, id)) {
      barracks = position;
    } else if (!troop.has_value() && Game::Units::is_troop_spawn(unit->spawn_type)) {
      troop = position;
    }
  }
  const auto focus =
      commander.has_value() ? commander : (barracks.has_value() ? barracks : troop);
  if (!focus.has_value()) {
    return false;
  }
  look_at_ground(*camera, *focus);
  return true;
}

void OrdersViewModel::set_hover_at_screen(qreal sx, qreal sy) {
  if (m_context.window == nullptr) {
    return;
  }
  const bool clearing = sx < 0.0 || sy < 0.0;
  const auto now = std::chrono::steady_clock::now();
  if (!clearing && m_last_hover.valid && m_last_hover.sx == sx &&
      m_last_hover.sy == sy && now - m_last_hover.at < k_stationary_hover_refresh) {
    ++m_hover_stats.throttled;
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = clearing ? m_host.lock_frame() : m_host.try_lock_frame();
  if (!frame_lock.owns_lock()) {
    ++m_hover_stats.lock_busy;
    return;
  }
  ++m_hover_stats.evaluated;
  m_last_hover = HoverEvaluation{.sx = sx, .sy = sy, .at = now, .valid = !clearing};
  if (m_context.input != nullptr) {
    m_context.input->set_hover_at_screen(sx, sy, *m_context.viewport);
  }

  m_commander.update_rally_preview_at(sx, sy);
  refresh_context_intent(sx, sy);
}

void OrdersViewModel::clear_context_intent() {
  const auto empty = App::Core::to_variant_map(App::Core::ContextIntentResolution{});
  if (m_context_intent == empty) {
    return;
  }
  m_context_intent = empty;
  emit context_intent_changed();
}

void OrdersViewModel::refresh_context_intent(qreal sx, qreal sy) {
  auto* world = m_context.world;
  auto* camera = m_context.active_camera;
  const auto* viewport = m_context.viewport;
  if (world == nullptr || camera == nullptr || viewport == nullptr ||
      m_commander.active()) {
    clear_context_intent();
    return;
  }

  if (sx < 0.0 || sy < 0.0) {
    clear_context_intent();
    return;
  }

  const QPointF mapped = viewport->map_input(sx, sy);

  App::Core::ContextIntentRequest request;
  request.world = world;
  request.local_owner_id = m_context.local_owner_id;
  request.cursor_mode =
      m_context.cursor != nullptr ? m_context.cursor->mode() : CursorMode::Normal;
  request.spectator_mode =
      m_context.level != nullptr && m_context.level->is_spectator_mode;
  request.placing_construction = m_placement.is_placing_construction();
  request.placing_formation = m_placement.is_placing_formation();

  std::vector<Engine::Core::EntityID> selection;
  if (auto* selection_system = &Game::Session::session_for(*world).selection()) {
    selection = selection_system->get_selected_units();
  }
  request.selection = &selection;

  const auto enemy_id = App::Utils::pick_enemy_unit_at_screen(world,
                                                              camera,
                                                              mapped.x(),
                                                              mapped.y(),
                                                              viewport->width,
                                                              viewport->height,
                                                              m_context.local_owner_id);
  if (enemy_id != 0U) {
    request.hovered_entity_id = enemy_id;
    request.hovered_is_enemy_unit = true;
  } else {
    request.hovered_entity_id =
        Game::Systems::PickingService::pick_unit_first(static_cast<float>(mapped.x()),
                                                       static_cast<float>(mapped.y()),
                                                       *world,
                                                       *camera,
                                                       viewport->width,
                                                       viewport->height,
                                                       0);
  }

  if (m_context.input != nullptr) {
    QString product_type;
    Engine::Core::EntityID interaction_target = 0;
    request.interaction_available = m_context.input->resolve_context_interaction(
        mapped.x(), mapped.y(), *viewport, product_type, interaction_target);
    request.interaction_product_type = product_type;
    if (request.interaction_available && interaction_target != 0) {
      request.hovered_entity_id = interaction_target;
    }
  }

  QVector3D ground;
  if (m_context.picking != nullptr &&
      m_context.picking->screen_to_ground(
          mapped, *camera, viewport->width, viewport->height, ground)) {
    request.has_ground = true;
    request.ground = ground;

    QVector3D const settled = Game::Systems::NavGrid::snap_to_walkable_ground(
        ground, k_cursor_ground_snap_cells);
    auto const wall = App::Utils::wall_walk_hover(
        *world, selection, m_context.local_owner_id, ground);
    request.wall_refusal = wall.refusal;
    request.wall_hint = wall.hint;
    request.forest_hint = App::Utils::forest_entry_hint(*world, selection, ground);
    request.ground_is_walkable =
        Game::Systems::NavGrid::is_world_position_walkable(settled) ||
        !wall.hint.isEmpty();
  }

  const auto resolution = App::Core::resolve_context_intent(request);
  auto map = App::Core::to_variant_map(resolution);
  if (map == m_context_intent) {
    return;
  }
  m_context_intent = std::move(map);
  emit context_intent_changed();
}

void OrdersViewModel::on_map_clicked(qreal sx, qreal sy) {
  if (m_context.window == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->on_map_clicked(
        sx, sy, m_context.local_owner_id, *m_context.viewport);
  }
}

void OrdersViewModel::on_right_click(qreal sx, qreal sy) {
  if (m_context.window == nullptr) {
    return;
  }
  Engine::Core::note_coverage(Engine::Core::CoverageEvent::FormationMove);
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->on_right_click(
        sx, sy, m_context.local_owner_id, *m_context.viewport);
  }
}

void OrdersViewModel::on_right_double_click(qreal sx, qreal sy) {
  if (m_context.window == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();

  if (m_right_mouse.placement_was_active_on_press) {
    m_right_mouse.double_click_handled = true;
    return;
  }

  auto* input = m_context.input;
  const bool started_formation_placement = m_right_mouse.started_formation_placement &&
                                           input != nullptr &&
                                           input->is_placing_formation();
  if (started_formation_placement) {
    input->on_formation_cancel();
  } else if (m_right_mouse.suppress_release_click ||
             m_placement.is_placing_construction()) {
    m_right_mouse.double_click_handled = true;
    return;
  }

  if (input != nullptr) {
    input->on_right_double_click(sx, sy, m_context.local_owner_id, *m_context.viewport);
  }
  m_right_mouse.double_click_handled = true;
}

auto OrdersViewModel::on_right_press(qreal sx, qreal sy) -> bool {
  if (m_context.window == nullptr) {
    return false;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_right_mouse.reset();
  m_right_mouse.active = true;
  m_right_mouse.press_position = QPointF(sx, sy);
  m_right_mouse.placement_was_active_on_press =
      m_placement.is_placing_formation() || m_placement.is_placing_construction();

  if (m_placement.is_placing_formation()) {
    m_placement.on_formation_cancel();
    m_right_mouse.suppress_release_click = true;
    return true;
  }
  if (m_placement.is_placing_construction()) {
    m_placement.on_construction_cancel();
    m_right_mouse.suppress_release_click = true;
    return true;
  }

  auto* input = m_context.input;
  if (input == nullptr) {
    return false;
  }
  m_right_mouse.suppress_release_click =
      input->on_right_press(sx, sy, m_context.local_owner_id, *m_context.viewport);
  m_right_mouse.started_formation_placement =
      !m_right_mouse.placement_was_active_on_press &&
      m_right_mouse.suppress_release_click && input->is_placing_formation();
  return m_right_mouse.suppress_release_click;
}

void OrdersViewModel::on_right_move(qreal sx, qreal sy) {
  if (m_context.window == nullptr || !m_right_mouse.active) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();

  const QPointF delta = QPointF(sx, sy) - m_right_mouse.press_position;
  if ((delta.x() * delta.x() + delta.y() * delta.y()) > k_drag_threshold_squared) {
    m_right_mouse.dragged = true;
  }

  auto* input = m_context.input;
  if (m_right_mouse.dragged && input != nullptr && input->is_placing_formation()) {
    input->on_right_drag_orient(sx, sy, *m_context.viewport);
  }
}

void OrdersViewModel::on_right_release(qreal sx, qreal sy) {
  if (m_context.window == nullptr) {
    m_right_mouse.reset();
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();

  if (m_right_mouse.double_click_handled) {
    m_right_mouse.reset();
    return;
  }

  auto* input = m_context.input;
  if (input != nullptr && input->is_placing_formation()) {
    input->on_formation_confirm();
    m_right_mouse.reset();
    return;
  }

  if (!m_right_mouse.suppress_release_click && input != nullptr) {
    input->on_right_click(sx, sy, m_context.local_owner_id, *m_context.viewport);
  }
  m_right_mouse.reset();
}

void OrdersViewModel::on_right_drag_orient(qreal sx, qreal sy) {
  on_right_move(sx, sy);
}

void OrdersViewModel::attack_at(qreal sx, qreal sy) {
  if (m_context.window == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.input != nullptr) {
    m_context.input->on_attack_click(
        sx, sy, m_context.local_owner_id, *m_context.viewport);
  }
}

void OrdersViewModel::guard_at(qreal sx, qreal sy) {
  if (m_context.input == nullptr || m_context.active_camera == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_guard_click(sx, sy, *m_context.viewport);
}

void OrdersViewModel::patrol_at(qreal sx, qreal sy) {
  if (m_context.input == nullptr || m_context.active_camera == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_patrol_click(sx, sy, *m_context.viewport);
}

void OrdersViewModel::deliver_civilians_at(qreal sx, qreal sy) {
  if (m_context.input == nullptr || m_context.active_camera == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_civilian_delivery_click(
      sx, sy, m_context.local_owner_id, *m_context.viewport);
}

void OrdersViewModel::stop() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_placement.is_placing_construction()) {
    m_placement.on_construction_cancel();
  }
  m_context.input->on_stop_command();
}

void OrdersViewModel::hold() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_hold_command();
}

void OrdersViewModel::gate() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_gate_command();
}

void OrdersViewModel::roll_stones() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_roll_stones_command();
}

void OrdersViewModel::cross_raft() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_cross_raft_command();
}

void OrdersViewModel::guard() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_guard_command();
}

void OrdersViewModel::run() {
  if (m_context.input == nullptr) {
    return;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  m_context.input->on_run_command();
}

void OrdersViewModel::heal() {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.cursor != nullptr && action_enabled(QStringLiteral("heal"))) {
    m_host.set_cursor_mode(CursorMode::Heal);
  }
}

void OrdersViewModel::build() {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.cursor != nullptr && action_enabled(QStringLiteral("build"))) {
    Engine::Core::note_coverage(Engine::Core::CoverageEvent::BuildPanel);
    m_host.set_cursor_mode(CursorMode::Build);
  }
}

namespace {

auto action_context(const App::Core::ClientContext& context)
    -> App::Core::ActionContext {
  App::Core::ActionContext out;
  out.world = context.world;
  out.cursor_mode =
      context.cursor != nullptr ? context.cursor->mode() : CursorMode::Normal;
  out.placing_construction =
      context.production != nullptr && context.production->is_placing_construction();
  out.pending_builder_construction_type =
      context.production != nullptr
          ? context.production->pending_builder_construction_type()
          : QString{};
  out.placing_formation = context.commands != nullptr &&
                          context.commands->formation().is_placing_formation();
  out.has_patrol_first_waypoint =
      context.commands != nullptr && context.commands->has_patrol_first_waypoint();
  return out;
}

} // namespace

auto OrdersViewModel::action_states() const -> QVariantMap {
  auto frame_lock = m_host.try_lock_frame();
  if (!frame_lock.owns_lock()) {
    if (m_has_action_states && !m_action_states_stale.load()) {
      return m_last_action_states;
    }
    frame_lock = m_host.lock_frame();
  }
  m_action_states_stale.store(false);
  m_last_action_states = App::Core::get_action_states(action_context(m_context));
  m_has_action_states = true;
  return m_last_action_states;
}

void OrdersViewModel::publish_frame() {
  App::Core::OrdersReadout readout{
      .command_mode = App::Core::get_current_action_mode(action_context(m_context))};
  if (m_context.selection != nullptr) {
    for (std::size_t group = 0; group < readout.control_group_sizes.size(); ++group) {
      readout.control_group_sizes[group] = m_context.selection->control_group_size(
          static_cast<int>(group), m_context.local_owner_id);
    }
  }
  m_readout.publish(std::move(readout));
}

auto OrdersViewModel::control_group_sizes() const -> QVariantList {
  QVariantList sizes;
  const auto readout = m_readout.read();
  for (int group = 0; group < 10; ++group) {
    sizes.append(readout ? readout->control_group_sizes[static_cast<std::size_t>(group)]
                         : 0);
  }
  return sizes;
}

auto OrdersViewModel::command_mode() const -> QString {
  const auto readout = m_readout.read();
  return readout ? readout->command_mode : QStringLiteral("normal");
}

auto OrdersViewModel::toggle_state(const QString& mode) const -> QString {
  const auto frame_lock = m_host.lock_frame();
  return App::Core::get_toggle_state(m_context.world, mode);
}

auto OrdersViewModel::mode_availability() const -> QVariantMap {
  const auto frame_lock = m_host.lock_frame();
  return App::Core::get_mode_availability(m_context.world);
}

auto OrdersViewModel::has_commandable_selection() const -> bool {
  const auto frame_lock = m_host.lock_frame();
  return App::Core::has_commandable_selection(m_context.world);
}

auto OrdersViewModel::action_enabled(const QString& action_id) const -> bool {
  return action_states()
      .value(action_id)
      .toMap()
      .value(QStringLiteral("enabled"))
      .toBool();
}

} // namespace App::ViewModels
