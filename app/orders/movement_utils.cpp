#include "app/orders/movement_utils.h"

#include <QCoreApplication>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "app/orders/order_submission.h"
#include "app/orders/rts_action_model.h"
#include "game/command/command.h"
#include "game/core/ambient_session.h"
#include "game/core/component_core.h"
#include "game/core/component_economy.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/formation/army_formation_service.h"
#include "game/map/ground_type.h"
#include "game/map/terrain_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/systems/combat_system/target_rules.h"
#include "game/systems/economy/civilian_delivery_system.h"
#include "game/systems/economy/construction_cost_catalog.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/wall_walk_orders.h"
#include "game/units/spawn_type.h"
#include "scene/camera.h"

namespace App::Utils {

auto snap_to_walkable_ground(const QVector3D& world_position) -> QVector3D {
  return Game::Systems::NavGrid::snap_to_walkable_ground(world_position);
}

auto ground_click_allowed(const QVector3D& clicked) -> bool {
  using Game::Systems::NavGrid;
  if (NavGrid::is_world_position_walkable(clicked)) {
    return true;
  }
  constexpr float max_nudge = 3.0F;
  const auto settled = snap_to_walkable_ground(clicked);
  return NavGrid::is_world_position_walkable(settled) &&
         (settled - clicked).length() <= max_nudge;
}

auto blocked_ground_reason(const QVector3D& at) -> App::Core::OrderRefusal {
  using Game::Systems::NavGrid;
  const auto* grid = NavGrid::get_pathfinder();
  auto reason = App::Core::unreachable_reason();
  if (grid == nullptr) {
    return reason;
  }
  const auto cell = grid->world_to_grid(at.x(), at.z());
  if (cell.x < 0 || cell.y < 0 || cell.x >= grid->grid_width() ||
      cell.y >= grid->grid_height()) {
    reason.text = QCoreApplication::translate(
        "OrderFeedback", "Outside the battlefield. Choose ground inside the map.");
  } else if (const auto* terrain = grid->terrain_service();
             terrain && !grid->is_terrain_walkable(cell.x, cell.y) &&
             Game::Map::is_water_terrain(terrain->get_terrain_type(cell.x, cell.y))) {
    reason.text = QCoreApplication::translate("OrderFeedback",
                                              "Deep water. Cross at a ford or bridge.");
  } else if (!grid->is_walkable(cell.x, cell.y)) {
    reason.text = QCoreApplication::translate(
        "OrderFeedback", "Blocked ground. Choose a clear spot nearby.");
  } else {
    reason.text = QCoreApplication::translate(
        "OrderFeedback",
        "No room for this group here. Try open ground or fewer troops.");
  }
  return reason;
}

auto issue_civilian_delivery_command(
    Engine::Core::World* world,
    const std::vector<Engine::Core::EntityID>& selected,
    Game::Systems::PickingService* picking_service,
    Render::GL::Camera* camera,
    qreal sx,
    qreal sy,
    int viewport_width,
    int viewport_height,
    int local_owner_id) -> App::Core::OrderOutcome {
  using App::Core::OrderKind;
  if ((world == nullptr) || selected.empty() || (picking_service == nullptr) ||
      (camera == nullptr) || (viewport_width <= 0) || (viewport_height <= 0)) {
    return App::Core::rejected_order(OrderKind::Deliver,
                                     App::Core::no_selection_reason());
  }

  Engine::Core::EntityID const target_id = picking_service->pick_unit_first(
      float(sx), float(sy), *world, *camera, viewport_width, viewport_height, 0);
  auto* target_entity = target_id != 0U ? world->get_entity(target_id) : nullptr;
  auto* target_unit = target_entity != nullptr
                          ? target_entity->get_component<Engine::Core::UnitComponent>()
                          : nullptr;
  auto* target_production =
      target_entity != nullptr
          ? target_entity->get_component<Engine::Core::ProductionComponent>()
          : nullptr;
  if ((target_unit == nullptr) || (target_production == nullptr) ||
      (target_unit->health <= 0) || (target_unit->owner_id != local_owner_id) ||
      !Game::Units::is_recruitment_building(target_unit->spawn_type)) {
    return App::Core::rejected_order_on(
        OrderKind::Deliver,
        App::Core::no_target_under_cursor_reason(OrderKind::Deliver),
        target_unit != nullptr ? target_id : 0);
  }

  int const free_population = std::max(
      0, target_production->manpower_limit() - target_production->manpower_available);
  if (free_population / Game::Systems::k_civilian_delivery_reserve_grant <= 0) {
    return App::Core::rejected_order_on(
        OrderKind::Deliver, App::Core::barracks_full_reason(), target_id);
  }

  std::vector<Engine::Core::EntityID> civilians;
  for (const auto selected_id : selected) {
    auto* entity = world->get_entity(selected_id);
    auto* unit = entity != nullptr
                     ? entity->get_component<Engine::Core::UnitComponent>()
                     : nullptr;
    if ((unit != nullptr) && (unit->owner_id == local_owner_id) &&
        (unit->spawn_type == Game::Units::SpawnType::Civilian)) {
      civilians.push_back(selected_id);
    }
  }
  if (civilians.empty()) {
    return App::Core::rejected_order_on(
        OrderKind::Deliver,
        App::Core::no_eligible_units_reason(OrderKind::Deliver),
        target_id);
  }

  App::Core::OrderRequest request;
  request.kind = OrderKind::Deliver;
  request.payload = Game::Command::DeliverCivilians{.units = std::move(civilians),
                                                    .barracks = target_id};
  request.target = target_id;
  return App::Core::submit_player_order(*world, local_owner_id, std::move(request));
}

auto issue_builder_repair_command(Engine::Core::World* world,
                                  const std::vector<Engine::Core::EntityID>& selected,
                                  Game::Systems::PickingService* picking_service,
                                  Render::GL::Camera* camera,
                                  qreal sx,
                                  qreal sy,
                                  int viewport_width,
                                  int viewport_height,
                                  int local_owner_id) -> App::Core::OrderOutcome {
  using App::Core::OrderKind;
  if ((world == nullptr) || selected.empty() || (picking_service == nullptr) ||
      (camera == nullptr) || (viewport_width <= 0) || (viewport_height <= 0)) {
    return App::Core::rejected_order(OrderKind::Repair,
                                     App::Core::no_selection_reason());
  }

  Engine::Core::EntityID const target_id = picking_service->pick_unit_first(
      float(sx), float(sy), *world, *camera, viewport_width, viewport_height, 0);
  auto* target_entity = target_id != 0U ? world->get_entity(target_id) : nullptr;
  auto* target_unit = target_entity != nullptr
                          ? target_entity->get_component<Engine::Core::UnitComponent>()
                          : nullptr;
  if (target_unit == nullptr ||
      !Game::Units::is_mended_by_builders(target_unit->spawn_type)) {
    return App::Core::rejected_order(
        OrderKind::Repair, App::Core::no_target_under_cursor_reason(OrderKind::Repair));
  }
  if ((target_unit->owner_id != local_owner_id) || target_unit->health <= 0) {
    return App::Core::rejected_order_on(
        OrderKind::Repair,
        App::Core::no_target_under_cursor_reason(OrderKind::Repair),
        target_id);
  }
  if (target_unit->health >= target_unit->max_health) {
    return App::Core::rejected_order_on(
        OrderKind::Repair, App::Core::no_repairs_needed_reason(), target_id);
  }

  std::vector<Engine::Core::EntityID> builders;
  for (const auto selected_id : selected) {
    auto* entity = world->get_entity(selected_id);
    auto* unit = entity != nullptr
                     ? entity->get_component<Engine::Core::UnitComponent>()
                     : nullptr;
    if ((unit != nullptr) && (unit->owner_id == local_owner_id) &&
        (unit->spawn_type == Game::Units::SpawnType::Builder) &&
        entity->has_component<Engine::Core::BuilderProductionComponent>()) {
      builders.push_back(selected_id);
    }
  }
  if (builders.empty()) {
    return App::Core::rejected_order_on(
        OrderKind::Repair,
        App::Core::no_eligible_units_reason(OrderKind::Repair),
        target_id);
  }

  App::Core::OrderRequest request;
  request.kind = OrderKind::Repair;
  request.payload = Game::Command::RepairStructure{.units = std::move(builders),
                                                   .structure = target_id};
  request.target = target_id;
  return App::Core::submit_player_order(*world, local_owner_id, std::move(request));
}

auto issue_builder_dismantle_command(
    Engine::Core::World* world,
    const std::vector<Engine::Core::EntityID>& selected,
    Game::Systems::PickingService* picking_service,
    Render::GL::Camera* camera,
    qreal sx,
    qreal sy,
    int viewport_width,
    int viewport_height,
    int local_owner_id) -> App::Core::OrderOutcome {
  using App::Core::OrderKind;
  if ((world == nullptr) || selected.empty() || (picking_service == nullptr) ||
      (camera == nullptr) || (viewport_width <= 0) || (viewport_height <= 0)) {
    return App::Core::rejected_order(OrderKind::Build,
                                     App::Core::no_selection_reason());
  }

  Engine::Core::EntityID const target_id = picking_service->pick_unit_first(
      float(sx), float(sy), *world, *camera, viewport_width, viewport_height, 0);
  auto* target_entity = target_id != 0U ? world->get_entity(target_id) : nullptr;
  if (target_entity == nullptr ||
      !target_entity->has_component<Engine::Core::BuildingComponent>()) {
    return App::Core::rejected_order(
        OrderKind::Build, App::Core::no_target_under_cursor_reason(OrderKind::Build));
  }
  auto* target_unit = target_entity->get_component<Engine::Core::UnitComponent>();
  if ((target_unit == nullptr) || (target_unit->owner_id != local_owner_id) ||
      target_unit->health <= 0) {
    return App::Core::rejected_order_on(
        OrderKind::Build, App::Core::not_your_building_reason(), target_id);
  }
  if (!Game::Systems::dismantle_info(
           Game::Units::spawn_typeToString(target_unit->spawn_type))
           .allowed) {
    return App::Core::rejected_order_on(
        OrderKind::Build, App::Core::building_is_protected_reason(), target_id);
  }

  std::vector<Engine::Core::EntityID> builders;
  for (const auto selected_id : selected) {
    auto* entity = world->get_entity(selected_id);
    auto* unit = entity != nullptr
                     ? entity->get_component<Engine::Core::UnitComponent>()
                     : nullptr;
    if ((unit != nullptr) && (unit->owner_id == local_owner_id) &&
        (unit->spawn_type == Game::Units::SpawnType::Builder) &&
        entity->has_component<Engine::Core::BuilderProductionComponent>()) {
      builders.push_back(selected_id);
    }
  }
  if (builders.empty()) {
    return App::Core::rejected_order_on(
        OrderKind::Build,
        App::Core::no_eligible_units_reason(OrderKind::Build),
        target_id);
  }

  App::Core::OrderRequest request;
  request.kind = OrderKind::Build;
  request.payload = Game::Command::DismantleStructure{.units = std::move(builders),
                                                      .structure = target_id};
  request.target = target_id;
  return App::Core::submit_player_order(*world, local_owner_id, std::move(request));
}

namespace {

auto is_hauling_a_load(const Engine::Core::World& world,
                       Engine::Core::EntityID unit) -> bool {
  const auto* carry = world.try_get<Engine::Core::ResourceCarryComponent>(unit);
  return carry != nullptr && !carry->empty();
}

} // namespace

auto forest_entry_hint(const Engine::Core::World& world,
                       const std::vector<Engine::Core::EntityID>& units,
                       const QVector3D& ground) -> QString {
  const auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return {};
  }
  const auto cell = Game::Systems::NavGrid::world_to_grid(ground.x(), ground.z());
  if (!pathfinder->is_forest(cell.x, cell.y)) {
    return {};
  }
  std::size_t ordered = 0;
  std::size_t cannot_enter = 0;
  for (auto const id : units) {
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
    auto const* movement = world.try_get<Engine::Core::MovementComponent>(id);
    if (unit == nullptr || unit->health <= 0 || movement == nullptr) {
      continue;
    }
    ++ordered;
    if (!movement->get_can_enter_forest()) {
      ++cannot_enter;
    }
  }
  return App::Core::forest_entry_note(cannot_enter, ordered);
}

