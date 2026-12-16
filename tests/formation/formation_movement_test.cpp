#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "core/component_combat.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "formation/army_formation_march.h"
#include "formation/army_formation_registry.h"
#include "formation/army_formation_service.h"
#include "systems/nation_registry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/troop_profile_service.h"

namespace {

using Game::Formation::ArmyFormationIntent;
using Game::Formation::ArmyFormationRegistry;
using Game::Formation::ArmyFormationRequest;
using Game::Formation::ArmyFormationRuntime;
using Game::Formation::ArmyFormationService;
using Game::Systems::NationID;

auto add_unit(Engine::Core::World& world, float x, float z) -> Engine::Core::EntityID {
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  transform->position = {x, 0.0F, z};
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = NationID::RomanRepublic;
  unit->health = 100;
  unit->max_health = 100;
  unit->speed = 2.0F;
  return entity->get_id();
}

auto commit(Engine::Core::World& world,
            const std::vector<Engine::Core::EntityID>& units,
            const QVector3D& anchor,
            float facing = 0.0F) {
  ArmyFormationRequest request;
  request.members = units;
  request.anchor = anchor;
  request.intent = ArmyFormationIntent::Line;
  request.spacing = 1.5F;
  request.facing = facing;
  return ArmyFormationService::commit(world, request);
}

class FormationMovementTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NavGrid::initialize(256, 256);
    auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
    if (pathfinder != nullptr) {
      pathfinder->update_navigation_grid();
    }
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    nations.register_nation({.id = NationID::RomanRepublic,
                             .display_name = "Roman Republic",
                             .doctrine = "rome"});
    Game::Systems::TroopProfileService::instance().clear();
    ArmyFormationRegistry::instance().clear();
  }

  void TearDown() override {
    ArmyFormationRegistry::instance().clear();
    Game::Systems::TroopProfileService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  static auto
  make_squad(Engine::Core::World& world) -> std::vector<Engine::Core::EntityID> {
    std::vector<Engine::Core::EntityID> units;
    for (int i = 0; i < 6; ++i) {
      units.push_back(add_unit(world, static_cast<float>(i) - 3.0F, 0.0F));
    }
    return units;
  }

  // Walks every troop towards its place as the dispatch would, without the
  // rest of the movement stack.
  static void march_for(Engine::Core::World& world, int ticks) {
    constexpr float k_tick = 0.1F;
    ArmyFormationRuntime runtime;
    auto& registry = ArmyFormationRegistry::for_world(world);
    for (int tick = 0; tick < ticks; ++tick) {
      runtime.update(&world, k_tick);
      for (auto const group : registry.group_ids()) {
        for (const auto& step :
             Game::Formation::March::steps(world, *registry.find(group))) {
          auto* transform = world.try_get<Engine::Core::TransformComponent>(step.troop);
          QVector3D const way(step.target.x() - transform->position.x,
                              0.0F,
                              step.target.z() - transform->position.z);
          float const stride = std::min(step.pace * k_tick, way.length());
          transform->position.x += way.normalized().x() * stride;
          transform->position.z += way.normalized().z() * stride;
          transform->rotation.y = step.facing;
        }
      }
    }
  }

  static auto worst_lag(Engine::Core::World& world,
                        const Game::Formation::ArmyFormation& formation) -> float {
    float worst = 0.0F;
    for (const auto& slot : formation.slot_list) {
      const auto* transform =
          world.try_get<Engine::Core::TransformComponent>(slot.occupant);
      worst = std::max(worst,
                       std::hypot(slot.world_position.x() - transform->position.x,
                                  slot.world_position.z() - transform->position.z));
    }
    return worst;
  }
};

} // namespace

TEST_F(FormationMovementTest, AnArmyFormsUpWhereItStandsAndMarchesToItsGround) {
  Engine::Core::World world;
  auto const units = make_squad(world);
  QVector3D const target(0.0F, 0.0F, 60.0F);

  auto const result = commit(world, units, target);
  ASSERT_TRUE(result.valid) << result.rejection_reason;

  const auto* formation = ArmyFormationRegistry::instance().find(result.group_id);
  ASSERT_NE(formation, nullptr);
  EXPECT_TRUE(formation->is_marching());
  EXPECT_NEAR(formation->goal().z(), target.z(), 2.0F);
  EXPECT_NEAR(formation->anchor.z(), 0.0F, 2.0F)
      << "the shape starts under its troops, not at the far end";
}

