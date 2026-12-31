#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "core/component.h"
#include "core/world.h"
#include "formation/army_formation_registry.h"
#include "map/bridge_geometry.h"
#include "map/map_definition.h"
#include "map/scatter/world_prop_clearance_index.h"
#include "map/terrain_service.h"
#include "session/session_context.h"
#include "systems/builder_product_types.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_system/formation_contact_processor.h"
#include "systems/combat_system/formation_presentation_publisher.h"
#include "systems/combat_system/formation_soldier_walk.h"
#include "systems/combat_system/formation_terrain_constraint.h"
#include "systems/formation_combat_geometry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/rigid_bodies.h"
#include "tests/systems/formation_combat_geometry/fixture.h"
#include "units/spawn_type.h"
#include "util/planar_math.h"
#include "util/turned_box.h"

namespace Tests::FormationGeometry {

namespace {

[[nodiscard]] auto largest_presented_step(
    const std::vector<Engine::Core::FormationSoldierPresentation>& previous,
    const std::vector<Engine::Core::FormationSoldierPresentation>& current) -> float {
  float largest = 0.0F;
  for (std::size_t i = 0; i < current.size() && i < previous.size(); ++i) {
    if (!current[i].alive || !previous[i].alive) {
      continue;
    }
    largest = std::max(largest,
                       std::hypot(current[i].local_x - previous[i].local_x,
                                  current[i].local_z - previous[i].local_z));
  }
  return largest;
}

} // namespace

TEST_F(FormationCombatGeometry, SoldiersWalkIntoContactInsteadOfSnapping) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 6.0F, 180.0F);
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_engage_close_speed = 3.2F;

  Game::Systems::Combat::update_formation_contacts(&world, k_dt);
  auto const* presentation =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_EQ(presentation->soldiers.size(), 12U);
  auto previous = presentation->soldiers;

  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;

  float largest_step = 0.0F;
  for (int tick = 0; tick < 90; ++tick) {
    Game::Systems::Combat::update_formation_contacts(&world, k_dt);
    largest_step = std::max(largest_step,
                            largest_presented_step(previous, presentation->soldiers));
    previous = presentation->soldiers;
  }
  EXPECT_LE(largest_step, k_engage_close_speed * k_dt + 1.0e-3F)
      << "a soldier walks to its contact point; it is never moved faster than "
         "the engage close speed in one tick";

  auto const* contact =
      attacker->get_component<Engine::Core::FormationContactComponent>();
  ASSERT_NE(contact, nullptr);
  EXPECT_TRUE(contact->in_contact);
  float furthest_offset = 0.0F;
  for (auto const& soldier : presentation->soldiers) {
    furthest_offset =
        std::max(furthest_offset,
                 std::hypot(soldier.contact_offset_x, soldier.contact_offset_z));
  }
  EXPECT_GT(furthest_offset, 0.01F)
      << "the rate limit slows the step into contact; it must not cancel it";
}

TEST_F(FormationCombatGeometry, ACasualtyFallsWhereItFought) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;
  constexpr float k_dt = 1.0F / 60.0F;
  for (int tick = 0; tick < 120; ++tick) {
    Game::Systems::Combat::update_formation_contacts(&world, k_dt);
  }
  auto const* presentation =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_EQ(presentation->soldiers.size(), 12U);

  std::size_t victim = presentation->soldiers.size();
  float victim_offset = 0.0F;
  for (std::size_t i = 0; i < presentation->soldiers.size(); ++i) {
    auto const& soldier = presentation->soldiers[i];
    float const offset = std::hypot(soldier.contact_offset_x, soldier.contact_offset_z);
    if (soldier.alive && offset > victim_offset) {
      victim = i;
      victim_offset = offset;
    }
  }
  ASSERT_LT(victim, presentation->soldiers.size());
  ASSERT_GT(victim_offset, 0.01F) << "the test needs a soldier standing off its slot";
  auto const before = presentation->soldiers[victim];

  auto* roster = Engine::Core::get_or_add_component<
      Engine::Core::FormationRosterPresentationComponent>(attacker);
  ASSERT_NE(roster, nullptr);
  roster->total_count = 12;
  roster->alive.assign(12, 1U);
  roster->alive[victim] = 0U;
  roster->live_count = 11;
  ++roster->revision;
  Game::Systems::Combat::update_formation_contacts(&world, k_dt);

  auto const& after = presentation->soldiers[victim];
  EXPECT_FALSE(after.alive);
  EXPECT_NEAR(after.local_x, before.local_x, 1.0e-3F)
      << "the body must not snap back to its formation slot on death";
  EXPECT_NEAR(after.local_z, before.local_z, 1.0e-3F);
  EXPECT_NEAR(after.local_yaw, before.local_yaw, 1.0e-3F);
}