auto wall_walk_hover(Engine::Core::World& world,
                     const std::vector<Engine::Core::EntityID>& units,
                     int owner_id,
                     const QVector3D& ground) -> WallWalkHover {
  namespace WallWalk = Game::Systems::WallWalk;
  WallWalkHover hover;
  std::size_t climbers = 0;
  std::size_t cannot = 0;
  for (auto const id : units) {
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (unit == nullptr || unit->health <= 0) {
      continue;
    }
    if (WallWalk::can_climb_walls(unit->spawn_type)) {
      ++climbers;
    } else {
      ++cannot;
    }
  }
  Game::Systems::PlanarPoint const at{.x = ground.x(), .z = ground.z()};
  if (climbers > 0U && WallWalk::is_wall_walk_without_access(world, owner_id, at)) {
    hover.refusal = App::Core::wall_without_stair_reason().text;
    return hover;
  }
  if (!WallWalk::wall_walk_order_at(world, owner_id, at)) {
    return hover;
  }
  if (climbers == 0U) {
    hover.refusal = App::Core::cannot_climb_walls_reason().text;
    return hover;
  }
  auto const posts = WallWalk::wall_walk_posts(world, owner_id, at, climbers, units);
  std::size_t const full = climbers - std::min(posts.size(), climbers);
  hover.hint = QCoreApplication::translate("OrderFeedback", "Climb the wall");
  if (auto const note = App::Core::wall_walk_note(cannot, full); !note.isEmpty()) {
    hover.hint += QStringLiteral(". ") + note;
  }
  return hover;
}

