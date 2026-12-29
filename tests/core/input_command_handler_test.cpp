#include <QLineF>

#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

#include "app/input/cursor_manager.h"
#include "app/input/cursor_mode.h"
#include "app/input/hover_tracker.h"
#include "app/input/input_command_handler.h"
#include "app/orders/command_controller.h"
#include "app/orders/movement_utils.h"
#include "app/orders/order_feedback.h"
#include "game/command/command_queue.h"
#include "game/command/command_validator.h"
#include "game/core/ambient_session.h"
#include "game/core/component_commander.h"
#include "game/core/component_economy.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/formation/army_formation_service.h"
#include "game/map/terrain_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/render_bridge/selection_controller.h"
#include "game/session/selection_service.h"
#include "game/session/selection_utils.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/unit_activity.h"
#include "scene/camera.h"

namespace {

class InputCommandHandlerTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Formation::ArmyFormationRegistry::instance().clear();
    Game::Session::SessionContext::active().selection().clear_selection();
    Game::Systems::NavGrid::initialize(32, 32);

    selection_system = &Game::Session::SessionContext::active().selection();
    ASSERT_NE(selection_system, nullptr);
    selection_system->clear_control_groups();

    selection_controller = std::make_unique<Game::Systems::SelectionController>(
        &world, selection_system, &picking_service);
    command_controller = std::make_unique<App::Controllers::CommandController>(
        &world, selection_system, &picking_service);
    hover_tracker = std::make_unique<HoverTracker>(&picking_service);
    input_handler = std::make_unique<InputCommandHandler>(&world,
                                                          selection_controller.get(),
                                                          command_controller.get(),
                                                          &cursor_manager,
                                                          hover_tracker.get(),
                                                          &picking_service,
                                                          &camera);

    camera.set_perspective(60.0F, 4.0F / 3.0F, 0.1F, 100.0F);
    camera.look_at(QVector3D(0.0F, 10.0F, 10.0F),
                   QVector3D(0.0F, 0.0F, 0.0F),
                   QVector3D(0.0F, 1.0F, 0.0F));
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  auto create_unit(float x,
                   float z,
                   int owner_id,
                   Game::Units::SpawnType spawn_type) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    if (entity == nullptr) {
      return nullptr;
    }

    auto* transform =
        entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    auto* movement = entity->add_component<Engine::Core::MovementComponent>();
    if (transform == nullptr || unit == nullptr || movement == nullptr) {
      return nullptr;
    }

    unit->owner_id = owner_id;
    unit->spawn_type = spawn_type;
    unit->speed = 3.0F;
    return entity;
  }

  auto world_to_screen(const QVector3D& world_pos) const -> QPointF {
    QPointF screen_pos;
    EXPECT_TRUE(
        camera.world_to_screen(world_pos, viewport.width, viewport.height, screen_pos));
    return screen_pos;
  }

  void place_formation_at(const QPointF& screen) {
    input_handler->on_formation_command();
    ASSERT_TRUE(input_handler->is_placing_formation());
    input_handler->on_formation_mouse_move(screen.x(), screen.y(), viewport);
  }

  auto capture_feedback() -> std::vector<App::Core::OrderOutcome>& {
    feedback.clear();
    QObject::connect(command_controller.get(),
                     &App::Controllers::CommandController::order_feedback,
                     command_controller.get(),
                     [this](const App::Core::OrderOutcome& outcome) {
                       feedback.push_back(outcome);
                     });
    return feedback;
  }

  std::vector<App::Core::OrderOutcome> feedback;
  Game::Command::ScopedImmediateDispatch immediate_orders;
  Engine::Core::World world;
  Game::Session::SelectionService* selection_system = nullptr;
  Game::Systems::PickingService picking_service;
  std::unique_ptr<Game::Systems::SelectionController> selection_controller;
  std::unique_ptr<App::Controllers::CommandController> command_controller;
  CursorManager cursor_manager;
  std::unique_ptr<HoverTracker> hover_tracker;
  Render::GL::Camera camera;
  std::unique_ptr<InputCommandHandler> input_handler;
  ViewportState viewport{800, 600};
};

TEST_F(InputCommandHandlerTest, RightPressConsumesCursorModeCancellation) {
  auto* unit = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  cursor_manager.set_mode(CursorMode::Attack);

  EXPECT_TRUE(input_handler->on_right_press(400.0, 300.0, 1, viewport));
  EXPECT_EQ(cursor_manager.mode(), CursorMode::Normal);
  EXPECT_FALSE(input_handler->is_placing_formation());
}

TEST_F(InputCommandHandlerTest, RightPressCancelsRepairAndDismantleInsteadOfMoving) {
  auto* builder = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Builder);
  ASSERT_NE(builder, nullptr);
  selection_system->select_unit(builder->get_id());

  for (const auto mode : {CursorMode::Repair, CursorMode::Dismantle}) {
    cursor_manager.set_mode(mode);
    EXPECT_TRUE(input_handler->on_right_press(400.0, 300.0, 1, viewport));
    EXPECT_EQ(cursor_manager.mode(), CursorMode::Normal);
    EXPECT_FALSE(input_handler->is_placing_formation());
  }
}

TEST_F(InputCommandHandlerTest, MinimapMoveClearsTheArmedOrderMode) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());
  cursor_manager.set_mode(CursorMode::Attack);

  input_handler->on_minimap_right_click(QVector3D(4.0F, 0.0F, 2.0F), 1);

  EXPECT_EQ(cursor_manager.mode(), CursorMode::Normal);
  EXPECT_TRUE(unit->get_component<Engine::Core::MovementComponent>()->get_has_target());
}

TEST_F(InputCommandHandlerTest, MoveOrderLiftsGuardWhileTroopsWalkBackToTheirPost) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());
  auto* guard = unit->add_component<Engine::Core::GuardModeComponent>();
  ASSERT_NE(guard, nullptr);
  guard->active = true;
  guard->has_guard_target = true;
  guard->returning_to_guard_position = true;

  input_handler->on_minimap_right_click(QVector3D(4.0F, 0.0F, 2.0F), 1);

  const auto* after = unit->get_component<Engine::Core::GuardModeComponent>();
  ASSERT_NE(after, nullptr);
  EXPECT_FALSE(after->active);
}