TEST_F(FormationCombatGeometry, BuilderWorkPostsStayFixedWhenTheCrewRootTurns) {
  Engine::Core::World world;
  auto* entity = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Builder;
  auto* builder = entity->add_component<Engine::Core::BuilderProductionComponent>();
  builder->in_progress = true;
  builder->at_construction_site = true;
  builder->has_construction_site = true;
  builder->product_type = "home";
  builder->construction_site_x = 1.0F;
  builder->construction_site_z = 2.0F;
  auto const before = Game::Systems::FormationCombat::resolve_layout(*entity);
  auto* root = entity->get_component<Engine::Core::TransformComponent>();
  root->rotation.y = 125.0F;
  root->position.x += 0.25F;
  auto const after = Game::Systems::FormationCombat::resolve_layout(*entity);
  ASSERT_EQ(before.live_slots.size(), after.live_slots.size());
  ASSERT_FALSE(after.live_slots.empty());
  for (std::size_t i = 0; i < after.live_slots.size(); ++i) {
    EXPECT_NEAR(before.live_slots[i].world_x, after.live_slots[i].world_x, 0.001F);
    EXPECT_NEAR(before.live_slots[i].world_z, after.live_slots[i].world_z, 0.001F);
  }
}

TEST_F(FormationCombatGeometry, AStrandedBuilderWalksInsteadOfTeleportingToHisPost) {
  Engine::Core::TransformComponent root;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = -14.0F;
  previous.world_yaw = 90.0F;
  formation.soldiers = {previous};
  std::vector<Game::Systems::Combat::Passerby> others;
  for (bool reform : {false, true}) {
    auto next = previous;
    next.local_x = 0.0F;
    next.local_z = 0.0F;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .squad_speed = 2.0F,
                                                .march_speed = 2.0F,
                                                .spacing = 0.6F,
                                                .external_reform = reform,
                                                .walking_to_work_posts = true,
                                                .worker = true,
                                                .delta_time = 0.05F},
                                               &previous,
                                               next);
    EXPECT_LE(
        std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z),
        0.1001F);
    EXPECT_LT(next.world_x, -13.0F);
  }
}

TEST_F(FormationCombatGeometry,
       AStrandedSoldierWalksBackInsteadOfTeleportingToHisSlot) {
  Engine::Core::TransformComponent root;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = -14.0F;
  previous.world_yaw = 90.0F;
  formation.soldiers = {previous};
  std::vector<Game::Systems::Combat::Passerby> others;
  for (bool mounted : {false, true}) {
    auto next = previous;
    next.local_x = 0.0F;
    next.local_z = 0.0F;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .squad_speed = 2.0F,
                                                .march_speed = 2.0F,
                                                .spacing = 0.6F,
                                                .mounted = mounted,
                                                .delta_time = 0.05F},
                                               &previous,
                                               next);
    float const step =
        std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z);
    EXPECT_GT(step, 0.0F) << "a stranded soldier still makes for his slot";
    EXPECT_LT(step, 0.5F) << "but he walks there instead of appearing in it";
    EXPECT_LT(next.world_x, -13.0F);
  }
}

TEST_F(FormationCombatGeometry, MarchingThroughCrowdingKeepsFeetAndGazeSteady) {
  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_speed = 1.5F;
  Engine::Core::TransformComponent root;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_z = previous.goal_z = 2.0F;
  previous.goal_valid = true;
  previous.world_velocity_z = k_speed;
  float lateral_travel = 0.0F;
  float total_turn = 0.0F;
  for (int tick = 0; tick < 60; ++tick) {
    // At the edge of a crowded lane the formation's turn and the side
    // with room for this slot can both change on successive ticks.
    formation.motion_root_yaw = root.rotation.y;
    formation.motion_root_z = root.position.z;
    root.rotation.y = tick % 2 == 0 ? 0.6F : 0.0F;
    root.position.z += k_speed * k_dt;
    auto next = previous;
    next.local_x = tick % 2 == 0 ? 0.1F : -0.1F;
    next.local_z = 2.0F;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = {},
                                                .squad_speed = k_speed,
                                                .march_speed = k_speed,
                                                .spacing = 0.6F,
                                                .position_is_authored = true,
                                                .delta_time = k_dt},
                                               &previous,
                                               next);
    lateral_travel += std::abs(next.world_x - previous.world_x);
    total_turn += std::abs(next.world_yaw - previous.world_yaw);
    previous = next;
  }
  EXPECT_NEAR(previous.world_z, 2.0F + k_speed, 0.05F);
  EXPECT_LT(lateral_travel, 1.0F);
  EXPECT_LT(total_turn, 30.0F);
}