namespace {

// Only an intact, already deployed army keeps its standing order. A subset
// or a new selection must be able to move without forming a new army.
auto standing_army_order(
    Engine::Core::World& world,
    const std::vector<Engine::Core::EntityID>& units,
    const QVector3D& destination,
    int owner_id,
    Game::Systems::MoveOrderKind kind,
    bool queue,
    std::vector<Game::Systems::CommandService::GroupSlot>* preview = nullptr)
    -> std::optional<Game::Command::DeployFormation> {
  if (units.size() < 2U) {
    return std::nullopt;
  }
  const auto& registry = Game::Formation::ArmyFormationRegistry::for_world(world);
  const auto* army = registry.find(registry.group_of(units.front()));
  if (army == nullptr || army->members.size() != units.size()) {
    return std::nullopt;
  }
  // Older saves can have a group from an ordinary right-click. Only the
  // explicit Formation action also enables formation mode on the troops.
  const bool deployed = std::ranges::all_of(units, [&](auto id) {
    const auto* mode = world.try_get<Engine::Core::FormationModeComponent>(id);
    return mode != nullptr && mode->active && registry.group_of(id) == army->id &&
           !world.has<Engine::Core::WallWalkerComponent>(id);
  });
  if (!deployed || Game::Systems::WallWalk::wall_walk_order_at(
                       world, owner_id, {.x = destination.x(), .z = destination.z()})) {
    return std::nullopt;
  }
  auto const order = Game::Formation::ArmyFormationService::standing_order(
      world, units, destination, queue);
  auto const plan = Game::Formation::ArmyFormationService::preview(world, order);
  if (!plan.valid || plan.blocked_count >= static_cast<int>(units.size())) {
    return std::nullopt;
  }
  if (preview != nullptr) {
    // The service returns each placement at its index in the requested army.
    preview->reserve(order.members.size());
    for (std::size_t i = 0; i < order.members.size(); ++i) {
      if (plan.stable_slot_ids[i] != Game::Formation::k_invalid_slot) {
        preview->push_back({.member = order.members[i],
                            .position = plan.positions[i],
                            .stable_slot_id = plan.stable_slot_ids[i],
                            .facing_angle = plan.facing_angles[i],
                            .placement = plan.slot_status[i]});
      }
    }
  }
  return Game::Command::DeployFormation{
      .units = order.members,
      .anchor = order.anchor,
      .facing = order.facing,
      .frontage = order.frontage,
      .spacing = order.spacing,
      .intent = order.intent,
      .doctrine = order.doctrine,
      .options = order.options,
      .kind = kind == Game::Systems::MoveOrderKind::PlayerMove
                  ? Game::Systems::MoveOrderKind::FormationMove
                  : kind,
      .queue = queue};
}

} // namespace

