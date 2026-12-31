#include <QVector3D>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "game/command/command_queue.h"
#include "game/core/component_combat.h"
#include "game/core/component_gameplay.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/ai_system.h"
#include "game/systems/ai_system/ai_attack_wave.h"
#include "game/systems/ai_system/ai_base_manager.h"
#include "game/systems/ai_system/ai_behavior_registry.h"
#include "game/systems/ai_system/ai_command_applier.h"
#include "game/systems/ai_system/ai_command_filter.h"
#include "game/systems/ai_system/ai_doctrine_catalog.h"
#include "game/systems/ai_system/ai_executor.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_settlement_frame.h"
#include "game/systems/ai_system/ai_snapshot_builder.h"
#include "game/systems/ai_system/ai_stall_recovery.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/ai_tribute.h"
#include "game/systems/ai_system/ai_utils.h"
#include "game/systems/ai_system/behaviors/ally_aid_behavior.h"
#include "game/systems/ai_system/behaviors/assault_behavior.h"
#include "game/systems/ai_system/behaviors/attack_behavior.h"
#include "game/systems/ai_system/behaviors/builder_behavior.h"
#include "game/systems/ai_system/behaviors/builder_catalog.h"
#include "game/systems/ai_system/behaviors/builder_intent.h"
#include "game/systems/ai_system/behaviors/builder_ledger.h"
#include "game/systems/ai_system/behaviors/builder_site_geometry.h"
#include "game/systems/ai_system/behaviors/builder_site_planner.h"
#include "game/systems/ai_system/behaviors/builder_town_plan.h"
#include "game/systems/ai_system/behaviors/commander_behavior.h"
#include "game/systems/ai_system/behaviors/defend_behavior.h"
#include "game/systems/ai_system/behaviors/economy_behavior.h"
#include "game/systems/ai_system/behaviors/expand_behavior.h"
#include "game/systems/ai_system/behaviors/garrison_behavior.h"
#include "game/systems/ai_system/behaviors/gather_behavior.h"
#include "game/systems/ai_system/behaviors/gold_vein_behavior.h"
#include "game/systems/ai_system/behaviors/harass_behavior.h"
#include "game/systems/ai_system/behaviors/local_engagement_behavior.h"
#include "game/systems/ai_system/behaviors/production_behavior.h"
#include "game/systems/ai_system/behaviors/rampart_behavior.h"
#include "game/systems/ai_system/behaviors/retreat_behavior.h"
#include "game/systems/ai_system/behaviors/squad_discipline_behavior.h"
#include "game/systems/combat_system/combat_utils.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/build_site.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/navigation_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"

namespace {

class AISystemTest : public ::testing::Test {
protected:
  Game::Command::ScopedImmediateDispatch immediate_orders;

  static void clear_shared_state() {
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    if (auto* navigation = Game::Systems::NavigationService::active_or_null()) {
      navigation->clear();
    }
  }

  void SetUp() override { clear_shared_state(); }

  void TearDown() override { clear_shared_state(); }

  static auto make_unit(Engine::Core::EntityID id,
                        float x,
                        float z) -> Game::Systems::AI::EntitySnapshot {
    Game::Systems::AI::EntitySnapshot unit;
    unit.id = id;
    unit.spawn_type = Game::Units::SpawnType::Spearman;
    unit.owner_id = 3;
    unit.health = 100;
    unit.max_health = 100;
    unit.pos_x = x;
    unit.pos_z = z;
    unit.movement.has_component = true;
    unit.movement.has_target = false;
    return unit;
  }

  static auto make_enemy(Engine::Core::EntityID id,
                         float x,
                         float z) -> Game::Systems::AI::ContactSnapshot {
    Game::Systems::AI::ContactSnapshot enemy;
    enemy.id = id;
    enemy.owner_id = 7;
    enemy.health = 100;
    enemy.max_health = 100;
    enemy.pos_x = x;
    enemy.pos_z = z;
    enemy.spawn_type = Game::Units::SpawnType::Spearman;
    return enemy;
  }

  static auto make_enemy_building(Engine::Core::EntityID id,
                                  float x,
                                  float z) -> Game::Systems::AI::ContactSnapshot {
    auto building = make_enemy(id, x, z);
    building.is_building = true;
    building.spawn_type = Game::Units::SpawnType::Barracks;
    return building;
  }

  static auto make_builder(Engine::Core::EntityID id,
                           float x,
                           float z) -> Game::Systems::AI::EntitySnapshot {
    auto builder = make_unit(id, x, z);
    builder.spawn_type = Game::Units::SpawnType::Builder;
    builder.builder_production.has_component = true;
    return builder;
  }

  static auto make_building(Engine::Core::EntityID id,
                            float x,
                            float z,
                            Game::Units::SpawnType spawn_type)
      -> Game::Systems::AI::EntitySnapshot {
    auto building = make_unit(id, x, z);
    building.is_building = true;
    building.spawn_type = spawn_type;
    return building;
  }

  static auto
  add_world_unit(Engine::Core::World& world,
                 int owner_id,
                 float x,
                 float z,
                 float vision_range,
                 bool ai_controlled,
                 bool is_building = false,
                 Game::Units::SpawnType spawn_type = Game::Units::SpawnType::Spearman)
      -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    (void)entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>(
        100, 100, 1.0F, vision_range);
    unit->owner_id = owner_id;
    unit->spawn_type = spawn_type;
    if (ai_controlled) {
      (void)entity->add_component<Engine::Core::AIControlledComponent>();
    }
    if (is_building) {
      (void)entity->add_component<Engine::Core::BuildingComponent>();
    }
    return entity;
  }

  static void register_sepulcher_nation(int owner_id = 3) {
    Game::Systems::Nation nation;
    nation.id = Game::Systems::NationID::IronSepulcher;
    nation.display_name = "The Iron Sepulcher";
    nation.playable = false;
    nation.has_economy = false;
    nation.ai_profile = "sepulcher_defense";
    nation.selectable_in_skirmish = false;
    Game::Systems::NationRegistry::instance().register_nation(std::move(nation));
    Game::Systems::NationRegistry::instance().set_player_nation(
        owner_id, Game::Systems::NationID::IronSepulcher);
  }

  static void register_economy_nation(int owner_id = 3) {
    Game::Systems::Nation nation;
    nation.id = Game::Systems::NationID::RomanRepublic;
    nation.display_name = "Rome";
    nation.playable = true;
    nation.has_economy = true;
    nation.ai_profile = "standard";

    Game::Systems::TroopType archer;
    archer.unit_type = Game::Units::TroopType::Archer;
    archer.display_name = "Archer";
    archer.is_melee = false;
    archer.priority = 1;
    nation.available_troops.push_back(archer);

    Game::Systems::TroopType spearman;
    spearman.unit_type = Game::Units::TroopType::Spearman;
    spearman.display_name = "Spearman";
    spearman.is_melee = true;
    spearman.priority = 1;
    nation.available_troops.push_back(spearman);

    Game::Systems::NationRegistry::instance().register_nation(std::move(nation));
    Game::Systems::NationRegistry::instance().set_player_nation(
        owner_id, Game::Systems::NationID::RomanRepublic);
  }

  static auto make_barracks(Engine::Core::EntityID id,
                            float x,
                            float z,
                            int queue_size = 0) -> Game::Systems::AI::EntitySnapshot {
    auto barracks = make_building(id, x, z, Game::Units::SpawnType::Barracks);
    barracks.production.has_component = true;
    barracks.production.max_units = 50;
    barracks.production.produced_count = 0;
    barracks.production.queue_size = queue_size;

    barracks.production.manpower_available = 500;
    return barracks;
  }

  static void initialize_world_props(const std::vector<Game::Map::WorldProp>& props) {
    Game::Map::TerrainService::instance().restore_from_serialized(
        8,
        8,
        1.0F,
        std::vector<float>(64, 0.0F),
        std::vector<Game::Map::TerrainType>(64, Game::Map::TerrainType::Flat),
        {},
        {},
        {},
        {},
        props,
        props);
  }
};

auto destination_for(const Game::Systems::AI::AICommand& command,
                     std::size_t index) -> QVector3D {
  return {command.move_target_x[index], 0.0F, command.move_target_z[index]};
}

auto steers_units(const Game::Systems::AI::AICommand& command) -> bool {
  return command.type == Game::Systems::AI::AICommandType::MoveUnits;
}

TEST_F(AISystemTest, ReinitializePicksUpOwnersRegisteredAfterConstruction) {
  Game::Systems::AISystem ai_system(Game::Systems::AISystem::Services{
      .owners = Game::Systems::OwnerRegistry::instance(),
      .nations = Game::Systems::NationRegistry::instance()});

  EXPECT_EQ(ai_system.ai_player_count(), 0U);

  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
  owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Opponent");

  EXPECT_EQ(ai_system.ai_player_count(), 0U);

  ai_system.reinitialize();

  EXPECT_EQ(ai_system.ai_player_count(), 1U);
}

TEST_F(AISystemTest, ReinitializeStartsANewMatchClockSoAllyPleasWaitAgain) {
  Game::Session::SessionContext session;
  Game::Systems::AISystem ai_system(Game::Systems::AISystem::Services{
      .owners = session.owners(), .nations = session.nations()});
  ai_system.update(&session.world(), 300.0F);
  ASSERT_DOUBLE_EQ(ai_system.serialize_state().value("total_game_time").toDouble(),
                   300.0);

  ai_system.reinitialize();

  EXPECT_DOUBLE_EQ(ai_system.serialize_state().value("total_game_time").toDouble(), 0.0)
      << "the previous match's clock made allies plead the moment the next began";
}

TEST_F(AISystemTest, ReinitializeStaggersInitialUpdateTimersAcrossAIPlayers) {
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
  owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "AI-1");
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI-2");
  owners.register_owner_with_id(4, Game::Systems::OwnerType::AI, "AI-3");

  Game::Systems::AISystem ai_system(Game::Systems::AISystem::Services{
      .owners = Game::Systems::OwnerRegistry::instance(),
      .nations = Game::Systems::NationRegistry::instance()});
  ai_system.set_update_interval(0.6F);
  ai_system.reinitialize();

  ASSERT_EQ(ai_system.ai_player_count(), 3U);
  EXPECT_FLOAT_EQ(ai_system.ai_update_timer(0), 0.0F);
  EXPECT_FLOAT_EQ(ai_system.ai_update_timer(1), 0.2F);
  EXPECT_FLOAT_EQ(ai_system.ai_update_timer(2), 0.4F);
}

TEST_F(AISystemTest, DifficultyChangesExecutionKnobsWithoutChangingStyleIdentity) {
  auto easy = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  Game::Systems::AI::AIStrategyFactory::apply_personality(easy, 0.72F, 0.38F, 0.41F);

  auto hard = easy;
  Game::Systems::AI::AIStrategyFactory::apply_difficulty(easy, "easy");
  Game::Systems::AI::AIStrategyFactory::apply_difficulty(hard, "hard");

  EXPECT_EQ(easy.reactive_attack_size, hard.reactive_attack_size);
  EXPECT_EQ(easy.proactive_attack_size, hard.proactive_attack_size);
  EXPECT_EQ(easy.desired_barracks_count, hard.desired_barracks_count);
  EXPECT_EQ(easy.target_builder_count, hard.target_builder_count);
  EXPECT_FLOAT_EQ(easy.attack_formation_spacing, hard.attack_formation_spacing);
  EXPECT_FLOAT_EQ(easy.gather_spacing, hard.gather_spacing);

  EXPECT_GT(easy.difficulty.update_interval_multiplier,
            hard.difficulty.update_interval_multiplier);
  EXPECT_LT(easy.difficulty.production_rate_multiplier,
            hard.difficulty.production_rate_multiplier);
}

TEST_F(AISystemTest, SnapshotExcludesLocalGuardAndPatrolAssignments) {
  Engine::Core::World world;

  auto* strategic = add_world_unit(world, 3, 0.0F, 0.0F, 20.0F, true);
  auto* guard = add_world_unit(world, 3, 10.0F, 0.0F, 20.0F, true);
  auto* patrol = add_world_unit(world, 3, 20.0F, 0.0F, 20.0F, true);
  ASSERT_NE(strategic, nullptr);
  ASSERT_NE(guard, nullptr);
  ASSERT_NE(patrol, nullptr);

  auto* guard_mode = guard->add_component<Engine::Core::GuardModeComponent>();
  guard_mode->active = true;
  guard_mode->has_guard_target = true;
  guard_mode->guard_position_x = 10.0F;
  guard_mode->guard_position_z = 0.0F;

  auto* patrol_mode = patrol->add_component<Engine::Core::PatrolComponent>();
  patrol_mode->patrolling = true;
  patrol_mode->waypoints = {{20.0F, 0.0F}, {25.0F, 0.0F}};

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.friendly_units.size(), 1U);
  EXPECT_EQ(snapshot.friendly_units.front().id, strategic->get_id());
}

TEST_F(AISystemTest, PersonalityChangesArmyCommitmentAndOrganization) {
  auto aggressive = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  auto defensive = aggressive;

  Game::Systems::AI::AIStrategyFactory::apply_personality(
      aggressive, 0.85F, 0.25F, 0.25F);
  Game::Systems::AI::AIStrategyFactory::apply_personality(
      defensive, 0.25F, 0.85F, 0.25F);

  EXPECT_LT(aggressive.reactive_attack_size, defensive.reactive_attack_size);
  EXPECT_LT(aggressive.proactive_attack_size, defensive.proactive_attack_size);
  EXPECT_LT(aggressive.reserve_units, defensive.reserve_units);
  EXPECT_LT(aggressive.attack_formation_spacing, defensive.attack_formation_spacing);
  EXPECT_GT(defensive.desired_defense_tower_count,
            aggressive.desired_defense_tower_count);
}

TEST_F(AISystemTest, PersonalityHarassmentControlsHarassForceSizing) {
  auto passive = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Harasser);
  auto active = passive;

  Game::Systems::AI::AIStrategyFactory::apply_personality(passive, 0.5F, 0.5F, 0.2F);
  Game::Systems::AI::AIStrategyFactory::apply_personality(active, 0.5F, 0.5F, 0.9F);

  EXPECT_EQ(passive.harass_units, 0);
  EXPECT_GT(active.harass_units, passive.harass_units);
}

TEST_F(AISystemTest, AIReasonerBuildsBaseAnchorFromUnitClusterWithoutBarracks) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.friendly_units = {
      make_unit(1, 28.0F, 25.0F),
      make_unit(2, 30.0F, 27.0F),
      make_unit(3, 48.0F, 58.0F),
      make_unit(4, 50.0F, 56.0F),
      make_unit(5, 58.0F, 60.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.has_base_anchor);
  EXPECT_EQ(context.primary_barracks, 0U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 52.0F);
  EXPECT_FLOAT_EQ(context.base_pos_z, 58.0F);
  EXPECT_FLOAT_EQ(context.station.x, 47.0F);
  EXPECT_FLOAT_EQ(context.station.z, 58.0F);
}

TEST_F(AISystemTest, AIReasonerKeepsPrimaryBarracksAnchoredToOriginalBase) {
  Game::Systems::AI::AISnapshot initial_snapshot;
  initial_snapshot.player_id = 3;
  initial_snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 38.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(initial_snapshot, context);
  ASSERT_EQ(context.primary_barracks, 50U);

  Game::Systems::AI::AISnapshot expanded_snapshot;
  expanded_snapshot.player_id = 3;
  expanded_snapshot.friendly_units = {
      make_building(60, 90.0F, 80.0F, Game::Units::SpawnType::Barracks),
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 38.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
  };

  Game::Systems::AI::AIReasoner::update_context(expanded_snapshot, context);

  EXPECT_EQ(context.primary_barracks, 50U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 40.0F);
  EXPECT_FLOAT_EQ(context.base_pos_z, 40.0F);
}

TEST_F(
    AISystemTest,
    AIReasonerChoosesExpansionSiteFromEnemyStrategicObjectiveAndIgnoresNeutralBarracks) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
      make_builder(10, 38.0F, 38.0F),
      make_unit(1, 36.0F, 40.0F),
      make_unit(2, 34.0F, 39.0F),
      make_unit(3, 35.0F, 42.0F),
  };

  auto neutral_barracks = make_enemy(201, 52.0F, 40.0F);
  neutral_barracks.is_building = true;
  neutral_barracks.spawn_type = Game::Units::SpawnType::Barracks;
  neutral_barracks.owner_id = Game::Core::NEUTRAL_OWNER_ID;

  auto enemy_base = make_enemy(301, 100.0F, 40.0F);
  enemy_base.is_building = true;
  enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
  enemy_base.owner_id = 7;

  snapshot.strategic_objectives = {neutral_barracks, enemy_base};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.has_expansion_site);
  EXPECT_GT(context.expansion_site_x, 60.0F);
  EXPECT_LT(context.expansion_site_x, 80.0F);
  EXPECT_FLOAT_EQ(context.expansion_site_z, 40.0F);
}

TEST_F(AISystemTest, GatherBehaviorUsesUnitAnchorWithoutBarracks) {
  Game::Systems::AI::GatherBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {make_unit(1, 10.0F, 10.0F)};

  Game::Systems::AI::AIContext context;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.has_base_anchor = true;
  context.station.x = 40.0F;
  context.station.z = 50.0F;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MoveUnits);
  ASSERT_EQ(commands.front().units.size(), 1U);
  EXPECT_EQ(commands.front().units.front(), 1U);
}

TEST_F(AISystemTest, AIReasonerKeepsDefensiveAIInGatheringWhenEnemyIsDistant) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 140.0F, 140.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);
}

TEST_F(AISystemTest,
       AttackBehaviorDoesNotAdvanceDefensiveGatheringForceTowardDistantEnemy) {
  Game::Systems::AI::AttackBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 90.0F, 90.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.total_units = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);

  EXPECT_TRUE(commands.empty());
}

TEST_F(AISystemTest, ClaimUnitsRefreshesExistingSameTaskAssignments) {
  Game::Systems::AI::AIContext context;
  context.assigned_units[7] = {
      Game::Systems::AI::BehaviorPriority::Normal, 1.0F, "gathering"};

  const auto claimed =
      Game::Systems::AI::claim_units({7},
                                     Game::Systems::AI::BehaviorPriority::Normal,
                                     "gathering",
                                     context,
                                     5.0F,
                                     2.0F);

  ASSERT_EQ(claimed.size(), 1U);
  EXPECT_EQ(claimed.front(), 7U);
  ASSERT_TRUE(context.assigned_units.contains(7));
  EXPECT_FLOAT_EQ(context.assigned_units.at(7).assignment_time, 5.0F);
}

TEST_F(AISystemTest, ARefreshedLowClaimYieldsToAHigherOneOnceItsLockHasRun) {
  Game::Systems::AI::AIContext context;
  for (float t = 0.0F; t <= 3.0F; t += 0.5F) {
    ASSERT_EQ(
        Game::Systems::AI::claim_units(
            {7}, Game::Systems::AI::BehaviorPriority::Low, "gathering", context, t)
            .size(),
        1U);
  }

  const auto stolen = Game::Systems::AI::claim_units(
      {7}, Game::Systems::AI::BehaviorPriority::High, "defending", context, 3.0F);

  ASSERT_EQ(stolen.size(), 1U)
      << "a gather station re-claiming its unit every update reset the lock each "
         "time, so no higher priority could ever take the unit";
  EXPECT_STREQ(context.assigned_units.at(7).assigned_task, "defending");
}

TEST_F(AISystemTest, AFreshLowClaimStillHoldsForItsLock) {
  Game::Systems::AI::AIContext context;
  ASSERT_EQ(
      Game::Systems::AI::claim_units(
          {7}, Game::Systems::AI::BehaviorPriority::Low, "gathering", context, 0.0F)
          .size(),
      1U);

  EXPECT_TRUE(
      Game::Systems::AI::claim_units(
          {7}, Game::Systems::AI::BehaviorPriority::High, "defending", context, 1.0F)
          .empty());
}

TEST_F(AISystemTest, CleanupDeadUnitsRemovesStaleAssignmentsForAliveUnits) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_unit(7, 12.0F, 8.0F)};

  Game::Systems::AI::AIContext context;
  context.assigned_units[7] = {
      Game::Systems::AI::BehaviorPriority::Normal, 1.0F, "attacking"};

  const auto alive =
      Game::Systems::AI::cleanup_dead_units(snapshot, context, snapshot.game_time);

  EXPECT_EQ(alive.size(), 1U);
  EXPECT_TRUE(context.assigned_units.empty());
}

TEST_F(AISystemTest, EntityEngagementRequiresNearbyEnemyNotOldDamage) {
  auto unit = make_unit(7, 10.0F, 10.0F);
  unit.health = 80;

  EXPECT_FALSE(Game::Systems::AI::is_entity_engaged(unit, {}));
  EXPECT_TRUE(
      Game::Systems::AI::is_entity_engaged(unit, {make_enemy(9, 12.0F, 10.0F)}));
}

TEST_F(AISystemTest, CommandFilterKeepsNonDuplicateUnitsInMultiUnitMoveCommands) {
  Game::Systems::AI::AICommandFilter filter;

  Game::Systems::AI::AICommand initial;
  initial.type = Game::Systems::AI::AICommandType::MoveUnits;
  initial.units = {1U, 2U};
  initial.move_target_x = {10.0F, 20.0F};
  initial.move_target_y = {0.0F, 0.0F};
  initial.move_target_z = {10.0F, 20.0F};

  auto first_pass = filter.filter({initial}, 0.0F);
  ASSERT_EQ(first_pass.size(), 1U);

  Game::Systems::AI::AICommand follow_up = initial;
  follow_up.move_target_x = {10.0F, 35.0F};
  follow_up.move_target_z = {10.0F, 35.0F};

  auto second_pass = filter.filter({follow_up}, 1.0F);

  ASSERT_EQ(second_pass.size(), 1U);
  ASSERT_EQ(second_pass.front().units.size(), 1U);
  EXPECT_EQ(second_pass.front().units.front(), 2U);
  ASSERT_EQ(second_pass.front().move_target_x.size(), 1U);
  EXPECT_FLOAT_EQ(second_pass.front().move_target_x.front(), 35.0F);
  EXPECT_FLOAT_EQ(second_pass.front().move_target_z.front(), 35.0F);
}

TEST_F(AISystemTest, CommandFilterForwardsOrdersThatCarryNoUnits) {
  Game::Systems::AI::AICommandFilter filter;

  Game::Systems::AI::AICommand trade;
  trade.type = Game::Systems::AI::AICommandType::TradeResource;
  trade.trade_resource = Game::Systems::ResourceType::Iron;
  trade.trade_is_purchase = true;

  auto forwarded = filter.filter({trade}, 0.0F);

  ASSERT_EQ(forwarded.size(), 1U)
      << "a marketplace order names no unit, so the duplicate filter must let it "
         "through instead of dropping the town's whole gold trade";
  EXPECT_EQ(forwarded.front().type, Game::Systems::AI::AICommandType::TradeResource);
  EXPECT_EQ(forwarded.front().trade_resource, Game::Systems::ResourceType::Iron);

  auto again = filter.filter({trade}, 0.1F);
  EXPECT_EQ(again.size(), 1U) << "a second lot at the same market is not a duplicate";
}