TEST_F(InputCommandHandlerTest, SelectArmyCanLeaveTheCommanderAtHome) {
  auto* commander = create_unit(1, 1, 1, Game::Units::SpawnType::Spearman);
  ASSERT_NE(commander, nullptr);
  commander->add_component<Engine::Core::CommanderComponent>();
  auto* archer = create_unit(2, 1, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(archer, nullptr);
  create_unit(3, 1, 2, Game::Units::SpawnType::Archer);
  create_unit(4, 1, 1, Game::Units::SpawnType::Builder);

  input_handler->select_all_troops(1);
  ASSERT_EQ(selection_system->get_selected_units().size(), 2U);
  input_handler->select_all_troops(1, false);
  const auto& selected = selection_system->get_selected_units();
  ASSERT_EQ(selected.size(), 1U);
  EXPECT_EQ(selected.front(), archer->get_id());
}

TEST_F(InputCommandHandlerTest, PreviewingACompanyDoesNotSendItAnywhere) {
  auto* archer = create_unit(-3, 0, 1, Game::Units::SpawnType::Archer);
  auto* spear = create_unit(-1, 0, 1, Game::Units::SpawnType::Spearman);
  ASSERT_NE(archer, nullptr);
  ASSERT_NE(spear, nullptr);
  const auto preview = App::Utils::preview_ground_move(
      world, {archer->get_id(), spear->get_id()}, QVector3D(4, 0, 4), 1);
  ASSERT_EQ(preview.size(), 2U);
  EXPECT_NE(preview[0].position, preview[1].position);
  for (auto* unit : {archer, spear}) {
    EXPECT_FALSE(
        unit->get_component<Engine::Core::MovementComponent>()->get_has_target());
  }
  EXPECT_TRUE(selection_system->get_selected_units().empty());
}

TEST_F(InputCommandHandlerTest, HudGroupClickKeepsOnlySelectedUnitsOfThatType) {
  auto* first_archer = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* second_archer = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* spearman = create_unit(-1.0F, 0.0F, 1, Game::Units::SpawnType::Spearman);
  auto* enemy_archer = create_unit(1.0F, 0.0F, 2, Game::Units::SpawnType::Archer);
  ASSERT_NE(first_archer, nullptr);
  ASSERT_NE(second_archer, nullptr);
  ASSERT_NE(spearman, nullptr);
  ASSERT_NE(enemy_archer, nullptr);

  selection_system->select_unit(first_archer->get_id());
  selection_system->select_unit(second_archer->get_id());
  selection_system->select_unit(spearman->get_id());
  selection_system->select_unit(enemy_archer->get_id());

  input_handler->select_selected_units_by_type(QStringLiteral("archer"), 1);

  const auto& selected = selection_system->get_selected_units();
  ASSERT_EQ(selected.size(), 2U);
  EXPECT_EQ(selected[0], first_archer->get_id());
  EXPECT_EQ(selected[1], second_archer->get_id());
}

TEST_F(InputCommandHandlerTest, StaleHudGroupDoesNotClearSelection) {
  auto* archer = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(archer, nullptr);
  selection_system->select_unit(archer->get_id());

  input_handler->select_selected_units_by_type(QStringLiteral("spearman"), 1);

  ASSERT_EQ(selection_system->get_selected_units().size(), 1U);
  EXPECT_EQ(selection_system->get_selected_units().front(), archer->get_id());
}

TEST_F(InputCommandHandlerTest, RightPressConsumesCollectCursorModeCancellation) {
  auto* unit = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Builder);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  cursor_manager.set_mode(CursorMode::Collect);

  EXPECT_TRUE(input_handler->on_right_press(400.0, 300.0, 1, viewport));
  EXPECT_EQ(cursor_manager.mode(), CursorMode::Normal);
}

TEST_F(InputCommandHandlerTest, RightPressConsumesBarracksRallyCursorModeCancellation) {
  auto* unit = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Barracks);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  cursor_manager.set_mode(CursorMode::PlaceBarracksRally);

  EXPECT_TRUE(input_handler->on_right_press(400.0, 300.0, 1, viewport));
  EXPECT_EQ(cursor_manager.mode(), CursorMode::Normal);
}

TEST_F(InputCommandHandlerTest, RightPressConsumesEnemyAttackCommand) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(enemy, nullptr);
  selection_system->select_unit(unit->get_id());

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));

  EXPECT_TRUE(
      input_handler->on_right_press(enemy_screen.x(), enemy_screen.y(), 1, viewport));

  auto* attack_target = unit->get_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr);
  EXPECT_EQ(attack_target->target_id, enemy->get_id());
  EXPECT_TRUE(attack_target->should_chase);
}

TEST_F(InputCommandHandlerTest, RightPressAppliesAttackOnlyToEligibleUnits) {
  auto* archer = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* builder = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Builder);
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(archer, nullptr);
  ASSERT_NE(builder, nullptr);
  ASSERT_NE(enemy, nullptr);
  selection_system->select_unit(archer->get_id());
  selection_system->select_unit(builder->get_id());

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));

  EXPECT_TRUE(
      input_handler->on_right_press(enemy_screen.x(), enemy_screen.y(), 1, viewport));

  auto* archer_target = archer->get_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(archer_target, nullptr);
  EXPECT_EQ(archer_target->target_id, enemy->get_id());
  EXPECT_EQ(builder->get_component<Engine::Core::AttackTargetComponent>(), nullptr);
}

TEST_F(InputCommandHandlerTest, ARamRightClickedOntoAnEnemyGateBattersIt) {
  auto* ram = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Ram);
  auto* gate = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::WallGate);
  ASSERT_NE(ram, nullptr);
  ASSERT_NE(gate, nullptr);
  ram->add_component<Engine::Core::AttackComponent>();
  gate->add_component<Engine::Core::BuildingComponent>();
  selection_system->select_unit(ram->get_id());

  QPointF const gate_screen = world_to_screen(QVector3D(0.0F, 3.0F, 0.0F));

  EXPECT_TRUE(
      input_handler->on_right_press(gate_screen.x(), gate_screen.y(), 1, viewport));
  EXPECT_FALSE(input_handler->is_placing_formation());

  auto* attack_target = ram->get_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr) << "the ram drove to the ground under the gate";
  EXPECT_EQ(attack_target->target_id, gate->get_id());
}

TEST_F(InputCommandHandlerTest, ARamRightClickedOnADefenderAtTheGateBattersTheGate) {
  auto* ram = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Ram);
  auto* gate = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::WallGate);
  auto* defender = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(ram, nullptr);
  ASSERT_NE(gate, nullptr);
  ASSERT_NE(defender, nullptr);
  ram->add_component<Engine::Core::AttackComponent>();
  gate->add_component<Engine::Core::BuildingComponent>();
  selection_system->select_unit(ram->get_id());

  QPointF const gate_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  (void)input_handler->on_right_press(gate_screen.x(), gate_screen.y(), 1, viewport);

  auto* attack_target = ram->get_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr)
      << "a ram cannot strike a man, so the click was lost";
  EXPECT_EQ(attack_target->target_id, gate->get_id());
}

TEST_F(InputCommandHandlerTest, InfantryRightClickedOntoAnEnemyGateOnlyMoves) {
  auto* spearman = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Spearman);
  auto* gate = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::WallGate);
  ASSERT_NE(spearman, nullptr);
  ASSERT_NE(gate, nullptr);
  spearman->add_component<Engine::Core::AttackComponent>();
  gate->add_component<Engine::Core::BuildingComponent>();
  selection_system->select_unit(spearman->get_id());

  QPointF const gate_screen = world_to_screen(QVector3D(0.0F, 3.0F, 0.0F));
  (void)input_handler->on_right_press(gate_screen.x(), gate_screen.y(), 1, viewport);

  EXPECT_EQ(spearman->get_component<Engine::Core::AttackTargetComponent>(), nullptr)
      << "a plain right-click sent infantry to hack at a wall";
}

