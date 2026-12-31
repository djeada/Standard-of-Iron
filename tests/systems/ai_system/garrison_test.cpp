#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <map>
#include <utility>
#include <vector>

#include "game/systems/ai_system/ai_command_applier.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_snapshot_builder.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/ai_system/behaviors/garrison_behavior.h"
#include "game/systems/ai_system/behaviors/gather_behavior.h"
#include "game/systems/ai_system/behaviors/rampart_behavior.h"
#include "game/systems/combat_system/combat_utils.h"
#include "game/systems/navigation/wall_network_service.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, AGarrisonPostsItsArchersOnTheNearestWallWalkAndStopsThere) {
  Game::Systems::AI::RampartBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 100.0F;
  auto archer_a = make_unit(1, 60.0F, 70.0F);
  auto archer_b = make_unit(2, 61.0F, 70.0F);
  archer_a.spawn_type = Game::Units::SpawnType::Archer;
  archer_b.spawn_type = Game::Units::SpawnType::Archer;
  snapshot.friendly_units = {archer_a, archer_b, make_unit(3, 62.0F, 70.0F)};
  for (int i = 0; i < 8; ++i) {
    snapshot.wall_posts.push_back({54.0F + (static_cast<float>(i) * 3.0F), 76.0F});
  }
  auto enemy = make_enemy(301, 80.0F, 100.0F);
  snapshot.visible_enemies = {enemy};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  context.strategy_config.posture = Game::Systems::AI::AIPosture::Garrison;
  context.has_base_anchor = true;
  context.base_pos_x = 80.0F;
  context.base_pos_z = 50.0F;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);
  ASSERT_EQ(commands.size(), 1U);
  const auto& post = commands.front();
  ASSERT_EQ(post.units.size(), 2U)
      << "only the archers go up; spearmen hold the ground";
  ASSERT_EQ(post.move_target_x.size(), 2U);
  EXPECT_GE(std::abs(post.move_target_x[0] - post.move_target_x[1]),
            Game::Systems::AI::RampartBehavior::k_post_spacing - 0.01F)
      << "two companies were posted on one stretch of balcony";

  commands.clear();
  snapshot.game_time = 110.0F;
  behavior.execute(snapshot, context, 5.0F, commands);
  EXPECT_TRUE(commands.empty()) << "archers already on their way were ordered again";

  Game::Systems::AI::AIContext field_context = context;
  field_context.strategy_config.posture = Game::Systems::AI::AIPosture::Field;
  EXPECT_FALSE(behavior.should_execute(snapshot, field_context))
      << "a field army does not man a wall";
}

TEST_F(AISystemTest, WithNoEnemyInSightAGarrisonMansTheWallOverItsOuterGate) {
  Game::Systems::AI::RampartBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 100.0F;

  auto archer = make_unit(1, 80.0F, 40.0F);
  archer.spawn_type = Game::Units::SpawnType::Archer;
  auto citadel_gate = make_unit(10, 80.0F, 47.0F);
  citadel_gate.is_building = true;
  citadel_gate.spawn_type = Game::Units::SpawnType::WallGate;
  auto outer_gate = make_unit(11, 80.0F, 82.0F);
  outer_gate.is_building = true;
  outer_gate.spawn_type = Game::Units::SpawnType::WallGate;
  snapshot.friendly_units = {archer, citadel_gate, outer_gate};
  snapshot.wall_posts = {{80.0F, 21.0F}, {74.0F, 81.0F}};
  snapshot.has_ward = true;
  snapshot.ward = {.x = 80.0F, .z = 51.0F, .wall_half_x = 38.0F, .wall_half_z = 31.0F};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config.posture = Game::Systems::AI::AIPosture::Garrison;
  context.has_base_anchor = true;
  context.base_pos_x = 80.0F;
  context.base_pos_z = 37.0F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);
  ASSERT_EQ(commands.size(), 1U);
  EXPECT_NEAR(commands.front().move_target_z.front(), 81.0F, 0.01F)
      << "the archers manned the back wall, facing nobody";
}

