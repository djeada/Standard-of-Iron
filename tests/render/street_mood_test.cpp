#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/rampager.h"
#include "game/core/world.h"
#include "game/systems/owner_registry.h"
#include "render/entity/colosseum_petals.h"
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

TEST_F(StreetMoodTest, TheNearbyTierLeadsTheCheerAndTheFarSideAnswers) {
  led_general();
  auto* rival = soldier(2, 15.0F);
  rival->add_component<CommanderComponent>();
  // They get up for every blow and catch on at once, but the chants leave them cold.
  constexpr float k_unmoved_by_chants = 0.75F;
  const Render::GL::StreetMood::Spectator near_seat{{20.0F, 4.0F, 0.0F},
                                                    k_unmoved_by_chants};
  const Render::GL::StreetMood::Spectator far_seat{{-20.0F, 4.0F, 0.0F},
                                                   k_unmoved_by_chants};
  mood.begin_frame(&world, &owners, {&world, 1, 1.0F});
  ASSERT_TRUE(mood.arena_focus().has_value());
  EXPECT_FLOAT_EQ(mood.arena_focus()->x(), 7.5F);
  EXPECT_FLOAT_EQ(mood.on_his_feet(near_seat, 1.0F), 0.0F);
  EXPECT_GT(mood.on_his_feet(near_seat, 1.45F), 0.5F);
  EXPECT_FLOAT_EQ(mood.on_his_feet(far_seat, 1.45F), 0.0F);
  EXPECT_GT(mood.on_his_feet(far_seat, 2.3F), 0.9F);
  mood.begin_frame(&world, &owners, {&world, 1, 5.0F});
  EXPECT_FLOAT_EQ(mood.on_his_feet(near_seat, 5.0F), 0.0F);
  rival->get_component<UnitComponent>()->health = 65;
  mood.begin_frame(&world, &owners, {&world, 1, 6.0F});
  EXPECT_GT(mood.on_his_feet(near_seat, 6.9F), 0.8F);
  EXPECT_LT(mood.celebration_age(6.5F), 0.0F);
  rival->get_component<UnitComponent>()->health = 0;
  mood.begin_frame(&world, &owners, {&world, 1, 7.0F});
  mood.begin_frame(&world, &owners, {&world, 1, 9.0F});
  EXPECT_GT(mood.on_his_feet(far_seat, 9.0F), 0.9F);
  EXPECT_FLOAT_EQ(mood.celebration_age(9.0F), 2.0F);
  mood.begin_frame(&world, &owners);
  EXPECT_FALSE(mood.arena_focus());
  EXPECT_FLOAT_EQ(mood.on_his_feet(near_seat, 9.0F), 0.0F);
  EXPECT_LT(mood.celebration_age(9.0F), 0.0F);
}

TEST_F(StreetMoodTest, AScratchRousesAFewAndAGreatBlowNearlyEverybody) {
  led_general();
  auto* rival = soldier(2, 15.0F);
  rival->add_component<CommanderComponent>();
  auto* life = rival->get_component<UnitComponent>();
  life->max_health = 1000;
  life->health = 1000;
  const auto risen = [&](float time) {
    int count = 0;
    for (int i = 0; i < 100; ++i) {
      const float calm = 0.01F * static_cast<float>(i);
      count += mood.on_his_feet({{0.0F, 4.0F, 20.0F}, calm}, time) > 0.9F ? 1 : 0;
    }
    return count;
  };
  mood.begin_frame(&world, &owners, {&world, 1, 1.0F});
  life->health -= 15;
  mood.begin_frame(&world, &owners, {&world, 1, 30.0F});
  const int scratch = risen(30.0F + 1.2F);
  EXPECT_GT(scratch, 30);
  EXPECT_LT(scratch, 60);
  life->health -= 80;
  mood.begin_frame(&world, &owners, {&world, 1, 60.0F});
  EXPECT_GT(risen(60.0F + 1.2F), 90);
}

TEST_F(StreetMoodTest, PetalsSettleInsideTheRailAndClearBeforeTheNextBout) {
  using Render::GL::sample_arena_petal;
  for (std::uint32_t seed = 0; seed < 100; ++seed) {
    EXPECT_FLOAT_EQ(sample_arena_petal(seed, 0.0F).size, 0.0F);
    auto const landed = sample_arena_petal(seed, 6.0F);
    EXPECT_GT(landed.size, 0.0F);
    EXPECT_NEAR(landed.position.y(), 0.025F, 0.0001F);
    EXPECT_LT(landed.position.z(), -10.0F);
    EXPECT_FLOAT_EQ(landed.tilt, 0.0F);
    EXPECT_EQ(landed.position, sample_arena_petal(seed, 7.0F).position);
    EXPECT_FLOAT_EQ(sample_arena_petal(seed, 11.0F).size, 0.0F);
  }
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

TEST_F(StreetMoodTest, ThePublicFearsTheDeadOnTheStandsAndNobodyElse) {
  led_general();
  auto* dead = soldier(2, 10.0F);
  mood.begin_frame(&world, &owners, {.world = &world, .player = 1, .time = 1.0F});
  EXPECT_FALSE(mood.panic()) << "one of Hannibal's men";

  dead->get_component<UnitComponent>()->nation_id =
      Game::Systems::NationID::IronSepulcher;
  mood.begin_frame(&world, &owners, {.world = &world, .player = 1, .time = 1.1F});
  EXPECT_FALSE(mood.panic()) << "he is still down on the sand";

  dead->get_component<TransformComponent>()->position.y = 3.0F;
  mood.begin_frame(&world, &owners, {.world = &world, .player = 1, .time = 1.2F});
  ASSERT_TRUE(mood.panic());
  EXPECT_GT(mood.terror({11.0F, 3.0F, 0.0F}).x(), 0.9F) << "away from him";
  EXPECT_LT(mood.terror({9.0F, 3.0F, 0.0F}).x(), -0.9F);
  EXPECT_FLOAT_EQ(mood.terror({20.0F, 3.0F, 0.0F}).length(), 0.0F);
  EXPECT_FLOAT_EQ(mood.dread({11.0F, 3.0F, 0.0F}), 1.0F);
  EXPECT_GT(mood.dread({30.0F, 3.0F, 0.0F}), mood.dread({45.0F, 3.0F, 0.0F}));

  dead->get_component<UnitComponent>()->health = 0;
  mood.begin_frame(&world, &owners, {.world = &world, .player = 1, .time = 1.3F});
  EXPECT_FALSE(mood.panic());
}

TEST_F(StreetMoodTest, EveryBlowAmongThePublicIsSeenOnce) {
  led_general();
  auto* dead = soldier(2, 10.0F);
  dead->get_component<UnitComponent>()->nation_id =
      Game::Systems::NationID::IronSepulcher;
  dead->get_component<TransformComponent>()->position.y = 3.0F;
  auto* rage = dead->add_component<RampagerComponent>();
  float time = 1.0F;
  auto const watch = [&] {
    mood.begin_frame(
        &world, &owners, {.world = &world, .player = 1, .time = time += 0.1F});
    return mood.slaughter().size();
  };
  EXPECT_EQ(watch(), 0U);
  *rage = {.blows = 1, .x = 10.5F, .y = 3.0F, .z = 0.0F};
  EXPECT_EQ(watch(), 1U);
  EXPECT_EQ(watch(), 1U);
  EXPECT_FLOAT_EQ(mood.slaughter().back().place.x(), 10.5F);
  *rage = {.blows = 2, .x = 12.0F, .y = 3.0F, .z = 0.0F};
  EXPECT_EQ(watch(), 2U);
}