TEST_F(AISystemTest, BuilderBehaviorRequestsBarracksWhenNoneExist) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_builder(11, 18.0F, 12.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.builder_count = 1;
  context.home_count = 2;
  context.defense_tower_count = 1;
  context.barracks_count = 0;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 55.0F;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type,
            Game::Systems::AI::AICommandType::StartBuilderConstruction);
  ASSERT_NE(commands.front().construction_type, nullptr);
  EXPECT_STREQ(commands.front().construction_type, "barracks");
}

TEST_F(AISystemTest, BuilderBehaviorHarvestsMissingStoneBeforeConstruction) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_builder(11, 18.0F, 12.0F)};
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 100);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 10);
  snapshot.resource_nodes.push_back(
      {77, Game::Map::WorldProp::Type::Boulder, 22.0F, 14.0F, false});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.builder_count = 1;
  context.home_count = 2;
  context.defense_tower_count = 1;
  context.barracks_count = 0;
  context.base_pos_x = 20.0F;
  context.base_pos_z = 15.0F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type,
            Game::Systems::AI::AICommandType::StartBuilderHarvest);
  EXPECT_STREQ(commands.front().construction_type, "collect_stone");
  EXPECT_EQ(commands.front().resource_target_id, 77U);
}

TEST_F(AISystemTest, BuilderBehaviorUsesStrategyDrivenBarracksTargets) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_builder(11, 18.0F, 12.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.builder_count = 1;
  context.home_count = 3;
  context.defense_tower_count = 1;
  context.barracks_count = 1;
  context.marketplace_count = 1;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 55.0F;
  context.macro_targets.home_count = 3;
  context.macro_targets.defense_tower_count = 1;
  context.macro_targets.barracks_count = 3;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  ASSERT_NE(commands.front().construction_type, nullptr);
  EXPECT_STREQ(commands.front().construction_type, "barracks");
}

TEST_F(AISystemTest, BuilderBehaviorUsesExpansionSiteForOutpostBarracks) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 8.0F;
  snapshot.friendly_units = {make_builder(11, 78.0F, 58.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Expanding;
  context.builder_count = 1;
  context.home_count = 3;
  context.barracks_count = 1;
  context.has_expansion_site = true;
  context.expansion_site_x = 80.0F;
  context.expansion_site_z = 60.0F;
  context.strategy_config.base_home_target = 3;
  context.strategy_config.desired_outpost_barracks_count = 1;
  context.outpost_barracks_count = 0;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type,
            Game::Systems::AI::AICommandType::StartBuilderConstruction);
  ASSERT_NE(commands.front().construction_type, nullptr);
  EXPECT_STREQ(commands.front().construction_type, "barracks");
  EXPECT_FLOAT_EQ(commands.front().construction_site_x, 80.0F);
  EXPECT_FLOAT_EQ(commands.front().construction_site_z, 60.0F);
}

TEST_F(AISystemTest, BuilderBehaviorSkipsDuplicateExpansionConstructionWhilePending) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 8.0F;
  snapshot.friendly_units = {make_builder(11, 78.0F, 58.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Expanding;
  context.builder_count = 1;
  context.home_count = 3;
  context.barracks_count = 1;
  context.has_expansion_site = true;
  context.expansion_site_x = 80.0F;
  context.expansion_site_z = 60.0F;
  context.expansion_construction_pending = true;
  context.strategy_config.base_home_target = 3;
  context.strategy_config.desired_outpost_barracks_count = 1;
  context.outpost_barracks_count = 0;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::StartBuilderConstruction) {
      continue;
    }
    EXPECT_FALSE(command.construction_site_x == 80.0F &&
                 command.construction_site_z == 60.0F)
        << "a second outpost was ordered on top of the one already being raised";
  }
}

namespace {

void split_map_with_a_river() {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 121;
  map_def.grid.height = 121;
  map_def.grid.tile_size = 1.0F;
  map_def.coordSystem = Game::Map::CoordSystem::World;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -60.0F), QVector3D(0.0F, 0.0F, 60.0F), 8.0F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  if (auto* pathfinder = Game::Systems::NavGrid::get_pathfinder()) {
    pathfinder->update_navigation_grid();
  }
}

} // namespace

TEST_F(AISystemTest, BuildersAreNotSentToASiteAcrossAnImpassableRiver) {
  split_map_with_a_river();
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  const QVector3D west(-30.0F, 0.0F, 10.0F);
  const QVector3D east(30.0F, 0.0F, 10.0F);
  ASSERT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(west));
  ASSERT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(east));
  ASSERT_FALSE(
      pathfinder->can_reach(Game::Systems::NavGrid::world_to_grid(west.x(), west.z()),
                            Game::Systems::NavGrid::world_to_grid(east.x(), east.z())))
      << "the fixture must cut the map in two";

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {make_builder(11, -30.0F, 0.0F)};

  EXPECT_TRUE(
      Game::Systems::AI::builders_can_reach_site(snapshot, "home", west.x(), west.z()));
  EXPECT_FALSE(
      Game::Systems::AI::builders_can_reach_site(snapshot, "home", east.x(), east.z()))
      << "a house ordered on the far bank can never be walked to";
  EXPECT_TRUE(Game::Systems::AI::builders_can_reach_site(
      snapshot, "wall_segment", east.x(), east.z()))
      << "walls are raised by the wall-network builders, not by the approach walk";

  snapshot.friendly_units.clear();
  EXPECT_TRUE(
      Game::Systems::AI::builders_can_reach_site(snapshot, "home", east.x(), east.z()))
      << "with no builder to judge from there is nothing to veto";
}

TEST_F(AISystemTest, TheSitePlannerSkipsASlotTheBuildersCannotWalkTo) {
  split_map_with_a_river();
  const QVector3D builder_spot(-30.0F, 0.0F, 0.0F);
  const QVector3D first_field(18.0F, 0.0F, 14.0F);
  ASSERT_EQ(Game::Systems::site_access_on_foot(
                builder_spot.x(), builder_spot.z(), first_field.x(), first_field.z()),
            Game::Systems::SiteAccess::CutOff)
      << "the fixture must put the second field slot across the river";

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_builder(11, builder_spot.x(), builder_spot.z())};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.base_pos_x = 0.0F;
  context.base_pos_z = 0.0F;

  const Game::Systems::AI::ConstructionLedger ledger;
  int counter = 1;
  const auto site = Game::Systems::AI::find_free_site(
      snapshot, context, ledger, Game::Systems::AI::BUILDING_TYPE_FARM, counter);

  ASSERT_TRUE(site.resolved);
  EXPECT_LT(site.x, 0.0F)
      << "the planner picked the field slot on the far side of the river";
  EXPECT_TRUE(Game::Systems::AI::builders_can_reach_site(
      snapshot, Game::Systems::AI::BUILDING_TYPE_FARM, site.x, site.z));
}

TEST_F(AISystemTest, TheSitePlannerDoesNotRetryASiteThatWasAbandonedAsUnreachable) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_builder(11, 0.0F, 0.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.base_pos_x = 0.0F;
  context.base_pos_z = 0.0F;

  Game::Systems::AI::ConstructionLedger ledger;
  int counter = 0;
  const auto first = Game::Systems::AI::find_free_site(
      snapshot, context, ledger, Game::Systems::AI::BUILDING_TYPE_FARM, counter);
  ASSERT_TRUE(first.resolved);

  ledger.note_site_order(first.x, first.z, -1, snapshot.game_time);
  ledger.note_unreachable_site(
      first.x + 3.0F, first.z - 2.0F, snapshot.game_time + 20.0F);

  snapshot.game_time = 40.0F;
  counter = 0;
  const auto again = Game::Systems::AI::find_free_site(
      snapshot, context, ledger, Game::Systems::AI::BUILDING_TYPE_FARM, counter);
  ASSERT_TRUE(again.resolved);
  EXPECT_GT(std::hypot(again.x - first.x, again.z - first.z), 4.0F)
      << "the planner picked the slot its builders had just given up on";

  snapshot.game_time = 700.0F;
  counter = 0;
  const auto later = Game::Systems::AI::find_free_site(
      snapshot, context, ledger, Game::Systems::AI::BUILDING_TYPE_FARM, counter);
  ASSERT_TRUE(later.resolved);
  EXPECT_FLOAT_EQ(later.x, first.x)
      << "the memory of an abandoned slot must fade so the ground can be retried";
  EXPECT_FLOAT_EQ(later.z, first.z);
}

TEST_F(AISystemTest, TheLedgerBlocksThePlanSlotOfAnAbandonedSiteForAWhile) {
  Game::Systems::AI::ConstructionLedger ledger;
  ledger.note_site_order(40.0F, 40.0F, 3, 5.0F);
  ledger.note_unreachable_site(46.0F, 44.0F, 50.0F);

  EXPECT_TRUE(ledger.site_was_abandoned(40.0F, 40.0F, 60.0F))
      << "the ordered slot, not only the nudged spot the crew walked to, is remembered";
  EXPECT_TRUE(ledger.site_was_abandoned(46.0F, 44.0F, 60.0F));
  EXPECT_FALSE(ledger.site_was_abandoned(80.0F, 80.0F, 60.0F));

  const auto blocked = ledger.blocked_plan_slots_at(60.0F);
  EXPECT_NE(std::find(blocked.begin(), blocked.end(), 3), blocked.end());

  ledger.note_unreachable_site(46.5F, 44.0F, 55.0F);
  EXPECT_EQ(ledger.blocked_plan_slots_at(60.0F).size(), 1U)
      << "every crew of one abandoned site reports it; that is still one site";

  EXPECT_FALSE(ledger.site_was_abandoned(40.0F, 40.0F, 5000.0F));
  EXPECT_TRUE(ledger.blocked_plan_slots_at(5000.0F).empty());
}

TEST_F(AISystemTest, BuilderBehaviorDoesNotReorderAnOutpostItsBuildersGaveUpOn) {
  Game::Systems::AI::AIContext fresh;
  fresh.player_id = 3;
  fresh.state = Game::Systems::AI::AIState::Expanding;
  fresh.builder_count = 1;
  fresh.home_count = 3;
  fresh.barracks_count = 1;
  fresh.has_expansion_site = true;
  fresh.expansion_site_x = 80.0F;
  fresh.expansion_site_z = 60.0F;
  fresh.strategy_config.base_home_target = 3;
  fresh.strategy_config.desired_outpost_barracks_count = 1;
  fresh.outpost_barracks_count = 0;

  const auto ordered_at_the_outpost =
      [](const std::vector<Game::Systems::AI::AICommand>& commands) {
        return std::any_of(
            commands.begin(),
            commands.end(),
            [](const Game::Systems::AI::AICommand& command) {
              return command.type ==
                         Game::Systems::AI::AICommandType::StartBuilderConstruction &&
                     std::hypot(command.construction_site_x - 80.0F,
                                command.construction_site_z - 60.0F) < 4.0F;
            });
      };

  Game::Systems::AI::BuilderBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 8.0F;
  snapshot.friendly_units = {make_builder(11, 78.0F, 58.0F)};

  auto context = fresh;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);
  ASSERT_TRUE(ordered_at_the_outpost(commands)) << "the fixture must order the outpost";

  auto gave_up = make_builder(11, 78.0F, 58.0F);
  gave_up.builder_production.gave_up_site_unreachable = true;
  gave_up.builder_production.construction_site_x = 80.0F;
  gave_up.builder_production.construction_site_z = 60.0F;
  snapshot.game_time = 40.0F;
  snapshot.friendly_units = {gave_up};

  context = fresh;
  commands.clear();
  behavior.execute(snapshot, context, 3.1F, commands);

  snapshot.game_time = 50.0F;
  snapshot.friendly_units = {make_builder(11, 78.0F, 58.0F)};
  context = fresh;
  commands.clear();
  behavior.execute(snapshot, context, 3.1F, commands);
  EXPECT_FALSE(ordered_at_the_outpost(commands))
      << "the planner paid for, abandoned and re-ordered the same unreachable outpost";
}

TEST_F(AISystemTest, BuilderBehaviorDoesNotOrderAnOutpostAcrossAnImpassableRiver) {
  split_map_with_a_river();

  Game::Systems::AI::BuilderBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 8.0F;
  snapshot.friendly_units = {make_builder(11, -30.0F, 0.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Expanding;
  context.builder_count = 1;
  context.home_count = 3;
  context.barracks_count = 1;
  context.has_base_anchor = true;
  context.base_pos_x = -30.0F;
  context.base_pos_z = 0.0F;
  context.has_expansion_site = true;
  context.expansion_site_x = 30.0F;
  context.expansion_site_z = 10.0F;
  context.strategy_config.base_home_target = 3;
  context.strategy_config.desired_outpost_barracks_count = 1;
  context.outpost_barracks_count = 0;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::StartBuilderConstruction) {
      continue;
    }
    EXPECT_LT(command.construction_site_x, 0.0F)
        << "an order was sent to a site no builder can walk to";
  }
}

TEST_F(AISystemTest, SnapshotBuilderFiltersEnemiesByOwnedVision) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  auto* visible_enemy = add_world_unit(world, 7, 8.0F, 0.0F, 12.0F, false, false);
  (void)add_world_unit(world, 7, 30.0F, 0.0F, 12.0F, false, false);
  (void)add_world_unit(world, 3, 0.0F, 0.0F, 12.0F, true, false);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.visible_enemies.size(), 1U);
  EXPECT_EQ(snapshot.visible_enemies.front().id, visible_enemy->get_id());
}

TEST_F(AISystemTest, SnapshotBuilderUsesBuildingVisionForBaseDefense) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  auto* visible_enemy = add_world_unit(world, 7, 15.0F, 0.0F, 12.0F, false, false);
  (void)add_world_unit(
      world, 3, 0.0F, 0.0F, 5.0F, true, true, Game::Units::SpawnType::Barracks);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.visible_enemies.size(), 1U);
  EXPECT_EQ(snapshot.visible_enemies.front().id, visible_enemy->get_id());
}

TEST_F(AISystemTest, SepulcherStrategyParsesAliasesAndDisablesEconomyTargets) {
  EXPECT_EQ(Game::Systems::AI::AIStrategyFactory::parse_strategy("sepulcher_defense"),
            Game::Systems::AI::AIStrategy::SepulcherDefense);
  EXPECT_EQ(Game::Systems::AI::AIStrategyFactory::parse_strategy("undead_defense"),
            Game::Systems::AI::AIStrategy::SepulcherDefense);

  const auto config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::SepulcherDefense);
  EXPECT_EQ(config.target_builder_count, 0);
  EXPECT_EQ(config.base_home_target, 0);
  EXPECT_EQ(config.desired_barracks_count, 0);
  EXPECT_EQ(config.desired_defense_tower_count, 0);
  EXPECT_EQ(config.desired_outpost_barracks_count, 0);
  EXPECT_EQ(config.harass_units, 0);
  EXPECT_GT(config.reserve_units, 0);
}

TEST_F(AISystemTest, SnapshotBuilderAddsShrineAndRuinDefenseAnchorsForSepulcherAI) {
  register_sepulcher_nation();
  initialize_world_props({{1, Game::Map::WorldProp::Type::MagicShrine, 12.0F, 14.0F},
                          {2, Game::Map::WorldProp::Type::Ruins, 18.0F, 20.0F},
                          {3, Game::Map::WorldProp::Type::Tent, 2.0F, 3.0F}});

  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "Sepulcher");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");
  (void)add_world_unit(world, 3, 10.0F, 10.0F, 12.0F, true, false);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.defense_anchors.size(), 2U);
  EXPECT_FLOAT_EQ(snapshot.defense_anchors[0].pos_x, 12.0F);
  EXPECT_FLOAT_EQ(snapshot.defense_anchors[1].pos_x, 18.0F);
}

TEST_F(AISystemTest, SepulcherReasonerPrefersStructuralShrineAnchorWithoutBarracks) {
  register_sepulcher_nation();

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.friendly_units = {
      make_unit(1, 13.0F, 11.0F),
      make_unit(2, 12.0F, 9.0F),
      make_unit(3, 70.0F, 70.0F),
  };
  snapshot.defense_anchors = {
      make_enemy(901, 12.0F, 10.0F),
      make_enemy(902, 80.0F, 80.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.has_base_anchor);
  EXPECT_TRUE(context.anchor_is_structural);
  EXPECT_EQ(context.primary_barracks, 0U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 12.0F);
  EXPECT_FLOAT_EQ(context.base_pos_z, 10.0F);
  EXPECT_FLOAT_EQ(context.station.x, 12.0F);
  EXPECT_FLOAT_EQ(context.station.z, 10.0F);
}

TEST_F(AISystemTest, NoEconomyBehaviorsDoNotRequestProductionBuildersOrExpansion) {
  register_sepulcher_nation();

  Game::Systems::AI::ProductionBehavior production_behavior;
  Game::Systems::AI::BuilderBehavior builder_behavior;
  Game::Systems::AI::ExpandBehavior expand_behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_builder(11, 18.0F, 12.0F),
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 42.0F, 40.0F),
      make_unit(2, 43.0F, 41.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.nation = Game::Systems::NationRegistry::instance().get_nation_for_player(
      context.player_id);
  context.state = Game::Systems::AI::AIState::Expanding;
  context.builder_count = 1;
  context.total_units = 3;
  context.max_troops_per_player = 500;
  context.has_expansion_site = true;

  EXPECT_FALSE(production_behavior.should_execute(snapshot, context));
  EXPECT_FALSE(builder_behavior.should_execute(snapshot, context));
  EXPECT_FALSE(expand_behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  production_behavior.execute(snapshot, context, 2.0F, commands);
  builder_behavior.execute(snapshot, context, 4.0F, commands);
  expand_behavior.execute(snapshot, context, 2.0F, commands);
  EXPECT_TRUE(commands.empty());
}

TEST_F(AISystemTest, EstablishedSepulcherShrinesRaiseOnlyOneDragon) {
  using namespace Game::Systems::AI;
  using Game::Units::SpawnType;
  using Game::Units::TroopType;
  auto& nations = Game::Systems::NationRegistry::instance();
  Game::Systems::initialize_default_content(nations);
  AIContext context;
  context.player_id = 3;
  context.nation = nations.get_nation(Game::Systems::NationID::IronSepulcher);
  ASSERT_NE(context.nation, nullptr);
  AISnapshot snapshot;
  snapshot.sepulcher_expansion_enabled = true;
  snapshot.max_troops_per_player = 360;
  for (int id : {11, 12}) {
    auto shrine = make_building(id, 12.0F, 10.0F, SpawnType::Barracks);
    shrine.production.has_component = true;
    snapshot.friendly_units.push_back(shrine);
  }
  for (int id = 1; id <= 5; ++id) {
    auto unit = make_unit(id, 14.0F, 10.0F);
    unit.spawn_type = SpawnType::SkeletonSwordsman;
    snapshot.friendly_units.push_back(unit);
  }
  const auto dragons_ordered = [&] {
    ProductionBehavior behavior;
    std::vector<AICommand> orders;
    behavior.execute(snapshot, context, 16.0F, orders);
    return std::count_if(orders.begin(), orders.end(), [](const AICommand& order) {
      return order.type == AICommandType::StartProduction &&
             order.product_type == TroopType::IronDragon;
    });
  };
  EXPECT_EQ(dragons_ordered(), 0);
  auto priest = make_unit(6, 14.0F, 10.0F);
  priest.spawn_type = SpawnType::GravePriest;
  snapshot.friendly_units.push_back(priest);
  snapshot.sepulcher_dragon_reserved = true;
  EXPECT_EQ(dragons_ordered(), 0);
  snapshot.sepulcher_dragon_reserved = false;
  EXPECT_EQ(dragons_ordered(), 1);
  snapshot.friendly_units.front().production.queued = {TroopType::IronDragon};
  EXPECT_EQ(dragons_ordered(), 0);
  snapshot.friendly_units.front().production.queued.clear();
  auto dragon = make_unit(7, 14.0F, 10.0F);
  dragon.spawn_type = SpawnType::IronDragon;
  snapshot.friendly_units.push_back(dragon);
  EXPECT_EQ(dragons_ordered(), 0);
}

TEST_F(AISystemTest, SepulcherStateMachineStaysLocalAndReturnsToGathering) {
  register_sepulcher_nation();

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 20.0F;
  snapshot.friendly_units = {
      make_unit(1, 12.0F, 10.0F),
      make_unit(2, 13.0F, 9.0F),
      make_unit(3, 14.0F, 10.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 60.0F, 60.0F)};
  snapshot.defense_anchors = {make_enemy(901, 12.0F, 10.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::SepulcherDefense);
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);

  context.state = Game::Systems::AI::AIState::Defending;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  context.nearby_threat_count = 0;
  context.barracks_under_threat = false;
  context.buildings_under_attack.clear();
  context.last_local_threat_time = 5.0F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);
}

TEST_F(AISystemTest, SnapshotBuilderOnlyOffersScoutedStrategicObjectives) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  auto* hidden_enemy_base = add_world_unit(
      world, 7, 60.0F, 0.0F, 12.0F, false, true, Game::Units::SpawnType::Barracks);
  auto* scout = add_world_unit(world, 3, 0.0F, 0.0F, 12.0F, true, false);

  Game::Systems::AI::KnownObjectives known;
  const auto unscouted = Game::Systems::AI::AISnapshotBuilder::build(world, 3, &known);
  EXPECT_TRUE(unscouted.visible_enemies.empty());
  EXPECT_TRUE(unscouted.strategic_objectives.empty())
      << "a base nothing has seen was handed to the planner";

  auto* transform = world.try_get<Engine::Core::TransformComponent>(scout->get_id());
  ASSERT_NE(transform, nullptr);
  transform->position.x = 58.0F;

  const auto scouted = Game::Systems::AI::AISnapshotBuilder::build(world, 3, &known);
  ASSERT_EQ(scouted.strategic_objectives.size(), 1U);
  EXPECT_EQ(scouted.strategic_objectives.front().id, hidden_enemy_base->get_id());

  transform->position.x = 0.0F;
  const auto remembered = Game::Systems::AI::AISnapshotBuilder::build(world, 3, &known);
  ASSERT_EQ(remembered.strategic_objectives.size(), 1U);
  EXPECT_EQ(remembered.strategic_objectives.front().id, hidden_enemy_base->get_id());
  EXPECT_TRUE(remembered.visible_enemies.empty());
}

TEST_F(AISystemTest, DefensiveAILeavesDefendingWhenOnlyDistantEnemyRemainsVisible) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 20.0F;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 120.0F, 120.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Defending;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  context.last_local_threat_time = 10.0F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);
}

TEST_F(AISystemTest, BuildingAttackMemoryKeepsAIInDefendingState) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 20.0F;
  auto barracks = make_unit(44, 32.0F, 22.0F);
  barracks.is_building = true;
  barracks.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.friendly_units = {
      make_unit(1, 30.0F, 20.0F),
      make_unit(2, 32.0F, 22.0F),
      make_unit(3, 34.0F, 24.0F),
      barracks,
  };
  snapshot.visible_enemies = {make_enemy(101, 120.0F, 120.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Defending;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  context.last_local_threat_time = 5.0F;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  context.buildings_under_attack[44] = 19.5F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Defending);
}