TEST_F(InputCommandHandlerTest, RepeatedGroundOrdersMoveTroopsWithoutAFormation) {
  auto* first = create_unit(-8.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* second = create_unit(6.0F, -6.0F, 1, Game::Units::SpawnType::Spearman);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  selection_system->select_unit(first->get_id());
  selection_system->select_unit(second->get_id());
  auto& seen = capture_feedback();

  for (const auto& target : {QVector3D(4, 0, 2), QVector3D(-3, 0, 4)}) {
    const auto screen = world_to_screen(target);
    EXPECT_FALSE(input_handler->on_right_press(screen.x(), screen.y(), 1, viewport));
    EXPECT_FALSE(input_handler->is_placing_formation());
    input_handler->on_right_click(screen.x(), screen.y(), 1, viewport);
    EXPECT_FALSE(input_handler->is_placing_formation());
    EXPECT_FALSE(input_handler->any_selected_in_formation_mode());
    EXPECT_EQ(Game::Formation::ArmyFormationRegistry::for_world(world).group_count(),
              0U);
    ASSERT_EQ(seen.size(), 1U);
    EXPECT_EQ(seen.front().kind, App::Core::OrderKind::Move);
    EXPECT_TRUE(seen.front().accepted());
    seen.clear();

    QVector3D centre;
    for (auto* unit : {first, second}) {
      auto* movement = unit->get_component<Engine::Core::MovementComponent>();
      ASSERT_NE(movement, nullptr);
      EXPECT_TRUE(movement->get_has_target());
      EXPECT_FALSE(movement->get_precise_arrival());
      EXPECT_FALSE(
          unit->get_component<Engine::Core::TransformComponent>()->has_desired_yaw);
      centre += QVector3D(movement->get_goal_x(), 0, movement->get_goal_y());
    }
    EXPECT_NEAR((centre * 0.5F - target).length(), 0.0F, 0.3F);
  }
}

TEST_F(InputCommandHandlerTest, AnOldAutomaticGroupDoesNotOptTroopsIntoFormationMode) {
  auto* a = create_unit(-3, -1, 1, Game::Units::SpawnType::Archer);
  auto* b = create_unit(-3, 1, 1, Game::Units::SpawnType::Spearman);
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  selection_system->select_unit(a->get_id());
  selection_system->select_unit(b->get_id());
  auto& registry = Game::Formation::ArmyFormationRegistry::for_world(world);
  registry.create_group(
      "rome", Game::Formation::ArmyFormationIntent::Line, {a->get_id(), b->get_id()});
  ASSERT_EQ(registry.group_count(), 1U);
  input_handler->on_minimap_right_click(QVector3D(4, 0, 2), 1);
  EXPECT_EQ(registry.group_count(), 0U);
  EXPECT_FALSE(input_handler->is_placing_formation());
  EXPECT_FALSE(input_handler->any_selected_in_formation_mode());
  for (auto* unit : {a, b}) {
    EXPECT_TRUE(
        unit->get_component<Engine::Core::MovementComponent>()->get_has_target());
  }
}

TEST_F(InputCommandHandlerTest, DirectMovesCentreTheGroupRegardlessOfSelectionOrder) {
  using Movement = Game::Systems::CommandService;
  auto* a = create_unit(-8, -9, 1, Game::Units::SpawnType::Spearman);
  auto* b = create_unit(10, -5, 1, Game::Units::SpawnType::Archer);
  auto* c = create_unit(5, 10, 1, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  ASSERT_NE(c, nullptr);
  const QVector3D click(1.2F, 0, 0.6F);
  const std::vector ids{a->get_id(), b->get_id(), c->get_id()};
  const auto plan =
      Movement::plan_ground_move(world, ids, click, Movement::Standing::AnyOrder);
  ASSERT_TRUE(plan.fully_placeable_for(ids));
  const auto targets = plan.target_positions();
  EXPECT_NEAR(((targets[0] + targets[1] + targets[2]) / 3 - click).length(), 0, 0.001F);
  EXPECT_GE((targets[0] - targets[1]).length() + 0.001F,
            Movement::get_unit_radius(world, ids[0]) +
                Movement::get_unit_radius(world, ids[1]));
  const auto reversed = Movement::plan_ground_move(
      world, {ids[2], ids[1], ids[0]}, click, Movement::Standing::AnyOrder);
  EXPECT_EQ(reversed.target_positions(),
            (std::vector{targets[2], targets[1], targets[0]}));
}

TEST_F(InputCommandHandlerTest, FormationRequiresTroopsAndRightClickOnlyCancelsIt) {
  input_handler->on_formation_command();
  EXPECT_FALSE(input_handler->is_placing_formation());
  auto* building = create_unit(-3, 0, 1, Game::Units::SpawnType::Barracks);
  ASSERT_NE(building, nullptr);
  building->add_component<Engine::Core::BuildingComponent>();
  selection_system->select_unit(building->get_id());
  input_handler->on_formation_command();
  EXPECT_FALSE(input_handler->is_placing_formation());

  auto* troop = create_unit(-4, 0, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(troop, nullptr);
  selection_system->select_unit(troop->get_id());
  input_handler->on_formation_command();
  ASSERT_TRUE(input_handler->is_placing_formation());
  EXPECT_TRUE(command_controller->formation().is_single_unit_placement());
  EXPECT_TRUE(input_handler->on_right_press(400, 300, 1, viewport));
  EXPECT_FALSE(input_handler->is_placing_formation());
  EXPECT_FALSE(
      troop->get_component<Engine::Core::MovementComponent>()->get_has_target());
}

TEST_F(InputCommandHandlerTest, ARightClickOnUnwalkableGroundIsRefusedAsUnreachable) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  buildings.register_building(9001U, "temple", 6.0F, 6.0F, 2, 0.0F);
  const QVector3D ruins(6.0F, 0.0F, 6.0F);
  ASSERT_FALSE(Game::Systems::NavGrid::is_world_position_walkable(ruins))
      << "the test needs a spot nobody can stand on";

  auto& feedback = capture_feedback();
  QPointF const ground_screen = world_to_screen(ruins);
  EXPECT_TRUE(
      input_handler->on_right_press(ground_screen.x(), ground_screen.y(), 1, viewport));
  EXPECT_FALSE(input_handler->is_placing_formation())
      << "a click nobody can reach never starts a placement";

  ASSERT_FALSE(feedback.empty()) << "a click that moves nobody must say so";
  const auto& outcome = feedback.back();
  EXPECT_TRUE(outcome.rejected());
  EXPECT_EQ(outcome.failure, App::Core::OrderFailure::Unreachable);
  EXPECT_TRUE(outcome.has_destination);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_FALSE(movement->get_has_target());
}

TEST_F(InputCommandHandlerTest,
       ARecruitTheBarracksCannotPayForIsRefusedWithTheReserve) {
  auto* barracks = world.create_entity();
  ASSERT_NE(barracks, nullptr);
  barracks->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit = barracks->add_component<Engine::Core::UnitComponent>();
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Barracks;
  unit->health = 100;
  auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
  production->max_units = 60;
  production->manpower_available = 5;
  selection_system->select_unit(barracks->get_id());

  auto& feedback = capture_feedback();
  command_controller->recruit_near_selected(QStringLiteral("archer"), 1);

  ASSERT_EQ(feedback.size(), 1U) << "the first refused recruit must be reported";
  const auto& outcome = feedback.front();
  EXPECT_EQ(outcome.kind, App::Core::OrderKind::Recruit);
  EXPECT_TRUE(outcome.rejected());
  EXPECT_EQ(outcome.failure, App::Core::OrderFailure::PopulationCap)
      << "a short reserve is a lack of people, not of coin";
  EXPECT_TRUE(outcome.reason.contains(QStringLiteral("5 / ")))
      << outcome.reason.toStdString();
  EXPECT_EQ(outcome.target, barracks->get_id());
  EXPECT_FALSE(production->in_progress);
}

TEST_F(InputCommandHandlerTest, ExplicitPlacementPreviewsOneTroopAtOnce) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  QPointF const ground_screen = world_to_screen(QVector3D(4.0F, 0.0F, 2.0F));

  place_formation_at(ground_screen);
  ASSERT_TRUE(input_handler->is_placing_formation());
  EXPECT_TRUE(command_controller->formation().is_single_unit_placement());

  const auto& preview = command_controller->formation().formation_preview();
  EXPECT_TRUE(preview.valid);
  ASSERT_EQ(preview.slot_list.size(), 1U);
  EXPECT_EQ(preview.slot_list.front().occupant, unit->get_id());

  EXPECT_TRUE(command_controller->formation().formation_intents().isEmpty())
      << "one troop has no army shape to choose";

  const QVariantMap options = command_controller->formation().formation_options();
  EXPECT_TRUE(options[QStringLiteral("single_unit")].toBool());
  EXPECT_EQ(options[QStringLiteral("unit_count")].toInt(), 1);
  EXPECT_EQ(options[QStringLiteral("slot_count")].toInt(), 1);
  EXPECT_FALSE(options[QStringLiteral("facing_explicit")].toBool());

  input_handler->on_formation_confirm();
  EXPECT_FALSE(input_handler->is_placing_formation());

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(InputCommandHandlerTest, OneTroopCanBeAimedAndFacesWhereItWasAimed) {
  auto* unit = create_unit(0.0F, -6.0F, 1, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  const QVector3D anchor(0.0F, 0.0F, 0.0F);
  QPointF const anchor_screen = world_to_screen(anchor);
  place_formation_at(anchor_screen);

  const QVector3D orient_target(-5.0F, 0.0F, 0.0F);
  QPointF const orient_screen = world_to_screen(orient_target);
  input_handler->on_formation_drag_begin(
      anchor_screen.x(), anchor_screen.y(), viewport);
  input_handler->on_formation_drag_update(
      orient_screen.x(), orient_screen.y(), viewport);
  input_handler->on_formation_drag_end();

  const QVector3D dragged =
      orient_target -
      command_controller->formation().get_formation_placement_position();
  float const dragged_degrees =
      std::atan2(dragged.x(), dragged.z()) * 180.0F / std::numbers::pi_v<float>;
  float const arrow_degrees =
      command_controller->formation().get_formation_facing_degrees();
  EXPECT_NEAR(arrow_degrees, dragged_degrees, 0.5F);
  EXPECT_NEAR(command_controller->formation().get_formation_aim_distance(),
              dragged.length(),
              0.3F);

  const auto& preview = command_controller->formation().formation_preview();
  ASSERT_EQ(preview.slot_list.size(), 1U);
  EXPECT_NEAR(preview.slot_list.front().facing, arrow_degrees, 0.5F);

  const QVariantMap options = command_controller->formation().formation_options();
  EXPECT_TRUE(options[QStringLiteral("facing_explicit")].toBool());
  EXPECT_NEAR(
      options[QStringLiteral("facing_degrees")].toFloat(), arrow_degrees, 0.01F);

  input_handler->on_formation_confirm();
  EXPECT_NEAR(
      command_controller->formation().get_formation_aim_distance(), 0.0F, 1e-6F);

  const auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  EXPECT_TRUE(transform->has_desired_yaw);
  EXPECT_NEAR(transform->desired_yaw, arrow_degrees, 0.5F);
  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(InputCommandHandlerTest, PositioningOneTroopDoesNotRegisterAnArmyFormation) {
  auto& registry = Game::Formation::ArmyFormationRegistry::instance();
  registry.clear();

  auto* first = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* second = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* third = create_unit(-1.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(third, nullptr);
  selection_system->select_unit(first->get_id());
  selection_system->select_unit(second->get_id());
  selection_system->select_unit(third->get_id());

  QPointF const ground_screen = world_to_screen(QVector3D(4.0F, 0.0F, 2.0F));
  place_formation_at(ground_screen);
  input_handler->on_formation_confirm();

  const auto group = registry.group_of(first->get_id());
  ASSERT_NE(group, Game::Formation::k_invalid_group);
  ASSERT_NE(registry.find(group), nullptr);
  EXPECT_EQ(registry.find(group)->members.size(), 3U);
  const QVector3D destination(2, 0, -4);
  const std::vector<Engine::Core::EntityID> members{
      third->get_id(), first->get_id(), second->get_id()};
  using Game::Formation::ArmyFormationService;
  const auto order = ArmyFormationService::standing_order(world, members, destination);
  const auto expected = ArmyFormationService::preview(world, order);
  ASSERT_TRUE(expected.valid);
  const auto preview = App::Utils::preview_ground_move(world, members, destination, 1);
  ASSERT_EQ(preview.size(), members.size());
  for (std::size_t i = 0; i < members.size(); ++i) {
    EXPECT_EQ(preview[i].member, order.members[i]);
    EXPECT_EQ(preview[i].stable_slot_id, expected.stable_slot_ids[i]);
    EXPECT_EQ(preview[i].position, expected.positions[i]);
    EXPECT_EQ(preview[i].placement, expected.slot_status[i]);
    EXPECT_FLOAT_EQ(preview[i].facing_angle, expected.facing_angles[i]);
  }
  input_handler->on_minimap_right_click(destination, 1);
  EXPECT_FALSE(input_handler->is_placing_formation());
  ASSERT_EQ(registry.group_of(first->get_id()), group);
  ASSERT_NE(registry.find(group), nullptr);
  EXPECT_EQ(registry.find(group)->members.size(), 3U);

  selection_system->clear_selection();
  selection_system->select_unit(first->get_id());
  QPointF const elsewhere = world_to_screen(QVector3D(-4.0F, 0.0F, 3.0F));
  input_handler->on_right_click(elsewhere.x(), elsewhere.y(), 1, viewport);

  ASSERT_NE(registry.find(group), nullptr);
  EXPECT_EQ(registry.find(group)->members.size(), 2U)
      << "moving one member out must leave the others in their group";
  EXPECT_EQ(registry.group_of(first->get_id()), Game::Formation::k_invalid_group)
      << "a troop sent somewhere on its own stays there";
  EXPECT_EQ(registry.group_ids().size(), 1U);

  auto* lone = create_unit(5.0F, 5.0F, 1, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(lone, nullptr);
  selection_system->clear_selection();
  selection_system->select_unit(lone->get_id());
  place_formation_at(ground_screen);
  input_handler->on_formation_confirm();
  EXPECT_EQ(registry.group_of(lone->get_id()), Game::Formation::k_invalid_group);
  EXPECT_EQ(registry.group_ids().size(), 1U);
  registry.clear();
}

TEST_F(InputCommandHandlerTest, TheFormationKeyPositionsOneTroopToo) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  input_handler->on_formation_command();
  ASSERT_TRUE(input_handler->is_placing_formation());
  EXPECT_TRUE(command_controller->formation().is_single_unit_placement());
  command_controller->formation().begin_formation_drag(QVector3D(2.0F, 0.0F, 2.0F));
  command_controller->formation().update_formation_drag(QVector3D(2.0F, 0.0F, 8.0F));
  command_controller->formation().end_formation_drag();

  EXPECT_NEAR(command_controller->formation().get_formation_placement_position().x(),
              2.0F,
              1e-4F);
  EXPECT_NEAR(command_controller->formation().get_formation_placement_position().z(),
              2.0F,
              1e-4F);
  EXPECT_NEAR(
      command_controller->formation().get_formation_facing_degrees(), 0.0F, 0.5F);
  EXPECT_NEAR(
      command_controller->formation().get_formation_aim_distance(), 6.0F, 1e-3F);

  input_handler->on_formation_confirm();
  const auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  EXPECT_TRUE(transform->has_desired_yaw);
  EXPECT_NEAR(transform->desired_yaw, 0.0F, 0.5F);
}

TEST_F(InputCommandHandlerTest,
       TheFormationKeyOpensPlacementOnAnArmyThatIsAlreadyFormed) {
  auto* first = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Swordsman);
  auto* second = create_unit(-1.0F, 0.0F, 1, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  selection_system->select_unit(first->get_id());
  selection_system->select_unit(second->get_id());

  input_handler->on_formation_command();
  ASSERT_TRUE(input_handler->is_placing_formation());
  command_controller->formation().begin_formation_drag(QVector3D(0.0F, 0.0F, 4.0F));
  command_controller->formation().update_formation_drag(QVector3D(6.0F, 0.0F, 4.0F));
  command_controller->formation().end_formation_drag();
  input_handler->on_formation_confirm();
  ASSERT_FALSE(input_handler->is_placing_formation());
  ASSERT_TRUE(command_controller->formation().any_selected_in_formation_mode())
      << "a deployed army stays in formation mode";

  input_handler->on_formation_command();
  EXPECT_TRUE(input_handler->is_placing_formation())
      << "the formation key must open a placement every time, not every other time";

  input_handler->on_formation_command();
  EXPECT_FALSE(input_handler->is_placing_formation());
}

TEST_F(InputCommandHandlerTest, FormationConfirmClearsPatrolBeforeApplyingMove) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* second = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(second, nullptr);
  auto* patrol = unit->add_component<Engine::Core::PatrolComponent>();
  ASSERT_NE(patrol, nullptr);
  patrol->patrolling = true;
  patrol->waypoints.emplace_back(-3.0F, 0.0F);
  patrol->waypoints.emplace_back(-1.0F, 0.0F);
  selection_system->select_unit(unit->get_id());
  selection_system->select_unit(second->get_id());

  QPointF const ground_screen = world_to_screen(QVector3D(4.0F, 0.0F, 2.0F));

  place_formation_at(ground_screen);
  input_handler->on_formation_confirm();

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FALSE(patrol->patrolling);
  EXPECT_TRUE(patrol->waypoints.empty());
}

TEST_F(InputCommandHandlerTest, RightDoubleClickDoesNotBypassFormationPlacement) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* second = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(second, nullptr);
  selection_system->select_unit(unit->get_id());
  selection_system->select_unit(second->get_id());

  QPointF const ground_screen = world_to_screen(QVector3D(4.0F, 0.0F, 2.0F));

  place_formation_at(ground_screen);
  ASSERT_TRUE(input_handler->is_placing_formation());

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_FALSE(movement->get_has_target());

  input_handler->on_right_double_click(
      ground_screen.x(), ground_screen.y(), 1, viewport);

  EXPECT_TRUE(input_handler->is_placing_formation());
  EXPECT_FALSE(movement->get_has_target());

  input_handler->on_formation_confirm();

  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(InputCommandHandlerTest, RightDoubleClickEnablesRunModeAndDispatchesMove) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  QPointF const ground_screen = world_to_screen(QVector3D(4.0F, 0.0F, 2.0F));

  input_handler->on_right_double_click(
      ground_screen.x(), ground_screen.y(), 1, viewport);

  auto* stamina = unit->get_component<Engine::Core::StaminaComponent>();
  ASSERT_NE(stamina, nullptr);
  EXPECT_TRUE(stamina->run_requested);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FALSE(input_handler->is_placing_formation());
}

TEST_F(InputCommandHandlerTest, MinimapRightClickMovesSelectedUnitsToWorldPosition) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  input_handler->on_formation_command();
  ASSERT_TRUE(input_handler->is_placing_formation());
  input_handler->on_minimap_right_click(QVector3D(4.0F, 0.0F, 2.0F), 1);
  EXPECT_FALSE(input_handler->is_placing_formation());

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_NEAR(movement->get_goal_x(), 4.0F, 0.01F);
  EXPECT_NEAR(movement->get_goal_y(), 2.0F, 0.01F);
}

TEST_F(InputCommandHandlerTest, MinimapRightClickDoesNothingWithNoSelection) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  input_handler->on_minimap_right_click(QVector3D(4.0F, 0.0F, 2.0F), 1);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_FALSE(movement->get_has_target());
}

TEST_F(InputCommandHandlerTest, MinimapRightClickDoesNothingInSpectatorMode) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());

  input_handler->set_spectator_mode(true);
  input_handler->on_minimap_right_click(QVector3D(4.0F, 0.0F, 2.0F), 1);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_FALSE(movement->get_has_target());
}