TEST_F(FormationCombatGeometry,
       ASoldierPinnedBehindABoulderNeverTeleportsOrSinksIntoIt) {
  Game::Map::MapDefinition map;
  map.grid.width = k_map;
  map.grid.height = k_map;
  map.grid.tile_size = 1.0F;
  map.biome.procedural_boulders_enabled = false;
  map.biome.procedural_iron_ore_enabled = false;
  map.biome.procedural_trees_enabled = false;
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map);
  Game::Map::WorldProp boulder;
  boulder.type = Game::Map::WorldProp::Type::Boulder;
  boulder.scale = 1.6F;
  ASSERT_NE(terrain.add_world_prop_at_world(boulder, 0.0F, 0.0F), 0U);
  Game::Systems::NavGrid::initialize(k_map, k_map);
  Game::Systems::NavGrid::get_pathfinder()->update_navigation_grid();
  auto const props = Game::Map::shared_world_prop_clearance_index();
  ASSERT_TRUE(props->overlaps(0.0F, 0.0F, 0.25F));

  Engine::Core::TransformComponent root;
  root.position = {0.0F, 0.0F, 5.0F};
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_x = root.position.x;
  formation.motion_root_z = root.position.z;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = 0.0F;
  previous.world_z = -3.5F;
  std::vector<Game::Systems::Combat::Passerby> others;
  float worst_step = 0.0F;
  float worst_depth = 0.0F;
  for (int tick = 0; tick < 900; ++tick) {
    formation.soldiers = {previous};
    auto next = previous;
    next.local_x = 0.0F;
    next.local_z = 0.0F;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .obstacles = props->ground().boxes(),
                                                .squad_speed = 1.5F,
                                                .march_speed = 1.5F,
                                                .spacing = 0.6F,
                                                .delta_time = 1.0F / 60.0F},
                                               &previous,
                                               next);
    worst_step = std::max(
        worst_step,
        std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z));
    worst_depth =
        std::max(worst_depth, props->overlap_depth(next.world_x, next.world_z, 0.2F));
    previous = next;
  }
  terrain.clear();
  Game::Systems::NavGrid::initialize(k_map, k_map);
  EXPECT_LT(worst_step, 0.1F) << "the soldier must walk, not appear in his slot";
  EXPECT_LT(worst_depth, 0.05F) << "and he never sinks into the boulder";
  EXPECT_LT(std::hypot(previous.world_x - root.position.x,
                       previous.world_z - root.position.z),
            0.05F)
      << "and he finds his way round it to his slot";
  EXPECT_LT(std::hypot(previous.world_velocity_x, previous.world_velocity_z), 0.05F)
      << "where he comes to rest";
}

TEST_F(FormationCombatGeometry, AMarchingSoldierWalksRoundABoulderInHisFile) {
  Game::Map::MapDefinition map;
  map.grid.width = k_map;
  map.grid.height = k_map;
  map.grid.tile_size = 1.0F;
  map.biome.procedural_boulders_enabled = false;
  map.biome.procedural_iron_ore_enabled = false;
  map.biome.procedural_trees_enabled = false;
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map);
  Game::Map::WorldProp boulder;
  boulder.type = Game::Map::WorldProp::Type::Boulder;
  boulder.scale = 1.6F;
  ASSERT_NE(terrain.add_world_prop_at_world(boulder, 0.0F, 0.0F), 0U);
  Game::Systems::NavGrid::initialize(k_map, k_map);
  Game::Systems::NavGrid::get_pathfinder()->update_navigation_grid();
  auto const props = Game::Map::shared_world_prop_clearance_index();

  constexpr float k_dt = 1.0F / 30.0F;
  constexpr float k_speed = 1.5F;
  for (float const file_x : {0.0F, 0.05F, -0.3F, 0.6F}) {
    Engine::Core::TransformComponent root;
    root.position = {0.0F, 0.0F, -6.0F};
    Engine::Core::FormationPresentationComponent formation;
    formation.motion_root_valid = true;
    formation.motion_root_x = root.position.x;
    formation.motion_root_z = root.position.z;
    Engine::Core::FormationSoldierPresentation previous;
    previous.alive = true;
    previous.world_motion_valid = true;
    previous.world_x = file_x;
    previous.world_z = root.position.z;
    std::vector<Game::Systems::Combat::Passerby> others;
    float worst_step = 0.0F;
    float worst_depth = 0.0F;
    float worst_lag = 0.0F;
    for (int tick = 0; tick < 360; ++tick) {
      formation.motion_root_x = root.position.x;
      formation.motion_root_z = root.position.z;
      root.position.z += k_speed * k_dt;
      formation.soldiers = {previous};
      auto next = previous;
      next.relocation_blocked = false;
      next.local_x = file_x;
      next.local_z = 0.0F;
      Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                  .formation = formation,
                                                  .in_the_way = others,
                                                  .obstacles = props->ground().boxes(),
                                                  .squad_speed = k_speed,
                                                  .march_speed = k_speed,
                                                  .spacing = 0.6F,
                                                  .position_is_authored = true,
                                                  .delta_time = k_dt},
                                                 &previous,
                                                 next);
      worst_step = std::max(
          worst_step,
          std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z));
      worst_depth =
          std::max(worst_depth, props->overlap_depth(next.world_x, next.world_z, 0.2F));
      float const lag =
          std::hypot(next.world_x - file_x, next.world_z - root.position.z);
      worst_lag = std::max(worst_lag, lag);
      previous = next;
    }
    float const final_lag =
        std::hypot(previous.world_x - file_x, previous.world_z - root.position.z);
    EXPECT_LT(worst_step, 0.2F) << "file " << file_x << ": he walks, never jumps";
    EXPECT_LT(worst_depth, 0.05F) << "file " << file_x << ": he stays out of the rock";
    EXPECT_LT(worst_lag, 2.0F) << "file " << file_x << ": he keeps up round the rock";
    EXPECT_LT(final_lag, 0.1F) << "file " << file_x << ": and is back in his slot";
  }
  terrain.clear();
  Game::Systems::NavGrid::initialize(k_map, k_map);
}