TEST_F(AISystemTest, StructuralBaseRequiresArmyAssemblyBeforeProactiveAttack) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 70.0F, 70.0F),
      make_unit(2, 72.0F, 70.0F),
      make_unit(3, 74.0F, 70.0F),
      make_unit(4, 76.0F, 70.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Aggressive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_TRUE(context.anchor_is_structural);
  EXPECT_LT(context.assembled_unit_count, context.macro_targets.assembly_size);

  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);

  snapshot.game_time = 12.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 35.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
      make_unit(3, 34.0F, 39.0F),
      make_unit(4, 35.0F, 42.0F),
  };

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_GE(context.assembled_unit_count, context.macro_targets.assembly_size);

  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Attacking);
}

TEST_F(AISystemTest, AIReasonerTransitionsToExpandingForOutpostPlan) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
      make_builder(10, 38.0F, 38.0F),
      make_unit(1, 36.0F, 40.0F),
      make_unit(2, 34.0F, 39.0F),
      make_unit(3, 35.0F, 42.0F),
  };
  auto enemy_base = make_enemy(301, 100.0F, 40.0F);
  enemy_base.is_building = true;
  enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.strategic_objectives = {enemy_base};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_TRUE(context.has_expansion_site);
  EXPECT_EQ(context.builder_count, 1);
  EXPECT_EQ(context.outpost_barracks_count, 0);
  EXPECT_EQ(context.outpost_home_count, 0);
  EXPECT_EQ(context.effective_reserve_units, 1);
  EXPECT_GE(context.assembled_unit_count, 3);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Expanding);
}

TEST_F(AISystemTest, AIReasonerKeepsStableReserveAssignmentsAcrossUpdates) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 40.5F, 40.0F),
      make_unit(2, 41.0F, 40.0F),
      make_unit(3, 52.0F, 40.0F),
      make_unit(4, 54.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  context.strategy_config.reserve_units = 2;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.reserve_unit_ids.size(), 2U);
  const auto first_reserve_ids = context.reserve_unit_ids;

  snapshot.game_time = 12.0F;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_EQ(context.reserve_unit_ids, first_reserve_ids);
}

TEST_F(AISystemTest, AIReasonerKeepsStableHarassAssignmentsAcrossUpdates) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 40.5F, 40.0F),
      make_unit(2, 41.0F, 40.0F),
      make_unit(3, 58.0F, 42.0F),
      make_unit(4, 60.0F, 44.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Harasser);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.effective_harass_units, 2);
  ASSERT_EQ(context.harass_unit_ids.size(), 2U);
  const auto first_harass_ids = context.harass_unit_ids;

  snapshot.game_time = 12.0F;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_EQ(context.harass_unit_ids, first_harass_ids);
}

TEST_F(AISystemTest, AIReasonerDoesNotCountHarassUnitsTowardProactiveAttackThreshold) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 15.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 35.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
      make_unit(3, 37.0F, 40.0F),
      make_unit(4, 52.0F, 42.0F),
      make_unit(5, 56.0F, 44.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Aggressive);
  context.strategy_config.harass_units = 3;
  context.strategy_config.harassment_range = 60.0F;
  context.strategy_config.reactive_attack_size = 2;
  context.strategy_config.proactive_attack_size = 5;
  context.strategy_config.desired_assembly_size = 5;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;

  ASSERT_EQ(context.effective_harass_units, 3);

  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);

  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);
}

TEST_F(AISystemTest, AIReasonerUsesExplicitProactiveAttackThreshold) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 35.0F, 40.0F),
      make_unit(2, 36.0F, 40.0F),
      make_unit(3, 34.0F, 39.0F),
      make_unit(4, 35.0F, 42.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  context.strategy_config.desired_assembly_size = 4;
  context.strategy_config.proactive_attack_size = 6;
  context.strategy_config.reserve_units = 0;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Gathering);

  context.strategy_config.proactive_attack_size = 4;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_EQ(context.assembled_unit_count, 4);
  EXPECT_EQ(context.macro_targets.assembly_size, 4);
  context.state = Game::Systems::AI::AIState::Gathering;
  context.state_timer = 3.1F;
  context.decision_timer = 2.1F;
  Game::Systems::AI::AIReasoner::update_state_machine(snapshot, context, 0.0F);
  EXPECT_EQ(context.state, Game::Systems::AI::AIState::Attacking);
}

TEST_F(AISystemTest, GatherBehaviorDoesNotPullReserveUnitsToRally) {
  Game::Systems::AI::GatherBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 6.0F;
  snapshot.friendly_units = {
      make_unit(1, 40.5F, 40.0F),
      make_unit(2, 10.0F, 10.0F),
      make_unit(3, 12.0F, 10.0F),
      make_unit(4, 14.0F, 10.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 40.0F;
  context.station.x = 55.0F;
  context.station.z = 40.0F;
  context.reserve_unit_ids = {1U};
  context.effective_reserve_units = 1;
  context.macro_targets.gather_spacing = 1.5F;
  context.macro_targets.assembly_radius = 10.0F;
  context.strategy_config.reserve_hold_radius = 6.0F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  ASSERT_FALSE(commands.empty());
  bool rally_order_seen = false;
  for (const auto& command : commands) {
    EXPECT_TRUE(steers_units(command));
    const bool has_reserve =
        std::find(command.units.begin(), command.units.end(), 1U) !=
        command.units.end();
    const bool has_attack_force =
        std::find(command.units.begin(), command.units.end(), 2U) !=
        command.units.end();
    EXPECT_FALSE(has_reserve && has_attack_force)
        << "the reserve marched off with the attack force";
    if (has_attack_force) {
      rally_order_seen = true;
    }
    if (has_reserve) {
      for (std::size_t i = 0; i < command.units.size(); ++i) {
        if (command.units[i] != 1U) {
          continue;
        }
        const auto destination = destination_for(command, i);
        const float dx = destination.x() - context.base_pos_x;
        const float dz = destination.z() - context.base_pos_z;
        EXPECT_LE(std::sqrt(dx * dx + dz * dz),
                  context.strategy_config.reserve_hold_radius + 2.0F)
            << "the reserve was posted away from the base it holds";
      }
    }
  }
  EXPECT_TRUE(rally_order_seen);
}

TEST_F(AISystemTest, ExpandBehaviorMovesAttackForceToExpansionSite) {
  Game::Systems::AI::ExpandBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 6.0F;
  snapshot.friendly_units = {
      make_unit(1, 20.0F, 20.0F),
      make_unit(2, 22.0F, 20.0F),
      make_unit(3, 24.0F, 20.0F),
      make_unit(4, 26.0F, 20.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Expanding;
  context.has_expansion_site = true;
  context.expansion_site_x = 80.0F;
  context.expansion_site_z = 60.0F;
  context.reserve_unit_ids = {1U};
  context.effective_reserve_units = 1;
  context.harass_unit_ids = {2U};
  context.effective_harass_units = 1;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MoveUnits);
  EXPECT_EQ(commands.front().units, (std::vector<Engine::Core::EntityID>{3U, 4U}));
}

TEST_F(AISystemTest, GatherBehaviorDoesNotPullHarassUnitsToRally) {
  Game::Systems::AI::GatherBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 6.0F;
  snapshot.friendly_units = {
      make_unit(1, 10.0F, 10.0F),
      make_unit(2, 12.0F, 10.0F),
      make_unit(3, 14.0F, 10.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.has_base_anchor = true;
  context.station.x = 40.0F;
  context.station.z = 40.0F;
  context.harass_unit_ids = {3U};
  context.effective_harass_units = 1;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_TRUE(steers_units(commands.front()));
  EXPECT_EQ(commands.front().units, (std::vector<Engine::Core::EntityID>{1U, 2U}));
}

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

TEST_F(AISystemTest, DefendBehaviorPrefersReserveUnitsForSmallThreats) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 40.5F, 40.0F),
      make_unit(2, 41.0F, 40.0F),
      make_unit(3, 65.0F, 40.0F),
      make_unit(4, 67.0F, 40.0F),
  };
  snapshot.visible_enemies = {make_enemy(101, 52.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Defending;
  context.primary_barracks = 50;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 40.0F;
  context.reserve_unit_ids = {1U, 2U};
  context.effective_reserve_units = 2;
  context.buildings_under_attack[50] = 9.5F;
  context.idle_units = 4;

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

TEST_F(AISystemTest, BaseManagerClustersBuildingsIntoDistinctBases) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_building(61, 44.0F, 38.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 100.0F, 40.0F),
      make_building(71, 104.0F, 42.0F, Game::Units::SpawnType::Home),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  ASSERT_EQ(context.bases.size(), 2U);
  EXPECT_NE(context.bases[0].id, context.bases[1].id);

  const auto* main = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(main, nullptr);
  EXPECT_EQ(main->role, Game::Systems::AI::BaseRole::Main);
  EXPECT_EQ(main->primary_barracks, 50U);
  EXPECT_EQ(main->barracks_count, 1);
  EXPECT_EQ(main->home_count, 2);

  const auto* second =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 100.0F, 40.0F);
  ASSERT_NE(second, nullptr);
  EXPECT_NE(second->id, main->id);
  EXPECT_EQ(second->primary_barracks, 70U);
  EXPECT_NE(second->role, Game::Systems::AI::BaseRole::Main);
}

TEST_F(AISystemTest, BaseManagerSeparatesProductionAndDefensiveResponsibilities) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 100.0F, 40.0F),
      make_building(80, 40.0F, 100.0F, Game::Units::SpawnType::DefenseTower),
      make_building(81, 44.0F, 104.0F, Game::Units::SpawnType::Home),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  ASSERT_EQ(context.bases.size(), 3U);

  const auto* production =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 100.0F, 40.0F);
  const auto* defensive =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 40.0F, 100.0F);
  ASSERT_NE(production, nullptr);
  ASSERT_NE(defensive, nullptr);

  EXPECT_GT(production->barracks_count, 0);
  EXPECT_EQ(defensive->barracks_count, 0);
  EXPECT_EQ(defensive->role, Game::Systems::AI::BaseRole::Defensive);
  EXPECT_NE(production->role, Game::Systems::AI::BaseRole::Defensive);
}

TEST_F(AISystemTest, ASoldierOnTheOuterSlotOfAWideStationIsStationedNotLeftAtSpawn) {

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 0.0F, 10.0F),
      make_unit(60, 0.0F, 11.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.station.x = 0.0F;
  context.station.z = 22.0F;
  context.macro_targets.assembly_radius = 9.0F;
  context.station.required_radius = 12.0F;

  Game::Systems::AI::update_station_report(snapshot, context);

  EXPECT_EQ(context.station_report.stationed, 1)
      << "a soldier on its outer slot, inside the ground the formation needs, "
         "was not counted at its station";
  EXPECT_EQ(context.station_report.at_spawn, 0)
      << "a soldier the AI stationed was reported as left by its barracks";
}

TEST_F(AISystemTest, BaseManagerKeepsBaseIdentityAcrossUpdates) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 100.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.bases.size(), 2U);
  const int main_id = context.main_base_id;
  const auto* second_before =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 100.0F, 40.0F);
  ASSERT_NE(second_before, nullptr);
  const int second_id = second_before->id;

  snapshot.game_time = 20.0F;
  snapshot.friendly_units.push_back(
      make_building(71, 103.0F, 41.0F, Game::Units::SpawnType::Home));

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  ASSERT_EQ(context.bases.size(), 2U);
  EXPECT_EQ(context.main_base_id, main_id);
  const auto* second_after =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 101.0F, 40.0F);
  ASSERT_NE(second_after, nullptr);
  EXPECT_EQ(second_after->id, second_id);
}

TEST_F(AISystemTest, ProductionContinuesFromSurvivingBaseWhenMainBaseIsDestroyed) {
  register_economy_nation();
  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 100.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  const auto* main = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(main, nullptr);
  ASSERT_EQ(main->primary_barracks, 50U);
  const int destroyed_base_id = main->id;

  Game::Systems::AI::AISnapshot after_loss;
  after_loss.player_id = 3;
  after_loss.game_time = 25.0F;
  after_loss.friendly_units = {make_barracks(70, 100.0F, 40.0F)};

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      after_loss, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(after_loss, context);

  ASSERT_EQ(context.bases.size(), 1U);
  EXPECT_NE(context.main_base_id, destroyed_base_id);
  EXPECT_EQ(context.primary_barracks, 70U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 100.0F);

  std::vector<Game::Systems::AI::AICommand> commands;
  ASSERT_TRUE(behavior.should_execute(after_loss, context));
  behavior.execute(after_loss, context, 5.0F, commands);

  const auto production_commands = std::count_if(
      commands.begin(), commands.end(), [](const Game::Systems::AI::AICommand& cmd) {
        return cmd.type == Game::Systems::AI::AICommandType::StartProduction;
      });
  EXPECT_EQ(production_commands, 1);
  for (const auto& cmd : commands) {
    if (cmd.type == Game::Systems::AI::AICommandType::StartProduction) {
      EXPECT_EQ(cmd.building_id, 70U);
    }
  }
}

TEST_F(AISystemTest, BaseManagerReleasesAssignmentsOwnedByADestroyedBase) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 100.0F, 40.0F),
      make_unit(1, 101.0F, 41.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  const auto* outpost =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 100.0F, 40.0F);
  ASSERT_NE(outpost, nullptr);

  const auto claimed =
      Game::Systems::AI::claim_units({1},
                                     Game::Systems::AI::BehaviorPriority::High,
                                     "defending",
                                     context,
                                     snapshot.game_time,
                                     2.0F,
                                     outpost->id);
  ASSERT_EQ(claimed.size(), 1U);
  ASSERT_TRUE(context.assigned_units.contains(1));

  Game::Systems::AI::AISnapshot after_loss;
  after_loss.player_id = 3;
  after_loss.game_time = 12.0F;
  after_loss.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_unit(1, 101.0F, 41.0F),
  };

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      after_loss, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(after_loss, context);

  EXPECT_EQ(context.reassigned_units_last_update, 1);
  EXPECT_FALSE(context.assigned_units.contains(1));
}

TEST_F(AISystemTest, BaseManagerMigratesStrategicCenterToStrongerForwardBase) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 100.0F, 40.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  const auto* main = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(main, nullptr);
  ASSERT_EQ(main->primary_barracks, 50U);

  snapshot.game_time = 40.0F;
  snapshot.friendly_units.push_back(make_barracks(71, 104.0F, 42.0F));
  snapshot.friendly_units.push_back(
      make_building(72, 96.0F, 44.0F, Game::Units::SpawnType::Home));
  snapshot.friendly_units.push_back(
      make_building(73, 103.0F, 36.0F, Game::Units::SpawnType::Home));

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  const auto* migrated = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(migrated, nullptr);
  EXPECT_EQ(migrated->primary_barracks, 70U);
  EXPECT_EQ(context.primary_barracks, 70U);
  EXPECT_FLOAT_EQ(context.base_pos_x, 100.0F);
}

TEST_F(AISystemTest, HomeIsTheCampTheCommanderHoldsEvenIfAnotherIsLarger) {
  auto commander = make_unit(1, 48.0F, 44.0F);
  commander.is_commander = true;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 200.0F, 40.0F),
      make_building(71, 196.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(72, 203.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(73, 206.0F, 44.0F, Game::Units::SpawnType::DefenseTower),
      commander,
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  for (const float now : {10.0F, 12.0F}) {
    snapshot.game_time = now;
    Game::Systems::AI::AIReasoner::update_context(snapshot, context);
    const auto* home = Game::Systems::AI::AIBaseManager::main_base(context);
    ASSERT_NE(home, nullptr);
    EXPECT_EQ(home->primary_barracks, 50U) << "at " << now;
  }

  snapshot.game_time = 14.0F;
  snapshot.friendly_units.pop_back();
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  const auto* heaviest = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(heaviest, nullptr);
  EXPECT_EQ(heaviest->primary_barracks, 70U) << "weight decides once nobody holds it";
}

TEST_F(AISystemTest, IsolatedBaseKeepsOwnRallyAndReportsItsOwnThreat) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 140.0F, 140.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 142.0F, 141.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  const auto* isolated =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 140.0F, 140.0F);
  const auto* main = Game::Systems::AI::AIBaseManager::main_base(context);
  ASSERT_NE(isolated, nullptr);
  ASSERT_NE(main, nullptr);

  EXPECT_TRUE(isolated->under_threat);
  EXPECT_FALSE(main->under_threat);
  EXPECT_FLOAT_EQ(isolated->rally_x, 135.0F);
  EXPECT_FLOAT_EQ(isolated->rally_z, 140.0F);
  EXPECT_FLOAT_EQ(main->rally_x, 35.0F);
  EXPECT_FLOAT_EQ(isolated->last_threat_time, 10.0F);
}

TEST_F(AISystemTest, DefendBehaviorDefendsThreatenedSecondaryBase) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 140.0F, 140.0F),
      make_unit(1, 60.0F, 60.0F),
      make_unit(2, 62.0F, 62.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 145.0F, 142.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  const auto* threatened =
      Game::Systems::AI::AIBaseManager::base_for_position(context, 140.0F, 140.0F);
  ASSERT_NE(threatened, nullptr);
  ASSERT_TRUE(threatened->under_threat);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_FALSE(commands.empty());
  const auto& response = commands.front();
  EXPECT_EQ(response.type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(response.target_id, 200U);
  ASSERT_FALSE(response.units.empty());

  for (const auto unit_id : response.units) {
    ASSERT_TRUE(context.assigned_units.contains(unit_id));
    EXPECT_EQ(context.assigned_units[unit_id].base_id, threatened->id);
  }
}

TEST_F(AISystemTest, ProductionBehaviorSetsRallyPointPerBase) {
  register_economy_nation();
  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_barracks(70, 140.0F, 140.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  std::unordered_map<Engine::Core::EntityID, std::pair<float, float>> rally_by_building;
  for (const auto& cmd : commands) {
    if (cmd.type == Game::Systems::AI::AICommandType::SetRallyPoint) {
      rally_by_building[cmd.building_id] = {cmd.rally_x, cmd.rally_z};
    }
  }

  ASSERT_EQ(rally_by_building.size(), 2U);
  EXPECT_FLOAT_EQ(rally_by_building[50].first, 35.0F);
  EXPECT_FLOAT_EQ(rally_by_building[50].second, 40.0F);
  EXPECT_FLOAT_EQ(rally_by_building[70].first, 135.0F);
  EXPECT_FLOAT_EQ(rally_by_building[70].second, 140.0F);
}

namespace {

void register_priced_roman_nation() {
  Game::Systems::Nation nation;
  nation.id = Game::Systems::NationID::RomanRepublic;
  nation.display_name = "Rome";
  nation.playable = true;
  nation.has_economy = true;
  nation.ai_profile = "standard";
  auto troop =
      [&nation](Game::Units::TroopType type, int cost, int wood, int iron, bool melee) {
        Game::Systems::TroopType entry;
        entry.unit_type = type;
        entry.cost = cost;
        entry.is_melee = melee;
        entry.priority = 1;
        entry.resource_costs.set(Game::Systems::ResourceType::Wood, wood);
        entry.resource_costs.set(Game::Systems::ResourceType::Iron, iron);
        nation.available_troops.push_back(entry);
      };
  troop(Game::Units::TroopType::Builder, 12, 20, 0, true);
  troop(Game::Units::TroopType::Spearman, 24, 30, 15, true);
  troop(Game::Units::TroopType::Archer, 20, 30, 10, false);
  Game::Systems::NationRegistry::instance().register_nation(std::move(nation));
  Game::Systems::NationRegistry::instance().set_player_nation(
      3, Game::Systems::NationID::RomanRepublic);
}

auto started_products(const std::vector<Game::Systems::AI::AICommand>& commands)
    -> std::vector<Game::Units::TroopType> {
  std::vector<Game::Units::TroopType> started;
  for (const auto& command : commands) {
    if (command.type == Game::Systems::AI::AICommandType::StartProduction) {
      started.push_back(command.product_type);
    }
  }
  return started;
}

} // namespace

TEST_F(AISystemTest, AFootHeavyTownStillRaisesTheBuilderItHasNone) {
  register_priced_roman_nation();

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  auto barracks = make_barracks(50, 40.0F, 40.0F);
  barracks.production.manpower_available = 42;
  snapshot.friendly_units.push_back(barracks);
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 40.0F + static_cast<float>(id), 50.0F));
  }
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 320);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 130);
  snapshot.has_resource_snapshot = true;

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;
  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.builder_count, 0);

  Game::Systems::AI::ProductionBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  const auto started = started_products(commands);
  ASSERT_FALSE(started.empty())
      << "the barracks waited for a builder it had already passed over";
  EXPECT_EQ(started.front(), Game::Units::TroopType::Builder)
      << "a builder is a worker, not a share of the foot";
}

TEST_F(AISystemTest, ABesiegedTownSpendsNoTimberOnASpareBuilder) {
  register_priced_roman_nation();

  auto spare_builder_bought = [](bool besieged) {
    Game::Systems::AI::AISnapshot snapshot;
    snapshot.player_id = 3;
    snapshot.game_time = 10.0F;
    auto barracks = make_barracks(50, 40.0F, 40.0F);
    barracks.production.manpower_available = 42;
    snapshot.friendly_units.push_back(barracks);
    for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
      auto archer = make_unit(id, 40.0F + static_cast<float>(id), 50.0F);
      archer.spawn_type = Game::Units::SpawnType::Archer;
      snapshot.friendly_units.push_back(archer);
    }
    for (Engine::Core::EntityID id = 20; id <= 27; ++id) {
      auto builder = make_unit(id, 30.0F + static_cast<float>(id - 20), 30.0F);
      builder.spawn_type = Game::Units::SpawnType::Builder;
      snapshot.friendly_units.push_back(builder);
    }
    snapshot.resources.set(Game::Systems::ResourceType::Wood, 25);
    snapshot.has_resource_snapshot = true;

    Game::Systems::AI::AIContext context;
    context.player_id = 3;
    context.max_troops_per_player = 500;
    Game::Systems::AI::AISnapshotBuilder::attach_nation(
        snapshot, context.player_id, Game::Systems::NationRegistry::instance());
    Game::Systems::AI::AIReasoner::update_context(snapshot, context);
    context.barracks_under_threat = besieged;

    Game::Systems::AI::ProductionBehavior behavior;
    std::vector<Game::Systems::AI::AICommand> commands;
    behavior.execute(snapshot, context, 5.0F, commands);
    const auto started = started_products(commands);
    return std::find(started.begin(), started.end(), Game::Units::TroopType::Builder) !=
           started.end();
  };

  EXPECT_TRUE(spare_builder_bought(false))
      << "a quiet town that cannot afford a soldier puts the timber into another crew";
  EXPECT_FALSE(spare_builder_bought(true))
      << "the last of the timber went on a ninth builder while the walls were under "
         "attack";
}

