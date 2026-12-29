#include <cmath>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>
#include <string>

#include "app/commander/commander_control_controller.h"
#include "app/commander/commander_mode_coordinator.h"
#include "app/commander/rally_placement.h"
#include "game/command/command_handlers.h"
#include "game/commander/commander_defence.h"
#include "game/core/commander_climb.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/commander_system.h"
#include "game/systems/movement/body_contact_system.h"
#include "game/systems/movement/movement_pipeline.h"
#include "game/systems/movement/route_follow_system_gate.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/stamina_system.h"
#include "scene/camera.h"

namespace {

auto find_repo_root() -> std::filesystem::path {
  auto path = std::filesystem::path(__FILE__).parent_path();
  while (!path.empty()) {
    if (std::filesystem::exists(path / "CMakeLists.txt") &&
        std::filesystem::exists(path / "ui" / "qml" / "GameView.qml")) {
      return path;
    }
    const auto parent = path.parent_path();
    if (parent == path) {
      break;
    }
    path = parent;
  }
  return std::filesystem::current_path();
}

auto read_text(const std::filesystem::path& path) -> std::string {
  std::ifstream input(path);
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

auto contains(const std::string& text, const std::string& needle) -> bool {
  return text.find(needle) != std::string::npos;
}

using App::Core::CommanderModeCoordinator;
using App::Core::CommanderModeState;

TEST(CommanderModeTransitionTest, EnteringIsAThreeStepTransitionOwnedByTheCoordinator) {
  CommanderModeCoordinator coordinator;
  EXPECT_EQ(coordinator.state(), CommanderModeState::Inactive);
  EXPECT_FALSE(coordinator.is_active());
  EXPECT_FALSE(coordinator.is_transitioning());

  ASSERT_TRUE(coordinator.begin_enter());
  EXPECT_EQ(coordinator.state(), CommanderModeState::Entering);
  EXPECT_FALSE(coordinator.is_active());
  EXPECT_TRUE(coordinator.is_transitioning());

  coordinator.complete_transition();
  EXPECT_EQ(coordinator.state(), CommanderModeState::Active);
  EXPECT_TRUE(coordinator.is_active());
  EXPECT_FALSE(coordinator.is_transitioning());
}

TEST(CommanderModeTransitionTest, ASecondEnterCannotStartWhileOneIsUnderway) {
  CommanderModeCoordinator coordinator;
  ASSERT_TRUE(coordinator.begin_enter());
  EXPECT_FALSE(coordinator.begin_enter());
  coordinator.complete_transition();
  EXPECT_FALSE(coordinator.begin_enter());
}

TEST(CommanderModeTransitionTest, ExitOnlyStartsFromAnActiveMode) {
  CommanderModeCoordinator coordinator;
  EXPECT_FALSE(coordinator.begin_exit());

  ASSERT_TRUE(coordinator.begin_enter());
  EXPECT_FALSE(coordinator.begin_exit());
  coordinator.complete_transition();

  ASSERT_TRUE(coordinator.begin_exit());
  EXPECT_EQ(coordinator.state(), CommanderModeState::Exiting);
  coordinator.complete_transition();
  EXPECT_EQ(coordinator.state(), CommanderModeState::Inactive);
}

TEST(CommanderModeTransitionTest, AnAbortedEntryLeavesTheModeInactive) {
  CommanderModeCoordinator coordinator;
  ASSERT_TRUE(coordinator.begin_enter());
  coordinator.abort_transition();
  EXPECT_EQ(coordinator.state(), CommanderModeState::Inactive);

  ASSERT_TRUE(coordinator.begin_enter());
  coordinator.complete_transition();
  ASSERT_TRUE(coordinator.begin_exit());
  coordinator.abort_transition();
  EXPECT_EQ(coordinator.state(), CommanderModeState::Active);
}

TEST(CommanderModeTransitionTest, EveryStateHasAStableName) {
  EXPECT_STREQ(App::Core::to_string(CommanderModeState::Inactive), "inactive");
  EXPECT_STREQ(App::Core::to_string(CommanderModeState::Entering), "entering");
  EXPECT_STREQ(App::Core::to_string(CommanderModeState::Active), "active");
  EXPECT_STREQ(App::Core::to_string(CommanderModeState::Exiting), "exiting");
}

TEST(CommanderModeTransitionTest, ModeSignalsAreEmittedOnceTheTransitionIsFinished) {
  const auto source =
      read_text(find_repo_root() / "app" / "viewmodels" / "commander_view_model.cpp");
  ASSERT_FALSE(source.empty());

  EXPECT_TRUE(contains(source, "if (!m_mode.begin_enter())"));
  EXPECT_TRUE(contains(source, "m_mode.complete_transition();"));
  EXPECT_TRUE(contains(source, "m_mode.abort_transition();"));
  EXPECT_TRUE(contains(source, "void CommanderViewModel::emit_mode_signal_changes"));

  EXPECT_FALSE(contains(source, R"(  m_game_mode = GameMode::Rgb;)"));
  EXPECT_FALSE(
      contains(source, "  m_game_mode = GameMode::Rts;\n  emit game_mode_changed();"));
  EXPECT_FALSE(
      contains(source, "  m_game_mode = GameMode::Rpg;\n  emit game_mode_changed();"));
}

TEST(CommanderModeTransitionTest, QmlReadsTheCoordinatorStateInsteadOfPairedFlags) {
  const auto root = find_repo_root();
  for (const char* name : {"GameView.qml", "HUD.qml", "Main.qml"}) {
    const auto source = read_text(root / "ui" / "qml" / name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_FALSE(contains(source, R"(game.commander.control_mode === "commander")"))
        << name << " still infers commander mode from control_mode";
    EXPECT_TRUE(contains(source, R"(game.commander.mode_state === "active")") ||
                contains(source, R"(game.commander.mode_state !== "active")"))
        << name << " never reads the coordinator state";
  }
}

} // namespace

TEST(CommanderModeTransitionTest, ARallyInDirectControlNeedsNoCursorPlacement) {
  Game::Session::SessionContext session;
  auto& world = session.world();
  world.set_presentation_enabled(false);
  auto* commander = world.create_entity();
  commander->add_component<Engine::Core::TransformComponent>(3.0F, 0.0F, 4.0F);
  auto* unit =
      commander->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  unit->owner_id = 1;
  auto* data = commander->add_component<Engine::Core::CommanderComponent>();
  data->fpv_controlled = true;

  // The direct order has no cursor or viewport dependency.
  EXPECT_TRUE(App::Core::RallyPlacement::rally_at_feet(world, *commander, 1));
  EXPECT_TRUE(data->fpv_controlled)
      << "the commander keeps control until the order applies";
}

namespace {
class CommanderModeResourcesTest : public ::testing::Test {
protected:
  void SetUp() override {
    commander = session.world().create_entity();
    commander->add_component<Engine::Core::TransformComponent>();
    auto* unit = commander->add_component<Engine::Core::UnitComponent>();
    unit->owner_id = 1;
    unit->health = 40;
    unit->max_health = 100;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    commander->add_component<Engine::Core::MovementComponent>();
    commander->add_component<Engine::Core::CommanderComponent>();
    stamina = commander->add_component<Engine::Core::StaminaComponent>();
    guard = commander->add_component<Engine::Core::CommanderGuardComponent>();
  }
  auto context() -> App::Core::CommanderModeContext {
    return {.world = &session.world(),
            .commander = commander,
            .commander_camera = &camera,
            .commander_control = &controller,
            .controlled_commander_id = commander->get_id(),
            .local_owner_id = 1};
  }
  Game::Session::SessionContext session;
  Engine::Core::Entity* commander{};
  Engine::Core::StaminaComponent* stamina{};
  Engine::Core::CommanderGuardComponent* guard{};
  CommanderControlController controller;
  Render::GL::Camera camera;
  App::Core::CommanderModeCoordinator coordinator;
};

TEST_F(CommanderModeResourcesTest, FirstEntryDoesNotRefillASpentPool) {
  stamina->max_stamina = 100.0F;
  stamina->stamina = 12.0F;
  stamina->regen_delay_remaining = 0.6F;
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
  EXPECT_FLOAT_EQ(stamina->stamina, 12.0F);
  EXPECT_FLOAT_EQ(stamina->regen_delay_remaining, 0.6F);
  EXPECT_GE(stamina->max_stamina, 100.0F);
}

TEST_F(CommanderModeResourcesTest, RepeatedSwitchesCannotEraseCombatDebt) {
  stamina->stamina = 17.0F;
  stamina->regen_delay_remaining = 0.6F;
  guard->guard_break_remaining = 0.8F;
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  data->posture = 90.0F;
  data->second_wind_cooldown_remaining = 12.0F;
  data->punish_window_remaining = 0.9F;
  for (int cycle = 0; cycle < 100; ++cycle) {
    ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
    EXPECT_FLOAT_EQ(data->punish_window_remaining, 0.9F)
        << "taking control must not close an opening the enemy earned";
    static_cast<void>(coordinator.exit_commander_control_mode(context()));
    EXPECT_FLOAT_EQ(stamina->stamina, 17.0F);
    EXPECT_FLOAT_EQ(stamina->regen_delay_remaining, 0.6F);
    EXPECT_FLOAT_EQ(guard->guard_break_remaining, 0.8F);
    EXPECT_FLOAT_EQ(data->posture, 90.0F);
    EXPECT_FLOAT_EQ(data->second_wind_cooldown_remaining, 12.0F);
    EXPECT_FLOAT_EQ(data->punish_window_remaining, 0.9F)
        << "leaving control must not close an opening the enemy earned";
    EXPECT_EQ(commander->get_component<Engine::Core::UnitComponent>()->health, 40);
  }
}

TEST_F(CommanderModeResourcesTest, SwitchingDoesNotStartStaminaRecoveryEarly) {
  stamina->stamina = 40.0F;
  stamina->spend(20.0F);
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
  Game::Systems::StaminaSystem system;
  system.update(&session.world(), 0.25F);
  EXPECT_FLOAT_EQ(stamina->stamina, 20.0F);
  EXPECT_FLOAT_EQ(stamina->regen_delay_remaining, 0.5F);
  static_cast<void>(coordinator.exit_commander_control_mode(context()));
  system.update(&session.world(), 0.25F);
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
  EXPECT_FLOAT_EQ(stamina->stamina, 20.0F);
  EXPECT_FLOAT_EQ(stamina->regen_delay_remaining, 0.25F);
  system.update(&session.world(), 0.3F);
  EXPECT_GT(stamina->stamina, 20.0F);
}

TEST_F(CommanderModeResourcesTest, AHandoffLeavesNoAirborneStateToCutTheNextJump) {
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  for (bool const entering : {true, false}) {
    data->jump_active = true;
    data->jump_height_offset = 0.4F;
    data->airborne_velocity = -11.0F;
    data->dive_attack_active = true;
    if (entering) {
      ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
    } else {
      static_cast<void>(coordinator.exit_commander_control_mode(context()));
    }
    EXPECT_FALSE(data->jump_active) << "entering=" << entering;
    EXPECT_FLOAT_EQ(data->jump_height_offset, 0.0F) << "entering=" << entering;
    EXPECT_FLOAT_EQ(data->airborne_velocity, 0.0F) << "entering=" << entering;
    EXPECT_FALSE(data->dive_attack_active)
        << "a stale dive shortens the next jump; entering=" << entering;
  }
}

TEST_F(CommanderModeResourcesTest, AColumnBelowCannotPushSomeoneOffAClimbOrRoof) {
  Game::Session::ScopedSession const scope(session);
  Game::Systems::NavGrid::initialize(32, 32);
  auto& world = session.world();
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
  auto* horse = world.create_entity();
  horse->add_component<Engine::Core::TransformComponent>(0.1F, 0.0F, 0.0F);
  auto* unit = horse->add_component<Engine::Core::UnitComponent>();
  unit->health = 100;
  // A friend would pass him wherever he stands.
  unit->owner_id = 2;
  unit->spawn_type = Game::Units::SpawnType::HorseArcher;
  horse->add_component<Engine::Core::MovementComponent>();
  horse->add_component<Engine::Core::MovementFactsComponent>()->desired.valid = true;

  Game::Systems::BodyContactSystem contact;
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  commander->add_component<Engine::Core::CommanderClimbComponent>();
  data->jump_active = true;
  data->jump_height_offset = 0.3F;
  contact.update(&world, 0.05F);
  EXPECT_EQ(contact.diagnostics().pairs_resolved, 0U);

  commander->remove_component<Engine::Core::CommanderClimbComponent>();
  data->jump_active = false;
  data->jump_height_offset = 3.0F;
  contact.update(&world, 0.05F);
  EXPECT_EQ(contact.diagnostics().pairs_resolved, 0U);
  EXPECT_FLOAT_EQ(
      commander->get_component<Engine::Core::TransformComponent>()->position.x, 0.0F);

  data->jump_height_offset = 0.0F;
  contact.update(&world, 0.05F);
  EXPECT_EQ(contact.diagnostics().pairs_resolved, 1U);
}

TEST_F(CommanderModeResourcesTest, TheManYouLeadStopsAtTheFlankOfABeastOrAnEngine) {
  Game::Session::ScopedSession const scope(session);
  Game::Systems::NavGrid::initialize(32, 32);
  auto& world = session.world();
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
  auto* man = commander->get_component<Engine::Core::TransformComponent>();
  auto* beast = world.create_entity();
  auto* body = beast->add_component<Engine::Core::TransformComponent>(0.3F, 0.0F, 0.2F);
  body->scale = {2.0F, 2.0F, 2.0F};
  auto* unit = beast->add_component<Engine::Core::UnitComponent>();
  unit->health = 100;
  unit->owner_id = 2;
  beast->add_component<Engine::Core::MovementComponent>();
  beast->add_component<Engine::Core::MovementFactsComponent>();
  // Fighting it must not excuse him from its body.
  commander->add_component<Engine::Core::AttackTargetComponent>()->target_id =
      beast->get_id();

  Game::Systems::BodyContactSystem contact;
  for (auto const type : {Game::Units::SpawnType::Elephant,
                          Game::Units::SpawnType::Catapult,
                          Game::Units::SpawnType::SiegeTower}) {
    unit->spawn_type = type;
    man->position.x = 0.0F;
    man->position.z = 0.0F;
    for (int tick = 0; tick < 30; ++tick) {
      contact.update(&world, 1.0F / 60.0F);
    }
    EXPECT_GT(std::hypot(man->position.x - 0.3F, man->position.z - 0.2F), 0.7F)
        << "he fights from inside spawn type " << static_cast<int>(type);
    EXPECT_FLOAT_EQ(body->position.x, 0.3F) << "one man shoved it aside";
    float const settled = man->position.x;
    contact.update(&world, 1.0F / 60.0F);
    EXPECT_NEAR(man->position.x, settled, 1.0e-3F) << "he jitters at its flank";
  }
}

TEST_F(CommanderModeResourcesTest, HandingBackALowFloorKeepsFeetOnIt) {
  Game::Session::ScopedSession const scope(session);
  Game::Systems::NavGrid::initialize(32, 32);
  auto& world = session.world();
  Game::Systems::BuildingFootprint hall(
      0.0F, 0.0F, 3.0F, 3.0F, 1, world.create_entity()->get_id());
  hall.roof = {.eave = 3.0F,
               .arcade = 3.0F,
               .arcade_floor = 0.2F,
               .arcade_ceiling = 2.0F};
  session.building_collision().register_footprint(hall);
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
  EXPECT_FLOAT_EQ(data->jump_height_offset, 0.2F);
  static_cast<void>(coordinator.exit_commander_control_mode(context()));
  EXPECT_FLOAT_EQ(data->jump_height_offset, 0.2F);
  Game::Systems::CommanderSystem commands;
  commands.update(&world, 0.05F);
  EXPECT_FALSE(data->jump_active);
  EXPECT_FLOAT_EQ(data->jump_height_offset, 0.2F);
  commander->get_component<Engine::Core::TransformComponent>()->position.x = 4.0F;
  commands.update(&world, 0.05F);
  EXPECT_FLOAT_EQ(data->jump_height_offset, 0.0F);
}

TEST_F(CommanderModeResourcesTest, ReleasingALedgeClearsTheFacadeBeforeFalling) {
  Game::Session::ScopedSession const scope(session);
  Game::Systems::NavGrid::initialize(32, 32);
  auto& world = session.world();
  auto const id = commander->get_id();
  session.building_collision().register_footprint(
      {0.0F, 0.0F, 4.0F, 4.0F, 1, world.create_entity()->get_id()});
  commander->get_component<Engine::Core::UnitComponent>()->speed = 2.0F;
  ASSERT_TRUE(coordinator.enter_commander_control_mode(context()).entered);
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  data->jump_active = true;
  data->jump_height_offset = 3.0F;
  commander->add_component<Engine::Core::CommanderClimbComponent>()->elapsed = 0.8F;
  Game::Command::handlers::apply_commander_ability(
      world,
      {.commander = id,
       .ability = Game::Command::CommanderAbility::FlagRally,
       .target = QVector3D(7.0F, 0.0F, 0.0F)});
  ASSERT_TRUE(data->fpv_controlled);
  EXPECT_FALSE(data->flag_rally_in_progress);
  static_cast<void>(coordinator.exit_commander_control_mode(context()));
  EXPECT_FALSE(data->fpv_controlled);
  EXPECT_FALSE(world.has<Engine::Core::CommanderClimbComponent>(id));
  auto const on_ground = [&] {
    auto const& pos = world.try_get<Engine::Core::TransformComponent>(id)->position;
    return Game::Systems::is_movement_point_allowed({pos.x, 0.0F, pos.z}, *commander);
  };
  ASSERT_FALSE(on_ground());
  Game::Systems::CommanderSystem commands;
  Game::Systems::MovementPipeline movement;
  bool fell = false;
  for (int tick = 0; tick < 100; ++tick) {
    movement.update(&world, 0.05F);
    commands.update(&world, 0.05F);
    if (!on_ground()) {
      EXPECT_FLOAT_EQ(data->jump_height_offset, 3.0F);
      EXPECT_FALSE(data->jump_active);
    }
    fell |= data->jump_active;
  }
  EXPECT_TRUE(on_ground());
  EXPECT_TRUE(fell);
  EXPECT_FALSE(data->jump_active);
  EXPECT_FLOAT_EQ(data->jump_height_offset, 0.0F);
}

TEST_F(CommanderModeResourcesTest, CombatTimersHaveOneSimulationOwnerInBothModes) {
  Game::Systems::CommanderSystem system;
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  for (bool controlled : {false, true}) {
    SCOPED_TRACE(controlled ? "direct control" : "army view");
    data->fpv_controlled = controlled;
    data->shield_bash_cooldown_remaining = 3.0F;
    data->vanguard_rush_cooldown_remaining = 4.5F;
    data->second_wind_cooldown_remaining = 8.0F;
    data->punish_window_remaining = 0.75F;
    data->posture = 60.0F;
    guard->active = false;
    if (controlled) {

      Game::Commander::CommanderDefence::advance_upkeep(*commander, true, 0.25F);
      EXPECT_FLOAT_EQ(data->posture, 60.0F);
      EXPECT_FLOAT_EQ(data->punish_window_remaining, 0.75F);
    }
    system.update(&session.world(), 0.25F);
    EXPECT_FLOAT_EQ(data->shield_bash_cooldown_remaining, 2.75F);
    EXPECT_FLOAT_EQ(data->vanguard_rush_cooldown_remaining, 4.25F);
    EXPECT_FLOAT_EQ(data->second_wind_cooldown_remaining, 7.75F);
    EXPECT_FLOAT_EQ(data->punish_window_remaining, 0.5F);
    EXPECT_FLOAT_EQ(data->posture, 60.0F - 18.0F * 0.25F);

    guard->active = true;
    data->posture = 60.0F;
    system.update(&session.world(), 0.25F);
    EXPECT_FLOAT_EQ(data->posture, 60.0F - 8.0F * 0.25F)
        << "a raised guard recovers posture more slowly in either mode";
    guard->active = false;
  }
}

TEST_F(CommanderModeResourcesTest, AnUncontrolledCommandersOpeningCloses) {

  Game::Systems::CommanderSystem system;
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  data->fpv_controlled = false;
  data->punish_window_remaining = 0.85F;
  for (int tick = 0; tick < 60; ++tick) {
    system.update(&session.world(), 1.0F / 60.0F);
  }
  EXPECT_FLOAT_EQ(data->punish_window_remaining, 0.0F);
}

TEST_F(CommanderModeResourcesTest, ARiposteExpiresWithItsTarget) {
  Game::Systems::CommanderSystem system;
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  for (bool controlled : {false, true}) {
    data->fpv_controlled = controlled;
    data->riposte_window_remaining = 0.5F;
    data->riposte_target_id = 42U;
    system.update(&session.world(), 0.25F);
    EXPECT_FLOAT_EQ(data->riposte_window_remaining, 0.25F);
    EXPECT_EQ(data->riposte_target_id, 42U);
    system.update(&session.world(), 0.25F);
    EXPECT_FLOAT_EQ(data->riposte_window_remaining, 0.0F);
    EXPECT_EQ(data->riposte_target_id, 0U);
  }
}

TEST_F(CommanderModeResourcesTest, GuardBreakRecoveryHasOneSimulationOwnerInBothModes) {
  Game::Systems::CommanderSystem system;
  Game::Commander::CommanderDefence defence;
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  for (bool controlled : {false, true}) {
    data->fpv_controlled = controlled;
    guard->guard_break_remaining = 0.5F;
    if (controlled) {
      Game::Commander::CommanderDefence::advance_upkeep(*commander, false, 0.1F);
    }

    EXPECT_FLOAT_EQ(guard->guard_break_remaining, 0.5F);
    system.update(&session.world(), 0.1F);
    EXPECT_NEAR(guard->guard_break_remaining, 0.4F, 1.0e-6F);
    defence.apply_guard(*commander, {.guard_held = true, .dt = 0.0F}, nullptr);
    EXPECT_FALSE(guard->active);
    system.update(&session.world(), 0.5F);
    EXPECT_FLOAT_EQ(guard->guard_break_remaining, 0.0F);
    defence.apply_guard(*commander, {.guard_held = true, .dt = 0.0F}, nullptr);
    EXPECT_TRUE(guard->active);
    defence.apply_guard(*commander, {.guard_held = false, .dt = 0.0F}, nullptr);
  }
}
} // namespace