TEST_F(AISystemTest, AGarrisonShunsAWallPostItsArchersCannotReach) {
  Game::Systems::AI::RampartBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  auto archer = make_unit(1, 60.0F, 70.0F);
  archer.spawn_type = Game::Units::SpawnType::Archer;
  snapshot.friendly_units = {archer};
  snapshot.wall_posts = {{60.0F, 76.0F}, {90.0F, 76.0F}};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config.posture = Game::Systems::AI::AIPosture::Garrison;
  context.has_base_anchor = true;
  context.base_pos_x = 60.0F;
  context.base_pos_z = 50.0F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);
  ASSERT_EQ(commands.size(), 1U);
  const float first_x = commands.front().move_target_x.front();

  commands.clear();
  snapshot.game_time =
      10.0F + Game::Systems::AI::RampartBehavior::k_climb_patience_seconds + 5.0F;
  behavior.execute(snapshot, context, 5.0F, commands);
  ASSERT_EQ(commands.size(), 1U) << "an archer that never reached its post stayed idle";
  EXPECT_GT(std::abs(commands.front().move_target_x.front() - first_x), 5.0F)
      << "the archer was sent to the post it had just failed to reach";
}

TEST_F(AISystemTest, AGarrisonsBuildersForageOnlyWithinReachOfTheWalls) {
  Game::Systems::AI::AIContext garrison;
  garrison.strategy_config.posture = Game::Systems::AI::AIPosture::Garrison;
  garrison.has_base_anchor = true;
  garrison.base_pos_x = 80.0F;
  garrison.base_pos_z = 50.0F;
  EXPECT_TRUE(Game::Systems::AI::forage_is_within_reach(garrison, 90.0F, 60.0F));
  EXPECT_FALSE(Game::Systems::AI::forage_is_within_reach(garrison, 24.0F, 140.0F))
      << "builders walked out of the gate to chop timber under the enemy's eyes";

  Game::Systems::AI::AIContext field = garrison;
  field.strategy_config.posture = Game::Systems::AI::AIPosture::Field;
  EXPECT_TRUE(Game::Systems::AI::forage_is_within_reach(field, 24.0F, 140.0F));
}

TEST_F(AISystemTest, AWalledGarrisonSoldierIsLeashedToItsWard) {
  Engine::Core::World world;
  auto* soldier = add_world_unit(world, 3, 80.0F, 60.0F, 20.0F, true);
  ASSERT_NE(soldier, nullptr);

  EXPECT_TRUE(Game::Systems::Combat::within_guard_reach(soldier, 80.0F, 130.0F))
      << "a soldier with no leash and no post answers anywhere";

  auto* controlled = soldier->get_component<Engine::Core::AIControlledComponent>();
  ASSERT_NE(controlled, nullptr);
  controlled->leash_x = 80.0F;
  controlled->leash_z = 50.0F;
  controlled->leash_half_x = 33.0F;
  controlled->leash_half_z = 31.0F;

  EXPECT_TRUE(Game::Systems::Combat::within_guard_reach(soldier, 80.0F, 78.0F))
      << "the gateway belongs to the garrison";
  EXPECT_FALSE(Game::Systems::Combat::within_guard_reach(soldier, 80.0F, 95.0F))
      << "the garrison came down the ramp to fight below the gate";
  EXPECT_FALSE(Game::Systems::Combat::within_guard_reach(soldier, 80.0F, 130.0F))
      << "the garrison chased a lone man down the ramp and onto the plain";
}

auto walled_town_snapshot() -> Game::Systems::AI::AISnapshot {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.has_ward = true;
  snapshot.ward = {.x = 80.0F, .z = 50.0F, .wall_half_x = 30.0F, .wall_half_z = 25.0F};
  return snapshot;
}

auto garrison_context() -> Game::Systems::AI::AIContext {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config.posture = Game::Systems::AI::AIPosture::Garrison;
  return context;
}

auto attacks_on(const std::vector<Game::Systems::AI::AICommand>& commands,
                Engine::Core::EntityID target) -> std::vector<Engine::Core::EntityID> {
  std::vector<Engine::Core::EntityID> units;
  for (const auto& command : commands) {
    if (command.type == Game::Systems::AI::AICommandType::AttackTarget &&
        command.target_id == target) {
      units.insert(units.end(), command.units.begin(), command.units.end());
    }
  }
  return units;
}