auto preview_ground_move(Engine::Core::World& world,
                         const std::vector<Engine::Core::EntityID>& selected,
                         const QVector3D& destination,
                         int owner_id)
    -> std::vector<Game::Systems::CommandService::GroupSlot> {
  using Game::Systems::CommandService;
  constexpr auto kind = Game::Systems::MoveOrderKind::PlayerMove;
  std::vector<Engine::Core::EntityID> movable;
  for (const auto id : selected) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (unit && unit->health > 0 && unit->owner_id == owner_id &&
        !world.has<Engine::Core::BuildingComponent>(id) &&
        !is_hauling_a_load(world, id)) {
      movable.push_back(id);
    }
  }
  std::vector<CommandService::GroupSlot> preview;
  if (movable.empty() ||
      standing_army_order(
          world, movable, destination, owner_id, kind, false, &preview)) {
    return preview;
  }
  return CommandService::plan_ground_move(
             world, movable, destination, CommandService::standing_after(kind))
      .member_slots;
}

auto submit_ground_move(Engine::Core::World& world,
                        const std::vector<Engine::Core::EntityID>& units,
                        const QVector3D& destination,
                        int owner_id,
                        Game::Systems::MoveOrderKind kind,
                        bool queue) -> App::Core::OrderOutcome {
  using App::Core::OrderKind;
  if (units.empty()) {
    return App::Core::rejected_order_at(
        OrderKind::Move, App::Core::no_selection_reason(), destination);
  }

  std::vector<Engine::Core::EntityID> non_buildings;
  non_buildings.reserve(units.size());
  for (auto const id : units) {
    if (!world.has<Engine::Core::BuildingComponent>(id)) {
      non_buildings.push_back(id);
    }
  }
  if (non_buildings.empty()) {
    return App::Core::rejected_order_at(
        OrderKind::Move, App::Core::no_selection_reason(), destination);
  }

  std::vector<Engine::Core::EntityID> movable;
  movable.reserve(non_buildings.size());
  for (auto const id : non_buildings) {
    if (!is_hauling_a_load(world, id)) {
      movable.push_back(id);
    }
  }
  if (movable.empty()) {
    return App::Core::rejected_order_at(
        OrderKind::Move, App::Core::hauling_load_reason(), destination);
  }
  const std::vector<Engine::Core::EntityID>& orderable = movable;

  namespace WallWalk = Game::Systems::WallWalk;
  bool const climbers = WallWalk::any_can_climb_walls(world, orderable);
  Game::Systems::PlanarPoint const at{.x = destination.x(), .z = destination.z()};
  if (climbers && WallWalk::is_wall_walk_without_access(world, owner_id, at)) {
    return App::Core::rejected_order_at(
        OrderKind::Move, App::Core::wall_without_stair_reason(), destination);
  }
  if (!climbers && WallWalk::wall_walk_order_at(world, owner_id, at)) {
    return App::Core::rejected_order_at(
        OrderKind::Move, App::Core::cannot_climb_walls_reason(), destination);
  }

  if (Game::Systems::NavGrid::get_pathfinder() != nullptr &&
      !Game::Systems::NavGrid::is_world_position_walkable(destination)) {
    const QVector3D snapped =
        Game::Systems::NavGrid::snap_to_walkable_ground(destination);
    if (!Game::Systems::NavGrid::is_world_position_walkable(snapped)) {
      return App::Core::rejected_order_at(
          OrderKind::Move, blocked_ground_reason(destination), destination);
    }
  }

  if (auto order =
          standing_army_order(world, orderable, destination, owner_id, kind, queue)) {
    App::Core::OrderRequest request;
    request.kind = OrderKind::Move;
    request.payload = std::move(*order);
    request.has_destination = true;
    request.destination = destination;
    auto outcome = App::Core::submit_player_order(world, owner_id, std::move(request));
    if (outcome.accepted()) {
      outcome.reason = forest_entry_hint(world, orderable, destination);
    }
    return outcome;
  }

  using Game::Systems::CommandService;
  const auto plan = CommandService::plan_ground_move(
      world, orderable, destination, CommandService::standing_after(kind));
  if (!plan.fully_placeable_for(orderable)) {
    return App::Core::rejected_order_at(
        OrderKind::Move, blocked_ground_reason(destination), destination);
  }

  // The company is sent to the spot and finds its places when it gets there. Only
  // a climb is planned from where the troops stand now, so it is never queued.
  bool const onto_wall = plan.wall_climbing > 0U;
  Game::Command::Move move;
  move.units = orderable;
  move.targets = onto_wall ? plan.target_positions() : std::vector{destination};
  move.kind = kind;
  move.queue = queue && !onto_wall;
  App::Core::OrderRequest request;
  request.kind = OrderKind::Move;
  request.payload = std::move(move);
  request.has_destination = true;
  // A wall order is marked on the planks it targets, wherever on the wall's
  // face or crest the click landed.
  request.destination =
      onto_wall ? QVector3D(plan.resolved_target.x(),
                            Game::Systems::PickingService::surface_height_at(
                                plan.resolved_target.x(), plan.resolved_target.z()),
                            plan.resolved_target.z())
                : destination;
  auto outcome = App::Core::submit_player_order(world, owner_id, std::move(request));
  if (outcome.accepted()) {
    outcome.reason = App::Core::wall_walk_note(plan.wall_cannot_climb, plan.wall_full);
    if (outcome.reason.isEmpty()) {
      outcome.reason = forest_entry_hint(world, orderable, destination);
    }
  }
  return outcome;
}