TEST_F(FormationCombatGeometry, SoldiersBesideABuildingNeverStandInsideOrBeyondIt) {
  std::vector<Game::Systems::TurnedBox> const wall{
      {.center_x = 2.0F, .center_z = 0.0F, .half_x = 1.0F, .half_z = 20.0F}};
  constexpr float k_dt = 1.0F / 30.0F;
  constexpr float k_speed = 1.5F;
  std::vector<Game::Systems::Combat::Passerby> others;
  for (bool const authored : {true, false}) {
    Engine::Core::TransformComponent root;
    root.position = {0.0F, 0.0F, -6.0F};
    Engine::Core::FormationPresentationComponent formation;
    formation.motion_root_valid = true;
    std::vector<Engine::Core::FormationSoldierPresentation> soldiers;
    for (int file = -3; file <= 3; ++file) {
      Engine::Core::FormationSoldierPresentation soldier;
      soldier.alive = true;
      soldier.world_motion_valid = true;
      soldier.slot_index = static_cast<std::uint16_t>(file + 3);
      soldier.local_x = static_cast<float>(file) * 0.6F;
      soldier.world_x = std::min(soldier.local_x, 0.5F);
      soldier.world_z = root.position.z;
      soldiers.push_back(soldier);
    }
    float deepest = -100.0F;
    float worst_step = 0.0F;
    for (int tick = 0; tick < 240; ++tick) {
      formation.motion_root_x = root.position.x;
      formation.motion_root_z = root.position.z;
      root.position.z += k_speed * k_dt;
      formation.soldiers = soldiers;
      auto const& before = formation.soldiers;
      for (std::size_t i = 0; i < soldiers.size(); ++i) {
        auto next = before[i];
        next.relocation_blocked = false;
        next.local_x = (static_cast<float>(i) - 3.0F) * 0.6F;
        next.local_z = 0.0F;
        Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                    .formation = formation,
                                                    .in_the_way = others,
                                                    .walls = wall,
                                                    .squad_speed = k_speed,
                                                    .march_speed = k_speed,
                                                    .spacing = 0.6F,
                                                    .position_is_authored = authored,
                                                    .delta_time = k_dt},
                                                   &before[i],
                                                   next);
        deepest = std::max(deepest, next.world_x - 1.0F);
        worst_step = std::max(worst_step,
                              std::hypot(next.world_x - before[i].world_x,
                                         next.world_z - before[i].world_z));
        soldiers[i] = next;
      }
    }
    EXPECT_LT(deepest, -0.2F) << "authored " << authored
                              << ": every man keeps clear of the wall face";
    EXPECT_LT(worst_step, 0.2F) << "authored " << authored;
    for (std::size_t i = 1; i < soldiers.size(); ++i) {
      EXPECT_GT(soldiers[i].world_x, soldiers[i - 1].world_x - 0.01F)
          << "authored " << authored << ": files keep their order";
    }
    EXPECT_NEAR(soldiers.front().world_x, -1.8F, 0.05F)
        << "authored " << authored << ": the open flank is untouched";
  }

  Engine::Core::TransformComponent root;
  Engine::Core::FormationPresentationComponent formation;
  Engine::Core::FormationSoldierPresentation fresh;
  fresh.alive = true;
  fresh.local_x = 1.8F;
  Game::Systems::Combat::walk_formation_slot({.actor = root,
                                              .formation = formation,
                                              .in_the_way = others,
                                              .walls = wall,
                                              .spacing = 0.6F,
                                              .delta_time = k_dt},
                                             nullptr,
                                             fresh);
  EXPECT_LT(fresh.world_x, 0.8F)
      << "a man who appears beside a wall appears outside it";
}

TEST_F(FormationCombatGeometry, ARejoiningRiderSkirtsAPropOnTheNextRoadCell) {
  using namespace Game::Systems;
  auto* grid = NavGrid::get_pathfinder();
  ASSERT_NE(grid, nullptr);
  auto const cell = grid->grid_to_world({k_map / 2, k_map / 2});
  // The navigation grid is clear. Only the rider sees the prop.
  std::vector<TurnedBox> const props{
      {.center_x = cell.x(), .center_z = cell.z(), .half_x = 0.25F, .half_z = 0.25F}};
  Engine::Core::TransformComponent root;
  root.position.x = cell.x() + 4.0F;
  root.position.z = cell.z();
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_x = root.position.x;
  formation.motion_root_z = root.position.z;
  constexpr float k_radius = 0.55F;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = cell.x() - 1.0F;
  previous.world_z = cell.z();
  previous.world_yaw = 90.0F;
  for (int tick = 0; tick < 360; ++tick) {
    Engine::Core::FormationSoldierPresentation next;
    next.alive = true;
    Combat::walk_formation_slot({.actor = root,
                                 .formation = formation,
                                 .in_the_way = {},
                                 .obstacles = props,
                                 .march_speed = 3.0F,
                                 .spacing = 1.0F,
                                 .body_radius = k_radius,
                                 .mounted = true,
                                 .delta_time = 1.0F / 60.0F},
                                &previous,
                                next);
    float const gap =
        segment_box_gap(props.front().local({previous.world_x, previous.world_z}),
                        props.front().local({next.world_x, next.world_z}),
                        props.front().half_x,
                        props.front().half_z);
    ASSERT_GE(gap, k_radius - 1.0e-3F) << "tick " << tick;
    previous = next;
  }
  EXPECT_NEAR(previous.world_x, root.position.x, 0.05F);
  EXPECT_NEAR(previous.world_z, root.position.z, 0.05F);
  EXPECT_FALSE(previous.reforming);
}