TEST_F(AISystemTest, ALoneRamUnderTheWallsDrawsASmallSallyNotTheWholeGarrison) {
  auto snapshot = walled_town_snapshot();
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 60.0F + (6.0F * static_cast<float>(id)), 60.0F));
  }
  auto ram = make_enemy(50, 80.0F, 85.0F);
  ram.spawn_type = Game::Units::SpawnType::Ram;
  snapshot.visible_enemies.push_back(ram);
  auto context = garrison_context();

  Game::Systems::AI::GarrisonBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  const auto party = attacks_on(commands, 50);
  EXPECT_EQ(
      party.size(),
      static_cast<std::size_t>(Game::Systems::AI::GarrisonBehavior::k_sally_party));
  for (const auto& command : commands) {
    if (command.type == Game::Systems::AI::AICommandType::AttackTarget) {
      EXPECT_TRUE(command.sally) << "the party is flagged so the leash lets it out";
    }
  }
}

TEST_F(AISystemTest, AnEscortedRamDrawsNoSally) {
  auto snapshot = walled_town_snapshot();
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 60.0F + (6.0F * static_cast<float>(id)), 60.0F));
  }
  auto ram = make_enemy(50, 80.0F, 85.0F);
  ram.spawn_type = Game::Units::SpawnType::Ram;
  snapshot.visible_enemies = {
      ram, make_enemy(51, 76.0F, 88.0F), make_enemy(52, 84.0F, 88.0F)};
  auto context = garrison_context();

  Game::Systems::AI::GarrisonBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  EXPECT_TRUE(attacks_on(commands, 50).empty())
      << "two companies walk beside the ram: going out is how a garrison is cut off";
}

TEST_F(AISystemTest, ASallyUnderWayIsNotRecalledTheMomentOneCompanyWalksUp) {
  auto snapshot = walled_town_snapshot();
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 60.0F + (6.0F * static_cast<float>(id)), 60.0F));
  }
  auto ram = make_enemy(50, 80.0F, 85.0F);
  ram.spawn_type = Game::Units::SpawnType::Ram;
  snapshot.visible_enemies = {ram};
  auto context = garrison_context();

  Game::Systems::AI::GarrisonBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);
  ASSERT_EQ(
      attacks_on(commands, 50).size(),
      static_cast<std::size_t>(Game::Systems::AI::GarrisonBehavior::k_sally_party));

  snapshot.visible_enemies.push_back(make_enemy(51, 77.0F, 88.0F));
  snapshot.visible_enemies.push_back(make_enemy(52, 83.0F, 88.0F));
  snapshot.game_time = 2.0F;
  commands.clear();
  behavior.execute(snapshot, context, 1.1F, commands);
  EXPECT_FALSE(attacks_on(commands, 50).empty())
      << "two companies came up and the party ran home with the ram at its mercy";

  for (Engine::Core::EntityID id = 53; id <= 55; ++id) {
    snapshot.visible_enemies.push_back(
        make_enemy(id, 76.0F + static_cast<float>(id - 53) * 4.0F, 82.0F));
  }
  snapshot.game_time = 3.0F;
  commands.clear();
  behavior.execute(snapshot, context, 1.1F, commands);
  EXPECT_TRUE(attacks_on(commands, 50).empty())
      << "outnumbered at the ram, the party should come back in";
}

TEST_F(AISystemTest, EveryGarrisonCompanyTurnsOnTheEnemyInsideTheWalls) {
  auto snapshot = walled_town_snapshot();
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 60.0F + (6.0F * static_cast<float>(id)), 40.0F));
  }
  snapshot.visible_enemies.push_back(make_enemy(60, 80.0F, 70.0F));
  auto context = garrison_context();

  Game::Systems::AI::GarrisonBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  EXPECT_EQ(attacks_on(commands, 60).size(), 6U)
      << "no company waits at its post to be taken one at a time";
}

TEST_F(AISystemTest, AGarrisonCompanyDrawnFromItsPostIsSentBack) {
  auto snapshot = walled_town_snapshot();
  snapshot.friendly_units = {make_unit(1, 70.0F, 60.0F), make_unit(2, 90.0F, 60.0F)};
  auto context = garrison_context();

  Game::Systems::AI::GarrisonBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);
  EXPECT_TRUE(commands.empty()) << "both companies stand on the posts they started at";

  snapshot.friendly_units[0].pos_x = 75.0F;
  snapshot.friendly_units[0].pos_z = 68.0F;
  commands.clear();
  behavior.execute(snapshot, context, 1.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MoveUnits);
  ASSERT_EQ(commands.front().units.size(), 1U);
  EXPECT_EQ(commands.front().units.front(), 1U);
  EXPECT_FLOAT_EQ(commands.front().move_target_x.front(), 70.0F);
  EXPECT_FLOAT_EQ(commands.front().move_target_z.front(), 60.0F);
}