TEST_F(AISystemTest, ProductionBehaviorRespectsPerBaseQueueLimit) {
  register_economy_nation();
  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F, 4),
      make_barracks(51, 44.0F, 44.0F, 1),
      make_barracks(70, 140.0F, 140.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  std::vector<Engine::Core::EntityID> produced_at;
  for (const auto& cmd : commands) {
    if (cmd.type == Game::Systems::AI::AICommandType::StartProduction) {
      produced_at.push_back(cmd.building_id);
    }
  }

  EXPECT_EQ(std::count(produced_at.begin(), produced_at.end(), 70U), 1);
  EXPECT_LE(std::count(produced_at.begin(), produced_at.end(), 50U) +
                std::count(produced_at.begin(), produced_at.end(), 51U),
            1);
}

TEST_F(AISystemTest, BuilderBehaviorFortifiesThreatenedSecondaryBase) {
  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_building(61, 44.0F, 38.0F, Game::Units::SpawnType::Home),
      make_barracks(70, 140.0F, 140.0F),
      make_builder(11, 120.0F, 120.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 145.0F, 142.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.builder_count, 1);

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 4.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  const auto& command = commands.front();
  EXPECT_EQ(command.type, Game::Systems::AI::AICommandType::StartBuilderConstruction);
  ASSERT_NE(command.construction_type, nullptr);
  EXPECT_STREQ(command.construction_type, "defense_tower");

  const float dx = command.construction_site_x - 140.0F;
  const float dz = command.construction_site_z - 140.0F;
  EXPECT_LE(std::sqrt((dx * dx) + (dz * dz)), 20.0F)
      << "the tower must be raised beside the threatened outpost";
  EXPECT_FALSE(command.construction_site_x == 140.0F &&
               command.construction_site_z == 140.0F)
      << "the tower must not be sited on top of the outpost barracks, which would "
         "have the order refused every tick";
}

TEST_F(AISystemTest, BuilderBehaviorDividesOneWorkSquadIntoSeveralParties) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto builders = make_builder(11, 40.0F, 40.0F);
  builders.squad_strength = 12;
  builders.squad_establishment = 12;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(60, 36.0F, 42.0F, Game::Units::SpawnType::Home),
      make_building(61, 44.0F, 38.0F, Game::Units::SpawnType::Home),
      builders,
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  Game::Systems::AI::BuilderBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 4.0F, commands);

  const auto divide = std::find_if(
      commands.begin(), commands.end(), [](const Game::Systems::AI::AICommand& cmd) {
        return cmd.type == Game::Systems::AI::AICommandType::DivideSquads;
      });
  ASSERT_NE(divide, commands.end())
      << "one twelve-strong work squad cannot cover a town's jobs at once";
  ASSERT_EQ(divide->units.size(), 1U);
  EXPECT_EQ(divide->units.front(), 11U);
}

TEST_F(AISystemTest, SquadDisciplineFoldsTwoDecimatedSquadsBackTogether) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto left = make_unit(1, 40.0F, 40.0F);
  left.squad_strength = 6;
  left.squad_establishment = 24;
  auto right = make_unit(2, 42.0F, 40.0F);
  right.squad_strength = 7;
  right.squad_establishment = 24;
  auto whole = make_unit(3, 44.0F, 40.0F);
  whole.squad_strength = 24;
  whole.squad_establishment = 24;

  snapshot.friendly_units = {make_barracks(50, 40.0F, 44.0F), left, right, whole};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  Game::Systems::AI::SquadDisciplineBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MergeSquads);
  ASSERT_EQ(commands.front().units.size(), 2U);
  EXPECT_NE(commands.front().units[0], 3U)
      << "a squad already at full strength has nothing to take on";
  EXPECT_NE(commands.front().units[1], 3U);
}

TEST_F(AISystemTest, ACommanderIsNeverDraftedIntoARaidingParty) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto commander = make_unit(9, 90.0F, 40.0F);
  commander.is_commander = true;
  commander.spawn_type = Game::Units::SpawnType::RomanVeteranConsul;

  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F),
                             commander,
                             make_unit(1, 41.0F, 40.0F),
                             make_unit(2, 42.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 120.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Harasser);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_EQ(std::find(context.harass_unit_ids.begin(),
                      context.harass_unit_ids.end(),
                      Engine::Core::EntityID{9}),
            context.harass_unit_ids.end())
      << "the lord is the one unit a nation cannot spend on a raid";
}

TEST_F(AISystemTest, AMarketTownBuysTheResourceItHasRunOutOf) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(70, 44.0F, 42.0F, Game::Units::SpawnType::Marketplace),
  };
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Gold, 900);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Food, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 5);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_EQ(context.marketplace_count, 1);

  Game::Systems::AI::EconomyBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  ASSERT_FALSE(commands.empty());
  for (const auto& command : commands) {
    EXPECT_EQ(command.type, Game::Systems::AI::AICommandType::TradeResource);
    EXPECT_EQ(command.trade_resource, Game::Systems::ResourceType::Stone);
    EXPECT_TRUE(command.trade_is_purchase)
        << "gold the town cannot spend is worth less than the stone it is short of";
  }
}

TEST_F(AISystemTest, ATownWithAThinPurseKeepsItsGoldInsteadOfTrading) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(70, 44.0F, 42.0F, Game::Units::SpawnType::Marketplace),
  };
  snapshot.has_resource_snapshot = true;

  snapshot.resources.set(Game::Systems::ResourceType::Gold, 120);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Food, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 5);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  Game::Systems::AI::EconomyBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  for (const auto& command : commands) {
    EXPECT_FALSE(command.trade_is_purchase)
        << "a town this poor should be selling its glut, never spending its last gold";
  }
}

TEST_F(AISystemTest, ATownWithoutAMarketNeverTrades) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Gold, 500);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 0);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  Game::Systems::AI::EconomyBehavior behavior;
  EXPECT_FALSE(behavior.should_execute(snapshot, context));
}

TEST_F(AISystemTest, ATownThatCannotBuildForWantOfStoneSellsTimberForIt) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(70, 44.0F, 42.0F, Game::Units::SpawnType::Marketplace),
  };
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Gold, 30);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 250);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 0);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.construction_need.set(Game::Systems::ResourceType::Wood, 50);
  context.construction_need.set(Game::Systems::ResourceType::Stone, 15);

  Game::Systems::AI::EconomyBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  ASSERT_FALSE(commands.empty())
      << "a town stripped of stone sat on its timber and never raised another home";
  EXPECT_EQ(commands.front().trade_resource, Game::Systems::ResourceType::Wood);
  EXPECT_FALSE(commands.front().trade_is_purchase);
  for (const auto& command : commands) {
    EXPECT_FALSE(command.trade_resource == Game::Systems::ResourceType::Wood &&
                 command.trade_is_purchase)
        << "bought back the timber it had just sold";
  }
}

TEST_F(AISystemTest, ATownSittingOnAPileOfTimberSellsItForTheStoneItLacks) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_barracks(50, 40.0F, 40.0F),
      make_building(70, 44.0F, 42.0F, Game::Units::SpawnType::Marketplace),
  };
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Gold, 60);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 3000);
  snapshot.resources.set(Game::Systems::ResourceType::Food, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 0);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.construction_need.set(Game::Systems::ResourceType::Stone, 15);

  Game::Systems::AI::EconomyBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  int timber_sold = 0;
  int stone_bought = 0;
  for (const auto& command : commands) {
    if (command.trade_resource == Game::Systems::ResourceType::Wood &&
        !command.trade_is_purchase) {
      ++timber_sold;
    }
    if (command.trade_resource == Game::Systems::ResourceType::Stone &&
        command.trade_is_purchase) {
      ++stone_bought;
    }
  }
  EXPECT_GT(timber_sold, 1) << "one lot a visit never dents a pile of 3000";
  EXPECT_GE(stone_bought, 1) << "the timber's gold never bought the stone it lacked";
}

TEST_F(AISystemTest, AnIdlePairIsSentToClaimTheNearestGoldVein) {
  Game::Systems::AI::GoldVeinBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 100.0F;
  snapshot.friendly_units = {make_unit(1, 40.0F, 50.0F),
                             make_unit(2, 41.0F, 50.0F),
                             make_unit(3, 42.0F, 50.0F)};
  snapshot.gold_veins = {
      {.anchor_id = 90, .owner_id = -1, .pos_x = 140.0F, .pos_z = 50.0F},
      {.anchor_id = 91, .owner_id = -1, .pos_x = 80.0F, .pos_z = 50.0F}};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);
  ASSERT_EQ(commands.size(), 1U) << "the veins lay unclaimed all match";
  const auto move = commands.front();
  ASSERT_EQ(move.units.size(), 2U) << "two soldiers claim a vein; the rest stay home";
  for (float x : move.move_target_x) {
    EXPECT_NEAR(x, 76.0F, 3.0F) << "the nearer vein is claimed first";
  }

  snapshot.gold_veins[1].owner_id = 3;
  snapshot.game_time = 160.0F;
  commands.clear();
  behavior.execute(snapshot, context, 2.0F, commands);
  EXPECT_TRUE(commands.empty());
  for (const auto id : move.units) {
    EXPECT_EQ(context.assigned_units.find(id), context.assigned_units.end())
        << "a won vein's cursed ground was left occupied";
  }
}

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

namespace {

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

} // namespace

TEST_F(AISystemTest, TheConstructionLedgerDefersEachBuildingOnItsOwnClock) {
  Game::Systems::AI::ConstructionLedger ledger;
  ledger.defer("ram", 60.0F);
  ledger.defer("barracks", 61.0F);

  EXPECT_TRUE(ledger.is_deferred("ram", 10.0F))
      << "deferring the barracks gave the ram its turn back";
  EXPECT_TRUE(ledger.is_deferred("barracks", 10.0F));
  EXPECT_FALSE(ledger.is_deferred("farm", 10.0F));
  EXPECT_FALSE(ledger.is_deferred("ram", 60.5F));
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

namespace {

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

} // namespace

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

TEST_F(AISystemTest, ForwardPlanAbandonsOutpostSiteAfterRepeatedFailures) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  auto build_snapshot = [](float game_time) {
    Game::Systems::AI::AISnapshot snapshot;
    snapshot.player_id = 3;
    snapshot.game_time = game_time;
    snapshot.friendly_units = {
        make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
        make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
        make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
        make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
        make_builder(10, 38.0F, 38.0F),
    };
    auto enemy_base = make_enemy(301, 140.0F, 40.0F);
    enemy_base.is_building = true;
    enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
    snapshot.strategic_objectives = {enemy_base};
    return snapshot;
  };

  auto snapshot = build_snapshot(10.0F);
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.has_expansion_site);
  const float first_site_x = context.expansion_site_x;
  const float first_site_z = context.expansion_site_z;

  float now = 10.0F;
  for (int attempt = 0;
       attempt < Game::Systems::AI::AIBaseManager::k_max_outpost_failures;
       ++attempt) {
    Game::Systems::AI::AIBaseManager::note_expansion_order(
        context, now, context.expansion_site_x, context.expansion_site_z);
    now += Game::Systems::AI::AIBaseManager::k_outpost_attempt_timeout + 1.0F;
    auto later = build_snapshot(now);
    Game::Systems::AI::AIReasoner::update_context(later, context);
  }

  EXPECT_EQ(context.forward_plan.abandoned_count, 1);
  ASSERT_EQ(context.abandoned_expansion_sites.size(), 1U);
  EXPECT_FLOAT_EQ(context.abandoned_expansion_sites.front().x, first_site_x);
  EXPECT_TRUE(Game::Systems::AI::AIBaseManager::site_is_abandoned(
      context, first_site_x, first_site_z, now));

  auto next = build_snapshot(now + 1.0F);
  Game::Systems::AI::AIReasoner::update_context(next, context);

  ASSERT_TRUE(context.has_expansion_site);
  EXPECT_FALSE(Game::Systems::AI::AIBaseManager::site_is_abandoned(
      context, context.expansion_site_x, context.expansion_site_z, now + 1.0F));
  EXPECT_GT(std::abs(context.expansion_site_z - first_site_z), 1.0F);
}

TEST_F(AISystemTest, ForwardPlanKeepsSiteWhileConstructionIsStillPending) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
      make_builder(10, 38.0F, 38.0F),
  };
  auto enemy_base = make_enemy(301, 140.0F, 40.0F);
  enemy_base.is_building = true;
  enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.strategic_objectives = {enemy_base};

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.has_expansion_site);

  Game::Systems::AI::AIBaseManager::note_expansion_order(
      context, 10.0F, context.expansion_site_x, context.expansion_site_z);

  snapshot.game_time =
      10.0F + Game::Systems::AI::AIBaseManager::k_outpost_attempt_timeout + 5.0F;
  snapshot.friendly_units[4].builder_production.has_construction_site = true;
  snapshot.friendly_units[4].builder_production.construction_site_x =
      context.expansion_site_x;
  snapshot.friendly_units[4].builder_production.construction_site_z =
      context.expansion_site_z;

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.expansion_construction_pending);
  EXPECT_EQ(context.forward_plan.failed_attempts, 0);
  EXPECT_TRUE(context.has_expansion_site);
  EXPECT_TRUE(context.abandoned_expansion_sites.empty());
}

TEST_F(AISystemTest, ForwardPlanClearsFailureCountOnceOutpostStructureExists) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_building(60, 35.0F, 36.0F, Game::Units::SpawnType::Home),
      make_building(61, 34.0F, 44.0F, Game::Units::SpawnType::Home),
      make_building(62, 45.0F, 37.0F, Game::Units::SpawnType::Home),
      make_builder(10, 38.0F, 38.0F),
  };
  auto enemy_base = make_enemy(301, 140.0F, 40.0F);
  enemy_base.is_building = true;
  enemy_base.spawn_type = Game::Units::SpawnType::Barracks;
  snapshot.strategic_objectives = {enemy_base};

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.has_expansion_site);

  Game::Systems::AI::AIBaseManager::note_expansion_order(
      context, 10.0F, context.expansion_site_x, context.expansion_site_z);
  context.forward_plan.failed_attempts = 2;

  snapshot.game_time = 100.0F;
  snapshot.friendly_units.push_back(make_building(90,
                                                  context.expansion_site_x,
                                                  context.expansion_site_z,
                                                  Game::Units::SpawnType::Barracks));

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_EQ(context.outpost_barracks_count, 1);
  EXPECT_EQ(context.forward_plan.failed_attempts, 0);
  EXPECT_FALSE(context.forward_plan.attempt_in_flight);
  EXPECT_TRUE(context.abandoned_expansion_sites.empty());
}

TEST_F(AISystemTest, ApplierWritesPerBaseRallyPointOntoBarracks) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");

  auto* main_barracks = add_world_unit(
      world, 3, 40.0F, 40.0F, 10.0F, true, true, Game::Units::SpawnType::Barracks);
  auto* outpost_barracks = add_world_unit(
      world, 3, 140.0F, 140.0F, 10.0F, true, true, Game::Units::SpawnType::Barracks);

  auto& economy = Game::Session::session_for(world).economy();
  economy.ensure_owner(3);
  for (const auto type : Game::Systems::k_all_resource_types) {
    economy.set(3, type, 500);
  }
  for (auto* barracks : {main_barracks, outpost_barracks}) {
    auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
    ASSERT_NE(production, nullptr);
    production->max_units = 280;
    production->manpower_available = 280;
  }

  Game::Systems::AI::AICommand main_rally;
  main_rally.type = Game::Systems::AI::AICommandType::SetRallyPoint;
  main_rally.building_id = main_barracks->get_id();
  main_rally.rally_x = 35.0F;
  main_rally.rally_z = 40.0F;

  Game::Systems::AI::AICommand outpost_rally;
  outpost_rally.type = Game::Systems::AI::AICommandType::SetRallyPoint;
  outpost_rally.building_id = outpost_barracks->get_id();
  outpost_rally.rally_x = 135.0F;
  outpost_rally.rally_z = 140.0F;

  Game::Systems::AI::AICommandApplier::apply(world, 3, {main_rally, outpost_rally});

  const auto* main_production =
      main_barracks->get_component<Engine::Core::ProductionComponent>();
  const auto* outpost_production =
      outpost_barracks->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(main_production, nullptr);
  ASSERT_NE(outpost_production, nullptr);

  EXPECT_TRUE(main_production->rally_set);
  EXPECT_FLOAT_EQ(main_production->rally_x, 35.0F);
  EXPECT_FLOAT_EQ(main_production->rally_z, 40.0F);

  EXPECT_TRUE(outpost_production->rally_set);
  EXPECT_FLOAT_EQ(outpost_production->rally_x, 135.0F);
  EXPECT_FLOAT_EQ(outpost_production->rally_z, 140.0F);
}

TEST_F(AISystemTest, ApplierIgnoresRallyCommandsForForeignBuildings) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  auto* enemy_barracks = add_world_unit(
      world, 7, 140.0F, 140.0F, 10.0F, false, true, Game::Units::SpawnType::Barracks);
  (void)enemy_barracks->add_component<Engine::Core::ProductionComponent>();

  Game::Systems::AI::AICommand rally;
  rally.type = Game::Systems::AI::AICommandType::SetRallyPoint;
  rally.building_id = enemy_barracks->get_id();
  rally.rally_x = 135.0F;
  rally.rally_z = 140.0F;

  Game::Systems::AI::AICommandApplier::apply(world, 3, {rally});

  const auto* production =
      enemy_barracks->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(production, nullptr);
  EXPECT_FALSE(production->rally_set);
}

TEST_F(AISystemTest, CommandFilterKeepsRallyCommandsThatCarryNoUnits) {
  Game::Systems::AI::AICommandFilter filter;

  Game::Systems::AI::AICommand rally;
  rally.type = Game::Systems::AI::AICommandType::SetRallyPoint;
  rally.building_id = 50;
  rally.rally_x = 35.0F;
  rally.rally_z = 40.0F;

  const auto filtered = filter.filter({rally}, 1.0F);

  ASSERT_EQ(filtered.size(), 1U);
  EXPECT_EQ(filtered.front().type, Game::Systems::AI::AICommandType::SetRallyPoint);
  EXPECT_EQ(filtered.front().building_id, 50U);
}

TEST_F(AISystemTest, PipelineKeepsSecondBaseProducingAfterMainBaseIsDestroyed) {
  register_economy_nation();

  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");

  auto* main_barracks = add_world_unit(
      world, 3, 40.0F, 40.0F, 20.0F, true, true, Game::Units::SpawnType::Barracks);
  auto* main_home = add_world_unit(
      world, 3, 36.0F, 42.0F, 20.0F, true, true, Game::Units::SpawnType::Home);
  auto* outpost_barracks = add_world_unit(
      world, 3, 100.0F, 40.0F, 20.0F, true, true, Game::Units::SpawnType::Barracks);

  auto& economy = Game::Session::session_for(world).economy();
  economy.ensure_owner(3);
  for (const auto type : Game::Systems::k_all_resource_types) {
    economy.set(3, type, 500);
  }
  for (auto* barracks : {main_barracks, outpost_barracks}) {
    auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
    ASSERT_NE(production, nullptr);
    production->max_units = 280;
    production->manpower_available = 280;
  }

  Game::Systems::AI::AIBehaviorRegistry registry;
  registry.register_behavior(std::make_unique<Game::Systems::AI::ProductionBehavior>());

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.nation = Game::Systems::NationRegistry::instance().get_nation_for_player(3);
  context.max_troops_per_player = 500;

  auto run_pipeline = [&](float delta_time) {
    const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
    Game::Systems::AI::AIReasoner::update_context(snapshot, context);
    std::vector<Game::Systems::AI::AICommand> commands;
    Game::Systems::AI::AIExecutor::run(
        snapshot, context, delta_time, registry, commands);
    Game::Systems::AI::AICommandApplier::apply(world, 3, commands);
    return commands;
  };

  const auto first_commands = run_pipeline(5.0F);

  ASSERT_EQ(context.bases.size(), 2U);
  EXPECT_EQ(context.primary_barracks, main_barracks->get_id());

  const auto* main_production =
      main_barracks->get_component<Engine::Core::ProductionComponent>();
  const auto* outpost_production =
      outpost_barracks->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(main_production, nullptr);
  ASSERT_NE(outpost_production, nullptr);
  EXPECT_TRUE(main_production->rally_set);
  EXPECT_TRUE(outpost_production->rally_set);
  EXPECT_FLOAT_EQ(main_production->rally_x, 35.0F);
  EXPECT_FLOAT_EQ(outpost_production->rally_x, 95.0F);

  const auto produced_for_outpost = std::count_if(
      first_commands.begin(),
      first_commands.end(),
      [&](const Game::Systems::AI::AICommand& cmd) {
        return cmd.type == Game::Systems::AI::AICommandType::StartProduction &&
               cmd.building_id == outpost_barracks->get_id();
      });
  EXPECT_EQ(produced_for_outpost, 1);

  const auto destroyed_base_id = context.main_base_id;
  world.destroy_entity(main_barracks->get_id());
  world.destroy_entity(main_home->get_id());

  const auto second_commands = run_pipeline(5.0F);

  ASSERT_EQ(context.bases.size(), 1U);
  EXPECT_NE(context.main_base_id, destroyed_base_id);
  EXPECT_EQ(context.primary_barracks, outpost_barracks->get_id());
  EXPECT_EQ(context.bases.front().role, Game::Systems::AI::BaseRole::Main);

  const auto still_producing = std::count_if(
      second_commands.begin(),
      second_commands.end(),
      [&](const Game::Systems::AI::AICommand& cmd) {
        return cmd.type == Game::Systems::AI::AICommandType::StartProduction &&
               cmd.building_id == outpost_barracks->get_id();
      });
  EXPECT_EQ(still_producing, 1);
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

TEST_F(AISystemTest, LocalEngagementRespondsWithNearbyUnitsOnly) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 110.0F, 40.0F),
      make_unit(2, 111.0F, 41.0F),
      make_unit(3, 112.0F, 42.0F),
      make_unit(4, 40.0F, 45.0F),
      make_unit(5, 41.0F, 46.0F),
      make_unit(6, 42.0F, 47.0F),
      make_unit(7, 43.0F, 48.0F),
      make_unit(8, 44.0F, 49.0F),
      make_unit(9, 45.0F, 50.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 118.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Gathering;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  const auto& command = commands.front();
  EXPECT_EQ(command.type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(command.target_id, 200U);
  EXPECT_TRUE(command.should_chase);
  EXPECT_LE(static_cast<int>(command.units.size()),
            context.strategy_config.max_local_responders);
  EXPECT_LT(static_cast<int>(command.units.size()), context.total_units);

  for (const auto unit_id : command.units) {
    EXPECT_TRUE(unit_id == 1U || unit_id == 2U || unit_id == 3U);
    EXPECT_EQ(std::string_view(context.assigned_units.at(unit_id).assigned_task),
              Game::Systems::AI::LocalEngagementBehavior::k_task_name);
  }
}

TEST_F(AISystemTest, LocalEngagementKeepsRespondingWhileAnotherBaseIsUnderAttack) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 110.0F, 40.0F),
      make_unit(2, 111.0F, 41.0F),
      make_unit(3, 112.0F, 42.0F),
  };
  snapshot.visible_enemies = {
      make_enemy(200, 118.0F, 40.0F),
      make_enemy(201, 44.0F, 42.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.any_base_under_threat);
  context.state = Game::Systems::AI::AIState::Defending;

  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().target_id, 200U);
}

