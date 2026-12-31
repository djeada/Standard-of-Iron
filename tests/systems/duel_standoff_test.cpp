#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

#include "game/core/component.h"
#include "game/core/duellist.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/duel_spacing.h"
#include "game/systems/movement/body_contact_system.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/walkability.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::CommanderComponent;
using Engine::Core::Entity;
using Engine::Core::TransformComponent;
using Game::Systems::BuildingCollisionRegistry;

constexpr float k_tick = 1.0F / 60.0F;
// How large commanders are drawn.
constexpr float k_scale = 0.62F;

// The player and a rival, who come at each other along x.
class DuelStandoffTest : public ::testing::Test {
protected:
  Engine::Core::World world;
  Game::Systems::BodyContactSystem contact;

  void SetUp() override {
    BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NavGrid::initialize(64, 64);
  }

  void TearDown() override {
    BuildingCollisionRegistry::instance().clear();
    Game::Systems::NavGrid::initialize(64, 64);
  }

  auto commander(float x, int owner) -> Entity& {
    auto* man = world.create_entity();
    auto* transform = man->add_component<TransformComponent>(x, 0.0F, 0.0F);
    transform->scale = {k_scale, k_scale, k_scale};
    auto* unit = man->add_component<Engine::Core::UnitComponent>(3000, 3000, 3.0F);
    unit->owner_id = owner;
    unit->spawn_type = Game::Units::SpawnType::RomanVeteranConsul;
    man->add_component<CommanderComponent>()->fpv_controlled = owner == 1;
    man->add_component<Engine::Core::MovementComponent>();
    man->add_component<Engine::Core::MovementFactsComponent>();
    return *man;
  }

  // Both keep walking at each other, as a player does who holds the key down.
  void they_press_on(Entity& left, Entity& right, float speed, int ticks = 180) {
    auto& a = left.get_component<TransformComponent>()->position;
    auto& b = right.get_component<TransformComponent>()->position;
    for (int tick = 0; tick < ticks; ++tick) {
      float const gap = std::max(1.0e-4F, std::hypot(b.x - a.x, b.z - a.z));
      float const step = speed * k_tick;
      QVector3D const way((b.x - a.x) / gap, 0.0F, (b.z - a.z) / gap);
      walk(left, way * step);
      walk(right, way * -step);
      contact.update(&world, k_tick);
      closest = std::min(closest, std::hypot(b.x - a.x, b.z - a.z));
    }
  }

  static void walk(Entity& man, const QVector3D& step) {
    auto& at = man.get_component<TransformComponent>()->position;
    auto* facts = man.get_component<Engine::Core::MovementFactsComponent>();
    facts->desired.valid = true;
    facts->desired.velocity_x = step.x() / k_tick;
    facts->desired.velocity_z = step.z() / k_tick;
    QVector3D const to(at.x + step.x(), 0.0F, at.z + step.z());
    auto const profile = Game::Systems::body_profile_for(man);
    if (Game::Systems::Walkability::can_stand(to, profile)) {
      at.x = to.x();
      at.z = to.z();
    }
  }

  static auto x_of(const Entity& man) -> float {
    return man.get_component<TransformComponent>()->position.x;
  }

  float closest{100.0F};
};

TEST_F(DuelStandoffTest, NobodyWalksThroughTheManHeFights) {
  auto& player = commander(-2.0F, 1);
  auto& rival = commander(2.0F, 2);
  float const apart =
      Game::Systems::DuelSpacing::standoff_between(player, rival).minimum;
  for (float const speed : {1.5F, 3.0F, 5.0F}) {
    they_press_on(player, rival, speed);
    EXPECT_LT(x_of(player), x_of(rival)) << "they changed sides at " << speed << " m/s";
    EXPECT_GT(closest, apart * 0.80F) << "one stood in the other at " << speed;
  }
}