class GarrisonBreachTest : public AISystemTest {
protected:
  static auto battered_gate_snapshot() -> Game::Systems::AI::AISnapshot {
    auto snapshot = walled_town_snapshot();
    const float posts[][2] = {{56.0F, 30.0F},
                              {104.0F, 30.0F},
                              {60.0F, 50.0F},
                              {100.0F, 50.0F},
                              {70.0F, 70.0F},
                              {90.0F, 70.0F}};
    Engine::Core::EntityID id = 1;
    for (const auto& post : posts) {
      snapshot.friendly_units.push_back(make_unit(id++, post[0], post[1]));
    }
    auto gate = make_unit(20, 80.0F, 75.0F);
    gate.is_building = true;
    gate.spawn_type = Game::Units::SpawnType::WallGate;
    snapshot.friendly_units.push_back(gate);
    return snapshot;
  }

  static void press_the_gate(Game::Systems::AI::AISnapshot& snapshot) {
    auto ram = make_enemy(50, 80.0F, 77.0F);
    ram.spawn_type = Game::Units::SpawnType::Ram;
    snapshot.visible_enemies = {ram,
                                make_enemy(51, 77.0F, 80.0F),
                                make_enemy(52, 83.0F, 80.0F),
                                make_enemy(53, 80.0F, 81.0F)};
  }
};

auto moved_to(const std::vector<Game::Systems::AI::AICommand>& commands)
    -> std::map<Engine::Core::EntityID, std::pair<float, float>> {
  std::map<Engine::Core::EntityID, std::pair<float, float>> targets;
  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::MoveUnits) {
      continue;
    }
    for (std::size_t i = 0; i < command.units.size(); ++i) {
      targets[command.units[i]] = {command.move_target_x[i], command.move_target_z[i]};
    }
  }
  return targets;
}

TEST_F(GarrisonBreachTest, TheGarrisonMassesBehindTheGateARamIsBattering) {
  auto snapshot = battered_gate_snapshot();
  auto context = garrison_context();
  Game::Systems::AI::GarrisonBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);
  EXPECT_TRUE(moved_to(commands).empty()) << "a quiet town keeps its posts";

  press_the_gate(snapshot);
  snapshot.game_time = 2.0F;
  commands.clear();
  behavior.execute(snapshot, context, 1.1F, commands);

  const auto targets = moved_to(commands);
  EXPECT_EQ(targets.size(), 6U) << "every free company answers the breach";
  for (const auto& [id, at] : targets) {
    EXPECT_LT(std::abs(at.first - 80.0F), 14.0F) << "company " << id;
    EXPECT_LT(at.second, 75.0F) << "company " << id << " formed outside the gate";
    EXPECT_GT(at.second, 58.0F) << "company " << id << " stayed deep in the town";
  }
}

TEST_F(GarrisonBreachTest, ACrowdAlongTheCurtainDoesNotDrawTheMusterFromTheRam) {
  auto snapshot = battered_gate_snapshot();
  auto curtain = make_unit(21, 104.0F, 75.0F);
  curtain.is_building = true;
  curtain.spawn_type = Game::Units::SpawnType::WallSegment;
  snapshot.friendly_units.push_back(curtain);
  press_the_gate(snapshot);
  for (Engine::Core::EntityID id = 60; id < 68; ++id) {
    snapshot.visible_enemies.push_back(
        make_enemy(id, 100.0F + static_cast<float>(id - 60), 79.0F));
  }
  auto context = garrison_context();
  Game::Systems::AI::GarrisonBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  snapshot.game_time = 2.0F;
  behavior.execute(snapshot, context, 1.1F, commands);

  const auto targets = moved_to(commands);
  ASSERT_FALSE(targets.empty());
  for (const auto& [id, at] : targets) {
    EXPECT_LT(std::abs(at.first - 80.0F), 14.0F)
        << "company " << id << " left the battered gate for men standing at a wall";
  }
}