TEST_F(FormationCombatGeometry, ARejoiningSoldierCrossesBetweenMovingWagons) {
  using namespace Game::Systems;
  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_radius = 0.31F;
  Engine::Core::TransformComponent root;
  root.position.z = -5.0F;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_z = root.position.z;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_yaw = 90.0F;
  previous.world_z = 1.19F;
  // Three wagons at convoy spacing. Their gaps pass across his way home.
  std::vector<TurnedBox> wagons(3);
  for (int tick = 0; tick < 180; ++tick) {
    float x = 3.0F + 1.2F * k_dt * static_cast<float>(tick);
    for (auto& wagon : wagons) {
      wagon = {.center_x = x,
               .half_x = 0.82F,
               .half_z = 2.23F,
               .cosine = 0.0F,
               .sine = 1.0F};
      x -= 5.6F;
    }
    Engine::Core::FormationSoldierPresentation next;
    next.alive = true;
    Combat::walk_formation_slot({.actor = root,
                                 .formation = formation,
                                 .in_the_way = {},
                                 .obstacles = wagons,
                                 .moving_obstacles = wagons,
                                 .march_speed = 2.08F,
                                 .spacing = 1.0F,
                                 .body_radius = k_radius,
                                 .delta_time = k_dt},
                                &previous,
                                next);
    for (auto const& wagon : wagons) {
      ASSERT_GE(wagon.distance_to({next.world_x, next.world_z}), k_radius - 1.0e-3F)
          << "tick " << tick;
    }
    previous = next;
  }
  EXPECT_NEAR(previous.world_z, root.position.z, 0.1F);
}

TEST_F(FormationCombatGeometry, ARejoiningRiderCannotRunThroughANewWall) {
  std::vector<Game::Systems::TurnedBox> const wall{{.half_x = 0.05F, .half_z = 2.0F}};
  std::vector<Game::Systems::Combat::Passerby> others;
  Engine::Core::TransformComponent root;
  root.position.x = 4.0F;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_x = root.position.x;
  constexpr float k_radius = 0.55F;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = -0.61F;
  previous.world_yaw = 90.0F;
  previous.world_velocity_x = 4.0F;
  previous.rejoining = true;
  previous.held_seconds = 1.0F;
  previous.route_x = root.position.x;
  // Hold a stale leg for the whole run to exercise local avoidance even
  // without a navigation grid update.
  previous.route_hold = 12.0F;
  for (int tick = 0; tick < 240; ++tick) {
    Engine::Core::FormationSoldierPresentation next;
    next.alive = true;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .walls = wall,
                                                .march_speed = 3.0F,
                                                .spacing = 1.0F,
                                                .body_radius = k_radius,
                                                .mounted = true,
                                                .delta_time = 0.05F},
                                               &previous,
                                               next);
    float const gap =
        Game::Systems::segment_box_gap({previous.world_x, previous.world_z},
                                       {next.world_x, next.world_z},
                                       wall.front().half_x,
                                       wall.front().half_z);
    ASSERT_GE(gap, k_radius - 1.0e-3F) << "tick " << tick;
    previous = next;
  }
  EXPECT_GT(previous.world_x, 3.0F) << "a clear detour brings him back to his unit";
}

TEST_F(FormationCombatGeometry, AFormationCanCrossAnObliqueBridgeButNotItsRails) {
  using namespace Game::Systems;
  Game::Map::Bridge const bridge{
      .start = {-6.0F, 0.0F, -8.0F}, .end = {6.0F, 0.0F, 8.0F}, .width = 8.0F};
  std::vector<TurnedBox> rails;
  Combat::append_bridge_rails(bridge, 1.0F, rails);
  ASSERT_FALSE(rails.empty());
  constexpr float k_radius = 0.5F;
  PlanarPoint const axis{0.6F, 0.8F};
  PlanarPoint const across{0.8F, -0.6F};
  for (float const side : {-1.0F, 1.0F}) {
    auto const entry = axis * (-12.0F * side);
    for (float const file : {-2.8F, 0.0F, 2.8F}) {
      auto const offset = across * file;
      EXPECT_FLOAT_EQ(
          first_blockage(rails, offset + entry, offset - entry, k_radius).open, 1.0F);
    }
    for (float const along : {-10.5F, -9.0F, 0.0F, 9.0F, 10.5F}) {
      auto const at = axis * along;
      auto const hit = first_blockage(rails, at, at + across * (side * 6.0F), k_radius);
      auto const profile = Game::Map::bridge_profile_at(bridge, 1.0F, along + 10.0F);
      float const limit = profile.rail_centre - profile.rail_half_thickness - k_radius;
      EXPECT_LE(hit.open * 6.0F, limit + 1.0e-3F);
      EXPECT_GE(hit.open * 6.0F, limit - 0.25F);
    }
  }
}