TEST_F(FormationMovementTest, TheShapeArrivesWithItsTroopsInTheirPlaces) {
  Engine::Core::World world;
  auto const units = make_squad(world);
  QVector3D const target(0.0F, 0.0F, 24.0F);
  auto const result = commit(world, units, target);
  ASSERT_TRUE(result.valid);

  march_for(world, 400);

  const auto* formation = ArmyFormationRegistry::instance().find(result.group_id);
  ASSERT_NE(formation, nullptr);
  EXPECT_FALSE(formation->is_marching());
  EXPECT_NEAR(formation->anchor.z(), target.z(), 0.1F);
  EXPECT_LT(worst_lag(world, *formation), 0.2F);
  EXPECT_TRUE(formation->is_formed())
      << Game::Formation::phase_to_string(formation->phase);
}

TEST_F(FormationMovementTest, TheShapeNeverOutrunsItsSlowestTroop) {
  Engine::Core::World world;
  auto const units = make_squad(world);
  world.try_get<Engine::Core::UnitComponent>(units.front())->speed = 6.0F;
  auto const result = commit(world, units, QVector3D(0.0F, 0.0F, 60.0F));
  ASSERT_TRUE(result.valid);

  auto& registry = ArmyFormationRegistry::instance();
  for (int second = 0; second < 15; ++second) {
    float const before = registry.find(result.group_id)->anchor.z();
    march_for(world, 10);
    float const after = registry.find(result.group_id)->anchor.z();
    EXPECT_GT(after, before) << "the army stood still at second " << second;
    EXPECT_LE(after - before, 2.0F + 1.0e-3F);
  }
}

TEST_F(FormationMovementTest, TroopsStayByTheirPlacesOnceTheArmyHasClosedUp) {
  Engine::Core::World world;
  auto const units = make_squad(world);
  auto const result = commit(world, units, QVector3D(0.0F, 0.0F, 60.0F));
  ASSERT_TRUE(result.valid);

  auto& registry = ArmyFormationRegistry::instance();
  march_for(world, 100);
  float worst = 0.0F;
  while (registry.find(result.group_id)->is_marching()) {
    march_for(world, 1);
    worst = std::max(worst, worst_lag(world, *registry.find(result.group_id)));
  }
  EXPECT_LT(worst, 1.5F) << "the line strung out on the march";
}

TEST_F(FormationMovementTest, ASecondOrderTakesTheArmyOverFromWhereItIs) {
  Engine::Core::World world;
  auto const units = make_squad(world);
  auto const first = commit(world, units, QVector3D(0.0F, 0.0F, 60.0F));
  ASSERT_TRUE(first.valid);
  march_for(world, 120);
  auto& registry = ArmyFormationRegistry::instance();
  QVector3D const on_the_way = registry.find(first.group_id)->anchor;

  auto const second = commit(world, units, QVector3D(0.0F, 0.0F, 80.0F));
  ASSERT_TRUE(second.valid);
  EXPECT_LT((registry.find(second.group_id)->anchor - on_the_way).length(), 1.5F)
      << "the shape jumped when the army got a new order";
}

TEST_F(FormationMovementTest, AQueuedOrderIsMarchedAfterTheCurrentOne) {
  Engine::Core::World world;
  auto const units = make_squad(world);
  ArmyFormationRequest request;
  request.members = units;
  request.spacing = 1.5F;
  request.intent = ArmyFormationIntent::Line;
  request.anchor = QVector3D(0.0F, 0.0F, 20.0F);
  ASSERT_TRUE(ArmyFormationService::commit(world, request).valid);
  request.anchor = QVector3D(20.0F, 0.0F, 20.0F);
  auto const queued = ArmyFormationService::commit(world, request, true);
  ASSERT_TRUE(queued.valid);

  const auto* formation = ArmyFormationRegistry::instance().find(queued.group_id);
  ASSERT_NE(formation, nullptr);
  ASSERT_GE(formation->route.size(), 2U);
  EXPECT_NEAR(formation->route.front().z(), 20.0F, 2.0F);
  EXPECT_NEAR(formation->route.front().x(), 0.0F, 2.0F);
  EXPECT_NEAR(formation->goal().x(), 20.0F, 2.0F);
}