TEST_F(GarrisonBreachTest, TheBreachMusterHoldsThroughALullThenStandsDown) {
  auto snapshot = battered_gate_snapshot();
  auto context = garrison_context();
  Game::Systems::AI::GarrisonBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);
  press_the_gate(snapshot);
  snapshot.game_time = 2.0F;
  commands.clear();
  behavior.execute(snapshot, context, 1.1F, commands);
  const auto muster = moved_to(commands);
  ASSERT_FALSE(muster.empty());
  for (auto& unit : snapshot.friendly_units) {
    if (const auto slot = muster.find(unit.id); slot != muster.end()) {
      unit.pos_x = slot->second.first;
      unit.pos_z = slot->second.second;
    }
  }

  snapshot.visible_enemies.clear();
  snapshot.game_time = 8.0F;
  commands.clear();
  behavior.execute(snapshot, context, 1.1F, commands);
  EXPECT_TRUE(moved_to(commands).empty())
      << "the assault drew back for breath and the garrison walked away from the gate";

  snapshot.game_time =
      2.0F + Game::Systems::AI::GarrisonBehavior::k_breach_linger_seconds + 2.0F;
  commands.clear();
  behavior.execute(snapshot, context, 1.1F, commands);
  const auto home = moved_to(commands);
  ASSERT_TRUE(home.contains(1U)) << "the muster never stood down";
  EXPECT_FLOAT_EQ(home.at(1U).first, 56.0F);
  EXPECT_FLOAT_EQ(home.at(1U).second, 30.0F);
}

TEST_F(AISystemTest, ASallyOrderSlipsTheLeashTheMomentItIsGiven) {
  Engine::Core::World world;
  auto* soldier = add_world_unit(world, 3, 80.0F, 60.0F, 20.0F, true);
  auto* ram = add_world_unit(
      world, 7, 80.0F, 95.0F, 10.0F, false, false, Game::Units::SpawnType::Ram);
  ASSERT_NE(soldier, nullptr);
  ASSERT_NE(ram, nullptr);
  auto* controlled = soldier->get_component<Engine::Core::AIControlledComponent>();
  controlled->leash_x = 80.0F;
  controlled->leash_z = 50.0F;
  controlled->leash_half_x = 30.0F;
  controlled->leash_half_z = 25.0F;

  Game::Systems::AI::AICommand sally;
  sally.type = Game::Systems::AI::AICommandType::AttackTarget;
  sally.units = {soldier->get_id()};
  sally.target_id = ram->get_id();
  sally.sally = true;
  Game::Systems::AI::AICommandApplier::apply(world, 3, {sally});

  EXPECT_TRUE(controlled->sallying);
  EXPECT_TRUE(Game::Systems::Combat::within_guard_reach(soldier, 80.0F, 95.0F))
      << "a leash still drawn round the walls until the next snapshot would drop "
         "the engine as out of reach before the party ever left";
}

TEST_F(AISystemTest, SnapshotOffersTheWallWalkAndWardOfAWalledTown) {
  Engine::Core::World world;
  for (int step = 0; step < 12; ++step) {
    auto* wall = add_world_unit(
        world, 3, 50.0F + (2.0F * static_cast<float>(step)), 40.0F, 20.0F, true);
    ASSERT_NE(wall, nullptr);
    wall->get_component<Engine::Core::UnitComponent>()->spawn_type =
        Game::Units::SpawnType::WallSegment;
    wall->add_component<Engine::Core::WallSegmentComponent>();
  }
  Game::Systems::WallNetworkService::refresh_world(world);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
  EXPECT_EQ(snapshot.wall_posts.size(), 12U)
      << "every stretch of balcony is a place to stand once one stair reaches it";
  ASSERT_TRUE(snapshot.has_ward);
  EXPECT_NEAR(snapshot.ward.x, 61.0F, 0.1F);
  EXPECT_NEAR(snapshot.ward.wall_half_x, 11.0F, 0.1F);
  EXPECT_GE(snapshot.ward.wall_half_z, 0.0F);

  Engine::Core::World bare;
  auto* lone = add_world_unit(bare, 3, 10.0F, 10.0F, 20.0F, true);
  ASSERT_NE(lone, nullptr);
  Game::Systems::WallNetworkService::refresh_world(bare);
  const auto bare_snapshot = Game::Systems::AI::AISnapshotBuilder::build(bare, 3);
  EXPECT_FALSE(bare_snapshot.has_ward);
  EXPECT_TRUE(bare_snapshot.wall_posts.empty());
}

