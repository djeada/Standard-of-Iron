#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <vector>

#include "game/systems/ai_system/ai_attack_wave.h"
#include "game/systems/ai_system/ai_behavior_registry.h"
#include "game/systems/ai_system/ai_command_filter.h"
#include "game/systems/ai_system/ai_doctrine_catalog.h"
#include "game/systems/ai_system/ai_executor.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_stall_recovery.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/ai_system/behaviors/assault_behavior.h"
#include "game/systems/ai_system/behaviors/attack_behavior.h"
#include "game/systems/ai_system/behaviors/harass_behavior.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, AttackBehaviorLeavesReserveUnitsAtHome) {
  Game::Systems::AI::AttackBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 12.0F;
  snapshot.friendly_units = {
      make_unit(1, 40.5F, 40.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
      make_unit(4, 36.0F, 26.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 42.0F, 24.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Attacking;
  context.total_units = 4;
  context.reserve_unit_ids = {1U};
  context.effective_reserve_units = 1;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_TRUE(std::find(commands.front().units.begin(),
                        commands.front().units.end(),
                        1U) == commands.front().units.end());
}

TEST_F(AISystemTest, AttackBehaviorLeavesHarassUnitsOutOfMainAttack) {
  Game::Systems::AI::AttackBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 12.0F;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 42.0F, 24.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Attacking;
  context.total_units = 3;
  context.harass_unit_ids = {3U};
  context.effective_harass_units = 1;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(commands.front().units, (std::vector<Engine::Core::EntityID>{1U, 2U}));
}

TEST_F(AISystemTest, HarassBehaviorUsesDedicatedRaidersTowardStrategicObjective) {
  Game::Systems::AI::HarassBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {
      make_unit(1, 28.0F, 20.0F),
      make_unit(2, 45.0F, 20.0F),
      make_unit(3, 47.0F, 22.0F),
  };
  auto objective = make_enemy(201, 90.0F, 70.0F);
  objective.is_building = true;
  objective.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.strategic_objectives = {objective};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Harasser);
  context.harass_unit_ids = {2U, 3U};
  context.effective_harass_units = 2;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MoveUnits);
  EXPECT_EQ(commands.front().units, (std::vector<Engine::Core::EntityID>{2U, 3U}));
}