TEST_F(AISystemTest, LocalEngagementLeavesUnitsClaimedByHigherPriorityWork) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_unit(1, 70.0F, 40.0F),
      make_unit(2, 71.0F, 41.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 78.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.total_units = 2;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  Game::Systems::AI::claim_units(
      {1U}, Game::Systems::AI::BehaviorPriority::Critical, "defending", context, 7.0F);
  Game::Systems::AI::claim_units(
      {2U}, Game::Systems::AI::BehaviorPriority::Low, "gathering", context, 7.0F);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  ASSERT_EQ(commands.front().units.size(), 1U);
  EXPECT_EQ(commands.front().units.front(), 2U);
}

TEST_F(AISystemTest, LocalEngagementDoesNotChargeAnOverwhelmingForce) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_unit(1, 70.0F, 40.0F), make_unit(2, 71.0F, 41.0F)};
  for (Engine::Core::EntityID id = 200; id < 212; ++id) {
    snapshot.visible_enemies.push_back(
        make_enemy(id, 84.0F + static_cast<float>(id - 200), 40.0F));
  }

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.total_units = 2;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);
  EXPECT_TRUE(commands.empty());
}

TEST_F(AISystemTest, LocalEngagementReleasesRespondersWhenThreatsLeave) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_unit(1, 70.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 76.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.total_units = 1;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);
  ASSERT_EQ(commands.size(), 1U);
  ASSERT_TRUE(context.assigned_units.contains(1U));

  snapshot.visible_enemies = {make_enemy(200, 160.0F, 40.0F)};
  snapshot.game_time = 12.0F;
  commands.clear();
  behavior.execute(snapshot, context, 2.0F, commands);
  EXPECT_TRUE(commands.empty());
  EXPECT_FALSE(context.assigned_units.contains(1U));
}

TEST_F(AISystemTest, LocalEngagementIsDisabledWhenAStrategyDoesNotWantIt) {
  Game::Systems::AI::LocalEngagementBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_unit(1, 70.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 74.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.total_units = 1;
  context.strategy_config.local_response_radius = 0.0F;
  context.strategy_config.max_local_responders = 0;

  EXPECT_FALSE(behavior.should_execute(snapshot, context));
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

TEST_F(AISystemTest, ExpansionistSkirmishAIRecallsEveryUnitWhenItsBaseIsAttacked) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 120.0F, 120.0F),
      make_unit(2, 122.0F, 121.0F),
      make_unit(3, 124.0F, 122.0F),
      make_unit(4, 126.0F, 123.0F),
      make_unit(5, 128.0F, 124.0F),
      make_unit(6, 130.0F, 125.0F),
      make_unit(7, 132.0F, 126.0F),
      make_unit(8, 134.0F, 127.0F),
  };
  snapshot.visible_enemies = {make_enemy(200, 44.0F, 42.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);
  ASSERT_TRUE(context.strategy_config.full_recall_on_base_threat);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_FALSE(commands.empty());
  std::size_t commanded_units = 0;
  for (const auto& command : commands) {
    commanded_units += command.units.size();
  }
  EXPECT_EQ(commanded_units, 8U);
}

TEST_F(AISystemTest, DefendBehaviorAnswersASingleIntruderWithAProportionalForce) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  for (Engine::Core::EntityID id = 1; id <= 8; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 30.0F + static_cast<float>(id), 40.0F));
  }
  snapshot.visible_enemies = {make_enemy(200, 60.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  ASSERT_FALSE(context.strategy_config.full_recall_on_base_threat);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  ASSERT_TRUE(context.barracks_under_threat);
  context.state = Game::Systems::AI::AIState::Defending;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::AttackTarget);
  EXPECT_EQ(commands.front().units.size(), 2U);
}

TEST_F(AISystemTest, DefendBehaviorDoesNotFeedMoreUnitsIntoAFightAlreadyCovered) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F),
                             make_unit(1, 58.0F, 40.0F),
                             make_unit(2, 59.0F, 41.0F),
                             make_unit(3, 30.0F, 40.0F),
                             make_unit(4, 31.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 60.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  for (const auto& command : commands) {
    EXPECT_NE(command.type, Game::Systems::AI::AICommandType::AttackTarget);
  }
}

TEST_F(AISystemTest, EnemyBuildingsNearABaseAreNotCountedAsThreats) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F),
                             make_unit(1, 38.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy_building(200, 55.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_EQ(context.nearby_threat_count, 0);
  EXPECT_FALSE(context.barracks_under_threat);
  EXPECT_FALSE(context.any_base_under_threat);
}

TEST_F(AISystemTest, HomesWithoutBarracksStillAnchorTheBase) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Home),
      make_building(51, 46.0F, 40.0F, Game::Units::SpawnType::Home),
      make_unit(1, 80.0F, 80.0F),
      make_unit(2, 82.0F, 82.0F),
      make_unit(3, 84.0F, 84.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_TRUE(context.has_base_anchor);
  EXPECT_TRUE(context.anchor_is_structural);
  EXPECT_EQ(context.primary_barracks, 0U);
  EXPECT_NEAR(context.base_pos_x, 43.0F, 0.01F);
  EXPECT_NEAR(context.base_pos_z, 40.0F, 0.01F);
}

TEST_F(AISystemTest, AssaultUnitsStayOnTheAttackWhileTheBaseIsRecalled) {
  Game::Systems::AI::DefendBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto wave_unit = make_unit(20, 130.0F, 130.0F);
  wave_unit.is_assault = true;
  snapshot.friendly_units = {
      make_building(50, 40.0F, 40.0F, Game::Units::SpawnType::Barracks),
      make_unit(1, 120.0F, 120.0F),
      make_unit(2, 122.0F, 121.0F),
      wave_unit,
  };
  snapshot.visible_enemies = {make_enemy(200, 44.0F, 42.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.state = Game::Systems::AI::AIState::Defending;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 2.0F, commands);

  for (const auto& command : commands) {
    for (const auto unit_id : command.units) {
      EXPECT_NE(unit_id, 20U);
    }
  }
}

TEST_F(AISystemTest, StrategyPresetsGiveDefendersLocalResponseAndSkirmishFullRecall) {
  const auto defensive = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  EXPECT_GT(defensive.local_response_radius, 0.0F);
  EXPECT_GT(defensive.max_local_responders, 0);
  EXPECT_FALSE(defensive.full_recall_on_base_threat);

  const auto expansionist = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Expansionist);
  EXPECT_TRUE(expansionist.full_recall_on_base_threat);
  EXPECT_GT(expansionist.expansion_priority, defensive.expansion_priority);
  EXPECT_GT(expansionist.desired_outpost_barracks_count,
            defensive.desired_outpost_barracks_count);
}

TEST_F(AISystemTest, SnapshotBuilderResolvesEngagementOncePerTick) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::Player, "Enemy");

  add_world_unit(world, 3, 40.0F, 40.0F, 30.0F, true);
  add_world_unit(world, 3, 90.0F, 90.0F, 30.0F, true);
  add_world_unit(world, 7, 42.0F, 41.0F, 30.0F, false);

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);

  ASSERT_EQ(snapshot.friendly_units.size(), 2U);
  for (const auto& friendly : snapshot.friendly_units) {
    EXPECT_TRUE(friendly.engagement_resolved);
  }

  const auto* near_enemy = &snapshot.friendly_units.front();
  const auto* far_from_enemy = &snapshot.friendly_units.back();
  if (near_enemy->pos_x > 50.0F) {
    std::swap(near_enemy, far_from_enemy);
  }

  EXPECT_TRUE(near_enemy->engaged);
  EXPECT_FALSE(far_from_enemy->engaged);
  EXPECT_TRUE(
      Game::Systems::AI::is_entity_engaged(*near_enemy, snapshot.visible_enemies));
  EXPECT_FALSE(
      Game::Systems::AI::is_entity_engaged(*far_from_enemy, snapshot.visible_enemies));
}

TEST_F(AISystemTest, EngagementHelperStillScansForHandBuiltSnapshots) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {make_unit(1, 40.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 42.0F, 41.0F)};

  ASSERT_FALSE(snapshot.friendly_units.front().engagement_resolved);
  EXPECT_TRUE(Game::Systems::AI::is_entity_engaged(snapshot.friendly_units.front(),
                                                   snapshot.visible_enemies));
}

TEST_F(AISystemTest, SnapshotBuilderMarksAssaultWaveUnitsFromTheirComponent) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");

  auto* garrison = add_world_unit(world, 3, 40.0F, 40.0F, 20.0F, true);
  auto* wave_unit = add_world_unit(world, 3, 90.0F, 90.0F, 20.0F, true);
  (void)wave_unit->add_component<Engine::Core::AssaultWaveComponent>();
  auto* attack = wave_unit->add_component<Engine::Core::AttackComponent>();
  attack->can_ranged = true;
  attack->range = 7.5F;

  auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
  ASSERT_EQ(snapshot.friendly_units.size(), 2U);

  for (const auto& entity : snapshot.friendly_units) {
    if (entity.id == wave_unit->get_id()) {
      EXPECT_TRUE(entity.is_assault);
      EXPECT_FLOAT_EQ(entity.ranged_reach, attack->range);
    } else {
      EXPECT_EQ(entity.id, garrison->get_id());
      EXPECT_FALSE(entity.is_assault);
    }
  }

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  snapshot.visible_enemies = {make_enemy(100, 95.0F, 90.0F)};
  Game::Systems::AI::AssaultBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> orders;
  behavior.execute(snapshot, context, 1.1F, orders);
  ASSERT_EQ(orders.size(), 1U);
  ASSERT_EQ(orders.front().units.size(), 1U);
  EXPECT_EQ(orders.front().units.front(), wave_unit->get_id());
}

TEST_F(AISystemTest, DeactivatedAssaultComponentReturnsAUnitToTheStandingArmy) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");

  auto* wave_unit = add_world_unit(world, 3, 90.0F, 90.0F, 20.0F, true);
  auto* assault = wave_unit->add_component<Engine::Core::AssaultWaveComponent>();
  assault->active = false;

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
  ASSERT_EQ(snapshot.friendly_units.size(), 1U);
  EXPECT_FALSE(snapshot.friendly_units.front().is_assault);
}

} // namespace

TEST_F(AISystemTest, ADoctrineThatWantsHorseRecruitsHorse) {
  Game::Systems::initialize_default_content(Game::Systems::NationRegistry::instance());
  Game::Systems::NationRegistry::instance().set_player_nation(
      3, Game::Systems::NationID::RomanRepublic);
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.recruitment.cavalry_share = 0.5F;
  doctrine.recruitment.ranged_share = 0.2F;
  doctrine.recruitment.siege_share = 0.0F;
  doctrine.recruitment.preferred = {"horse_swordsman"};

  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 60.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F),
                             make_builder(11, 38.0F, 40.0F),
                             make_builder(12, 39.0F, 41.0F),
                             make_builder(13, 41.0F, 41.0F),
                             make_builder(14, 42.0F, 41.0F),
                             make_builder(15, 43.0F, 41.0F),
                             make_builder(16, 44.0F, 41.0F)};
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Food, 400);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 400);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 400);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 400);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.target_builder_count = 0;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.target_builder_count = 0;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  bool asked_for_horse = false;
  std::string asked;
  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::StartProduction) {
      continue;
    }
    asked += Game::Units::troop_typeToString(command.product_type) + " ";
    asked_for_horse = asked_for_horse ||
                      Game::Units::is_cavalry(
                          Game::Units::spawn_typeFromTroopType(command.product_type));
  }
  EXPECT_TRUE(asked_for_horse)
      << "a doctrine that asks for half its army on horseback must recruit horse; it "
         "asked for: "
      << (asked.empty() ? std::string("nothing") : asked);
}

TEST_F(AISystemTest, AHorseDoctrineStillRecruitsHorseOnceTheTownIsGrown) {
  Game::Systems::initialize_default_content(Game::Systems::NationRegistry::instance());
  Game::Systems::NationRegistry::instance().set_player_nation(
      3, Game::Systems::NationID::RomanRepublic);

  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.recruitment.cavalry_share = 0.30F;
  doctrine.recruitment.ranged_share = 0.30F;
  doctrine.recruitment.siege_share = 0.0F;
  doctrine.recruitment.preferred = {"horse_swordsman", "swordsman"};

  Game::Systems::AI::ProductionBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 900.0F;
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  for (Engine::Core::EntityID id = 11; id <= 20; ++id) {
    snapshot.friendly_units.push_back(
        make_builder(id, 38.0F + static_cast<float>(id % 4), 41.0F));
  }
  for (Engine::Core::EntityID id = 30; id <= 31; ++id) {
    snapshot.friendly_units.push_back(make_unit(id, 42.0F, 42.0F));
  }
  for (Engine::Core::EntityID id = 40; id <= 42; ++id) {
    auto archer = make_unit(id, 43.0F, 43.0F);
    archer.spawn_type = Game::Units::SpawnType::Archer;
    snapshot.friendly_units.push_back(archer);
  }
  for (Engine::Core::EntityID id = 50; id <= 53; ++id) {
    auto engine = make_unit(id, 44.0F, 44.0F);
    engine.spawn_type = Game::Units::SpawnType::Catapult;
    snapshot.friendly_units.push_back(engine);
  }
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Food, 330);
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 300);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 200);
  snapshot.resources.set(Game::Systems::ResourceType::Iron, 180);

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;

  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.strategy_config.doctrine = &doctrine;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  std::string asked;
  bool asked_for_horse = false;
  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::StartProduction) {
      continue;
    }
    asked += Game::Units::troop_typeToString(command.product_type) + " ";
    asked_for_horse = asked_for_horse ||
                      Game::Units::is_cavalry(
                          Game::Units::spawn_typeFromTroopType(command.product_type));
  }
  EXPECT_TRUE(asked_for_horse)
      << "a grown town whose doctrine wants a third of its army mounted must recruit "
         "horse; it asked for: "
      << (asked.empty() ? std::string("nothing") : asked);
}

TEST_F(AISystemTest, BuilderCatalogPreservesConstructionNameIdentity) {
  using namespace Game::Systems::AI;
  for (const char* name : {BUILDING_TYPE_HOME,
                           BUILDING_TYPE_DEFENSE_TOWER,
                           BUILDING_TYPE_WALL_SEGMENT,
                           BUILDING_TYPE_WALL_GATE,
                           BUILDING_TYPE_BARRACKS,
                           BUILDING_TYPE_MARKETPLACE,
                           BUILDING_TYPE_CATAPULT,
                           BUILDING_TYPE_BALLISTA,
                           BUILDING_TYPE_RAM,
                           BUILDING_TYPE_SIEGE_TOWER,
                           BUILDING_TYPE_FARM}) {
    EXPECT_EQ(building_type_name(name), name) << name;
  }
}

TEST_F(AISystemTest, AuthoredTownPlanAdvancesPastCompletedHomes) {
  using namespace Game::Systems::AI;
  TownPlan plan;
  plan.steps = {{.building = "home", .x = 12.0F, .z = 12.0F},
                {.building = "farm", .x = 24.0F, .z = 12.0F}};
  AIDoctrine doctrine;
  doctrine.town_plan = &plan;
  AIContext context;
  context.strategy_config.doctrine = &doctrine;
  SettlementAssessment town;
  town.standing.homes = 2;
  town.targets.homes = 2;
  town.targets.farms = 1;
  PlanStepChoice choice;
  ASSERT_TRUE(authored_plan_step(context, {}, town, nullptr, {}, choice));
  EXPECT_STREQ(choice.building, "farm");
  EXPECT_EQ(choice.slot, 1);
}