TEST_F(FormationCombatGeometry, AWorkerEscapesACrowdedPostBetweenTwoFaces) {
  using namespace Game::Systems;
  std::vector<TurnedBox> const both{
      {.center_x = -0.5F, .half_x = 0.45F, .half_z = 0.65F},
      {.center_x = 0.5F, .half_x = 0.45F, .half_z = 0.65F}};
  std::vector<Combat::Passerby> others;
  Engine::Core::TransformComponent root;
  root.position.z = 3.0F;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_z = root.position.z;
  // A pair of new wings, or one wing and a parked cart. Resolving each
  // separately just alternates between the two occupied faces.
  for (bool const cart : {false, true}) {
    Combat::SlotWalk walk{.actor = root,
                          .formation = formation,
                          .in_the_way = others,
                          .walls = both,
                          .march_speed = 2.0F,
                          .spacing = 0.65F,
                          .body_radius = 0.3F,
                          .walking_to_work_posts = true,
                          .worker = true,
                          .delta_time = 0.05F};
    if (cart) {
      walk.walls = Boxes(both).first(1);
      walk.obstacles = Boxes(both).last(1);
    }
    Engine::Core::FormationSoldierPresentation previous;
    previous.alive = true;
    previous.world_motion_valid = true;
    for (int tick = 0; tick < 30; ++tick) {
      Engine::Core::FormationSoldierPresentation next;
      next.alive = true;
      next.local_z = -root.position.z;
      Combat::walk_formation_slot(walk, &previous, next);
      PlanarPoint const at{next.world_x, next.world_z};
      ASSERT_GE(1.0e-3F, deepest_overlap(both, at, walk.body_radius));
      EXPECT_LT(planar_length(at), 1.5F);
      previous = next;
    }
  }
}

TEST_F(FormationCombatGeometry, AChargingFileKeepsPaceAlongAWallItsSlotsLieBehind) {
  std::vector<Game::Systems::TurnedBox> const wall{
      {.center_x = 2.0F, .center_z = 0.0F, .half_x = 1.0F, .half_z = 20.0F}};
  constexpr float k_dt = 1.0F / 30.0F;
  constexpr float k_speed = 1.5F;
  std::vector<Game::Systems::Combat::Passerby> others;
  for (bool const closed : {false, true}) {
    Engine::Core::TransformComponent root;
    root.position = {0.0F, 0.0F, -6.0F};
    Engine::Core::FormationPresentationComponent formation;
    formation.motion_root_valid = true;
    std::vector<Engine::Core::FormationSoldierPresentation> soldiers;
    for (int file = -3; file <= 3; ++file) {
      Engine::Core::FormationSoldierPresentation soldier;
      soldier.alive = true;
      soldier.world_motion_valid = true;
      soldier.slot_index = static_cast<std::uint16_t>(file + 3);
      soldier.local_x = static_cast<float>(file) * 0.6F;
      soldier.world_x = std::min(soldier.local_x, 0.5F);
      soldier.world_z = root.position.z;
      soldiers.push_back(soldier);
    }
    float deepest = -100.0F;
    for (int tick = 0; tick < 240; ++tick) {
      formation.motion_root_x = root.position.x;
      formation.motion_root_z = root.position.z;
      root.position.z += k_speed * k_dt;
      formation.soldiers = soldiers;
      auto const& before = formation.soldiers;
      for (std::size_t i = 0; i < soldiers.size(); ++i) {
        auto next = before[i];
        next.relocation_blocked = false;
        next.local_x = (static_cast<float>(i) - 3.0F) * 0.6F;
        next.local_z = 0.0F;
        Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                    .formation = formation,
                                                    .in_the_way = others,
                                                    .walls = wall,
                                                    .squad_speed = k_speed,
                                                    .march_speed = k_speed,
                                                    .spacing = 0.6F,
                                                    .engaged = true,
                                                    .closed_with_target = closed,
                                                    .delta_time = k_dt},
                                                   &before[i],
                                                   next);
        deepest = std::max(deepest, next.world_x - 1.0F);
        soldiers[i] = next;
      }
    }
    EXPECT_LT(deepest, 0.0F) << "closed " << closed << ": nobody steps into the wall";
    for (auto const& soldier : soldiers) {
      if (closed && soldier.slot_index >= 5U) {
        EXPECT_GT(soldier.world_z, -5.0F)
            << "file " << soldier.slot_index
            << " stood still against the wall his contact slot lies in";
        continue;
      }
      EXPECT_GT(soldier.world_z, root.position.z - 1.0F)
          << "closed " << closed << ": file " << soldier.slot_index
          << " was left standing against the wall";
    }
  }
}

