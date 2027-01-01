#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <string_view>
#include <vector>

#include "game/systems/ai_system/ai_attack_wave.h"
#include "game/systems/ai_system/ai_doctrine_catalog.h"
#include "game/systems/ai_system/behaviors/attack_behavior.h"
#include "game/systems/ai_system/behaviors/gather_behavior.h"
#include "game/systems/ai_system/behaviors/retreat_behavior.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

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

} // namespace
