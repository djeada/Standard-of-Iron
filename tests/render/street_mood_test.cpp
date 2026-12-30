#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/systems/owner_registry.h"
#include "render/entity/street_mood.h"

namespace {

using namespace Engine::Core;
using Render::GL::StreetMood;

class StreetMoodTest : public ::testing::Test {
protected:
  void SetUp() override {
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Rome");
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Carthage");
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);
  }

  auto soldier(int owner, float x) -> Entity* {
    auto* man = world.create_entity();
    auto* unit = man->add_component<UnitComponent>(100, 100, 1.0F, 10.0F);
    unit->owner_id = owner;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    man->add_component<TransformComponent>(x, 0.0F, 0.0F);
    return man;
  }

  auto led_general() -> Entity* {
    auto* man = soldier(1, 0.0F);
    man->add_component<CommanderComponent>()->fpv_controlled = true;
    return man;
  }

  World world;
  Game::Systems::OwnerRegistry owners;
  StreetMood mood;
};

TEST_F(StreetMoodTest, ACrowdPartsSmoothlyRoundTheGeneral) {
  led_general();
  mood.begin_frame(&world, &owners);
  float before = 0.0F;
  for (float x = 3.0F; x > 0.05F; x -= 0.05F) {
    QVector3D const step = mood.step_aside({x, 0.0F, 0.0F});
    EXPECT_GE(step.x(), before - 1.0e-4F);
    EXPECT_LE(step.x() - before, 0.06F) << "a hop at " << x;
    before = step.x();
  }
  EXPECT_GT(before, 0.8F);
  EXPECT_EQ(mood.step_aside({0.5F, 6.0F, 0.0F}).length(), 0.0F)
      << "he is on the roof, nobody in the street need move";
}

TEST_F(StreetMoodTest, PeopleDuckASwungBladeAndStraightenAfterIt) {
  auto* action = led_general()->add_component<RpgCommanderActionComponent>();
  action->action_running = true;
  action->action_duration = 1.0F;
  float before = 0.0F;
  float deepest = 0.0F;
  for (int frame = 0; frame <= 60; ++frame) {
    action->action_elapsed_time = static_cast<float>(frame) / 60.0F;
    mood.begin_frame(&world, &owners);
    float const now = mood.flinch({1.5F, 0.0F, 0.0F});
    EXPECT_LE(std::abs(now - before), 0.2F) << "a jerk at frame " << frame;
    deepest = std::max(deepest, now);
    before = now;
  }
  EXPECT_GT(deepest, 0.9F);
  EXPECT_LT(before, 0.05F);
  EXPECT_EQ(mood.flinch({8.0F, 0.0F, 0.0F}), 0.0F);
}

TEST_F(StreetMoodTest, CrowdCheersContactOnTheSandAndSettlesDuringRecovery) {
  auto* action = led_general()->add_component<RpgCommanderActionComponent>();
  action->action_running = true;
  action->action_duration = 0.8F;
  action->action_elapsed_time = 0.5F;
  mood.begin_frame(&world, &owners);
  EXPECT_FLOAT_EQ(mood.arena_cheer({}), 0.0F) << "a miss";
  action->contact_normalized_time = 0.375F;
  action->action_elapsed_time = 0.3F;
  mood.begin_frame(&world, &owners);
  EXPECT_NEAR(mood.arena_cheer({}), 0.0F, 1.0e-5F);
  action->action_elapsed_time = 0.5F;
  mood.begin_frame(&world, &owners);
  EXPECT_FLOAT_EQ(mood.arena_cheer({}), 1.0F);
  EXPECT_FLOAT_EQ(mood.arena_cheer({19.0F, 0.0F, 0.0F}), 0.5F);
  EXPECT_FLOAT_EQ(mood.arena_cheer({40.0F, 0.0F, 0.0F}), 0.0F);
  action->action_elapsed_time = 0.75F;
  mood.begin_frame(&world, &owners);
  EXPECT_LT(mood.arena_cheer({}), 0.2F);
  action->action_running = false;
  mood.begin_frame(&world, &owners);
  EXPECT_FLOAT_EQ(mood.arena_cheer({}), 0.0F);
}

TEST_F(StreetMoodTest, OnlyAnEnemyAtTheDoorEmptiesTheStreet) {
  led_general();
  auto* raider = soldier(2, 60.0F);
  mood.begin_frame(&world, &owners);
  EXPECT_EQ(mood.out_of_doors({}, 1), 1.0F) << "their own army is no danger";
  raider->get_component<TransformComponent>()->position.x = 12.0F;
  mood.begin_frame(&world, &owners);
  EXPECT_EQ(mood.out_of_doors({}, 1), 0.0F);
  owners.set_owner_team(2, 1);
  EXPECT_EQ(mood.out_of_doors({}, 1), 0.0F) << "relations stay fixed for the frame";
  mood.begin_frame(&world, &owners);
  EXPECT_EQ(mood.out_of_doors({}, 1), 1.0F) << "the raiders are now allies";
  owners.set_owner_team(2, 2);
  raider->get_component<UnitComponent>()->health = 0;
  mood.begin_frame(&world, &owners);
  EXPECT_EQ(mood.out_of_doors({}, 1), 1.0F);
}

} // namespace