TEST_F(AISystemTest, BuilderBehaviorTurnsPlannedWallsIntoTheSettlementFrame) {
  Game::Systems::AI::TownPlan plan;
  plan.id = "test_ring";
  plan.steps.push_back(
      {.building = "wall_segment", .x = 0.0F, .z = -12.0F, .rotation = 30.0F});
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.town_plan = &plan;

  Game::Systems::AI::BuilderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  snapshot.friendly_units = {make_builder(11, 18.0F, 12.0F),
                             make_barracks(5, 40.0F, 55.0F)};
  snapshot.visible_enemies = {make_enemy_building(90, 140.0F, 55.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.builder_count = 1;
  context.home_count = 2;
  context.farm_count = 2;
  context.barracks_count = 1;
  context.primary_barracks = 5;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 55.0F;
  context.has_base_anchor = true;
  context.strategy_config.doctrine = &doctrine;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.1F, commands);

  ASSERT_FALSE(commands.empty());
  const auto& command = commands.front();
  ASSERT_EQ(command.type, Game::Systems::AI::AICommandType::StartBuilderConstruction);
  EXPECT_STREQ(command.construction_type, "wall_segment");

  EXPECT_NEAR(command.construction_site_x, 40.0F + 12.0F, 0.01F)
      << "negative plan z faces the enemy, which stands in +x";
  EXPECT_NEAR(command.construction_site_z, 55.0F, 0.01F);

  EXPECT_NEAR(command.construction_rotation_y, 270.0F + 30.0F, 0.01F)
      << "a wall along the front runs along z here (yaw 270), plus the step's own turn";
  EXPECT_TRUE(context.settlement_facing_locked);
  EXPECT_NEAR(context.settlement_facing_x, -1.0F, 0.001F);
  EXPECT_NEAR(context.settlement_facing_z, 0.0F, 0.001F);
}

namespace {

auto make_castrum_plan() -> Game::Systems::AI::TownPlan {
  Game::Systems::AI::TownPlan plan;
  plan.id = "test_castrum";
  plan.steps.push_back({.building = "wall_gate", .x = 0.0F, .z = -18.0F});
  for (float x = -20.0F; x <= 20.0F; x += 4.0F) {
    if (std::abs(x) > 3.0F) {
      plan.steps.push_back({.building = "wall_segment", .x = x, .z = -18.0F});
    }
    plan.steps.push_back({.building = "wall_segment", .x = x, .z = 18.0F});
  }
  for (float z = -16.0F; z <= 16.0F; z += 4.0F) {
    plan.steps.push_back({.building = "wall_segment", .x = -20.0F, .z = z});
    plan.steps.push_back({.building = "wall_segment", .x = 20.0F, .z = z});
  }
  plan.steps.push_back({.building = "home", .x = -12.0F, .z = 12.0F});
  plan.steps.push_back({.building = "defense_tower", .x = -8.0F, .z = -14.0F});
  return plan;
}

} // namespace

TEST_F(AISystemTest, SettlementStationsComeFromTheTownPlan) {
  const auto plan = make_castrum_plan();
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.town_plan = &plan;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 30.0F;

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.settlement_facing_locked = true;
  context.settlement_facing_x = 0.0F;
  context.settlement_facing_z = -1.0F;
  context.station.x = 35.0F;
  context.station.z = 50.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.posture = Game::Systems::AI::AIPosture::Garrison;
  context.strategy_config.personality.aggression = 0.25F;

  Game::Systems::AI::apply_settlement_stations(snapshot, context);
  Game::Systems::AI::resolve_station(snapshot, context);
  ASSERT_TRUE(context.has_settlement_stations);
  EXPECT_FALSE(context.musters_outside) << "a garrison doctrine musters in its ward";

  const auto inside = plan.muster_offset(Game::Systems::AI::MusterSide::Inside);
  const auto expected = Game::Systems::AI::plan_offset_to_world(
      QVector2D(0.0F, -1.0F), inside.x, inside.z);
  EXPECT_NEAR(context.station.x, 40.0F + expected.x(), 0.01F);
  EXPECT_NEAR(context.station.z, 50.0F + expected.z(), 0.01F);
  EXPECT_GT(inside.z, -18.0F) << "the ward is behind the front wall";
  EXPECT_LT(inside.z, -Game::Systems::AI::TownPlan::k_anchor_clearance);

  context.strategy_config.posture = Game::Systems::AI::AIPosture::Field;
  context.strategy_config.personality.aggression = 0.85F;
  Game::Systems::AI::apply_settlement_stations(snapshot, context);
  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_TRUE(context.musters_outside) << "a bold doctrine forms up before its gate";
  const auto outside = plan.muster_offset(Game::Systems::AI::MusterSide::Outside);
  EXPECT_LT(outside.z, -18.0F);
  EXPECT_NEAR(context.station.x, context.muster_outside_x, 0.01F);
  EXPECT_NEAR(context.station.z, context.muster_outside_z, 0.01F);
  EXPECT_NEAR(context.muster_inside_x, 40.0F + expected.x(), 0.01F);
}

TEST_F(AISystemTest, GatherGivesEveryUnstationedSoldierARankEvenOnTheRallyDot) {
  Game::Systems::AI::GatherBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 6.0F;
  snapshot.friendly_units = {
      make_unit(1, 60.0F, 50.0F),
      make_unit(2, 60.0F, 50.0F),
      make_unit(3, 60.3F, 50.2F),
      make_unit(4, 40.0F, 52.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.has_settlement_stations = true;
  context.musters_outside = true;
  context.station.x = 60.0F;
  context.station.z = 50.0F;
  context.muster_outside_x = 60.0F;
  context.muster_outside_z = 50.0F;
  context.muster_inside_x = 46.0F;
  context.muster_inside_z = 50.0F;
  context.garrison_unit_ids = {4U};
  context.strategy_config.posture = Game::Systems::AI::AIPosture::Field;
  context.strategy_config.personality.aggression = 0.85F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  std::vector<Engine::Core::EntityID> moved;
  bool garrison_posted_inside = false;
  for (const auto& command : commands) {
    ASSERT_TRUE(steers_units(command));
    for (std::size_t i = 0; i < command.units.size(); ++i) {
      moved.push_back(command.units[i]);
      const auto destination = destination_for(command, i);
      const float rally_dx = destination.x() - 60.0F;
      const float rally_dz = destination.z() - 50.0F;
      const float ward_dx = destination.x() - 46.0F;
      const float ward_dz = destination.z() - 50.0F;
      if (command.units[i] == 4U) {
        garrison_posted_inside = std::hypot(ward_dx, ward_dz) < 6.0F;
        EXPECT_GT(std::hypot(rally_dx, rally_dz), 6.0F)
            << "the garrison marched out to the field muster";
      } else {
        EXPECT_LT(std::hypot(rally_dx, rally_dz), 6.0F)
            << "unit " << command.units[i] << " was posted away from the rally";
      }
    }
  }
  std::sort(moved.begin(), moved.end());
  EXPECT_EQ(moved.size() + static_cast<std::size_t>(context.gather_report.settled), 4U)
      << "every soldier is either given ranks or already standing in one";
  for (const Engine::Core::EntityID id : {1U, 2U, 3U, 4U}) {
    EXPECT_NE(context.assigned_units.find(id), context.assigned_units.end())
        << "unit " << id << " was left off the muster roll";
  }
  EXPECT_TRUE(garrison_posted_inside) << "the garrison holds the ward behind the wall";
  const auto claim = context.assigned_units.find(4U);
  ASSERT_NE(claim, context.assigned_units.end());
  EXPECT_EQ(std::string_view(claim->second.assigned_task), "garrison");
}

TEST_F(AISystemTest, AttackWaveAssemblesAtTheRallyBeforeItCommits) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 3;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 500.0F;
  snapshot.friendly_units = {
      make_unit(1, 40.0F, 52.0F),
      make_unit(2, 42.0F, 52.0F),
      make_unit(3, 44.0F, 52.0F),
  };
  snapshot.visible_enemies = {make_enemy_building(90, 140.0F, 55.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 40.0F;
  context.station.z = 30.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_TRUE(context.wave.assembling)
      << "three soldiers make the wave; it should form";
  EXPECT_FALSE(context.wave.committed) << "nobody stands at the rally yet";
  EXPECT_EQ(context.wave.assembled, 0);
  EXPECT_EQ(context.wave.assembly_required, 2);

  snapshot.game_time = 510.0F;
  snapshot.friendly_units[0].pos_z = 31.0F;
  snapshot.friendly_units[1].pos_z = 32.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_FALSE(context.wave.committed)
      << "the ranks have only just formed; a wave settles before it marches";

  snapshot.game_time = 513.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_TRUE(context.wave.committed)
      << "two of three in ranks at the rally is enough; the third joins on the road";
  EXPECT_FALSE(context.wave.assembling);
  EXPECT_EQ(context.wave.members.size(), 2U)
      << "the wave marches with the soldiers that are ready; the third is staged "
         "for the next one rather than counted and trailed";

  Game::Systems::AI::AIContext patient = context;
  patient.wave = {};
  snapshot.friendly_units[0].pos_z = 52.0F;
  snapshot.friendly_units[1].pos_z = 52.0F;
  snapshot.game_time = 600.0F;
  Game::Systems::AI::update_attack_wave(snapshot, patient);
  EXPECT_FALSE(patient.wave.committed);
  snapshot.game_time = 631.0F;
  Game::Systems::AI::update_attack_wave(snapshot, patient);
  EXPECT_TRUE(patient.wave.committed)
      << "a wave that has waited half a minute marches with what it has";
}

TEST_F(AISystemTest, AWaveThatKnowsOfNoEnemyGoesLookingAcrossTheMap) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 3;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 500.0F;
  snapshot.has_map_bounds = true;
  snapshot.map_min_x = -200.0F;
  snapshot.map_max_x = 200.0F;
  snapshot.map_min_z = -200.0F;
  snapshot.map_max_z = 200.0F;
  snapshot.friendly_units = {make_unit(1, -150.0F, -150.0F),
                             make_unit(2, -151.0F, -150.0F),
                             make_unit(3, -152.0F, -150.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.base_pos_x = -150.0F;
  context.base_pos_z = -150.0F;
  context.station.x = -150.0F;
  context.station.z = -150.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  snapshot.game_time = 503.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed)
      << "a ready army with nothing in sight stays home";
  EXPECT_EQ(context.wave.target_id, 0U);
  EXPECT_GT(context.wave.target_x, 100.0F) << "the search starts on the far side";
  EXPECT_GT(context.wave.target_z, 100.0F);

  for (auto& unit : snapshot.friendly_units) {
    unit.pos_x = context.wave.target_x;
    unit.pos_z = context.wave.target_z;
  }
  const float first_x = context.wave.target_x;
  const float first_z = context.wave.target_z;
  snapshot.game_time = 560.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_TRUE(context.wave.committed) << "an empty corner does not end the search";
  EXPECT_GT(
      std::hypot(context.wave.target_x - first_x, context.wave.target_z - first_z),
      100.0F)
      << "having looked there, the wave moves on round the map";

  snapshot.visible_enemies = {make_enemy_building(90, 60.0F, 120.0F)};
  snapshot.game_time = 561.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_EQ(context.wave.target_id, 90U) << "what the search finds becomes the target";
}

namespace {

auto ready_wave_context(Game::Systems::AI::AIDoctrine& doctrine)
    -> Game::Systems::AI::AIContext {
  doctrine.wave.size = 3;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;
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
  return context;
}

} // namespace

TEST_F(AISystemTest, AWaveDoesNotMarchIntoAGarrisonItCannotBeat) {

  Game::Systems::AI::AIDoctrine doctrine;
  auto context = ready_wave_context(doctrine);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 500.0F;
  snapshot.friendly_units = {make_unit(1, 40.0F, 50.0F),
                             make_unit(2, 41.0F, 50.0F),
                             make_unit(3, 42.0F, 50.0F)};
  auto tower = make_enemy_building(91, 125.0F, 85.0F);
  tower.spawn_type = Game::Units::SpawnType::DefenseTower;
  snapshot.strategic_objectives = {make_enemy_building(90, 120.0F, 80.0F), tower};
  snapshot.visible_enemies = {make_enemy(201, 118.0F, 78.0F),
                              make_enemy(202, 122.0F, 78.0F),
                              make_enemy(203, 118.0F, 84.0F),
                              make_enemy(204, 122.0F, 84.0F)};

  Game::Systems::AI::update_attack_wave(snapshot, context);
  snapshot.game_time = 503.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_FALSE(context.wave.committed)
      << "three squads marched on four squads and a tower";
  EXPECT_EQ(context.wave.declined, 1);

  snapshot.visible_enemies.clear();
  snapshot.game_time = 540.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  snapshot.game_time = 543.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_FALSE(context.wave.committed)
      << "a garrison out of sight was forgotten after a minute";

  auto farm = make_enemy_building(95, 40.0F, 160.0F);
  farm.spawn_type = Game::Units::SpawnType::Home;
  snapshot.strategic_objectives.push_back(farm);
  snapshot.game_time = 580.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  snapshot.game_time = 583.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed)
      << "a weaker target was known and the army stayed home anyway";
  EXPECT_EQ(context.wave.target_id, 95U);
}

TEST_F(AISystemTest, AWaveThatMeetsMoreThanItCanBeatComesHomeWhole) {
  Game::Systems::AI::AIDoctrine doctrine;
  auto context = ready_wave_context(doctrine);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 500.0F;
  snapshot.friendly_units = {make_unit(1, 40.0F, 50.0F),
                             make_unit(2, 41.0F, 50.0F),
                             make_unit(3, 42.0F, 50.0F),
                             make_unit(4, 43.0F, 50.0F)};
  snapshot.strategic_objectives = {make_enemy_building(90, 120.0F, 80.0F)};
  Game::Systems::AI::update_attack_wave(snapshot, context);
  snapshot.game_time = 503.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed) << "nothing was known to defend the barracks";
  ASSERT_EQ(context.wave.members.size(), 4U);

  for (auto& unit : snapshot.friendly_units) {
    unit.pos_x = 105.0F;
    unit.pos_z = 75.0F;
    unit.engaged = true;
  }
  for (Engine::Core::EntityID id = 201; id <= 208; ++id) {
    snapshot.visible_enemies.push_back(
        make_enemy(id, 112.0F + static_cast<float>(id - 201), 78.0F));
  }
  snapshot.game_time = 530.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_FALSE(context.wave.committed)
      << "the wave fed itself into a stronger garrison";
  EXPECT_EQ(context.wave.withdrawing.size(), 4U);

  Game::Systems::AI::RetreatBehavior retreat;
  ASSERT_TRUE(retreat.should_execute(snapshot, context));
  std::vector<Game::Systems::AI::AICommand> commands;
  retreat.execute(snapshot, context, 1.1F, commands);
  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MoveUnits);
  EXPECT_EQ(commands.front().units.size(), 4U) << "the whole wave is ordered home";
  for (const float x : commands.front().move_target_x) {
    EXPECT_LT(x, 60.0F) << "the withdrawal heads for home, not the enemy";
  }

  Game::Systems::AI::AIContext even = ready_wave_context(doctrine);
  for (auto& unit : snapshot.friendly_units) {
    unit.pos_x = 40.0F;
    unit.pos_z = 50.0F;
    unit.engaged = false;
  }
  snapshot.visible_enemies.clear();
  snapshot.game_time = 600.0F;
  Game::Systems::AI::update_attack_wave(snapshot, even);
  snapshot.game_time = 603.0F;
  Game::Systems::AI::update_attack_wave(snapshot, even);
  ASSERT_TRUE(even.wave.committed);
  for (auto& unit : snapshot.friendly_units) {
    unit.pos_x = 105.0F;
    unit.pos_z = 75.0F;
    unit.engaged = true;
  }
  for (Engine::Core::EntityID id = 301; id <= 304; ++id) {
    snapshot.visible_enemies.push_back(
        make_enemy(id, 112.0F + static_cast<float>(id - 301), 78.0F));
  }
  snapshot.game_time = 630.0F;
  Game::Systems::AI::update_attack_wave(snapshot, even);
  EXPECT_TRUE(even.wave.committed) << "a fresh wave gave up an even fight";
}

TEST_F(AISystemTest, AnArmyAdvancingOnASightedEnemyIsNotCalledBackToTheMuster) {
  Game::Systems::AI::AttackBehavior attack;
  Game::Systems::AI::GatherBehavior gather;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 400.0F;
  snapshot.friendly_units = {make_unit(1, 40.0F, 50.0F),
                             make_unit(2, 42.0F, 50.0F),
                             make_unit(3, 44.0F, 50.0F)};
  snapshot.visible_enemies = {make_enemy(80, 42.0F, 130.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Attacking;
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 40.0F;
  context.station.z = 30.0F;
  context.strategy_config.aggression_modifier = 1.0F;

  auto moved_units = [](const std::vector<Game::Systems::AI::AICommand>& commands) {
    std::vector<Engine::Core::EntityID> units;
    for (const auto& command : commands) {
      if (command.type == Game::Systems::AI::AICommandType::MoveUnits) {
        units.insert(units.end(), command.units.begin(), command.units.end());
      }
    }
    return units;
  };

  std::vector<Game::Systems::AI::AICommand> commands;
  attack.execute(snapshot, context, 1.6F, commands);
  ASSERT_EQ(moved_units(commands).size(), 3U) << "the army should advance on the enemy";
  for (const Engine::Core::EntityID id : {1U, 2U, 3U}) {
    const auto claim = context.assigned_units.find(id);
    ASSERT_NE(claim, context.assigned_units.end());
    EXPECT_EQ(std::string_view(claim->second.assigned_task), "attacking");
  }

  for (auto& unit : snapshot.friendly_units) {
    unit.pos_z = 70.0F;
    unit.movement.has_target = true;
    unit.movement.has_objective = true;
    unit.movement.objective_x = unit.pos_x;
    unit.movement.objective_z = 128.0F;
  }
  snapshot.game_time = 401.1F;
  commands.clear();
  gather.execute(snapshot, context, 1.1F, commands);
  EXPECT_TRUE(moved_units(commands).empty()) << "the muster recalled the advance";

  snapshot.game_time = 401.6F;
  commands.clear();
  attack.execute(snapshot, context, 1.6F, commands);
  EXPECT_TRUE(moved_units(commands).empty())
      << "an advance already under way is re-ordered every round";
}

namespace {

struct StationPlan {
  std::unordered_map<Engine::Core::EntityID, QVector3D> slot_of;
  int commands = 0;
  std::vector<Game::Systems::AI::AICommand> raw;
  Game::Systems::AI::AIContext::GatherReport report;
};

auto run_gather(const Game::Systems::AI::AIContext& seed,
                const Game::Systems::AI::AISnapshot& snapshot) -> StationPlan {
  Game::Systems::AI::GatherBehavior behavior;
  Game::Systems::AI::AIContext context = seed;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);

  StationPlan plan;
  plan.report = context.gather_report;
  plan.raw = commands;
  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::MoveUnits) {
      continue;
    }
    ++plan.commands;
    for (std::size_t i = 0; i < command.units.size(); ++i) {
      plan.slot_of.emplace(command.units[i],
                           QVector3D(command.move_target_x[i],
                                     command.move_target_y[i],
                                     command.move_target_z[i]));
    }
  }
  return plan;
}

auto muster_context() -> Game::Systems::AI::AIContext {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 40.0F;
  context.station.z = 50.0F;
  context.station.facing_deg = 180.0F;
  context.macro_targets.gather_spacing = 1.5F;
  return context;
}

} // namespace

TEST_F(AISystemTest, GatherPlansTheSameRanksWhereverTheTroopsStand) {
  const auto context = muster_context();

  Game::Systems::AI::AISnapshot approaching_from_the_north;
  approaching_from_the_north.game_time = 10.0F;
  Game::Systems::AI::AISnapshot approaching_from_the_south;
  approaching_from_the_south.game_time = 10.0F;
  for (int i = 0; i < 8; ++i) {
    const auto id = static_cast<Engine::Core::EntityID>(i + 1);
    const float lateral = 20.0F + static_cast<float>(i) * 2.0F;
    approaching_from_the_north.friendly_units.push_back(make_unit(id, lateral, 20.0F));
    approaching_from_the_south.friendly_units.push_back(
        make_unit(id, 80.0F - lateral, 80.0F));
  }

  const auto north = run_gather(context, approaching_from_the_north);
  const auto south = run_gather(context, approaching_from_the_south);

  ASSERT_EQ(north.slot_of.size(), 8U);
  ASSERT_EQ(south.slot_of.size(), 8U);
  for (const auto& [id, slot] : north.slot_of) {
    const auto other = south.slot_of.find(id);
    ASSERT_NE(other, south.slot_of.end());
    EXPECT_NEAR(slot.x(), other->second.x(), 0.001F)
        << "the muster plan must not turn under the troops walking into it, unit "
        << id;
    EXPECT_NEAR(slot.z(), other->second.z(), 0.001F);
  }
}

TEST_F(AISystemTest, GatherStopsOrderingOnceTheArmyStandsInItsRanks) {
  const auto context = muster_context();

  Game::Systems::AI::AISnapshot marching;
  marching.game_time = 10.0F;
  for (int i = 0; i < 8; ++i) {
    marching.friendly_units.push_back(
        make_unit(static_cast<Engine::Core::EntityID>(i + 1),
                  20.0F + static_cast<float>(i) * 2.0F,
                  20.0F));
  }

  const auto first = run_gather(context, marching);
  ASSERT_EQ(first.slot_of.size(), 8U);
  EXPECT_EQ(first.report.ordered, 8);

  Game::Systems::AI::AISnapshot in_ranks;
  in_ranks.game_time = 24.0F;
  for (const auto& unit : marching.friendly_units) {
    auto standing = unit;
    const auto slot = first.slot_of.at(unit.id);
    standing.pos_x = slot.x();
    standing.pos_z = slot.z();
    in_ranks.friendly_units.push_back(standing);
  }

  const auto settled = run_gather(context, in_ranks);
  EXPECT_EQ(settled.commands, 0)
      << "a settled muster must not be given the same order every second";
  EXPECT_EQ(settled.report.settled, 8);
  EXPECT_EQ(settled.report.ordered, 0);
}

TEST_F(AISystemTest, GatherLeavesAUnitThatIsStillWalkingToItsSlotAlone) {
  const auto context = muster_context();

  Game::Systems::AI::AISnapshot marching;
  marching.game_time = 10.0F;
  for (int i = 0; i < 6; ++i) {
    marching.friendly_units.push_back(
        make_unit(static_cast<Engine::Core::EntityID>(i + 1),
                  20.0F + static_cast<float>(i) * 2.0F,
                  20.0F));
  }

  const auto first = run_gather(context, marching);
  ASSERT_EQ(first.slot_of.size(), 6U);

  Game::Systems::AI::AISnapshot underway = marching;
  underway.game_time = 12.0F;
  for (auto& unit : underway.friendly_units) {
    const auto slot = first.slot_of.at(unit.id);
    unit.movement.has_objective = true;
    unit.movement.has_target = true;
    unit.movement.objective_x = slot.x();
    unit.movement.objective_z = slot.z();
  }

  const auto second = run_gather(context, underway);
  EXPECT_EQ(second.commands, 0);
  EXPECT_EQ(second.report.holding, 6);

  Game::Systems::AI::AISnapshot stuck = underway;
  stuck.game_time = 20.0F;
  for (auto& unit : stuck.friendly_units) {
    unit.movement.has_target = false;
  }
  const auto third = run_gather(context, stuck);
  EXPECT_EQ(third.report.ordered, 6)
      << "a goal nobody is walking towards is not a hold";
}

TEST_F(AISystemTest, GatherDoesNotOverrideAnInFlightStallDetour) {
  auto context = muster_context();
  Game::Systems::AI::AIContext::StallRecord record;
  record.last_nudge = 9.0F;
  record.nudges = 1;
  context.stalled_units.emplace(3U, record);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  for (int i = 0; i < 6; ++i) {
    snapshot.friendly_units.push_back(
        make_unit(static_cast<Engine::Core::EntityID>(i + 1),
                  20.0F + static_cast<float>(i) * 2.0F,
                  20.0F));
  }
  const auto plan = run_gather(context, snapshot);
  EXPECT_EQ(plan.slot_of.count(3U), 0U)
      << "gathering must not steer a unit whose detour is still in flight";
  EXPECT_EQ(plan.slot_of.size(), 5U);
}

TEST_F(AISystemTest, OneMoveOwnerPerUnitInABatch) {
  Game::Systems::AI::AICommand detour;
  detour.type = Game::Systems::AI::AICommandType::MoveUnits;
  detour.units = {5U};
  detour.move_target_x = {11.0F};
  detour.move_target_y = {0.0F};
  detour.move_target_z = {12.0F};

  Game::Systems::AI::AICommand muster;
  muster.type = Game::Systems::AI::AICommandType::MoveUnits;
  muster.units = {5U, 6U};
  muster.move_target_x = {40.0F, 41.0F};
  muster.move_target_y = {0.0F, 0.0F};
  muster.move_target_z = {50.0F, 51.0F};

  const auto arbitrated =
      Game::Systems::AI::AICommandFilter::arbitrate_move_ownership({detour, muster});

  ASSERT_EQ(arbitrated.size(), 2U);
  EXPECT_EQ(arbitrated[0].units, (std::vector<Engine::Core::EntityID>{5U}));
  EXPECT_FLOAT_EQ(arbitrated[0].move_target_x.front(), 11.0F);
  EXPECT_EQ(arbitrated[1].units, (std::vector<Engine::Core::EntityID>{6U}));
  ASSERT_EQ(arbitrated[1].move_target_x.size(), 1U);
  EXPECT_FLOAT_EQ(arbitrated[1].move_target_x.front(), 41.0F);
  EXPECT_FLOAT_EQ(arbitrated[1].move_target_z.front(), 51.0F);
}

TEST_F(AISystemTest, StationFacingWaitsOutAWobblingThreatFrame) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.anchor_station.offered = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.anchor_station.x = 40.0F;
  context.anchor_station.z = 50.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  snapshot.visible_enemies = {make_enemy(90, 40.0F, 10.0F)};

  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_EQ(context.station.source, Game::Systems::AI::StationSource::Anchor);
  const float locked = context.station.facing_deg;
  EXPECT_EQ(context.station.turns, 0);

  snapshot.visible_enemies = {make_enemy(91, 90.0F, 50.0F)};
  snapshot.game_time = 12.0F;
  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_FLOAT_EQ(context.station.facing_deg, locked)
      << "the ranks do not turn the moment a contact appears on another flank";

  snapshot.game_time = 15.0F;
  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_FLOAT_EQ(context.station.facing_deg, locked);

  snapshot.game_time = 21.0F;
  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_GT(
      Game::Systems::AI::shortest_angle_between(context.station.facing_deg, locked),
      45.0F)
      << "a threat that persists past the dwell does turn the station";
  EXPECT_EQ(context.station.turns, 1);
}

TEST_F(AISystemTest, TheSettlementMusterOutranksTheBaseRallyAsTheStation) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.anchor_station.offered = true;
  context.anchor_station.x = 12.0F;
  context.anchor_station.z = 13.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;

  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_EQ(context.station.source, Game::Systems::AI::StationSource::Anchor);
  EXPECT_FLOAT_EQ(context.station.x, 12.0F);

  Game::Systems::AI::AIBase base;
  base.id = 1;
  base.role = Game::Systems::AI::BaseRole::Main;
  base.rally_x = 30.0F;
  base.rally_z = 31.0F;
  context.bases.push_back(base);
  context.main_base_id = 1;

  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_EQ(context.station.source, Game::Systems::AI::StationSource::MainBaseRally);
  EXPECT_FLOAT_EQ(context.station.x, 30.0F);

  context.has_settlement_stations = true;
  context.musters_outside = true;
  context.muster_outside_x = 55.0F;
  context.muster_outside_z = 56.0F;

  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_EQ(context.station.source, Game::Systems::AI::StationSource::SettlementMuster);
  EXPECT_FLOAT_EQ(context.station.x, 55.0F);
  EXPECT_FLOAT_EQ(context.bases.front().rally_x, 30.0F)
      << "the base keeps its own rally; only the resolver owns the station";
}