TEST_F(DuelStandoffTest, WithAWallAtHisBackHeLeavesTheStepToTheOther) {
  auto& buildings = BuildingCollisionRegistry::instance();
  buildings.register_building(77U, "barracks", 6.0F, 0.0F, 3, 0.0F);
  for (bool const player_at_the_wall : {false, true}) {
    SCOPED_TRACE(player_at_the_wall);
    float x = 0.0F;
    auto& at_the_wall = commander(x, player_at_the_wall ? 1 : 2);
    auto const profile = Game::Systems::body_profile_for(at_the_wall);
    while (x < 6.0F &&
           Game::Systems::Walkability::can_stand({x + 0.05F, 0.0F, 0.0F}, profile)) {
      x += 0.05F;
    }
    ASSERT_LT(x, 5.5F) << "there is no wall to stand at";
    at_the_wall.get_component<TransformComponent>()->position.x = x;
    auto& other = commander(x - 2.0F, player_at_the_wall ? 2 : 1);
    closest = 100.0F;
    they_press_on(other, at_the_wall, 3.0F);
    EXPECT_GT(
        closest,
        0.80F *
            Game::Systems::DuelSpacing::standoff_between(other, at_the_wall).minimum);
    EXPECT_LT(x_of(other), x_of(at_the_wall));
    world.destroy_entity(at_the_wall.get_id());
    world.destroy_entity(other.get_id());
  }
}

TEST_F(DuelStandoffTest, AChampionWhoComesInDrivesOutWhoeverStandsInHisGate) {
  using Engine::Core::DuelStance;
  auto& player = commander(-0.8F, 1);
  auto& champion = commander(0.8F, 2);
  auto* duellist = champion.add_component<Engine::Core::DuellistComponent>();
  duellist->mark_x = -12.0F;
  auto const both_walk = [&](float seconds) {
    for (float t = 0.0F; t < seconds; t += k_tick) {
      walk(player, {5.0F * k_tick, 0.0F, 0.0F});
      walk(champion, {-2.8F * k_tick, 0.0F, 0.0F});
      contact.update(&world, k_tick);
    }
  };
  both_walk(1.0F);
  EXPECT_NEAR(x_of(champion), 0.8F - 2.8F, 0.1F) << "he was held up in his own gate";
  EXPECT_LT(x_of(player), x_of(champion) - 0.5F);

  // Not beside him either, and not in a leap.
  auto& at = player.get_component<TransformComponent>()->position;
  at.x = x_of(champion) - 0.2F;
  at.z = 1.2F;
  player.get_component<CommanderComponent>()->dodge_active = true;
  both_walk(0.5F);
  EXPECT_LT(x_of(player), x_of(champion) - 0.5F) << "he slipped by him";
  player.get_component<CommanderComponent>()->dodge_active = false;
  at.z = 0.0F;

  duellist->stance = DuelStance::Measure;
  float const on_the_sand = x_of(champion);
  both_walk(1.0F);
  EXPECT_GT(x_of(champion), on_the_sand) << "there they give ground alike";
}

TEST_F(DuelStandoffTest, ALeapStillTakesHimPast) {
  auto& player = commander(-0.2F, 1);
  auto& rival = commander(0.2F, 2);
  player.get_component<CommanderComponent>()->dodge_active = true;
  contact.update(&world, k_tick);
  EXPECT_FLOAT_EQ(x_of(player), -0.2F);
  EXPECT_FLOAT_EQ(x_of(rival), 0.2F);

  // Come down in each other they part at once, but not in one tick.
  player.get_component<CommanderComponent>()->dodge_active = false;
  float const before = x_of(rival) - x_of(player);
  contact.update(&world, k_tick);
  EXPECT_GT(x_of(rival) - x_of(player), before);
  EXPECT_LT(x_of(rival) - x_of(player), before + 0.36F);
  for (int tick = 0; tick < 12; ++tick) {
    contact.update(&world, k_tick);
  }
  EXPECT_GT(x_of(rival) - x_of(player), 0.80F);
}

} // namespace