TEST_F(AISystemTest, AttackBehaviorPicksSoldierOverCloserBuilding) {
  Game::Systems::AI::AttackBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
  };
  auto damaged_building = make_enemy_building(101, 33.0F, 23.0F);
  damaged_building.health = 10;
  snapshot.visible_enemies = {
      damaged_building,
      make_enemy(102, 38.0F, 28.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Attacking;
  context.total_units = 2;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(commands.front().target_id, 102U);
  EXPECT_TRUE(commands.front().should_chase);
}

TEST_F(AISystemTest,
       AttackBehaviorMarchesTheWaveOnItsObjectiveWhenOnlyBuildingsAreInView) {
  Game::Systems::AI::AttackBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {
      make_unit(1, 0.0F, 0.0F),
      make_unit(2, 2.0F, 1.0F),
      make_unit(3, 1.0F, 3.0F),
  };

  auto tower = make_enemy_building(101, -24.0F, -14.0F);
  tower.spawn_type = Game::Units::SpawnType::DefenseTower;
  snapshot.visible_enemies = {tower};

  snapshot.strategic_objectives = {make_enemy_building(7, -37.5F, -37.5F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Attacking;
  context.total_units = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Aggressive);
  context.wave.committed = true;
  context.wave.members = {1, 2, 3};
  context.wave.target_id = 7;
  context.wave.target_x = -37.5F;
  context.wave.target_z = -37.5F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);

  ASSERT_EQ(commands.size(), 1U)
      << "a committed wave with its objective out of sight must still be ordered "
         "to march";
  const auto& order = commands.front();
  EXPECT_EQ(order.type, Game::Systems::AI::AICommandType::MoveUnits);
  ASSERT_EQ(order.move_target_x.size(), 3U);
  float average_x = 0.0F;
  float average_z = 0.0F;
  for (std::size_t index = 0; index < order.move_target_x.size(); ++index) {
    average_x += order.move_target_x[index];
    average_z += order.move_target_z[index];
  }
  average_x /= 3.0F;
  average_z /= 3.0F;

  const float from_here = std::hypot(-37.5F - 1.0F, -37.5F - 1.3F);
  const float from_there = std::hypot(-37.5F - average_x, -37.5F - average_z);
  EXPECT_LT(from_there, from_here * 0.25F)
      << "the wave was ordered to " << average_x << "," << average_z
      << ", which is no closer to its objective at -37.5,-37.5";
}

TEST_F(AISystemTest, AssaultBehaviorPicksSoldierOverCloserBuilding) {
  Game::Systems::AI::AssaultBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  auto assault_unit = make_unit(1, 30.0F, 20.0F);
  assault_unit.is_assault = true;
  snapshot.friendly_units = {assault_unit};
  snapshot.visible_enemies = {
      make_enemy_building(101, 31.0F, 21.0F),
      make_enemy(102, 45.0F, 35.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MoveUnits);
  ASSERT_EQ(commands.front().move_target_x.size(), 1U);
  EXPECT_NEAR(commands.front().move_target_x.front(), 45.0F, 8.0F);
  EXPECT_NEAR(commands.front().move_target_z.front(), 35.0F, 8.0F);
}

TEST_F(AISystemTest, AssaultBehaviorImmediatelyBreachesHostileGateAcrossAttackLane) {
  Game::Systems::AI::AssaultBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  auto assault_unit = make_unit(1, 0.0F, 0.0F);
  assault_unit.is_assault = true;
  snapshot.friendly_units = {assault_unit};

  auto gate = make_enemy_building(101, 10.0F, 0.0F);
  gate.spawn_type = Game::Units::SpawnType::WallGate;
  snapshot.visible_enemies = {gate, make_enemy(102, 30.0F, 0.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(commands.front().target_id, 101U);
  EXPECT_TRUE(commands.front().should_chase);
}

TEST_F(AISystemTest, SkeletonArchersCoverTheBreachWithoutChasingThroughTheGate) {
  using namespace Game::Systems::AI;
  using Game::Units::SpawnType;
  auto sword = make_unit(1, 0.0F, 0.0F);
  sword.is_assault = true;
  sword.spawn_type = SpawnType::SkeletonSwordsman;
  sword.has_march_target = true;
  sword.march_target_x = 20.0F;
  auto bow = sword;
  bow.id = 2;
  bow.spawn_type = SpawnType::SkeletonArcher;
  bow.ranged_reach = 7.0F;
  auto gate = make_enemy_building(101, 3.0F, 0.0F);
  gate.spawn_type = SpawnType::WallGate;
  auto defender = make_enemy(102, 6.0F, 0.0F);
  auto fallen = make_enemy(103, 1.0F, 0.0F);
  fallen.health = 0;
  auto wagon = make_enemy(104, 2.0F, 0.0F);
  wagon.spawn_type = SpawnType::SupplyWagon;
  auto builder = make_enemy(105, 3.0F, 1.0F);
  builder.spawn_type = SpawnType::Builder;
  auto civilian = make_enemy(106, 4.0F, 0.0F);
  civilian.spawn_type = SpawnType::Civilian;
  AISnapshot snapshot;
  snapshot.friendly_units = {sword, bow};
  snapshot.visible_enemies = {gate, defender, fallen, wagon, builder, civilian};
  AIContext context;
  context.player_id = 3;
  AssaultBehavior behavior;
  std::vector<AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  ASSERT_EQ(orders.size(), 2U);
  for (const auto& order : orders) {
    ASSERT_EQ(order.type, AICommandType::AttackTarget);
    ASSERT_EQ(order.units.size(), 1U);
    const bool shoots = order.units.front() == bow.id;
    EXPECT_EQ(order.target_id, shoots ? defender.id : gate.id);
    EXPECT_EQ(order.should_chase, !shoots);
  }

  // The defender withdrew. Seek a firing position instead of shooting timber.
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {bow};
  defender.pos_x = 10.0F;
  snapshot.visible_enemies = {gate, defender, wagon, builder, civilian};
  orders.clear();
  behavior.execute(snapshot, context, 1.1F, orders);
  ASSERT_EQ(orders.size(), 1U);
  EXPECT_EQ(orders.front().type, AICommandType::MoveUnits);
  ASSERT_EQ(orders.front().move_target_x.size(), 1U);
  EXPECT_LT(orders.front().move_target_x.front(), gate.pos_x);
}

TEST_F(AISystemTest, SkeletonArchersStayOutsideTheGateWhenTheCampIsOffAxis) {
  using namespace Game::Systems::AI;
  using Game::Units::SpawnType;
  auto west = make_unit(1, 47.0F, 59.0F);
  west.is_assault = true;
  west.spawn_type = SpawnType::SkeletonArcher;
  west.ranged_reach = 7.0F;
  west.has_march_target = true;
  west.march_target_x = 59.5F;
  west.march_target_z = 86.0F;
  auto east = west;
  east.id = 2;
  east.pos_x = 49.0F;
  auto gate = make_enemy_building(101, 48.0F, 61.0F);
  gate.spawn_type = SpawnType::WallGate;
  AISnapshot snapshot;
  snapshot.friendly_units = {west, east};
  snapshot.visible_enemies = {gate};
  AIContext context;
  context.player_id = 3;
  AssaultBehavior behavior;
  std::vector<AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  ASSERT_EQ(orders.size(), 1U);
  const auto& move = orders.front();
  ASSERT_EQ(move.type, AICommandType::MoveUnits);
  ASSERT_EQ(move.move_target_x.size(), 2U);
  ASSERT_EQ(move.move_target_z.size(), 2U);
  EXPECT_LT(move.move_target_x[0], gate.pos_x);
  EXPECT_GT(move.move_target_x[1], gate.pos_x);
  EXPECT_LT(move.move_target_z[0], gate.pos_z);
  EXPECT_LT(move.move_target_z[1], gate.pos_z);
}

TEST_F(AISystemTest, IronDragonFliesOverTheGateWhileTheColumnBreachesIt) {
  using namespace Game::Systems::AI;
  AssaultBehavior behavior;
  AISnapshot snapshot;
  auto dragon = make_unit(1, 0.F, 0.F);
  dragon.is_assault = true;
  dragon.spawn_type = Game::Units::SpawnType::IronDragon;
  dragon.has_march_target = true;
  dragon.march_target_reachable = false;
  dragon.march_target_x = 30.F;
  auto infantry = make_unit(2, 0.F, 1.F);
  infantry.is_assault = true;
  snapshot.friendly_units = {dragon, infantry};
  auto gate = make_enemy_building(101, 10.F, 0.F);
  gate.spawn_type = Game::Units::SpawnType::WallGate;
  snapshot.visible_enemies = {gate, make_enemy(102, 30.F, 0.F)};
  AIContext context;
  context.player_id = 3;
  std::vector<AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  ASSERT_EQ(orders.size(), 2U);
  for (auto const& order : orders) {
    ASSERT_EQ(order.units.size(), 1U);
    if (order.units.front() == dragon.id) {
      EXPECT_EQ(order.type, AICommandType::MoveUnits);
      ASSERT_EQ(order.move_target_x.size(), 1U);
      EXPECT_FLOAT_EQ(order.move_target_x.front(), 30.F);
    } else {
      EXPECT_EQ(order.type, AICommandType::AttackTarget);
      EXPECT_EQ(order.target_id, gate.id);
    }
  }
  orders.clear();
  dragon.attack_target_id = 102;
  snapshot.friendly_units = {dragon};
  behavior.execute(snapshot, context, 1.1F, orders);
  EXPECT_TRUE(orders.empty());
}

TEST_F(AISystemTest, AssaultBehaviorDoesNotReplaceActiveAuthoredMarch) {
  Game::Systems::AI::AssaultBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  auto assault_unit = make_unit(1, 0.0F, 0.0F);
  assault_unit.is_assault = true;
  assault_unit.has_march_target = true;
  assault_unit.march_target_x = 40.0F;
  assault_unit.march_target_z = 0.0F;
  assault_unit.movement.has_target = true;
  snapshot.friendly_units = {assault_unit};
  snapshot.strategic_objectives = {make_enemy_building(101, 20.0F, 20.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  EXPECT_TRUE(commands.empty());
}

TEST_F(AISystemTest, ABridgeWaveBreachesOnAStallAndKeepsAHealthyDetour) {
  using namespace Game::Systems::AI;
  auto skeleton = make_unit(1, 0.0F, 0.0F);
  skeleton.spawn_type = Game::Units::SpawnType::SkeletonSwordsman;
  skeleton.is_assault = true;
  skeleton.has_march_target = true;
  skeleton.march_target_x = 40.0F;
  skeleton.movement.has_target = true;
  auto wall = make_enemy_building(101, 3.0F, 0.0F);
  wall.spawn_type = Game::Units::SpawnType::WallSegment;
  AISnapshot snapshot;
  snapshot.friendly_units = {skeleton};
  snapshot.visible_enemies = {wall};
  AIContext context;
  AssaultBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  // A detour along the river can take time without closing the straight-line gap.
  snapshot.game_time = 10.0F;
  snapshot.friendly_units.front().pos_z = 1.0F;
  behavior.execute(snapshot, context, 1.1F, orders);
  EXPECT_TRUE(orders.empty());

  auto& movement = snapshot.friendly_units.front().movement;
  movement.stalled = true;
  movement.has_objective = true;
  movement.objective_x = skeleton.march_target_x;
  update_stall_recovery(snapshot, context, orders);
  ASSERT_EQ(orders.size(), 1U);
  ASSERT_EQ(orders.front().type, AICommandType::MoveUnits);

  AIBehaviorRegistry registry;
  registry.register_behavior(std::make_unique<AssaultBehavior>());
  AIExecutor::run(snapshot, context, 1.1F, registry, orders);
  AICommandFilter filter;
  const auto filtered = filter.filter(orders, snapshot.game_time);
  ASSERT_EQ(filtered.size(), 1U);
  EXPECT_EQ(filtered.front().type, AICommandType::AttackTarget);
  EXPECT_EQ(filtered.front().target_id, wall.id);
}

TEST_F(AISystemTest, AStalledAssaultResumesAfterItsRecoveryDetour) {
  using namespace Game::Systems::AI;
  auto unit = make_unit(1, 0.0F, 0.0F);
  unit.is_assault = true;
  unit.has_march_target = true;
  unit.march_target_x = 40.0F;
  unit.movement.has_target = true;
  unit.movement.stalled = true;
  AISnapshot snapshot;
  snapshot.friendly_units = {unit};
  snapshot.game_time = 10.0F;
  AIContext context;
  auto& record = context.stalled_units[unit.id];
  record.nudges = 1;
  record.last_nudge = snapshot.game_time;
  AssaultBehavior behavior;
  std::vector<AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  EXPECT_TRUE(orders.empty());

  snapshot.game_time += k_stall_detour_lifetime;
  behavior.execute(snapshot, context, 1.1F, orders);
  ASSERT_EQ(orders.size(), 1U);
  EXPECT_EQ(orders.front().type, AICommandType::MoveUnits);
  ASSERT_EQ(orders.front().move_target_x.size(), 1U);
  EXPECT_GT(orders.front().move_target_x.front(), 30.0F);
}

TEST_F(AISystemTest, HarassBehaviorPicksSoldierOverCloserBuilding) {
  Game::Systems::AI::HarassBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_unit(1, 45.0F, 20.0F)};
  snapshot.visible_enemies = {
      make_enemy_building(101, 47.0F, 22.0F),
      make_enemy(102, 55.0F, 30.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Harasser);
  context.strategy_config.harassment_range = 50.0F;
  context.harass_unit_ids = {1U};
  context.effective_harass_units = 1;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(commands.front().target_id, 102U);
}

TEST_F(AISystemTest, StandingNextToEnemyBuildingDoesNotCountAsEngaged) {
  auto unit = make_unit(7, 10.0F, 10.0F);

  EXPECT_FALSE(Game::Systems::AI::is_entity_engaged(
      unit, {make_enemy_building(9, 11.0F, 10.0F)}));
  EXPECT_TRUE(
      Game::Systems::AI::is_entity_engaged(unit, {make_enemy(9, 11.0F, 10.0F)}));
}

TEST_F(AISystemTest, HarassBehaviorStopsWhenBaseIsUnderThreat) {
  Game::Systems::AI::HarassBehavior const behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {
      make_unit(1, 28.0F, 20.0F),
      make_unit(2, 45.0F, 20.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 42.0F, 20.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.barracks_under_threat = true;
  context.harass_unit_ids = {1U};
  context.effective_harass_units = 1;
  context.strategy_config.harassment_range = 50.0F;

  EXPECT_FALSE(behavior.should_execute(snapshot, context));
}

TEST_F(AISystemTest, AttackBehaviorUsesConfiguredFormationSpacing) {
  Game::Systems::AI::AttackBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 12.0F;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 80.0F, 80.0F)};

  Game::Systems::AI::AIContext compact_context;
  compact_context.player_id = 3;
  compact_context.state = Game::Systems::AI::AIState::Attacking;
  compact_context.total_units = 3;
  compact_context.strategy_config.attack_formation_spacing = 1.5F;

  std::vector<Game::Systems::AI::AICommand> compact_commands;
  behavior.execute(snapshot, compact_context, 1.6F, compact_commands);
  ASSERT_EQ(compact_commands.size(), 1U);

  Game::Systems::AI::AttackBehavior wide_behavior;
  Game::Systems::AI::AIContext wide_context = compact_context;
  wide_context.strategy_config.attack_formation_spacing = 3.5F;

  std::vector<Game::Systems::AI::AICommand> wide_commands;
  wide_behavior.execute(snapshot, wide_context, 1.6F, wide_commands);
  ASSERT_EQ(wide_commands.size(), 1U);

  const float compact_span =
      *std::max_element(compact_commands.front().move_target_x.begin(),
                        compact_commands.front().move_target_x.end()) -
      *std::min_element(compact_commands.front().move_target_x.begin(),
                        compact_commands.front().move_target_x.end());
  const float wide_span = *std::max_element(wide_commands.front().move_target_x.begin(),
                                            wide_commands.front().move_target_x.end()) -
                          *std::min_element(wide_commands.front().move_target_x.begin(),
                                            wide_commands.front().move_target_x.end());

  EXPECT_LT(compact_span, wide_span);
}

TEST_F(AISystemTest, AWaveMarchesOnARememberedObjectiveWithNothingInSight) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 3;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 500.0F;
  snapshot.friendly_units = {
      make_unit(1, 40.0F, 50.0F),
      make_unit(2, 41.0F, 50.0F),
      make_unit(3, 42.0F, 50.0F),
  };
  snapshot.strategic_objectives = {make_enemy_building(101, 120.0F, 80.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 40.0F;
  context.station.z = 50.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  snapshot.game_time = 503.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed);
  EXPECT_EQ(context.wave.target_id, 101U)
      << "a base scouted earlier is marched on without searching for it again";
  EXPECT_FLOAT_EQ(context.wave.target_x, 120.0F);
  EXPECT_FLOAT_EQ(context.wave.target_z, 80.0F);
}

TEST_F(AISystemTest, AttackBehaviorUsesChaseForUnitTargets) {
  Game::Systems::AI::AttackBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 12.0F;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 42.0F, 24.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Attacking;
  context.total_units = 3;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_TRUE(commands.front().should_chase);
}

TEST_F(AISystemTest, AssaultWaveUnitsAreTrackedSeparatelyFromTheStandingArmy) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto wave_unit = make_unit(20, 90.0F, 40.0F);
  wave_unit.is_assault = true;
  auto second_wave_unit = make_unit(21, 92.0F, 41.0F);
  second_wave_unit.is_assault = true;

  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 38.0F, 40.0F),
      make_unit(2, 36.0F, 41.0F),
      wave_unit,
      second_wave_unit,
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  snapshot.visible_enemies = {make_enemy(100, 95.0F, 40.0F)};
  Game::Systems::AI::AssaultBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  ASSERT_EQ(orders.size(), 1U);
  EXPECT_EQ(orders.front().units, (std::vector<Engine::Core::EntityID>{20U, 21U}));

  const auto attack_force =
      Game::Systems::AI::collect_attack_force_units(snapshot, context);
  for (const auto* unit : attack_force) {
    EXPECT_FALSE(unit->is_assault);
  }
}

TEST_F(AISystemTest, AssaultBehaviorAttacksWhileTheAIItselfStaysDefensive) {
  Game::Systems::AI::AssaultBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto wave_unit = make_unit(20, 90.0F, 40.0F);
  wave_unit.is_assault = true;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      wave_unit,
  };
  snapshot.visible_enemies = {make_enemy(200, 120.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  const auto& command = commands.front();
  EXPECT_EQ(command.type, Game::Systems::AI::AICommandType::MoveUnits);
  ASSERT_EQ(command.units.size(), 1U);
  EXPECT_EQ(command.units.front(), 20U);
  ASSERT_FALSE(command.move_target_x.empty());
  EXPECT_GT(command.move_target_x.front(), 100.0F);
}

TEST_F(AISystemTest, AssaultBehaviorEngagesTargetsItHasAlreadyReached) {
  Game::Systems::AI::AssaultBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto wave_unit = make_unit(20, 118.0F, 40.0F);
  wave_unit.is_assault = true;
  snapshot.friendly_units = {wave_unit};
  snapshot.visible_enemies = {make_enemy(200, 120.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(commands.front().target_id, 200U);
  EXPECT_TRUE(commands.front().should_chase);
}

TEST_F(AISystemTest, AssaultSpreadsAWaveOverTheDefendersItReached) {
  Game::Systems::AI::AssaultBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  for (Engine::Core::EntityID id = 20; id < 28; ++id) {
    auto wave_unit = make_unit(id, 118.0F + static_cast<float>(id - 20) * 0.5F, 36.0F);
    wave_unit.is_assault = true;
    snapshot.friendly_units.push_back(wave_unit);
  }
  auto commander = make_enemy(200, 120.0F, 40.0F);
  commander.spawn_type = Game::Units::SpawnType::RomanFieldCommander;
  commander.player_driven = true;
  snapshot.visible_enemies = {
      commander, make_enemy(201, 116.0F, 42.0F), make_enemy(202, 124.0F, 42.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  std::map<Engine::Core::EntityID, std::size_t> assailants;
  std::size_t assigned = 0;
  for (const auto& command : commands) {
    ASSERT_EQ(command.type, Game::Systems::AI::AICommandType::AttackTarget);
    EXPECT_TRUE(command.should_chase);
    assailants[command.target_id] += command.units.size();
    assigned += command.units.size();
  }
  EXPECT_EQ(assigned, 8U) << "every unit that reached the fight gets a target";
  EXPECT_LE(assailants[200], 3U) << "a commander draws three squads, not the wave";
  EXPECT_GT(assailants[201], 0U);
  EXPECT_GT(assailants[202], 0U);
}

TEST_F(AISystemTest, SpareSkeletonSwordsPressTheLineWhenTheCommanderIsSurrounded) {
  using namespace Game::Systems::AI;
  AISnapshot snapshot;
  for (Engine::Core::EntityID id = 1; id <= 12; ++id) {
    auto sword = make_unit(id, 0.0F, 0.0F);
    sword.spawn_type = Game::Units::SpawnType::SkeletonSwordsman;
    sword.is_assault = true;
    snapshot.friendly_units.push_back(sword);
  }
  auto commander = make_enemy(101, 1.0F, 0.0F);
  commander.spawn_type = Game::Units::SpawnType::RomanFieldCommander;
  snapshot.visible_enemies = {commander, make_enemy(102, 4.0F, 0.0F)};
  AIContext context;
  context.player_id = 3;
  AssaultBehavior behavior;
  std::vector<AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  std::map<Engine::Core::EntityID, std::size_t> attackers;
  for (const auto& order : orders) {
    ASSERT_EQ(order.type, AICommandType::AttackTarget);
    attackers[order.target_id] += order.units.size();
  }
  EXPECT_EQ(attackers[commander.id], 3U);
  EXPECT_EQ(attackers[102], 9U);
}

TEST_F(AISystemTest, AssaultKeepsAUnitOnTheDefenderItIsAlreadyFighting) {
  Game::Systems::AI::AssaultBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  auto wave_unit = make_unit(20, 118.0F, 40.0F);
  wave_unit.is_assault = true;
  wave_unit.attack_target_id = 202;
  snapshot.friendly_units = {wave_unit};
  snapshot.visible_enemies = {make_enemy(201, 119.0F, 40.0F),
                              make_enemy(202, 126.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().target_id, 202U)
      << "a squad already locked in a fight is not re-pointed at a closer man";
}

} // namespace