TEST_F(AISystemTest, AWaveCountsSoldiersStandingInRanksNotSoldiersInTheRadius) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 3;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 500.0F;
  snapshot.friendly_units = {
      make_unit(1, 40.0F, 31.0F),
      make_unit(2, 40.0F, 32.0F),
      make_unit(3, 44.0F, 52.0F),
  };
  snapshot.visible_enemies = {make_enemy_building(90, 140.0F, 55.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 40.0F;
  context.station.z = 30.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;

  Game::Systems::AI::AIContext walking = context;
  walking.wave = {};
  snapshot.friendly_units[0].movement.has_target = true;
  snapshot.friendly_units[1].movement.has_target = true;
  Game::Systems::AI::update_attack_wave(snapshot, walking);
  EXPECT_EQ(walking.wave.assembled, 0)
      << "two soldiers still crossing the muster ground are not two soldiers in ranks";
  EXPECT_FALSE(walking.wave.committed);

  Game::Systems::AI::AIContext standing = context;
  standing.wave = {};
  snapshot.friendly_units[0].movement.has_target = false;
  snapshot.friendly_units[1].movement.has_target = false;
  Game::Systems::AI::update_attack_wave(snapshot, standing);
  EXPECT_EQ(standing.wave.assembled, 2);
  EXPECT_FALSE(standing.wave.committed) << "the ranks must hold before they march";

  snapshot.game_time = 503.0F;
  Game::Systems::AI::update_attack_wave(snapshot, standing);
  EXPECT_TRUE(standing.wave.committed);
  EXPECT_FALSE(standing.wave.departed_under_strength);
}

TEST_F(AISystemTest, AWaveThatRunsOutOfPatienceRecordsThatItLeftUnderStrength) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 3;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 500.0F;
  snapshot.friendly_units = {
      make_unit(1, 40.0F, 60.0F),
      make_unit(2, 42.0F, 60.0F),
      make_unit(3, 44.0F, 60.0F),
  };
  snapshot.visible_enemies = {make_enemy_building(90, 140.0F, 55.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 40.0F;
  context.station.z = 30.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.assembling);
  ASSERT_FALSE(context.wave.committed);

  snapshot.game_time = 531.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_TRUE(context.wave.committed);
  EXPECT_TRUE(context.wave.departed_under_strength)
      << "a timeout may reduce the force, but it must not call it ready";
}

TEST_F(AISystemTest, StationStandingSeparatesArrivingReformingAndReady) {
  using Game::Systems::AI::StationStanding;

  Game::Systems::AI::AIContext context;
  context.station.x = 40.0F;
  context.station.z = 50.0F;
  context.macro_targets.assembly_radius = 8.0F;

  auto standing = make_unit(1, 40.0F, 51.0F);
  EXPECT_EQ(Game::Systems::AI::station_standing(standing, context, 10.0F),
            StationStanding::Ready);

  auto reforming = standing;
  reforming.movement.has_target = true;
  EXPECT_EQ(Game::Systems::AI::station_standing(reforming, context, 10.0F),
            StationStanding::Reforming);

  auto arriving = make_unit(2, 90.0F, 90.0F);
  arriving.movement.has_target = true;
  EXPECT_EQ(Game::Systems::AI::station_standing(arriving, context, 10.0F),
            StationStanding::Arriving);

  auto wedged = standing;
  wedged.movement.stalled = true;
  EXPECT_EQ(Game::Systems::AI::station_standing(wedged, context, 10.0F),
            StationStanding::Blocked);

  Game::Systems::AI::AIContext stood_down = context;
  Game::Systems::AI::AIContext::StallRecord record;
  record.stood_down_until = 40.0F;
  stood_down.stalled_units.emplace(1U, record);
  EXPECT_EQ(Game::Systems::AI::station_standing(standing, stood_down, 10.0F),
            StationStanding::Blocked);
}

TEST_F(AISystemTest, AMusterWithNoWalkableGroundIsRefusedNotDispatched) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 121;
  map_def.grid.height = 121;
  map_def.grid.tile_size = 1.0F;
  map_def.coordSystem = Game::Map::CoordSystem::World;
  // The river drowns the whole map: the farthest relocation probe reaches 2.6
  // footprint radii (about 38 m for twelve troops), and must find no dry land.
  map_def.rivers.push_back(
      {QVector3D(-60.0F, 0.0F, 0.0F), QVector3D(60.0F, 0.0F, 0.0F), 124.0F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  const QVector3D drowned(0.0F, 0.0F, 0.0F);
  ASSERT_FALSE(Game::Systems::NavGrid::is_world_position_walkable(drowned))
      << "the fixture must put the muster in the water";

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.state = Game::Systems::AI::AIState::Gathering;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.anchor_station.offered = true;
  context.anchor_station.x = drowned.x();
  context.anchor_station.z = drowned.z();
  context.base_pos_x = drowned.x();
  context.base_pos_z = drowned.z();
  context.macro_targets.gather_spacing = 1.5F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  for (int i = 0; i < 12; ++i) {
    snapshot.friendly_units.push_back(
        make_unit(static_cast<Engine::Core::EntityID>(i + 1),
                  -20.0F + static_cast<float>(i),
                  -50.0F));
  }

  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_FALSE(context.station.fits)
      << "a muster drowned in a river, with every relocation probe also drowned, "
         "cannot hold the army";
  EXPECT_FALSE(context.station.relocated);
  EXPECT_GT(context.station.required_radius, 0.0F);

  Game::Systems::AI::GatherBehavior behavior;
  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.1F, commands);
  EXPECT_TRUE(commands.empty())
      << "a station that cannot hold the army must not be marched into";
  EXPECT_EQ(context.gather_report.refused_stations, 1);
  EXPECT_EQ(context.gather_report.ordered, 0);
}

TEST_F(AISystemTest, AMusterBesideAnObstructionIsRelocatedOntoGroundThatHoldsIt) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 121;
  map_def.grid.height = 121;
  map_def.grid.tile_size = 1.0F;
  map_def.coordSystem = Game::Map::CoordSystem::World;
  map_def.rivers.push_back(
      {QVector3D(-60.0F, 0.0F, -6.0F), QVector3D(60.0F, 0.0F, -6.0F), 24.0F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  ASSERT_FALSE(
      Game::Systems::NavGrid::is_world_position_walkable(QVector3D(0.0F, 0.0F, -6.0F)));

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.anchor_station.offered = true;
  context.anchor_station.x = 0.0F;
  context.anchor_station.z = -6.0F;
  context.base_pos_x = 0.0F;
  context.base_pos_z = -6.0F;
  context.macro_targets.gather_spacing = 1.5F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  for (int i = 0; i < 8; ++i) {
    snapshot.friendly_units.push_back(
        make_unit(static_cast<Engine::Core::EntityID>(i + 1),
                  -20.0F + static_cast<float>(i),
                  30.0F));
  }

  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_TRUE(context.station.fits);
  EXPECT_TRUE(context.station.relocated)
      << "the muster must step out of the river rather than stand in it";
  EXPECT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(
      QVector3D(context.station.x, 0.0F, context.station.z)));
}

TEST_F(AISystemTest, AStationThatCannotHoldTheArmyIsReportedNotSilentlyUsed) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.anchor_station.offered = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.anchor_station.x = 40.0F;
  context.anchor_station.z = 50.0F;
  context.macro_targets.gather_spacing = 1.5F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 5.0F;
  for (int i = 0; i < 16; ++i) {
    snapshot.friendly_units.push_back(
        make_unit(static_cast<Engine::Core::EntityID>(i + 1),
                  40.0F + static_cast<float>(i),
                  50.0F));
  }

  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_TRUE(context.station.fits)
      << "open ground with no navigation loaded holds any muster";
  EXPECT_FALSE(context.station.relocated);
  EXPECT_GT(context.station.required_radius, 1.5F)
      << "sixteen soldiers need more ground than one file";
  EXPECT_FLOAT_EQ(context.station.x, 40.0F);

  const float first_radius = context.station.required_radius;
  const float checked_at = context.station.measured_at;
  snapshot.game_time = 6.0F;
  Game::Systems::AI::resolve_station(snapshot, context);
  EXPECT_FLOAT_EQ(context.station.measured_at, checked_at)
      << "an unchanged station and roster must not be re-measured every tick";
  EXPECT_FLOAT_EQ(context.station.required_radius, first_radius);
}

TEST_F(AISystemTest, ApplierDropsSubjectsAStaleSnapshotNoLongerOwns) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::AI, "Rival");

  auto* mine = add_world_unit(world, 3, 10.0F, 10.0F, 10.0F, true);
  auto* theirs = add_world_unit(world, 7, 20.0F, 20.0F, 10.0F, true);
  ASSERT_NE(mine, nullptr);
  ASSERT_NE(theirs, nullptr);
  const auto ghost = theirs->get_id() + 1000U;

  Game::Systems::AI::AICommand move;
  move.type = Game::Systems::AI::AICommandType::MoveUnits;
  move.units = {mine->get_id(), theirs->get_id(), ghost};
  move.move_target_x = {50.0F, 51.0F, 52.0F};
  move.move_target_y = {0.0F, 0.0F, 0.0F};
  move.move_target_z = {50.0F, 51.0F, 52.0F};

  const auto report = Game::Systems::AI::AICommandApplier::apply(world, 3, {move});
  EXPECT_EQ(report.stale_subjects, 2)
      << "a rival's unit and a dead id are not this AI's to steer";

  const auto* rival_movement = theirs->get_component<Engine::Core::MovementComponent>();
  EXPECT_TRUE(rival_movement == nullptr || !rival_movement->is_under_way())
      << "the rival unit must not have been given an order";
}

TEST_F(AISystemTest, TheBaseKeepsItsOwnRallyWhileTheStationIsResolvedSeparately) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 20.0F;
  snapshot.friendly_units = {
      make_barracks(50, 60.0F, 60.0F),
      make_unit(1, 62.0F, 60.0F),
  };

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  ASSERT_FALSE(context.bases.empty());
  EXPECT_EQ(context.station.source, Game::Systems::AI::StationSource::MainBaseRally);
  EXPECT_FLOAT_EQ(context.station.x, context.bases.front().rally_x)
      << "with no town plan the station is the main base's rally";

  const float base_rally = context.bases.front().rally_x;
  context.station.x = base_rally - 40.0F;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  EXPECT_FLOAT_EQ(context.bases.front().rally_x, base_rally)
      << "moving the station must not write back onto the base";
}

TEST_F(AISystemTest, ArbitrationGivesAUnitToTheHighestPriorityClaimNotTheFirst) {
  Game::Systems::AI::AICommand muster;
  muster.type = Game::Systems::AI::AICommandType::MoveUnits;
  muster.owner = Game::Systems::AI::BehaviorPriority::Low;
  muster.units = {5U, 6U};
  muster.move_target_x = {40.0F, 41.0F};
  muster.move_target_y = {0.0F, 0.0F};
  muster.move_target_z = {50.0F, 51.0F};

  Game::Systems::AI::AICommand detour;
  detour.type = Game::Systems::AI::AICommandType::MoveUnits;
  detour.owner = Game::Systems::AI::BehaviorPriority::High;
  detour.units = {5U};
  detour.move_target_x = {11.0F};
  detour.move_target_y = {0.0F};
  detour.move_target_z = {12.0F};

  const auto arbitrated =
      Game::Systems::AI::AICommandFilter::arbitrate_move_ownership({muster, detour});

  ASSERT_EQ(arbitrated.size(), 2U);
  EXPECT_EQ(arbitrated[0].units, (std::vector<Engine::Core::EntityID>{6U}))
      << "the low-priority muster keeps only the unit nobody outranked it for";
  EXPECT_FLOAT_EQ(arbitrated[0].move_target_x.front(), 41.0F);
  EXPECT_EQ(arbitrated[1].units, (std::vector<Engine::Core::EntityID>{5U}));
  EXPECT_FLOAT_EQ(arbitrated[1].move_target_x.front(), 11.0F);
}

TEST_F(AISystemTest, ADetourKeepsItsUnitAfterTheStallFlagClears) {
  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  auto wedged = make_unit(1, 20.0F, 20.0F);
  wedged.movement.has_objective = true;
  wedged.movement.objective_x = 60.0F;
  wedged.movement.objective_z = 20.0F;
  wedged.movement.has_target = true;
  wedged.movement.stalled = true;
  snapshot.friendly_units = {wedged};

  std::vector<Game::Systems::AI::AICommand> commands;
  Game::Systems::AI::update_stall_recovery(snapshot, context, commands);
  ASSERT_EQ(commands.size(), 1U) << "a wedged soldier is given a detour";
  EXPECT_EQ(commands.front().owner, Game::Systems::AI::BehaviorPriority::High);
  EXPECT_TRUE(Game::Systems::AI::is_under_recovery(1U, context, snapshot.game_time));

  snapshot.friendly_units[0].movement.stalled = false;
  snapshot.game_time = 12.0F;
  commands.clear();
  Game::Systems::AI::update_stall_recovery(snapshot, context, commands);
  EXPECT_TRUE(Game::Systems::AI::is_under_recovery(1U, context, snapshot.game_time))
      << "the detour keeps the unit while it is walking it, not only while stalled";

  snapshot.game_time = 10.0F + Game::Systems::AI::k_stall_detour_lifetime + 1.0F;
  commands.clear();
  Game::Systems::AI::update_stall_recovery(snapshot, context, commands);
  EXPECT_FALSE(Game::Systems::AI::is_under_recovery(1U, context, snapshot.game_time))
      << "and lets go once the detour has had its time";
  EXPECT_TRUE(context.stalled_units.empty());
}

TEST_F(AISystemTest, AnUnreachableDetourIsNotIssued) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 121;
  map_def.grid.height = 121;
  map_def.grid.tile_size = 1.0F;
  map_def.coordSystem = Game::Map::CoordSystem::World;
  map_def.rivers.push_back(
      {QVector3D(-60.0F, 0.0F, 0.0F), QVector3D(60.0F, 0.0F, 0.0F), 30.0F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  const QVector3D north(0.0F, 0.0F, -30.0F);
  const QVector3D south(0.0F, 0.0F, 30.0F);
  ASSERT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(north));
  ASSERT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(south));
  ASSERT_FALSE(pathfinder->can_reach(
      Game::Systems::NavGrid::world_to_grid(north.x(), north.z()),
      Game::Systems::NavGrid::world_to_grid(south.x(), south.z())))
      << "the fixture must cut the map in two";

  Game::Systems::AI::AIContext context;
  context.player_id = 3;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 10.0F;
  auto wedged = make_unit(1, north.x(), north.z());
  wedged.movement.has_objective = true;
  wedged.movement.objective_x = south.x();
  wedged.movement.objective_z = south.z();
  wedged.movement.has_target = true;
  wedged.movement.stalled = true;
  snapshot.friendly_units = {wedged};

  std::vector<Game::Systems::AI::AICommand> commands;
  Game::Systems::AI::update_stall_recovery(snapshot, context, commands);
  for (const auto& command : commands) {
    for (std::size_t i = 0; i < command.units.size(); ++i) {
      EXPECT_TRUE(pathfinder->can_reach(
          Game::Systems::NavGrid::world_to_grid(north.x(), north.z()),
          Game::Systems::NavGrid::world_to_grid(command.move_target_x[i],
                                                command.move_target_z[i])))
          << "a detour must be somewhere the soldier can actually walk to";
    }
  }
}

TEST_F(AISystemTest, ADecisionThatOverrunsItsWallClockBudgetStillLandsOnItsOwnTick) {
  const auto first_decision_update = [](std::chrono::microseconds budget) {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Opponent");
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);
    owners.set_local_player_id(1);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    nations.set_player_nation(1, Game::Systems::NationID::RomanRepublic);
    nations.set_player_nation(2, Game::Systems::NationID::Carthage);

    Engine::Core::World world;
    constexpr int k_host = 900;
    for (int index = 0; index < k_host; ++index) {
      const float x = static_cast<float>(index % 30);
      const float z = static_cast<float>(index / 30);
      (void)add_world_unit(world, 2, x, z, 20.0F, true);
      (void)add_world_unit(world, 1, x + 40.0F, z, 20.0F, false);
    }

    Game::Systems::AISystem ai_system(
        Game::Systems::AISystem::Services{.owners = owners, .nations = nations});
    ai_system.reinitialize();
    ai_system.set_update_interval(0.1F);
    ai_system.set_decision_wait_budget(budget);

    int updates = 0;
    while (updates < 400 && ai_system.completed_decision_count() == 0) {
      ai_system.update(&world, 0.1F);
      ++updates;
    }
    return updates;
  };

  const int with_room_to_spare = first_decision_update(std::chrono::seconds{5});
  const int with_no_budget_at_all = first_decision_update(std::chrono::microseconds{0});

  EXPECT_LT(with_room_to_spare, 400);
  EXPECT_EQ(with_room_to_spare, with_no_budget_at_all)
      << "how long the worker took must not decide which update applies its plan";
}

TEST_F(AISystemTest, ARaidWaveDoesNotDrawTheCommanderOutOfHisCamp) {
  Game::Systems::AI::CommanderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  auto commander = make_unit(1, 0.0F, 0.0F);
  commander.is_commander = true;
  snapshot.friendly_units.push_back(commander);
  for (Engine::Core::EntityID id = 10; id < 16; ++id) {
    auto raider = make_unit(id, 20.0F, static_cast<float>(id - 10));
    raider.is_assault = true;
    snapshot.friendly_units.push_back(raider);
  }
  snapshot.visible_enemies = {make_enemy(50, 30.0F, 0.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.commander_ids = {1};
  context.has_base_anchor = true;
  context.station.x = 0.0F;
  context.station.z = 0.0F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::MoveUnits) {
      continue;
    }
    ASSERT_FALSE(command.move_target_x.empty());
    EXPECT_LT(command.move_target_x.front(), 8.0F)
        << "the commander marched after a mission raid wave he does not lead";
  }
}

TEST_F(AISystemTest, ACommanderAnswersAPlayerCommandersChallengeOnlyWhenItIsOneOnOne) {
  auto commands_for =
      [](const std::vector<Game::Systems::AI::ContactSnapshot>& enemies) {
        Game::Systems::AI::CommanderBehavior behavior;
        Game::Systems::AI::AISnapshot snapshot;
        auto commander = make_unit(1, 0.0F, 0.0F);
        commander.is_commander = true;
        snapshot.friendly_units.push_back(commander);
        snapshot.visible_enemies = enemies;
        Game::Systems::AI::AIContext context;
        context.player_id = 3;
        context.commander_ids = {1};
        context.has_base_anchor = true;
        context.base_pos_x = 40.0F;
        context.station.x = 40.0F;
        std::vector<Game::Systems::AI::AICommand> commands;
        behavior.execute(snapshot, context, 5.0F, commands);
        return commands;
      };
  auto attacks = [](const std::vector<Game::Systems::AI::AICommand>& commands,
                    Engine::Core::EntityID target) {
    return std::any_of(commands.begin(), commands.end(), [&](const auto& command) {
      return command.type == Game::Systems::AI::AICommandType::AttackTarget &&
             command.target_id == target;
    });
  };

  auto challenger = make_enemy(50, 8.0F, 0.0F);
  challenger.spawn_type = Game::Units::SpawnType::CarthageSwordCommander;
  challenger.player_driven = true;
  EXPECT_TRUE(attacks(commands_for({challenger}), 50))
      << "the enemy commander ran from the player's commander, so the duel the "
         "player walked up to never happened";

  auto rts_commander = challenger;
  rts_commander.player_driven = false;
  EXPECT_FALSE(attacks(commands_for({rts_commander}), 50));

  EXPECT_FALSE(attacks(commands_for({challenger, make_enemy(51, 10.0F, 2.0F)}), 50))
      << "a challenger who brought his troops is still a threat to step away from";

  auto approaching = challenger;
  approaching.pos_x = 21.0F;
  EXPECT_TRUE(attacks(commands_for({approaching}), 50))
      << "the enemy commander walked home in front of a challenger twenty metres "
         "away, so he could never be caught";

  auto distant = challenger;
  distant.pos_x = 30.0F;
  EXPECT_FALSE(attacks(commands_for({distant}), 50));
}

TEST_F(AISystemTest, AGatherStationDoesNotHoldACommanderBackFromADuel) {
  Game::Systems::AI::CommanderBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 30.0F;
  auto commander = make_unit(1, 0.0F, 0.0F);
  commander.is_commander = true;
  snapshot.friendly_units.push_back(commander);
  auto challenger = make_enemy(50, 12.0F, 0.0F);
  challenger.spawn_type = Game::Units::SpawnType::CarthageSwordCommander;
  challenger.player_driven = true;
  snapshot.visible_enemies = {challenger};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.commander_ids = {1};
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.station.x = 40.0F;
  context.assigned_units[1] = {
      Game::Systems::AI::BehaviorPriority::Low, snapshot.game_time, "gathering"};

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);
  EXPECT_TRUE(std::any_of(commands.begin(),
                          commands.end(),
                          [](const auto& command) {
                            return command.type ==
                                       Game::Systems::AI::AICommandType::AttackTarget &&
                                   command.target_id == 50;
                          }))
      << "the gather station re-claimed the commander every update, so the duel "
         "claim could never take him and Scipio walked off to his muster point";
}

namespace {

auto committed_wave_context(Game::Systems::AI::AIDoctrine& doctrine)
    -> Game::Systems::AI::AIContext {
  doctrine.wave.size = 3;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;
  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 40.0F;
  context.station.z = 50.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;
  context.wave.committed = true;
  context.wave.members = {1, 2, 3, 4};
  context.wave.initial_size = 4;
  context.wave.target_id = 90;
  context.wave.target_x = 140.0F;
  context.wave.target_z = 55.0F;
  context.wave.committed_at = 100.0F;
  context.wave.progress_at = 100.0F;
  return context;
}

} // namespace

TEST_F(AISystemTest, AWaveThatMakesNoHeadwayForThreeMinutesIsCalledOff) {
  Game::Systems::AI::AIDoctrine doctrine;
  auto context = committed_wave_context(doctrine);
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.friendly_units = {make_unit(1, 80.0F, 55.0F),
                             make_unit(2, 81.0F, 55.0F),
                             make_unit(3, 82.0F, 55.0F),
                             make_unit(4, 83.0F, 55.0F)};
  snapshot.visible_enemies = {make_enemy_building(90, 140.0F, 55.0F)};

  for (float t = 110.0F; t < 250.0F; t += 10.0F) {
    snapshot.game_time = t;
    Game::Systems::AI::update_attack_wave(snapshot, context);
  }
  ASSERT_TRUE(context.wave.committed) << "under three minutes is still patience";
  snapshot.game_time = 300.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_FALSE(context.wave.committed)
      << "a wave standing still for over three minutes must end, not march forever";
}

TEST_F(AISystemTest, AWaveThatKeepsClosingOnItsTargetStaysCommitted) {
  Game::Systems::AI::AIDoctrine doctrine;
  auto context = committed_wave_context(doctrine);
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.visible_enemies = {make_enemy_building(90, 400.0F, 55.0F)};
  context.wave.target_x = 400.0F;
  for (float t = 110.0F; t < 500.0F; t += 10.0F) {
    const float front = 40.0F + (t - 100.0F) * 0.6F;
    snapshot.game_time = t;
    snapshot.friendly_units = {make_unit(1, front, 55.0F),
                               make_unit(2, front + 1.0F, 55.0F),
                               make_unit(3, front + 2.0F, 55.0F),
                               make_unit(4, front + 3.0F, 55.0F)};
    Game::Systems::AI::update_attack_wave(snapshot, context);
  }
  EXPECT_TRUE(context.wave.committed) << "a long march that is getting there is fine";
}

TEST_F(AISystemTest, ReinforcementsJoinAWaveOnlyNearItsFront) {
  Game::Systems::AI::AIDoctrine doctrine;
  auto context = committed_wave_context(doctrine);
  context.wave.members = {1, 2, 3};
  context.wave.initial_size = 3;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 120.0F;
  snapshot.friendly_units = {make_unit(1, 120.0F, 55.0F),
                             make_unit(2, 121.0F, 55.0F),
                             make_unit(3, 122.0F, 55.0F),
                             make_unit(7, 40.0F, 50.0F),
                             make_unit(8, 118.0F, 57.0F)};
  snapshot.visible_enemies = {make_enemy_building(90, 140.0F, 55.0F)};
  Game::Systems::AI::update_attack_wave(snapshot, context);
  const auto& members = context.wave.members;
  EXPECT_NE(std::find(members.begin(), members.end(), 8U), members.end())
      << "a soldier beside the front joins it";
  EXPECT_EQ(std::find(members.begin(), members.end(), 7U), members.end())
      << "a recruit at home must not be counted into a wave 80 m away";
}

TEST_F(AISystemTest, AnArmyTargetIsNeverAWorker) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 3;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Army,
                                   Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 500.0F;
  snapshot.friendly_units = {make_unit(1, 40.0F, 50.0F),
                             make_unit(2, 41.0F, 50.0F),
                             make_unit(3, 42.0F, 50.0F)};
  auto builder = make_enemy(80, 60.0F, 50.0F);
  builder.spawn_type = Game::Units::SpawnType::Builder;
  auto soldier = make_enemy(81, 120.0F, 50.0F);
  snapshot.visible_enemies = {builder, soldier};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 41.0F;
  context.station.z = 50.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  snapshot.game_time = 540.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed);
  EXPECT_EQ(context.wave.target_id, 81U)
      << "the army target is the soldier; the nearer builder is the economy";
}