TEST_F(AISystemTest, GarrisonPostureNeverInitiatesAttacksOrExpansion) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 30.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  for (Engine::Core::EntityID id = 1; id <= 12; ++id) {
    snapshot.friendly_units.push_back(make_unit(
        id, 36.0F + static_cast<float>(id % 4), 40.0F + static_cast<float>(id / 4)));
  }
  snapshot.visible_enemies = {make_enemy(200, 140.0F, 40.0F)};

  Game::Systems::AI::AIPlayerProfile profile;
  profile.strategy = Game::Systems::AI::AIStrategy::Aggressive;
  profile.posture = Game::Systems::AI::AIPosture::Garrison;
  profile.personality.aggression = 0.9F;

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config =
      Game::Systems::AI::AIStrategyFactory::create_config(profile);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 30.0F;
  context.decision_timer = 30.0F;
  context.last_meaningful_action_time = 30.0F;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.5F);
  Game::Systems::AI::AIReasoner::validate_state(context);

  EXPECT_NE(context.state, Game::Systems::AI::AIState::Attacking);
  EXPECT_NE(context.state, Game::Systems::AI::AIState::Expanding);
  EXPECT_EQ(context.effective_harass_units, 0);
  EXPECT_FALSE(context.has_expansion_site);

  context.state = Game::Systems::AI::AIState::Attacking;
  Game::Systems::AI::AIReasoner::validate_state(context);
  EXPECT_NE(context.state, Game::Systems::AI::AIState::Attacking);
}

TEST_F(AISystemTest, FieldPostureWithTheSameStrategyStillAttacks) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 30.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  for (Engine::Core::EntityID id = 1; id <= 12; ++id) {
    snapshot.friendly_units.push_back(make_unit(
        id, 36.0F + static_cast<float>(id % 4), 40.0F + static_cast<float>(id / 4)));
  }
  snapshot.visible_enemies = {make_enemy(200, 140.0F, 40.0F)};

  Game::Systems::AI::AIPlayerProfile profile;
  profile.strategy = Game::Systems::AI::AIStrategy::Aggressive;
  profile.posture = Game::Systems::AI::AIPosture::Field;
  profile.personality.aggression = 0.9F;

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config =
      Game::Systems::AI::AIStrategyFactory::create_config(profile);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 30.0F;
  context.decision_timer = 30.0F;
  context.last_meaningful_action_time = 30.0F;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.5F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Attacking);
}

TEST_F(AISystemTest, PostureParsingFallsBackToTheCallerDefault) {
  using Game::Systems::AI::AIPosture;
  namespace AIStrategyFactory = Game::Systems::AI::AIStrategyFactory;
  EXPECT_EQ(AIStrategyFactory::parse_posture("garrison"), AIPosture::Garrison);
  EXPECT_EQ(AIStrategyFactory::parse_posture("Field", AIPosture::Garrison),
            AIPosture::Field);
  EXPECT_EQ(AIStrategyFactory::parse_posture("", AIPosture::Garrison),
            AIPosture::Garrison);
  EXPECT_EQ(AIStrategyFactory::parse_posture("nonsense"), AIPosture::Field);
}

TEST_F(AISystemTest, GarrisonGathersEachUnitAtItsNearestBase) {
  Game::Systems::AI::GatherBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(51, 140.0F, 40.0F, Game::Units::SpawnType::Home),
      make_building(52, 146.0F, 44.0F, Game::Units::SpawnType::Home),
      make_unit(1, 60.0F, 40.0F),
      make_unit(2, 120.0F, 40.0F),
  };

  Game::Systems::AI::AIPlayerProfile profile;
  profile.strategy = Game::Systems::AI::AIStrategy::Defensive;
  profile.posture = Game::Systems::AI::AIPosture::Garrison;

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config =
      Game::Systems::AI::AIStrategyFactory::create_config(profile);
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.bases.size(), 2U);
  context.state = Game::Systems::AI::AIState::Gathering;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  bool unit_two_goes_east = false;
  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::MoveUnits) {
      continue;
    }
    for (std::size_t i = 0; i < command.units.size(); ++i) {
      if (command.units[i] == 2U) {
        unit_two_goes_east = command.move_target_x[i] > 100.0F;
      }
    }
  }
  EXPECT_TRUE(unit_two_goes_east);
}

} // namespace