TEST_F(InputCommandHandlerTest, MinimapRightClickMovesMultipleSelectedUnitsToTarget) {
  auto* unit1 = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* unit2 = create_unit(-1.0F, 0.0F, 1, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit1, nullptr);
  ASSERT_NE(unit2, nullptr);
  selection_system->select_unit(unit1->get_id());
  selection_system->select_unit(unit2->get_id());

  input_handler->on_minimap_right_click(QVector3D(4.0F, 0.0F, 2.0F), 1);

  auto* mv1 = unit1->get_component<Engine::Core::MovementComponent>();
  auto* mv2 = unit2->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(mv1, nullptr);
  ASSERT_NE(mv2, nullptr);
  EXPECT_TRUE(mv1->get_has_target());
  EXPECT_TRUE(mv2->get_has_target());
  EXPECT_FALSE(input_handler->is_placing_formation());
  EXPECT_FALSE(mv1->get_precise_arrival());
  EXPECT_FALSE(mv2->get_precise_arrival());
  EXPECT_EQ(Game::Formation::ArmyFormationRegistry::for_world(world).group_count(), 0U);
}

TEST_F(InputCommandHandlerTest, FormationSlotsKeepTheirMeaningAcrossSelections) {
  auto* archer = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* spearman = create_unit(-1.0F, 0.0F, 1, Game::Units::SpawnType::Spearman);
  ASSERT_NE(archer, nullptr);
  ASSERT_NE(spearman, nullptr);

  selection_system->select_unit(archer->get_id());
  selection_system->select_unit(spearman->get_id());
  QPointF const ground_screen = world_to_screen(QVector3D(4.0F, 0.0F, 2.0F));
  place_formation_at(ground_screen);
  ASSERT_TRUE(command_controller->formation().is_placing_formation());

  const QStringList mixed = command_controller->formation().formation_intents();
  EXPECT_EQ(mixed.size(), 10);
  EXPECT_EQ(mixed.at(0), QStringLiteral("faction_default"));
  EXPECT_EQ(mixed.at(1), QStringLiteral("line"));
  EXPECT_EQ(mixed.at(2), QStringLiteral("column"));

  input_handler->on_formation_cancel();

  auto* second_archer = create_unit(-4.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(second_archer, nullptr);
  selection_system->clear_selection();
  selection_system->select_unit(archer->get_id());
  selection_system->select_unit(second_archer->get_id());
  place_formation_at(ground_screen);

  EXPECT_EQ(command_controller->formation().formation_intents(), mixed);
}

TEST_F(InputCommandHandlerTest, FormationsTheSelectionCannotFieldCarryAReason) {
  auto* archer = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* second_archer = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(archer, nullptr);
  ASSERT_NE(second_archer, nullptr);
  selection_system->select_unit(archer->get_id());
  selection_system->select_unit(second_archer->get_id());

  QPointF const ground_screen = world_to_screen(QVector3D(4.0F, 0.0F, 2.0F));
  place_formation_at(ground_screen);

  const QString reason =
      command_controller->formation().formation_intent_unavailable_reason(
          QStringLiteral("encirclement"));
  EXPECT_FALSE(reason.isEmpty());

  EXPECT_TRUE(
      command_controller->formation()
          .formation_intent_unavailable_reason(QStringLiteral("faction_default"))
          .isEmpty());
}

TEST_F(InputCommandHandlerTest, DoctrineChoicesAreOfferedFromTheRegistryNotAFixedList) {
  const QVariantList options =
      command_controller->formation().formation_doctrine_options();
  ASSERT_GE(options.size(), 2);

  EXPECT_TRUE(options.at(0).toMap()[QStringLiteral("id")].toString().isEmpty());
  EXPECT_FALSE(options.at(0).toMap()[QStringLiteral("name")].toString().isEmpty());

  QStringList ids;
  for (const QVariant& entry : options) {
    const QVariantMap option = entry.toMap();
    EXPECT_FALSE(option[QStringLiteral("name")].toString().isEmpty());
    ids.append(option[QStringLiteral("id")].toString());
  }
  EXPECT_TRUE(ids.contains(QStringLiteral("rome")));
  EXPECT_TRUE(ids.contains(QStringLiteral("carthage")));
}

TEST_F(InputCommandHandlerTest, ThePlacementArrowPointsWhereTheUnitsEndUpFacing) {
  auto* first = create_unit(-3.0F, -6.0F, 1, Game::Units::SpawnType::Archer);
  auto* second = create_unit(-1.0F, -6.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  selection_system->select_unit(first->get_id());
  selection_system->select_unit(second->get_id());

  const QVector3D anchor(0.0F, 0.0F, 0.0F);
  QPointF const anchor_screen = world_to_screen(anchor);
  place_formation_at(anchor_screen);
  ASSERT_TRUE(command_controller->formation().is_placing_formation());

  const QVector3D orient_target(-6.0F, 0.0F, 0.0F);
  QPointF const orient_screen = world_to_screen(orient_target);
  input_handler->on_formation_drag_begin(
      anchor_screen.x(), anchor_screen.y(), viewport);
  input_handler->on_formation_drag_update(
      orient_screen.x(), orient_screen.y(), viewport);
  input_handler->on_formation_drag_end();

  // An army faces perpendicular to the line drawn with the left button.
  const float dragged_degrees = 0.0F;
  float const arrow_degrees =
      command_controller->formation().get_formation_facing_degrees();
  EXPECT_NEAR(arrow_degrees, dragged_degrees, 0.5F);
  EXPECT_NEAR(command_controller->formation().formation_preview().facing,
              arrow_degrees,
              0.001F);

  input_handler->on_formation_confirm();

  for (const auto* unit : {first, second}) {
    const auto* transform = unit->get_component<Engine::Core::TransformComponent>();
    ASSERT_NE(transform, nullptr);
    EXPECT_TRUE(transform->has_desired_yaw);
    EXPECT_NEAR(transform->desired_yaw, arrow_degrees, 0.5F);
  }
}

TEST_F(InputCommandHandlerTest, UntouchedPlacementFacesAwayFromTheUnitsThatMarch) {
  auto* first = create_unit(-1.0F, -6.0F, 1, Game::Units::SpawnType::Archer);
  auto* second = create_unit(1.0F, -6.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  selection_system->select_unit(first->get_id());
  selection_system->select_unit(second->get_id());

  QPointF const anchor_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  place_formation_at(anchor_screen);

  const QVector3D anchor =
      command_controller->formation().get_formation_placement_position();
  const QVector3D march(anchor.x() - 0.0F, 0.0F, anchor.z() - (-6.0F));
  float const march_degrees =
      std::atan2(march.x(), march.z()) * 180.0F / std::numbers::pi_v<float>;

  EXPECT_NEAR(command_controller->formation().get_formation_facing_degrees(),
              march_degrees,
              0.5F);

  input_handler->on_formation_confirm();

  const auto* transform = first->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  EXPECT_NEAR(transform->desired_yaw, march_degrees, 0.5F);
}

TEST_F(InputCommandHandlerTest, RightPressAttackPublishesFeedbackForTheClickedEnemy) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  auto* bystander = create_unit(3.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(enemy, nullptr);
  ASSERT_NE(bystander, nullptr);
  selection_system->select_unit(unit->get_id());
  auto& seen = capture_feedback();

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  EXPECT_TRUE(
      input_handler->on_right_press(enemy_screen.x(), enemy_screen.y(), 1, viewport));

  ASSERT_EQ(seen.size(), 1U);
  EXPECT_TRUE(seen.front().accepted());
  EXPECT_EQ(seen.front().kind, App::Core::OrderKind::Attack);
  EXPECT_EQ(seen.front().target, enemy->get_id());
  EXPECT_NE(seen.front().target, bystander->get_id());
}

TEST_F(InputCommandHandlerTest, RightPressOnEnemyWithBuildersOnlyIsRefusedAndConsumed) {
  auto* builder = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Builder);
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(builder, nullptr);
  ASSERT_NE(enemy, nullptr);
  selection_system->select_unit(builder->get_id());
  auto& seen = capture_feedback();

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  EXPECT_TRUE(
      input_handler->on_right_press(enemy_screen.x(), enemy_screen.y(), 1, viewport));
  EXPECT_FALSE(input_handler->is_placing_formation());

  ASSERT_EQ(seen.size(), 1U);
  EXPECT_TRUE(seen.front().rejected());
  EXPECT_EQ(seen.front().kind, App::Core::OrderKind::Attack);
  EXPECT_EQ(seen.front().target, enemy->get_id());
  EXPECT_FALSE(seen.front().reason.isEmpty());
  EXPECT_EQ(builder->get_component<Engine::Core::AttackTargetComponent>(), nullptr);
  auto* movement = builder->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_FALSE(movement->get_has_target());
}

TEST_F(InputCommandHandlerTest, RightClickOnGroundPublishesAMoveWithTheDestination) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());
  auto& seen = capture_feedback();

  QVector3D const destination(4.0F, 0.0F, 2.0F);
  QPointF const ground_screen = world_to_screen(destination);
  input_handler->on_right_click(ground_screen.x(), ground_screen.y(), 1, viewport);

  ASSERT_EQ(seen.size(), 1U);
  EXPECT_TRUE(seen.front().accepted());
  EXPECT_EQ(seen.front().kind, App::Core::OrderKind::Move);
  ASSERT_TRUE(seen.front().has_destination);
  EXPECT_NEAR(seen.front().destination.x(), destination.x(), 0.25F);
  EXPECT_NEAR(seen.front().destination.z(), destination.z(), 0.25F);
}