auto pick_enemy_unit_at_screen(Engine::Core::World* world,
                               Render::GL::Camera* camera,
                               qreal sx,
                               qreal sy,
                               int viewport_width,
                               int viewport_height,
                               int local_owner_id) -> Engine::Core::EntityID {
  if ((world == nullptr) || (camera == nullptr) || (viewport_width <= 0) ||
      (viewport_height <= 0)) {
    return 0;
  }
  Engine::Core::EntityID const target_id =
      Game::Systems::PickingService::pick_unit_first(
          float(sx), float(sy), *world, *camera, viewport_width, viewport_height, 0);
  if (target_id == 0U) {
    return 0;
  }
  const auto ruling = Game::Systems::Combat::evaluate_target(
      *Game::Session::services_for(*world).owners,
      local_owner_id,
      world->get_entity(target_id),
      {.intent = Game::Systems::Combat::EngagementIntent::AutoAcquired,
       .allow_buildings = false});
  return ruling == Game::Systems::Combat::TargetRefusal::None ? target_id : 0;
}

auto only_engines_selected(Engine::Core::World* world,
                           const std::vector<Engine::Core::EntityID>& selected)
    -> bool {
  return world != nullptr && !selected.empty() &&
         std::all_of(
             selected.begin(), selected.end(), [world](Engine::Core::EntityID id) {
               auto const* unit = world->try_get<Engine::Core::UnitComponent>(id);
               return unit != nullptr &&
                      Game::Units::is_siege_engine_spawn(unit->spawn_type);
             });
}