TEST_F(FormationCombatGeometry, RestingCompanyPublishesEnteringAndLeavingAnArmy) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  auto& world = session.world();
  Game::Systems::NavGrid::initialize(k_map, k_map);
  auto* company = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const publish = [&] {
    Game::Systems::Combat::publish_formation_presentation(world, 1.0F / 30.0F);
  };
  for (int tick = 0; tick < 300; ++tick) {
    publish();
  }
  auto const* pose =
      company->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(pose, nullptr);
  ASSERT_NE(pose->rest_key, 0U);
  EXPECT_FALSE(pose->in_army_formation);
  auto const revision = pose->revision;
  auto& formations = Game::Formation::ArmyFormationRegistry::for_world(world);
  auto const group = formations.create_group(
      "rome", Game::Formation::ArmyFormationIntent::Line, {company->get_id()});
  publish();
  EXPECT_TRUE(pose->in_army_formation);
  EXPECT_GT(pose->revision, revision);
  auto const grouped_revision = pose->revision;
  formations.remove_group(group);
  publish();
  EXPECT_FALSE(pose->in_army_formation);
  EXPECT_GT(pose->revision, grouped_revision);
}

TEST_F(FormationCombatGeometry, FirstPublicationChecksADistantTraversalSlot) {
  Engine::Core::World world;
  auto* company = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*company);
  ASSERT_FALSE(layout.live_slots.empty());
  auto const index = layout.live_slots.front().index;
  auto* traversal =
      company->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  traversal->slot_states.push_back(
      {.slot_index = index, .current_local_x = 16.0F, .alive = true});
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  Game::Systems::BuildingFootprint const wall(16.0F, 0.0F, 1.0F, 3.0F, 1, 987657);
  buildings.register_footprint(wall);
  Game::Systems::Combat::publish_formation_presentation(world, 0.05F);
  buildings.unregister_building(wall.entity_id);
  auto const* pose =
      company->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(pose, nullptr);
  ASSERT_LT(index, pose->soldiers.size());
  auto const& man = pose->soldiers[index];
  ASSERT_TRUE(man.world_motion_valid);
  EXPECT_LE(man.world_x, 15.5F - layout.body_radius);
}

TEST_F(FormationCombatGeometry, ANewBuildingMovesBuildersOutOfItsFootprint) {
  Engine::Core::World world;
  auto* crew = add_spearmen(world, 1, 0.0F, 0.0F);
  crew->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Builder;
  Game::Systems::Combat::publish_formation_presentation(world, 0.05F);
  auto const* pose =
      crew->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(pose, nullptr);
  ASSERT_FALSE(pose->soldiers.empty());
  auto const& man = pose->soldiers.front();
  ASSERT_TRUE(man.world_motion_valid);
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  Game::Systems::BuildingFootprint const post(
      man.world_x, man.world_z, 0.2F, 0.2F, 1, 987656);
  buildings.register_footprint(post);
  Game::Systems::Combat::publish_formation_presentation(world, 0.05F);
  buildings.unregister_building(post.entity_id);
  EXPECT_TRUE(pose->soldiers.front().near_building);
  for (auto const& worker : pose->soldiers) {
    if (worker.alive) {
      EXPECT_GE(Game::Systems::body_box_of(post).distance_to(
                    {worker.world_x, worker.world_z}),
                0.27F);
    }
  }
}

TEST_F(FormationCombatGeometry, SoldiersOnAFarmKeepTheirFootingWithoutFalling) {
  Engine::Core::World world;
  auto* company = add_spearmen(world, 1, 0.0F, 0.0F);
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  constexpr Engine::Core::EntityID farm = 987655;
  buildings.register_building(farm, "farm", 0.0F, 0.0F, 1);
  auto const publish = [&] {
    Game::Systems::Combat::publish_formation_presentation(world, 1.0F / 30.0F);
  };
  for (int tick = 0; tick < 3; ++tick) {
    publish();
    auto const* pose =
        company->get_component<Engine::Core::FormationPresentationComponent>();
    if (pose == nullptr) {
      buildings.unregister_building(farm);
      FAIL() << "the formation was not published";
    }
    int supported = 0;
    for (auto const& man : pose->soldiers) {
      if (man.alive && man.world_motion_valid && man.on_building_floor) {
        ++supported;
        EXPECT_GT(man.elevation, 0.0F);
        EXPECT_FLOAT_EQ(man.height_above_ground(), 0.0F);
        EXPECT_TRUE(man.near_building);
      }
    }
    EXPECT_GT(supported, 0) << "tick " << tick;
  }
  buildings.unregister_building(farm);
  publish();
  auto const* pose =
      company->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(pose, nullptr);
  for (auto const& man : pose->soldiers) {
    EXPECT_FALSE(man.on_building_floor);
    EXPECT_FALSE(man.near_building);
    EXPECT_FLOAT_EQ(man.elevation, 0.0F);
  }
}