TEST_F(InputCommandHandlerTest, RightClickWithEmptySelectionPublishesNothing) {
  auto& seen = capture_feedback();

  input_handler->on_right_click(400.0, 300.0, 1, viewport);
  input_handler->on_minimap_right_click(QVector3D(2.0F, 0.0F, 2.0F), 1);
  EXPECT_FALSE(input_handler->on_right_press(400.0, 300.0, 1, viewport));

  EXPECT_TRUE(seen.empty());
}

TEST_F(InputCommandHandlerTest, AttackModeClickPublishesFeedbackAndResetsTheCursor) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(enemy, nullptr);
  selection_system->select_unit(unit->get_id());
  cursor_manager.set_mode(CursorMode::Attack);
  auto& seen = capture_feedback();

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  input_handler->on_attack_click(enemy_screen.x(), enemy_screen.y(), 1, viewport);

  EXPECT_EQ(cursor_manager.mode(), CursorMode::Normal);
  ASSERT_EQ(seen.size(), 1U);
  EXPECT_TRUE(seen.front().accepted());
  EXPECT_EQ(seen.front().target, enemy->get_id());
}

TEST_F(InputCommandHandlerTest, AttackModeClickOnGroundIssuesAttackMove) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* second = create_unit(-2.0F, 0.0F, 1, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(second, nullptr);
  selection_system->select_unit(unit->get_id());
  selection_system->select_unit(second->get_id());
  cursor_manager.set_mode(CursorMode::Attack);
  auto& seen = capture_feedback();

  QPointF const ground_screen = world_to_screen(QVector3D(4.0F, 0.0F, 2.0F));
  input_handler->on_attack_click(ground_screen.x(), ground_screen.y(), 1, viewport);

  EXPECT_EQ(cursor_manager.mode(), CursorMode::Normal);
  ASSERT_EQ(seen.size(), 1U);
  EXPECT_TRUE(seen.front().accepted());
  EXPECT_FALSE(input_handler->is_placing_formation());
  EXPECT_FALSE(input_handler->any_selected_in_formation_mode());
  EXPECT_EQ(Game::Formation::ArmyFormationRegistry::for_world(world).group_count(), 0U);
  for (auto* attacker : {unit, second}) {
    auto* intent = attacker->get_component<Engine::Core::PlayerOrderIntentComponent>();
    ASSERT_NE(intent, nullptr);
    EXPECT_EQ(intent->kind, Engine::Core::PlayerOrderIntentKind::AttackMove);
    EXPECT_FALSE(intent->keeps_to_the_walk());
    EXPECT_EQ(attacker->get_component<Engine::Core::AttackTargetComponent>(), nullptr);
    ASSERT_TRUE(intent->destination.has_value());
    EXPECT_TRUE(intent->destination->shared) << "they find their places on arrival";
  }
}