auto pick_enemy_structure_for_engines(
    Engine::Core::World* world,
    const std::vector<Engine::Core::EntityID>& selected,
    Render::GL::Camera* camera,
    qreal sx,
    qreal sy,
    int viewport_width,
    int viewport_height,
    int local_owner_id) -> Engine::Core::EntityID {
  if ((world == nullptr) || (camera == nullptr) || (viewport_width <= 0) ||
      (viewport_height <= 0)) {
    return 0;
  }
  const bool has_engine =
      std::any_of(selected.begin(), selected.end(), [world](Engine::Core::EntityID id) {
        auto const* unit = world->try_get<Engine::Core::UnitComponent>(id);
        return unit != nullptr && Game::Units::is_siege_engine_spawn(unit->spawn_type);
      });
  if (!has_engine) {
    return 0;
  }
  Engine::Core::EntityID const target_id = Game::Systems::PickingService::pick_building(
      float(sx), float(sy), *world, *camera, viewport_width, viewport_height);
  if (target_id == 0U || !world->has<Engine::Core::BuildingComponent>(target_id)) {
    return 0;
  }
  const auto ruling = Game::Systems::Combat::evaluate_target(
      *Game::Session::services_for(*world).owners,
      local_owner_id,
      world->get_entity(target_id),
      {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
       .allow_buildings = true});
  return ruling == Game::Systems::Combat::TargetRefusal::None ? target_id : 0;
}