TEST_F(AISystemTest, CheapestRecruitIgnoresMountsElephantsAndEngines) {
  using Game::Systems::AI::is_foot_line_recruit;
  using Game::Units::TroopType;
  EXPECT_TRUE(is_foot_line_recruit(TroopType::Spearman));
  EXPECT_TRUE(is_foot_line_recruit(TroopType::Archer));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::Elephant));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::MountedSwordsman));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::Catapult));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::Builder));
  EXPECT_FALSE(is_foot_line_recruit(TroopType::Civilian));
}

TEST_F(AISystemTest, SoldiersAlreadyStrikingTheTargetAreNotOrderedAgain) {
  Game::Systems::AI::AttackBehavior behavior;
  Game::Systems::AI::AIDoctrine doctrine;
  auto context = committed_wave_context(doctrine);
  context.wave.members = {1, 2};
  context.state = Game::Systems::AI::AIState::Attacking;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 200.0F;
  snapshot.friendly_units = {make_unit(1, 138.0F, 55.0F), make_unit(2, 139.0F, 56.0F)};
  snapshot.visible_enemies = {make_enemy_building(90, 140.0F, 55.0F)};

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);
  ASSERT_FALSE(commands.empty()) << "the wave at the walls should strike the building";

  for (auto& unit : snapshot.friendly_units) {
    unit.attack_target_id = 90;
  }
  snapshot.game_time = 201.6F;
  commands.clear();
  behavior.execute(snapshot, context, 1.6F, commands);
  EXPECT_TRUE(commands.empty())
      << "re-sending the ranks every round broke off the blows against the walls";
}

TEST_F(AISystemTest, ACommittedWaveWithNothingInSightMarchesOnItsOwnTarget) {
  Game::Systems::AI::AttackBehavior behavior;
  Game::Systems::AI::AIDoctrine doctrine;
  auto context = committed_wave_context(doctrine);
  context.wave.members = {1, 2, 3};
  context.state = Game::Systems::AI::AIState::Attacking;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 200.0F;
  snapshot.friendly_units = {make_unit(1, 60.0F, 55.0F),
                             make_unit(2, 61.0F, 55.0F),
                             make_unit(3, 62.0F, 55.0F)};

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 1.6F, commands);
  ASSERT_FALSE(commands.empty()) << "the wave stood still with nobody in sight";
  const auto& move = commands.front();
  ASSERT_EQ(move.type, Game::Systems::AI::AICommandType::MoveUnits);
  float mean_x = 0.0F;
  for (float x : move.move_target_x) {
    mean_x += x;
  }
  mean_x /= static_cast<float>(move.move_target_x.size());
  EXPECT_GT(mean_x, 120.0F) << "the march goes to the wave's remembered target";
}

namespace {

auto commander_config(Game::Systems::AI::AIStrategy strategy,
                      float aggression,
                      float defense) -> Game::Systems::AI::AIStrategyConfig {
  Game::Systems::AI::AIStrategyConfig config;
  config.strategy = strategy;
  config.personality.aggression = aggression;
  config.personality.defense = defense;
  config.personality.harassment = 0.2F;
  return config;
}

auto stock_of(Game::Systems::ResourceType type,
              int amount) -> Game::Systems::ResourceAmounts {
  Game::Systems::ResourceAmounts stock{};
  stock.set(type, amount);
  return stock;
}

} // namespace

TEST_F(AISystemTest, AnEconomicCommanderIsMoreGenerousThanARusher) {
  using Game::Systems::AI::AIStrategy;
  const auto hanno = commander_config(AIStrategy::Economic, 0.35F, 0.75F);
  const auto marcellus = commander_config(AIStrategy::Rusher, 0.9F, 0.3F);
  EXPECT_GT(Game::Systems::AI::ally_generosity(hanno),
            Game::Systems::AI::ally_generosity(marcellus) + 0.3F);

  const Game::Systems::AllyTributeRequest ask{.requester = 1,
                                              .giver = 3,
                                              .resource =
                                                  Game::Systems::ResourceType::Wood,
                                              .amount = 100};
  const auto rich = stock_of(Game::Systems::ResourceType::Wood, 600);
  const auto generous = Game::Systems::AI::answer_ally_request(hanno, rich, ask, false);
  EXPECT_EQ(generous.verdict, Game::Systems::AllyTributeVerdict::Granted);
  EXPECT_EQ(generous.granted, 100);

  const auto stingy =
      Game::Systems::AI::answer_ally_request(marcellus, rich, ask, false);
  EXPECT_NE(stingy.verdict, Game::Systems::AllyTributeVerdict::Granted)
      << "a rusher keeps its wood for the next wave";
}

TEST_F(AISystemTest, AnAllyWithNothingToSpareRefusesAndOneUnderAttackGivesLess) {
  using Game::Systems::AI::AIStrategy;
  const auto hanno = commander_config(AIStrategy::Economic, 0.35F, 0.75F);
  const Game::Systems::AllyTributeRequest ask{.requester = 1,
                                              .giver = 3,
                                              .resource =
                                                  Game::Systems::ResourceType::Iron,
                                              .amount = 100};
  const auto poor = Game::Systems::AI::answer_ally_request(
      hanno, stock_of(Game::Systems::ResourceType::Iron, 70), ask, false);
  EXPECT_EQ(poor.verdict, Game::Systems::AllyTributeVerdict::RefusedShort);
  EXPECT_EQ(poor.granted, 0);

  const auto rich = stock_of(Game::Systems::ResourceType::Iron, 400);
  const auto calm = Game::Systems::AI::answer_ally_request(hanno, rich, ask, false);
  const auto besieged = Game::Systems::AI::answer_ally_request(hanno, rich, ask, true);
  EXPECT_LT(besieged.granted, calm.granted)
      << "a commander defending his own walls keeps more of his iron";
}

TEST_F(AISystemTest, AnAllyRemembersHowItsOwnAppealsWereAnswered) {
  using Game::Systems::AllyCallKind;
  using Game::Systems::AllyCallVerdict;
  using Game::Systems::AI::AIStrategy;
  const auto hanno = commander_config(AIStrategy::Balanced, 0.5F, 0.5F);
  const Game::Systems::AllyTributeRequest ask{.requester = 1,
                                              .giver = 3,
                                              .resource =
                                                  Game::Systems::ResourceType::Wood,
                                              .amount = 200};
  const auto rich = stock_of(Game::Systems::ResourceType::Wood, 700);
  const auto friendly =
      Game::Systems::AI::answer_ally_request(hanno, rich, ask, false, 1.0F);
  const auto slighted =
      Game::Systems::AI::answer_ally_request(hanno, rich, ask, false, -1.0F);
  EXPECT_GT(friendly.granted, slighted.granted)
      << "an ally who was refused and let down gives less than one who was helped";

  auto cautious = commander_config(AIStrategy::Balanced, 0.5F, 0.5F);
  cautious.aggression_modifier = 1.0F;
  const Game::Systems::AI::AllyCallStanding ready{.under_threat = false,
                                                  .spare_units = 10};
  EXPECT_EQ(
      Game::Systems::AI::answer_ally_call(cautious, ready, AllyCallKind::Attack, 0.0F),
      AllyCallVerdict::Accepted);
  EXPECT_EQ(
      Game::Systems::AI::answer_ally_call(cautious, ready, AllyCallKind::Attack, -1.0F),
      AllyCallVerdict::RefusedUnwilling)
      << "promises broken to this commander make him stay home";
}

TEST_F(AISystemTest, SpareTroopsMarchToAnAllyWhoseBarracksIsUnderAttack) {
  Game::Systems::AI::AllyAidBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 100.0F;
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 40.0F + static_cast<float>(id), 50.0F));
  }
  snapshot.allies_under_attack.push_back(Game::Systems::AI::AllyCall{
      .owner_id = 4, .pos_x = 120.0F, .pos_z = 50.0F, .strength = 5});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.5F, commands);
  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().units.size(), 3U) << "half the spare troops go, half stay";
  EXPECT_NEAR(commands.front().move_target_x.front(), 120.0F, 4.0F);

  context.barracks_under_threat = true;
  EXPECT_FALSE(behavior.should_execute(snapshot, context))
      << "an AI under attack itself looks to its own walls first";
}

TEST_F(AISystemTest, ACallForHelpIsAnsweredByTemperamentAndCircumstance) {
  using Game::Systems::AllyCallKind;
  using Game::Systems::AllyCallVerdict;
  using Game::Systems::AI::AIStrategy;
  auto cautious = commander_config(AIStrategy::Defensive, 0.25F, 0.85F);
  cautious.aggression_modifier = 1.0F;
  auto warlike = commander_config(AIStrategy::Rusher, 0.9F, 0.3F);
  warlike.aggression_modifier = 1.0F;
  const Game::Systems::AI::AllyCallStanding ready{.under_threat = false,
                                                  .spare_units = 10};

  EXPECT_EQ(Game::Systems::AI::answer_ally_call(cautious, ready, AllyCallKind::Defend),
            AllyCallVerdict::Accepted);
  EXPECT_EQ(Game::Systems::AI::answer_ally_call(cautious, ready, AllyCallKind::Attack),
            AllyCallVerdict::RefusedUnwilling)
      << "a cautious commander will not storm a camp on request";
  EXPECT_EQ(Game::Systems::AI::answer_ally_call(warlike, ready, AllyCallKind::Attack),
            AllyCallVerdict::Accepted);

  const Game::Systems::AI::AllyCallStanding besieged{.under_threat = true,
                                                     .spare_units = 10};
  EXPECT_EQ(
      Game::Systems::AI::answer_ally_call(cautious, besieged, AllyCallKind::Defend),
      AllyCallVerdict::RefusedUnderThreat);
  const Game::Systems::AI::AllyCallStanding spent{.under_threat = false,
                                                  .spare_units = 1};
  EXPECT_EQ(Game::Systems::AI::answer_ally_call(warlike, spent, AllyCallKind::Attack),
            AllyCallVerdict::RefusedNoArmy);

  auto timid = warlike;
  timid.aggression_modifier = 0.0F;
  EXPECT_EQ(Game::Systems::AI::answer_ally_call(timid, ready, AllyCallKind::Attack),
            AllyCallVerdict::RefusedUnwilling)
      << "a commander that never attacks cannot promise to";
}

TEST_F(AISystemTest, APledgedDefenceMarchesBeyondTheUsualReachWithNoThreatInSight) {
  Game::Systems::AI::AllyAidBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 100.0F;
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 40.0F + static_cast<float>(id), 50.0F));
  }
  const float far_x = 40.0F + Game::Systems::AI::k_ally_aid_reach + 60.0F;
  snapshot.pledges.push_back({.kind = Game::Systems::AllyCallKind::Defend,
                              .requester = 1,
                              .target = 77,
                              .pos_x = far_x,
                              .pos_z = 50.0F,
                              .expires_at = 150.0F});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.5F, commands);
  ASSERT_EQ(commands.size(), 1U);
  EXPECT_NEAR(commands.front().move_target_x.front(), far_x, 4.0F);

  snapshot.game_time = 151.0F;
  EXPECT_FALSE(behavior.should_execute(snapshot, context)) << "the pledge has lapsed";
}

TEST_F(AISystemTest, AnAttackPledgeSendsTheWaveAtTheCalledBuilding) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 8;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 600.0F;
  for (Engine::Core::EntityID id = 1; id <= 5; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 40.0F + static_cast<float>(id), 50.0F));
  }
  snapshot.visible_enemies = {make_enemy(90, 70.0F, 50.0F)};
  snapshot.strategic_objectives = {make_enemy_building(95, 220.0F, 180.0F)};
  snapshot.pledges.push_back({.kind = Game::Systems::AllyCallKind::Attack,
                              .requester = 1,
                              .target = 95,
                              .pos_x = 220.0F,
                              .pos_z = 180.0F,
                              .expires_at = 690.0F});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 41.0F;
  context.station.z = 50.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;
  context.wave.ended_at = 590.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_FALSE(context.wave.committed) << "the men rest a moment after the last wave";

  context.wave.ended_at = 500.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed)
      << "five men are short of a wave of eight, but a promise is a promise";
  EXPECT_EQ(context.wave.target_id, 95U)
      << "the wave goes to the building the player named, not the nearest enemy";

  context.wave.target_id = 90;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_EQ(context.wave.target_id, 95U) << "a wave already out turns toward the call";
}

TEST_F(AISystemTest, AnAllyAsksThePlayerOnlyForWhatItLacksAndThePlayerHas) {
  using Game::Systems::ResourceType;
  Game::Systems::ResourceAmounts ai{};
  ai.set(ResourceType::Food, 10);
  ai.set(ResourceType::Wood, 400);
  ai.set(ResourceType::Gold, 400);
  ai.set(ResourceType::Stone, 400);
  ai.set(ResourceType::Iron, 400);
  Game::Systems::ResourceAmounts player{};
  player.set(ResourceType::Food, 800);

  const auto plea = Game::Systems::AI::pick_ally_plea(ai, player);
  ASSERT_TRUE(plea.has_value());
  EXPECT_EQ(plea->resource, ResourceType::Food);
  EXPECT_GE(plea->amount, 50);
  EXPECT_LE(plea->amount, 200);
  EXPECT_EQ(plea->amount % 25, 0);

  Game::Systems::ResourceAmounts poor_player{};
  poor_player.set(ResourceType::Food, 60);
  EXPECT_FALSE(Game::Systems::AI::pick_ally_plea(ai, poor_player).has_value())
      << "never ask a player who cannot spare it";

  ai.set(ResourceType::Food, 400);
  EXPECT_FALSE(Game::Systems::AI::pick_ally_plea(ai, player).has_value())
      << "a well-stocked ally does not beg";
}

TEST_F(AISystemTest, AnAllyOnTheAttackIsJoinedBeforeTheFullWaveHasGathered) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 8;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 600.0F;
  snapshot.friendly_units = {make_unit(1, 40.0F, 50.0F),
                             make_unit(2, 41.0F, 50.0F),
                             make_unit(3, 42.0F, 50.0F),
                             make_unit(4, 43.0F, 50.0F)};
  snapshot.visible_enemies = {make_enemy(90, 150.0F, 60.0F),
                              make_enemy(91, 60.0F, 150.0F)};
  snapshot.ally_attacks.push_back(Game::Systems::AI::AllyCall{
      .owner_id = 4, .pos_x = 145.0F, .pos_z = 58.0F, .strength = 6});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 41.0F;
  context.station.z = 50.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed)
      << "four men are short of a wave of eight, but enough to join an ally's fight";
  EXPECT_EQ(context.wave.target_id, 90U)
      << "the target is the enemy the ally is fighting";
}

TEST_F(AISystemTest, CiviliansAreQueuedOnlyWhenTheHomeCanRaiseThemAndFoodPaysForThem) {
  Game::Systems::Nation nation;
  nation.id = Game::Systems::NationID::Carthage;
  nation.has_economy = true;
  Game::Systems::TroopType civilian;
  civilian.unit_type = Game::Units::TroopType::Civilian;
  civilian.cost = 1;
  civilian.resource_costs.set(Game::Systems::ResourceType::Food, 20);
  nation.available_troops.push_back(civilian);

  auto home = make_building(60, 40.0F, 40.0F, Game::Units::SpawnType::Home);
  home.owner_id = 3;
  home.production.has_component = true;
  home.production.max_units = 3;
  home.production.manpower_available = 3;

  const auto civilians_ordered = [&](int food, int home_manpower) {
    Game::Systems::AI::ProductionBehavior behavior;
    Game::Systems::AI::AISnapshot snapshot;
    snapshot.player_id = 3;
    snapshot.game_time = 10.0F;
    auto house = home;
    house.production.manpower_available = home_manpower;
    snapshot.friendly_units = {house};
    snapshot.has_resource_snapshot = true;
    snapshot.resources.set(Game::Systems::ResourceType::Food, food);
    Game::Systems::AI::AIContext context;
    context.player_id = 3;
    context.max_troops_per_player = 500;
    context.nation = &nation;
    std::vector<Game::Systems::AI::AICommand> commands;
    behavior.execute(snapshot, context, 5.0F, commands);
    return std::count_if(commands.begin(), commands.end(), [](const auto& command) {
      return command.type == Game::Systems::AI::AICommandType::StartProduction &&
             command.product_type == Game::Units::TroopType::Civilian;
    });
  };

  EXPECT_EQ(civilians_ordered(5, 3), 0) << "five food cannot raise a civilian";
  EXPECT_EQ(civilians_ordered(100, 0), 0) << "a Home that has raised its three is done";
  EXPECT_EQ(civilians_ordered(100, 3), 1);
}

TEST_F(AISystemTest, AnAllySharesItsSightAndCallsForHelpAndAttacks) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(4, Game::Systems::OwnerType::Player, "Ally");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::AI, "Enemy");
  owners.set_owner_team(3, 1);
  owners.set_owner_team(4, 1);
  owners.set_owner_team(7, 2);

  (void)add_world_unit(world, 3, 0.0F, 0.0F, 12.0F, true, false);
  (void)add_world_unit(
      world, 4, 100.0F, 0.0F, 14.0F, false, true, Game::Units::SpawnType::Barracks);
  auto* raider_a = add_world_unit(world, 7, 108.0F, 0.0F, 10.0F, false, false);
  (void)add_world_unit(world, 7, 110.0F, 4.0F, 10.0F, false, false);

  auto* far_enemy = add_world_unit(world, 7, 200.0F, 60.0F, 10.0F, false, false);
  for (int i = 0; i < 3; ++i) {
    auto* fighter = add_world_unit(
        world, 4, 195.0F + static_cast<float>(i), 58.0F, 12.0F, false, false);
    auto* target = fighter->add_component<Engine::Core::AttackTargetComponent>();
    target->target_id = far_enemy->get_id();
  }

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
  const bool sees_raider = std::any_of(
      snapshot.visible_enemies.begin(),
      snapshot.visible_enemies.end(),
      [&](const auto& contact) { return contact.id == raider_a->get_id(); });
  EXPECT_TRUE(sees_raider) << "the ally's barracks sees what the AI cannot";
  ASSERT_EQ(snapshot.allies_under_attack.size(), 1U);
  EXPECT_EQ(snapshot.allies_under_attack.front().owner_id, 4);
  ASSERT_EQ(snapshot.ally_attacks.size(), 1U);
  EXPECT_NEAR(snapshot.ally_attacks.front().pos_x, 196.0F, 1.0F);
}

TEST_F(AISystemTest, ABuildingSiteMustLieWhollyOnTheMap) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.has_map_bounds = true;
  snapshot.map_min_x = -63.5F;
  snapshot.map_max_x = 63.5F;
  snapshot.map_min_z = -63.5F;
  snapshot.map_max_z = 63.5F;

  EXPECT_TRUE(Game::Systems::AI::site_is_free(
      snapshot, Game::Systems::AI::BUILDING_TYPE_FARM, 38.5F, 38.5F));
  EXPECT_FALSE(Game::Systems::AI::site_is_free(
      snapshot, Game::Systems::AI::BUILDING_TYPE_FARM, 69.6F, 38.5F))
      << "a field beyond the map edge was offered, so the order was clamped onto "
         "ground the game refused and the crew stood idle";
  EXPECT_FALSE(Game::Systems::AI::site_is_free(
      snapshot, Game::Systems::AI::BUILDING_TYPE_HOME, 18.0F, 61.0F))
      << "a home hanging over the map edge was offered";
}

TEST_F(AISystemTest, ATownShortOfRoofsSavesForTheNextHome) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 30.0F;
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 20);
  snapshot.resources.set(Game::Systems::ResourceType::Stone, 90);
  snapshot.resource_nodes.push_back(
      {77, Game::Map::WorldProp::Type::PineTree, 22.0F, 14.0F, false});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.home_count = 2;

  Game::Systems::AI::ConstructionIntent home;
  home.type = Game::Systems::AI::BUILDING_TYPE_HOME;
  const std::vector<Game::Systems::AI::ConstructionIntent> intents{home};
  const Game::Systems::AI::ConstructionLedger ledger;

  const auto choice =
      Game::Systems::AI::choose_construction_intent(snapshot, context, intents, ledger);
  EXPECT_EQ(choice.chosen, nullptr);
  EXPECT_EQ(context.saving_for_a_roof.get(Game::Systems::ResourceType::Wood), 50)
      << "the builders waited on timber for a home and nobody kept it for them";

  context.home_count = 4;
  (void)Game::Systems::AI::choose_construction_intent(
      snapshot, context, intents, ledger);
  EXPECT_TRUE(context.saving_for_a_roof.empty())
      << "a town with its first roofs up still held its barracks back";
}

TEST_F(AISystemTest, TheBarracksDoesNotSpendTimberSavedForAHome) {
  Game::Systems::Nation nation;
  nation.id = Game::Systems::NationID::RomanRepublic;
  nation.display_name = "Rome";
  nation.playable = true;
  nation.has_economy = true;
  nation.ai_profile = "standard";
  Game::Systems::TroopType spearman;
  spearman.unit_type = Game::Units::TroopType::Spearman;
  spearman.display_name = "Spearman";
  spearman.is_melee = true;
  spearman.priority = 1;
  spearman.resource_costs.set(Game::Systems::ResourceType::Wood, 20);
  nation.available_troops.push_back(spearman);
  Game::Systems::NationRegistry::instance().register_nation(std::move(nation));
  Game::Systems::NationRegistry::instance().set_player_nation(
      3, Game::Systems::NationID::RomanRepublic);

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;
  snapshot.has_resource_snapshot = true;
  snapshot.resources.set(Game::Systems::ResourceType::Wood, 60);
  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F)};
  for (Engine::Core::EntityID id = 60; id < 64; ++id) {
    auto guard = make_unit(id, 42.0F, 40.0F);
    guard.spawn_type = Game::Units::SpawnType::Archer;
    snapshot.friendly_units.push_back(guard);
  }

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.max_troops_per_player = 500;
  Game::Systems::AI::AISnapshotBuilder::attach_nation(
      snapshot, context.player_id, Game::Systems::NationRegistry::instance());
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);
  context.melee_count = 0;
  context.ranged_count = 4;

  const auto recruits = [&] {
    Game::Systems::AI::ProductionBehavior behavior;
    std::vector<Game::Systems::AI::AICommand> commands;
    behavior.execute(snapshot, context, 5.0F, commands);
    return std::count_if(commands.begin(), commands.end(), [](const auto& command) {
      return command.type == Game::Systems::AI::AICommandType::StartProduction &&
             command.product_type == Game::Units::TroopType::Spearman;
    });
  };

  ASSERT_EQ(recruits(), 1) << "the barracks should recruit with timber to spare";

  context.saving_for_a_roof.set(Game::Systems::ResourceType::Wood, 50);
  EXPECT_EQ(recruits(), 0)
      << "the barracks spent the last of the timber the builders were saving "
         "for a home";

  context.barracks_under_threat = true;
  EXPECT_EQ(recruits(), 1) << "a barracks under attack held back its defenders";
}