TEST_F(InputCommandHandlerTest, MinimapRightClickPublishesMoveFeedback) {
  auto* unit = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);
  selection_system->select_unit(unit->get_id());
  auto& seen = capture_feedback();

  input_handler->on_minimap_right_click(QVector3D(5.0F, 0.0F, 5.0F), 1);

  ASSERT_EQ(seen.size(), 1U);
  EXPECT_TRUE(seen.front().accepted());
  EXPECT_EQ(seen.front().kind, App::Core::OrderKind::Move);
  EXPECT_EQ(seen.front().destination, QVector3D(5.0F, 0.0F, 5.0F));
}

TEST_F(InputCommandHandlerTest, ClickingAnEnemyInspectsItInsteadOfSelectingIt) {
  auto* mine = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(mine, nullptr);
  ASSERT_NE(enemy, nullptr);
  selection_system->select_unit(mine->get_id());

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  input_handler->on_click_select(
      enemy_screen.x(), enemy_screen.y(), false, 1, viewport);

  EXPECT_TRUE(selection_system->get_selected_units().empty())
      << "inspecting an enemy replaces the own selection, it is not a multiselect";
  EXPECT_EQ(selection_system->inspected_entity(), enemy->get_id());
}

TEST_F(InputCommandHandlerTest, ABuilderInTheBarracksYardIsPickedBeforeTheBarracks) {
  auto* barracks = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Barracks);
  ASSERT_NE(barracks, nullptr);
  barracks->add_component<Engine::Core::BuildingComponent>();
  auto* builder = create_unit(0.8F, 0.0F, 1, Game::Units::SpawnType::Builder);
  ASSERT_NE(builder, nullptr);

  QPointF const barracks_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  QPointF const builder_screen = world_to_screen(QVector3D(0.8F, 0.0F, 0.0F));

  QPointF const click = builder_screen + (barracks_screen - builder_screen) * 0.7;
  ASSERT_LT(QLineF(click, builder_screen).length(), 30.0)
      << "the click must still be inside the builder's pick radius";
  ASSERT_LT(QLineF(click, barracks_screen).length(),
            QLineF(click, builder_screen).length())
      << "the barracks pivot must be the nearer of the two";

  input_handler->on_click_select(click.x(), click.y(), false, 1, viewport);

  ASSERT_EQ(selection_system->get_selected_units().size(), 1U);
  EXPECT_EQ(selection_system->get_selected_units().front(), builder->get_id());
}