TEST_F(FormationMovementTest, TheAnchorGoesRoundAWallInsteadOfThroughIt) {
  Engine::Core::World world;
  auto const units = make_squad(world);
  QVector3D const target(0.0F, 0.0F, 24.0F);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  auto const wall = Game::Systems::NavGrid::world_to_grid(0.0F, 12.0F);
  for (int dx = -20; dx <= 12; ++dx) {
    pathfinder->set_obstacle(wall.x + dx, wall.y, true);
    pathfinder->set_obstacle(wall.x + dx, wall.y + 1, true);
  }

  auto const result = commit(world, units, target);
  ASSERT_TRUE(result.valid);
  const auto* formation = ArmyFormationRegistry::instance().find(result.group_id);
  ASSERT_NE(formation, nullptr);
  ASSERT_GT(formation->route.size(), 1U);
  QVector3D from = formation->anchor;
  for (const auto& waypoint : formation->route) {
    EXPECT_TRUE(pathfinder->is_world_segment_walkable(
        from, waypoint, Game::Systems::Pathfinding::Passability::Light, 0.0F))
        << "the shape is led through the wall";
    from = waypoint;
  }
  EXPECT_NEAR(formation->goal().z(), target.z(), 2.0F);
}

TEST_F(FormationMovementTest, TroopsWithOtherDutiesAreLeftAlone) {
  Engine::Core::World world;
  auto const units = make_squad(world);
  auto const result = commit(world, units, QVector3D(0.0F, 0.0F, 20.0F));
  ASSERT_TRUE(result.valid);
  world.emplace<Engine::Core::HoldModeComponent>(units[0])->active = true;
  world.emplace<Engine::Core::AttackTargetComponent>(units[1])->target_id = 9999U;

  const auto* formation = ArmyFormationRegistry::instance().find(result.group_id);
  ASSERT_NE(formation, nullptr);
  auto const steps = Game::Formation::March::steps(world, *formation);
  EXPECT_EQ(steps.size(), units.size() - 2U);
  for (const auto& step : steps) {
    EXPECT_NE(step.troop, units[0]) << "a troop told to hold was marched off";
    EXPECT_NE(step.troop, units[1]) << "a troop was called off its enemy";
  }
}

TEST_F(FormationMovementTest, TerrainFittingKeepsSlotsOnWalkableGround) {
  Game::Systems::NavGrid::initialize(64, 64);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Engine::Core::World world;
  auto const units = make_squad(world);

  QVector3D const target(24.0F, 0.0F, 24.0F);
  auto const centre = Game::Systems::NavGrid::world_to_grid(target.x(), target.z());
  for (int dx = -1; dx <= 1; ++dx) {
    pathfinder->set_obstacle(centre.x + dx, centre.y, true);
  }

  auto const result = commit(world, units, target);
  ASSERT_TRUE(result.valid) << result.rejection_reason;

  int placed = 0;
  for (std::size_t i = 0; i < result.positions.size(); ++i) {
    if (result.slot_status[i] == Game::Formation::SlotStatus::Blocked) {
      continue;
    }
    ++placed;
    EXPECT_TRUE(Game::Systems::NavGrid::is_world_position_walkable(result.positions[i]))
        << "unit index " << i;
  }
  EXPECT_GT(placed, 0);
}

TEST_F(FormationMovementTest, NarrowGroundCompressesRatherThanStackingUnits) {
  Game::Systems::NavGrid::initialize(64, 64);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Engine::Core::World world;
  auto const units = make_squad(world);

  QVector3D const target(32.0F, 0.0F, 32.0F);
  auto const centre = Game::Systems::NavGrid::world_to_grid(target.x(), target.z());
  for (int dz = -6; dz <= 6; ++dz) {
    pathfinder->set_obstacle(centre.x - 3, centre.y + dz, true);
    pathfinder->set_obstacle(centre.x + 3, centre.y + dz, true);
  }

  auto const result = commit(world, units, target);

  std::vector<QVector3D> placed;
  for (std::size_t i = 0; i < result.positions.size(); ++i) {
    if (result.slot_status[i] == Game::Formation::SlotStatus::Blocked) {
      continue;
    }
    for (const auto& other : placed) {
      float const dx = other.x() - result.positions[i].x();
      float const dz = other.z() - result.positions[i].z();
      EXPECT_GT(std::sqrt(dx * dx + dz * dz), 0.4F)
          << "units " << i << " share a position";
    }
    placed.push_back(result.positions[i]);
  }
}
