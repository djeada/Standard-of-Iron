#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_settlement_frame.h"
#include "game/systems/ai_system/behaviors/expand_behavior.h"
#include "game/systems/ai_system/behaviors/gather_behavior.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

auto destination_for(const Game::Systems::AI::AICommand& command,
                     std::size_t index) -> QVector3D {
  return {command.move_target_x[index], 0.0F, command.move_target_z[index]};
}

auto steers_units(const Game::Systems::AI::AICommand& command) -> bool {
  return command.type == Game::Systems::AI::AICommandType::MoveUnits;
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

} // namespace