TEST_F(InputCommandHandlerTest, ClickingTheBarracksAwayFromAnyUnitStillSelectsIt) {
  auto* barracks = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Barracks);
  ASSERT_NE(barracks, nullptr);
  barracks->add_component<Engine::Core::BuildingComponent>();
  auto* builder = create_unit(6.0F, 0.0F, 1, Game::Units::SpawnType::Builder);
  ASSERT_NE(builder, nullptr);

  QPointF const screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  input_handler->on_click_select(screen.x(), screen.y(), false, 1, viewport);

  ASSERT_EQ(selection_system->get_selected_units().size(), 1U);
  EXPECT_EQ(selection_system->get_selected_units().front(), barracks->get_id());
}

TEST_F(InputCommandHandlerTest, ClickingAnEnemyBuildingInspectsIt) {
  auto* barracks = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Barracks);
  ASSERT_NE(barracks, nullptr);
  barracks->add_component<Engine::Core::BuildingComponent>();

  QPointF const screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  input_handler->on_click_select(screen.x(), screen.y(), false, 1, viewport);

  EXPECT_EQ(selection_system->inspected_entity(), barracks->get_id());
}

TEST_F(InputCommandHandlerTest, SelectingOwnUnitsClearsTheInspectedEnemy) {
  auto* mine = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(mine, nullptr);
  ASSERT_NE(enemy, nullptr);
  selection_system->set_inspected_entity(enemy->get_id());

  QPointF const mine_screen = world_to_screen(QVector3D(-3.0F, 0.0F, 0.0F));
  input_handler->on_click_select(mine_screen.x(), mine_screen.y(), false, 1, viewport);

  ASSERT_EQ(selection_system->get_selected_units().size(), 1U);
  EXPECT_EQ(selection_system->get_selected_units().front(), mine->get_id());
  EXPECT_EQ(selection_system->inspected_entity(), 0U);
}

TEST_F(InputCommandHandlerTest, ClickingEmptyGroundClearsTheInspectedEnemy) {
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(enemy, nullptr);
  selection_system->set_inspected_entity(enemy->get_id());

  QPointF const ground_screen = world_to_screen(QVector3D(6.0F, 0.0F, 6.0F));
  input_handler->on_click_select(
      ground_screen.x(), ground_screen.y(), false, 1, viewport);

  EXPECT_EQ(selection_system->inspected_entity(), 0U);
}