TEST_F(FormationCombatGeometry, ACompanyRestsBesideAWagonAndMakesRoomWhenItComes) {
  constexpr float k_dt = 1.0F / 30.0F;
  Engine::Core::World world;
  auto* company = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* wagon = world.create_entity();
  auto* cart = wagon->add_component<Engine::Core::TransformComponent>();
  cart->position = {5.0F, 0.0F, 0.0F};
  auto* unit = wagon->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 1.0F);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::SupplyWagon;

  auto const settle = [&] {
    for (int tick = 0; tick < 300; ++tick) {
      Game::Systems::Combat::publish_formation_presentation(world, k_dt);
    }
    return company->get_component<Engine::Core::FormationPresentationComponent>();
  };
  auto const* ranks = settle();
  ASSERT_NE(ranks, nullptr);
  ASSERT_FALSE(ranks->soldiers.empty());
  EXPECT_NE(ranks->rest_key, 0U) << "a wagon that stands keeps nobody on his feet";
  auto const seen = ranks->revision;
  Game::Systems::Combat::publish_formation_presentation(world, k_dt);
  EXPECT_EQ(ranks->revision, seen);

  cart->position.x = 1.0F;
  ranks = settle();
  auto const grounds = Game::Systems::standing_grounds(world);
  ASSERT_EQ(grounds.size(), 1U);
  for (auto const& soldier : ranks->soldiers) {
    EXPECT_FALSE(grounds.front().holds({.x = soldier.world_x, .z = soldier.world_z}))
        << "man " << soldier.slot_index << " stands in the wagon";
  }
  EXPECT_NE(ranks->rest_key, 0U) << "and they rest again where they have room";
}

TEST_F(FormationCombatGeometry, RepairAndDismantlePostsSurroundTheTargetBuilding) {
  Engine::Core::World world;
  auto* entity = add_spearmen(world, 1, 0.0F, 0.0F);
  entity->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Builder;
  auto* builder = entity->add_component<Engine::Core::BuilderProductionComponent>();
  builder->in_progress = true;
  builder->at_construction_site = true;
  builder->has_construction_site = true;
  builder->product_type = "home";
  builder->construction_site_x = 5.0F;
  builder->construction_site_z = 2.0F;
  builder->construction_site_rotation_y = 40.0F;
  auto const expected = Game::Systems::FormationCombat::resolve_layout(*entity);

  auto* home = world.create_entity();
  auto* target = home->add_component<Engine::Core::TransformComponent>();
  target->position = {5.0F, 0.0F, 2.0F};
  target->rotation.y = 40.0F;
  home->add_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Home;
  builder->structure_task_entity_id = home->get_id();
  builder->construction_site_x = 0.0F;
  builder->construction_site_z = 0.0F;
  builder->construction_site_rotation_y = 0.0F;
  for (auto const job : {Game::Systems::k_builder_product_repair,
                         Game::Systems::k_builder_product_dismantle}) {
    builder->product_type = job;
    auto const actual = Game::Systems::FormationCombat::resolve_layout(*entity);
    ASSERT_EQ(expected.live_slots.size(), actual.live_slots.size());
    for (std::size_t i = 0; i < actual.live_slots.size(); ++i) {
      EXPECT_NEAR(expected.live_slots[i].world_x, actual.live_slots[i].world_x, 0.001F);
      EXPECT_NEAR(expected.live_slots[i].world_z, actual.live_slots[i].world_z, 0.001F);
    }
  }
}

TEST_F(FormationCombatGeometry, ABuilderWalksAroundABuildingToReachHisPost) {
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  constexpr Engine::Core::EntityID obstacle = 987654;
  buildings.register_footprint({0.0F, 0.0F, 4.0F, 4.0F, 1, obstacle});
  Game::Systems::NavGrid::get_pathfinder()->update_navigation_grid();
  Engine::Core::TransformComponent root;
  root.position.x = -6.0F;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_x = root.position.x;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = -6.0F;
  previous.world_yaw = 90.0F;
  std::vector<Game::Systems::Combat::Passerby> others;
  auto const walls = buildings.solid_bodies().boxes();
  float max_step = 0.0F;
  bool crossed_building = false;
  for (int i = 0; i < 1200; ++i) {
    Engine::Core::FormationSoldierPresentation next;
    next.alive = true;
    next.local_x = 12.0F;
    formation.soldiers = {previous};
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .walls = walls,
                                                .squad_speed = 2.0F,
                                                .march_speed = 2.0F,
                                                .spacing = 0.6F,
                                                .walking_to_work_posts = true,
                                                .worker = true,
                                                .delta_time = 0.05F},
                                               &previous,
                                               next);
    max_step = std::max(
        max_step,
        std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z));
    crossed_building = crossed_building ||
                       (std::abs(next.world_x) < 2.0F && std::abs(next.world_z) < 2.0F);
    previous = next;
  }
  buildings.unregister_building(obstacle);
  EXPECT_LE(max_step, 0.1001F);
  EXPECT_FALSE(crossed_building);
  EXPECT_NEAR(previous.world_x, 6.0F, 0.2F);
  EXPECT_NEAR(previous.world_z, 0.0F, 0.2F);
}

} // namespace Tests::FormationGeometry