auto issue_attack_command(Engine::Core::World* world,
                          const std::vector<Engine::Core::EntityID>& selected,
                          Engine::Core::EntityID target_id,
                          int local_owner_id) -> App::Core::OrderOutcome {
  using App::Core::OrderKind;
  if (world == nullptr || selected.empty()) {
    return App::Core::rejected_order_on(
        OrderKind::Attack, App::Core::no_selection_reason(), target_id);
  }
  auto attackers = App::Core::filter_selected_units_for_action(
      world, selected, QStringLiteral("attack"));

  if (auto const* target_unit = world->try_get<Engine::Core::UnitComponent>(target_id);
      target_unit != nullptr &&
      Game::Units::is_wall_network_spawn(target_unit->spawn_type)) {
    for (auto const id : selected) {
      auto const* unit = world->try_get<Engine::Core::UnitComponent>(id);
      if (unit != nullptr && unit->owner_id == local_owner_id &&
          unit->spawn_type == Game::Units::SpawnType::SiegeTower &&
          std::find(attackers.begin(), attackers.end(), id) == attackers.end()) {
        attackers.push_back(id);
      }
    }
  }
  if (attackers.empty()) {
    return App::Core::rejected_order_on(
        OrderKind::Attack,
        App::Core::no_eligible_units_reason(OrderKind::Attack),
        target_id);
  }
  App::Core::OrderRequest request;
  request.kind = OrderKind::Attack;
  request.payload =
      Game::Command::AttackTarget{.units = attackers, .target = target_id};
  request.target = target_id;
  return App::Core::submit_player_order(*world, local_owner_id, std::move(request));
}

auto issue_move_or_attack_command(Engine::Core::World* world,
                                  const std::vector<Engine::Core::EntityID>& selected,
                                  Game::Systems::PickingService* picking_service,
                                  Render::GL::Camera* camera,
                                  qreal sx,
                                  qreal sy,
                                  int viewport_width,
                                  int viewport_height,
                                  int local_owner_id,
                                  bool queue) -> App::Core::OrderOutcome {
  using App::Core::OrderKind;
  if ((world == nullptr) || selected.empty() || (picking_service == nullptr) ||
      (camera == nullptr) || (viewport_width <= 0) || (viewport_height <= 0)) {
    return App::Core::rejected_order(OrderKind::Move, App::Core::no_selection_reason());
  }

  Engine::Core::EntityID const target_id =
      only_engines_selected(world, selected)
          ? 0U
          : pick_enemy_unit_at_screen(
                world, camera, sx, sy, viewport_width, viewport_height, local_owner_id);
  if (target_id != 0U) {
    return issue_attack_command(world, selected, target_id, local_owner_id);
  }

  if (Engine::Core::EntityID const structure_id =
          pick_enemy_structure_for_engines(world,
                                           selected,
                                           camera,
                                           sx,
                                           sy,
                                           viewport_width,
                                           viewport_height,
                                           local_owner_id);
      structure_id != 0U) {
    return issue_attack_command(world, selected, structure_id, local_owner_id);
  }

  QVector3D hit;
  if (!picking_service->screen_to_ground(
          QPointF(sx, sy), *camera, viewport_width, viewport_height, hit)) {
    return App::Core::rejected_order(OrderKind::Move,
                                     App::Core::no_ground_under_cursor_reason());
  }
  return submit_ground_move(*world,
                            selected,
                            hit,
                            local_owner_id,
                            Game::Systems::MoveOrderKind::PlayerMove,
                            queue);
}

} // namespace App::Utils