TEST_F(InputCommandHandlerTest, ShiftClickingAnEnemyDoesNotInspectOrDeselect) {
  auto* mine = create_unit(-3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(mine, nullptr);
  ASSERT_NE(enemy, nullptr);
  selection_system->select_unit(mine->get_id());

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  input_handler->on_click_select(enemy_screen.x(), enemy_screen.y(), true, 1, viewport);

  ASSERT_EQ(selection_system->get_selected_units().size(), 1U);
  EXPECT_EQ(selection_system->inspected_entity(), 0U);
}

TEST_F(InputCommandHandlerTest, TheInspectFilterCanVetoHiddenEnemies) {
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(enemy, nullptr);
  selection_controller->set_inspect_filter(
      [](Engine::Core::EntityID) { return false; });

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  input_handler->on_click_select(
      enemy_screen.x(), enemy_screen.y(), false, 1, viewport);

  EXPECT_EQ(selection_system->inspected_entity(), 0U);
}

TEST_F(InputCommandHandlerTest, DeadEnemiesCannotBeInspected) {
  auto* enemy = create_unit(0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(enemy, nullptr);
  enemy->get_component<Engine::Core::UnitComponent>()->health = 0;

  QPointF const enemy_screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  input_handler->on_click_select(
      enemy_screen.x(), enemy_screen.y(), false, 1, viewport);

  EXPECT_EQ(selection_system->inspected_entity(), 0U);
}

TEST_F(InputCommandHandlerTest, CtrlNumberStoresOnlyLiveOwnUnitsInTheGroup) {
  auto* a = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* b = create_unit(1.0F, 0.0F, 1, Game::Units::SpawnType::Spearman);
  auto* enemy = create_unit(2.0F, 0.0F, 2, Game::Units::SpawnType::Archer);
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  ASSERT_NE(enemy, nullptr);
  a->get_component<Engine::Core::UnitComponent>()->health = 10;
  b->get_component<Engine::Core::UnitComponent>()->health = 10;
  enemy->get_component<Engine::Core::UnitComponent>()->health = 10;
  selection_system->select_unit(a->get_id());
  selection_system->select_unit(b->get_id());
  selection_system->select_unit(enemy->get_id());

  EXPECT_EQ(input_handler->assign_control_group(1, 1), 2);
  EXPECT_EQ(selection_system->control_group(1),
            (std::vector<Engine::Core::EntityID>{a->get_id(), b->get_id()}));

  selection_system->clear_selection();
  EXPECT_EQ(input_handler->assign_control_group(1, 1), 0)
      << "storing an empty selection clears the group";
  EXPECT_TRUE(selection_system->control_group(1).empty());
}

TEST_F(InputCommandHandlerTest, RecallingAGroupReplacesOrExtendsTheSelection) {
  auto* a = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* b = create_unit(1.0F, 0.0F, 1, Game::Units::SpawnType::Spearman);
  auto* c = create_unit(3.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  for (auto* entity : {a, b, c}) {
    ASSERT_NE(entity, nullptr);
    entity->get_component<Engine::Core::UnitComponent>()->health = 10;
  }
  selection_system->select_unit(a->get_id());
  selection_system->select_unit(b->get_id());
  ASSERT_EQ(input_handler->assign_control_group(4, 1), 2);

  selection_system->clear_selection();
  selection_system->select_unit(c->get_id());
  ASSERT_TRUE(input_handler->recall_control_group(4, false, 1));
  EXPECT_EQ(selection_system->get_selected_units(),
            (std::vector<Engine::Core::EntityID>{a->get_id(), b->get_id()}));

  selection_system->clear_selection();
  selection_system->select_unit(c->get_id());
  ASSERT_TRUE(input_handler->recall_control_group(4, true, 1));
  EXPECT_EQ(
      selection_system->get_selected_units(),
      (std::vector<Engine::Core::EntityID>{c->get_id(), a->get_id(), b->get_id()}));
}

TEST_F(InputCommandHandlerTest, TheDeadDropOutOfAControlGroup) {
  auto* a = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* b = create_unit(1.0F, 0.0F, 1, Game::Units::SpawnType::Spearman);
  for (auto* entity : {a, b}) {
    ASSERT_NE(entity, nullptr);
    entity->get_component<Engine::Core::UnitComponent>()->health = 10;
  }
  selection_system->select_unit(a->get_id());
  selection_system->select_unit(b->get_id());
  ASSERT_EQ(input_handler->assign_control_group(2, 1), 2);

  a->get_component<Engine::Core::UnitComponent>()->health = 0;
  selection_system->clear_selection();
  ASSERT_TRUE(input_handler->recall_control_group(2, false, 1));
  EXPECT_EQ(selection_system->get_selected_units(),
            (std::vector<Engine::Core::EntityID>{b->get_id()}));
  EXPECT_EQ(selection_system->control_group(2),
            (std::vector<Engine::Core::EntityID>{b->get_id()}));

  b->get_component<Engine::Core::UnitComponent>()->health = 0;
  selection_system->clear_selection();
  EXPECT_FALSE(input_handler->recall_control_group(2, false, 1))
      << "a wiped-out group has nothing to recall";
  EXPECT_TRUE(selection_system->get_selected_units().empty());
  EXPECT_TRUE(selection_system->control_group(2).empty());
}

TEST_F(InputCommandHandlerTest, SpectatorsHaveNoControlGroups) {
  auto* a = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(a, nullptr);
  a->get_component<Engine::Core::UnitComponent>()->health = 10;
  selection_system->select_unit(a->get_id());
  input_handler->set_spectator_mode(true);
  EXPECT_EQ(input_handler->assign_control_group(1, 1), 0);
  EXPECT_FALSE(input_handler->recall_control_group(1, false, 1));
  input_handler->set_spectator_mode(false);
}

TEST_F(InputCommandHandlerTest, SelectIdleBuildersTakesOnlyBuildersWithNoJob) {
  auto* idle = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Builder);
  auto* building = create_unit(2.0F, 0.0F, 1, Game::Units::SpawnType::Builder);
  auto* gathering = create_unit(4.0F, 0.0F, 1, Game::Units::SpawnType::Builder);
  auto* enemy = create_unit(6.0F, 0.0F, 2, Game::Units::SpawnType::Builder);
  auto* archer = create_unit(8.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  for (auto* entity : {idle, building, gathering, enemy, archer}) {
    ASSERT_NE(entity, nullptr);
    entity->get_component<Engine::Core::UnitComponent>()->health = 10;
  }
  idle->add_component<Engine::Core::BuilderProductionComponent>();
  auto* site = building->add_component<Engine::Core::BuilderProductionComponent>();
  site->has_construction_site = true;
  site->product_type = "home";
  auto* gather = gathering->add_component<Engine::Core::BuilderProductionComponent>();
  gather->auto_gather = true;
  enemy->add_component<Engine::Core::BuilderProductionComponent>();
  selection_system->select_unit(archer->get_id());

  EXPECT_EQ(input_handler->select_idle_builders(1), 1);
  EXPECT_EQ(selection_system->get_selected_units(),
            (std::vector<Engine::Core::EntityID>{idle->get_id()}))
      << "a builder raising a Home or hauling wood is not idle, and neither is "
         "the enemy's";

  idle->get_component<Engine::Core::BuilderProductionComponent>()
      ->has_construction_site = true;
  idle->get_component<Engine::Core::BuilderProductionComponent>()->product_type =
      "home";
  EXPECT_EQ(input_handler->select_idle_builders(1), 0);
  EXPECT_EQ(selection_system->get_selected_units().size(), 1U)
      << "with nobody idle the selection must be left alone";

  gather->report_fault(Engine::Core::BuilderTaskFault::TargetLost);
  EXPECT_EQ(input_handler->select_idle_builders(1), 1);
  EXPECT_EQ(selection_system->get_selected_units(),
            (std::vector<Engine::Core::EntityID>{gathering->get_id()}))
      << "a crew that finds nothing left to gather stands idle";
}

TEST_F(InputCommandHandlerTest, TheControlGroupStripCountsOnlyTheLivingAndOwned) {
  auto* a = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  auto* b = create_unit(1.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  a->get_component<Engine::Core::UnitComponent>()->health = 10;
  b->get_component<Engine::Core::UnitComponent>()->health = 10;
  selection_system->select_unit(a->get_id());
  selection_system->select_unit(b->get_id());
  ASSERT_EQ(input_handler->assign_control_group(3, 1), 2);

  EXPECT_EQ(selection_controller->control_group_size(3, 1), 2);
  EXPECT_EQ(selection_controller->control_group_size(4, 1), 0);
  EXPECT_EQ(selection_controller->control_group_size(3, 2), 0);

  a->get_component<Engine::Core::UnitComponent>()->health = 0;
  EXPECT_EQ(selection_controller->control_group_size(3, 1), 1)
      << "a dead squad must drop out of the strip without a recall";
  EXPECT_EQ(selection_system->control_group(3).size(), 2U)
      << "reading the strip must not rewrite the group";
}

TEST_F(InputCommandHandlerTest, ACapturedBuildingLeavesTheSelection) {
  auto* barracks = create_unit(0.0F, 0.0F, 1, Game::Units::SpawnType::Barracks);
  auto* archer = create_unit(2.0F, 0.0F, 1, Game::Units::SpawnType::Archer);
  ASSERT_NE(barracks, nullptr);
  ASSERT_NE(archer, nullptr);
  barracks->get_component<Engine::Core::UnitComponent>()->health = 100;
  archer->get_component<Engine::Core::UnitComponent>()->health = 10;
  selection_system->select_unit(barracks->get_id());
  selection_system->select_unit(archer->get_id());

  barracks->get_component<Engine::Core::UnitComponent>()->owner_id = 2;
  Game::Selection::sanitize_selection(&world, selection_system, 1);

  EXPECT_EQ(selection_system->get_selected_units(),
            (std::vector<Engine::Core::EntityID>{archer->get_id()}))
      << "the recruit panel kept listing a barracks the player had lost";
}

TEST_F(InputCommandHandlerTest,
       RightClickGroundIgnoresSelectedBuildingWithoutAttachingMovement) {
  auto* barracks = world.create_entity();
  ASSERT_NE(barracks, nullptr);
  barracks->add_component<Engine::Core::TransformComponent>(-2.0F, 0.0F, 0.0F);
  auto* unit = barracks->add_component<Engine::Core::UnitComponent>();
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Barracks;
  unit->health = 2000;
  unit->max_health = 2000;
  barracks->add_component<Engine::Core::BuildingComponent>();

  selection_system->select_unit(barracks->get_id());
  QPointF const target_screen = world_to_screen(QVector3D(3.0F, 0.0F, 2.0F));

  EXPECT_FALSE(
      input_handler->on_right_press(target_screen.x(), target_screen.y(), 1, viewport));
  input_handler->on_right_click(target_screen.x(), target_screen.y(), 1, viewport);
  input_handler->on_right_double_click(
      target_screen.x(), target_screen.y(), 1, viewport);
  input_handler->on_minimap_right_click(QVector3D(3.0F, 0.0F, 2.0F), 1);

  EXPECT_EQ(barracks->get_component<Engine::Core::MovementComponent>(), nullptr)
      << "a right-click with only a building selected must never attach movement";

  Game::Command::Command move_cmd;
  move_cmd.owner_id = 1;
  move_cmd.source = Game::Command::Source::LocalPlayer;
  move_cmd.payload = Game::Command::Move{.units = {barracks->get_id()},
                                         .targets = {QVector3D(3.0F, 0.0F, 2.0F)}};
  EXPECT_EQ(Game::Command::validate(world, move_cmd).rejection,
            Game::Command::Rejection::NoSubjects);

  Game::Systems::CommandService::move_unit(
      world, barracks->get_id(), QVector3D(3.0F, 0.0F, 2.0F));
  EXPECT_EQ(barracks->get_component<Engine::Core::MovementComponent>(), nullptr);
  EXPECT_EQ(Game::Systems::classify_unit_activity(*barracks).kind,
            Game::Systems::ActivityKind::Idle);
}

} // namespace
