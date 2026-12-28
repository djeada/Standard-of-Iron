#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

#include "game/core/component_economy.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "render/creature/wildlife/wildlife_breed.h"
#include "render/entity/registry.h"
#include "render/entity/wildlife/wildlife_draw_state.h"

namespace {

using Animation::StateId;
using Render::Wildlife::Breed;
using Render::Wildlife::Clip;
using Render::Wildlife::k_leg_count;
using Render::Wildlife::k_monkey_breed;
using Render::Wildlife::k_sheep_breed;
using Render::Wildlife::k_wolf_breed;
using Render::Wildlife::RigPose;

constexpr float k_contact = Engine::Core::WildlifeComponent::k_bite_impact_phase;

auto standing(const Breed& breed) -> RigPose {
  return pose_animal(*breed.anatomy, {});
}

auto at(const Breed& breed, StateId state, float phase) -> RigPose {
  return breed.pose(*breed.clip(state), phase);
}

auto jaw_gap(const RigPose& pose) -> float {
  return (pose.jaw_tip - pose.muzzle).length();
}

auto highest_point(const RigPose& pose) -> float {
  return std::max({pose.body_front.y(), pose.body_rear.y(), pose.withers.y()});
}

TEST(WildlifeActionPose, WolfLungeDrivesTheWholeBodyForward) {
  auto const still = standing(k_wolf_breed);
  auto const snap = at(k_wolf_breed, StateId::AttackMelee, k_contact);

  EXPECT_GT(snap.muzzle.z() - still.muzzle.z(), 0.20F);
  EXPECT_LT(snap.body_front.y(), still.body_front.y() - 0.06F);
  EXPECT_GT(snap.body_rear.y() - snap.body_front.y(),
            still.body_rear.y() - still.body_front.y() + 0.06F);
  EXPECT_GT(snap.legs[0].toe.z() - still.legs[0].toe.z(), 0.15F);
}

TEST(WildlifeActionPose, BiteEndsWhereItBegan) {
  auto const ready = at(k_wolf_breed, StateId::AttackMelee, 0.0F);
  auto const done = at(k_wolf_breed, StateId::AttackMelee, 1.0F);
  EXPECT_LT((done.muzzle - ready.muzzle).length(), 0.001F);
  EXPECT_LT((done.jaw_tip - ready.jaw_tip).length(), 0.001F);
}

TEST(WildlifeActionPose, BiteRearPawsBraceInsteadOfFollowingTheChest) {
  auto const ready = at(k_wolf_breed, StateId::AttackMelee, 0.0F);
  auto const contact = at(k_wolf_breed, StateId::AttackMelee, k_contact);
  EXPECT_GT(contact.body_front.z() - ready.body_front.z(), 0.25F);
  for (std::size_t i = 2; i < k_leg_count; ++i) {
    EXPECT_LT((contact.legs[i].toe - ready.legs[i].toe).length(), 0.08F);
  }
}

TEST(WildlifeActionPose, TheWolfGapesBeforeItCloses) {
  float const shut = jaw_gap(standing(k_wolf_breed));
  EXPECT_GT(jaw_gap(at(k_wolf_breed, StateId::AttackMelee, k_contact * 0.5F)),
            shut + 0.06F)
      << "a bite whose jaw barely parts reads as a nudge";
  EXPECT_NEAR(jaw_gap(at(k_wolf_breed, StateId::AttackMelee, k_contact)), shut, 0.01F)
      << "the teeth have to meet when the damage lands";
}

TEST(WildlifeActionPose, WolfWorriesWhatItHasHoldOf) {
  float left = 0.0F;
  float right = 0.0F;
  float body = 0.0F;
  for (int step = 0; step <= 40; ++step) {
    float const phase = k_contact + (0.45F * static_cast<float>(step) / 40.0F);
    auto const pose = at(k_wolf_breed, StateId::AttackMelee, phase);
    left = std::min(left, pose.muzzle.x());
    right = std::max(right, pose.muzzle.x());
    body = std::max(body, std::abs(pose.withers.x()));
  }
  EXPECT_LT(left, -0.05F) << "the shake has to go both ways or it is a lean";
  EXPECT_GT(right, 0.05F);
  EXPECT_LT(body, right);
}

TEST(WildlifeActionPose, WolfCollapsePutsTheAnimalOnItsSide) {
  auto const up = standing(k_wolf_breed);
  auto const down = at(k_wolf_breed, StateId::Dead, 0.0F);

  EXPECT_LT(highest_point(down), highest_point(up) * 0.45F);
  EXPECT_LT(down.muzzle.y(), up.muzzle.y() * 0.35F);

  float feet = 0.0F;
  for (const auto& leg : down.legs) {
    feet += leg.foot.x() / static_cast<float>(k_leg_count);
  }
  EXPECT_GT(std::abs(feet - down.body_rear.x()), 0.22F)
      << "the legs should lie beside the body, not under it";
}

TEST(WildlifeActionPose, EveryDeathGetsLowerAndArrivesAtTheCorpse) {
  for (auto const& assets : Render::Wildlife::breed_assets()) {
    SCOPED_TRACE(std::string(assets.breed->name));
    auto const end = at(*assets.breed, StateId::Die, 1.0F);
    auto const corpse = at(*assets.breed, StateId::Dead, 0.0F);
    EXPECT_LT(highest_point(at(*assets.breed, StateId::Die, 0.6F)),
              highest_point(standing(*assets.breed)));
    EXPECT_LT((end.muzzle - corpse.muzzle).length(), 1.0e-4F);
    for (std::size_t i = 0; i < k_leg_count; ++i) {
      EXPECT_LT((end.legs[i].toe - corpse.legs[i].toe).length(), 1.0e-4F);
    }
  }
}

TEST(WildlifeActionPose, ADeadSheepLiesOnItsBackWithItsLegsInTheAir) {
  auto const up = standing(k_sheep_breed);
  auto const down = at(k_sheep_breed, StateId::Dead, 0.0F);

  float const body_up = (up.body_front.y() + up.body_rear.y()) * 0.5F;
  float const body_down = (down.body_front.y() + down.body_rear.y()) * 0.5F;
  EXPECT_LT(body_down, body_up * 0.75F) << "the body should be down on the grass";
  EXPECT_LT(down.poll.y(), up.poll.y() * 0.35F) << "the head should be down too";
  for (const auto& leg : down.legs) {
    EXPECT_GT(leg.toe.y(), leg.shoulder.y() + 0.20F)
        << "every hoof should point at the sky, cartoon style";
  }
}

TEST(WildlifeActionPose, ASheepHopsStiffBeforeItTipsOver) {
  auto const up = standing(k_sheep_breed);
  auto const airborne = at(k_sheep_breed, StateId::Die, 0.15F);
  EXPECT_GT(airborne.body_front.y(), up.body_front.y() + 0.04F)
      << "a cartoon sheep jumps up rigid before it keels over";
  EXPECT_NEAR(airborne.legs[0].toe.y() - airborne.legs[0].shoulder.y(),
              up.legs[0].toe.y() - up.legs[0].shoulder.y(),
              0.05F)
      << "still upright at the top of the hop";
}

TEST(WildlifeActionPose, TheSheepsLegsBoingAfterTheLanding) {
  auto const still = at(k_sheep_breed, StateId::Dead, 0.0F);
  float moved = 0.0F;
  for (int step = 0; step <= 20; ++step) {
    float const phase = 0.60F + (0.25F * static_cast<float>(step) / 20.0F);
    auto const bouncing = at(k_sheep_breed, StateId::Die, phase);
    for (std::size_t i = 0; i < k_leg_count; ++i) {
      moved = std::max(moved, (bouncing.legs[i].toe - still.legs[i].toe).length());
    }
  }
  EXPECT_GT(moved, 0.03F) << "the legs should spring after the sheep lands";
}

TEST(WildlifeActionPose, AStandingAnimalStillBreathesAndLooksAround) {
  for (auto const& assets : Render::Wildlife::breed_assets()) {
    SCOPED_TRACE(std::string(assets.breed->name));
    auto const start = at(*assets.breed, StateId::Idle, 0.0F);
    float chest = 0.0F;
    float gaze = 0.0F;
    for (int step = 1; step < 48; ++step) {
      auto const pose =
          at(*assets.breed, StateId::Idle, static_cast<float>(step) / 48.0F);
      chest = std::max(chest, (pose.body_front - start.body_front).length());
      gaze = std::max(gaze, (pose.muzzle - start.muzzle).length());
    }
    EXPECT_GT(chest, 0.004F) << "without a breath it is a statue";
    EXPECT_GT(gaze, 0.03F);
  }
}

TEST(WildlifeActionPose, ASheepStartleThrowsItOffTheSpotAndBringsItBack) {
  auto const still = standing(k_sheep_breed);
  auto const thrown = at(k_sheep_breed, StateId::WildlifeStartle, 0.22F);
  EXPECT_GT(std::abs(thrown.body_rear.x() - still.body_rear.x()), 0.05F)
      << "the body has to shy sideways, not just nod";
  EXPECT_GT(thrown.body_rear.y() - still.body_rear.y(), 0.02F)
      << "the sheep should come off the ground as it bolts";
  EXPECT_GT(thrown.poll.y() - still.poll.y(), 0.03F) << "the head should be thrown up";

  auto const recovered = at(k_sheep_breed, StateId::WildlifeStartle, 1.0F);
  EXPECT_LT((recovered.body_rear - still.body_rear).length(), 0.015F)
      << "the clip has to end where the gait clips start or it will pop";
}

TEST(WildlifeActionPose, ASheepButtsWithItsBrowAndNotWithItsNose) {
  auto const still = standing(k_sheep_breed);
  auto const coiled = at(k_sheep_breed, StateId::AttackMelee, 0.15F);
  auto const hit = at(k_sheep_breed, StateId::AttackMelee, k_contact);

  EXPECT_LT(coiled.poll.z(), still.poll.z()) << "it rocks back before it goes";
  EXPECT_GT(hit.poll.z(), still.poll.z() + 0.15F);
  EXPECT_LT(hit.poll.y(), still.poll.y() - 0.08F);
  EXPECT_LT(hit.muzzle.y(), hit.poll.y() - 0.05F) << "chin tucked in, skull first";
  for (std::size_t i = 2; i < k_leg_count; ++i) {
    EXPECT_LT((hit.legs[i].toe - still.legs[i].toe).length(), 0.08F);
  }
}

TEST(WildlifeActionPose, AWolfHowlsAtTheSky) {
  auto const still = standing(k_wolf_breed);
  auto const howl = at(k_wolf_breed, StateId::WildlifeCall, 0.5F);
  EXPECT_GT(howl.muzzle.y(), still.muzzle.y() + 0.12F);
  EXPECT_GT(howl.muzzle.y(), howl.poll.y() + 0.05F) << "nose up, not just head up";
  EXPECT_GT(jaw_gap(howl), jaw_gap(still) + 0.03F);
}

TEST(WildlifeActionPose, RestingAnimalsLieDown) {
  for (const Breed* breed : {&k_sheep_breed, &k_wolf_breed}) {
    SCOPED_TRACE(std::string(breed->name));
    EXPECT_LT(highest_point(at(*breed, StateId::WildlifeRest, 0.0F)),
              highest_point(standing(*breed)) * 0.65F);
  }
}

TEST(WildlifeActionPose, AMonkeyStandsUpToLookAround) {
  auto const still = standing(k_monkey_breed);
  auto const upright = at(k_monkey_breed, StateId::WildlifeTense, 0.5F);
  EXPECT_GT(upright.poll.y(), still.poll.y() + 0.12F);
  EXPECT_GT(upright.legs[0].toe.y(), 0.10F) << "its hands leave the ground";
  EXPECT_LT(upright.legs[2].toe.y(), 0.05F);
}

TEST(WildlifeActionPose, MonkeyKeepsItsWeightOnPlantedHandsAndFeet) {
  auto const rest = standing(k_monkey_breed);
  for (auto state : {StateId::Walk, StateId::Run}) {
    auto const* clip = k_monkey_breed.clip(state);
    ASSERT_NE(clip, nullptr);
    ASSERT_NE(clip->gait, nullptr);
    auto const& gait = *clip->gait;
    bool airborne = false;
    for (int step = 0; step < 100; ++step) {
      float const t = static_cast<float>(step) / 100.0F;
      auto const pose = k_monkey_breed.pose(*clip, t);
      int supporting = 0;
      for (std::size_t leg = 0; leg < k_leg_count; ++leg) {
        auto const stride = foot_at(gait, t - gait.footfall[leg]);
        if (stride.shift.y() == 0.0F) {
          auto ground = rest.legs[leg].toe + stride.shift;
          auto const landing = k_monkey_breed.pose(*clip, gait.footfall[leg]);
          ground.setX(landing.legs[leg].toe.x());
          EXPECT_LT((pose.legs[leg].toe - ground).length(), 0.001F)
              << clip->desc.name << " limb " << leg << " slipped at " << t;
        }
        if (pose.legs[leg].toe.y() < rest.legs[leg].toe.y() + 0.001F) {
          ++supporting;
        }
      }
      if (state == StateId::Walk) {
        EXPECT_GE(supporting, 2);
      }
      airborne |= supporting == 0;
    }
    EXPECT_EQ(airborne, state == StateId::Run);
  }
}

TEST(WildlifeActionPose, MonkeyScratchesThenExaminesItsHand) {
  auto const calm = at(k_monkey_breed, StateId::Idle, 0.02F);
  auto const scratch = at(k_monkey_breed, StateId::Idle, 0.52F);
  auto const inspect = at(k_monkey_breed, StateId::Idle, 0.76F);
  QVector3D const ribs(0.100F, 0.292F, 0.075F);
  EXPECT_LT((scratch.legs[1].toe - ribs).length(), 0.03F);
  EXPECT_LT((scratch.legs[0].toe - calm.legs[0].toe).length(), 0.03F)
      << "the other hand stays on its knee";
  EXPECT_GT(inspect.legs[1].toe.z(), inspect.muzzle.z() + 0.03F);
  EXPECT_LT(inspect.muzzle.y(), calm.muzzle.y() - 0.03F) << "it looks down at it";
  EXPECT_LT((inspect.legs[0].toe - inspect.legs[1].toe).length(), 0.10F)
      << "and picks at it with the other";
}

TEST(WildlifeActionPose, MonkeyForagesFromGroundToMouthWithBothHands) {
  for (std::size_t hand = 0; hand < 2; ++hand) {
    float const start = hand == 1 ? 0.0F : 0.5F;
    auto const pick = at(k_monkey_breed, StateId::Hold, start + 0.12F);
    auto const eat = at(k_monkey_breed, StateId::Hold, start + 0.32F);
    EXPECT_LT(pick.legs[hand].toe.y(), 0.02F);
    EXPECT_GT(pick.legs[1 - hand].toe.y(), 0.15F);
    // The toe is where the fingers begin; their tips are at the mouth.
    EXPECT_LT((eat.legs[hand].toe - eat.jaw_tip).length(), 0.05F);
    EXPECT_GT(eat.muzzle.y(), pick.muzzle.y() + 0.10F);
  }
}

TEST(WildlifeActionState, BiteAndDeathProgressComeFromSimulationComponents) {
  Engine::Core::World world;
  auto* entity = world.create_entity();
  auto* wildlife = entity->add_component<Engine::Core::WildlifeComponent>();
  wildlife->species = Game::Wildlife::Species::Wolf;
  wildlife->behavior = Game::Wildlife::Behavior::Stalk;
  wildlife->bite_timer =
      Engine::Core::WildlifeComponent::k_bite_animation_seconds * 0.5F;

  Render::GL::DrawContext ctx;
  ctx.entity = entity;
  auto state = Render::GL::Wildlife::resolve_draw_state(ctx, 3.1F);
  EXPECT_NEAR(state.bite_progress, 0.5F, 0.001F);
  EXPECT_EQ(state.behavior, Game::Wildlife::Behavior::Stalk);

  auto* death = entity->add_component<Engine::Core::DeathAnimationComponent>();
  death->state = Engine::Core::DeathSequenceState::Dying;
  death->state_time = 0.45F;
  death->state_duration = 0.90F;
  state = Render::GL::Wildlife::resolve_draw_state(ctx, 3.1F);
  EXPECT_NEAR(state.death_progress, 0.5F, 0.001F);
  EXPECT_FALSE(state.dead);

  death->state = Engine::Core::DeathSequenceState::DeadHold;
  state = Render::GL::Wildlife::resolve_draw_state(ctx, 3.1F);
  EXPECT_FLOAT_EQ(state.death_progress, 1.0F);
  EXPECT_TRUE(state.dead);
  EXPECT_FLOAT_EQ(state.sink_progress, 0.0F);

  death->state = Engine::Core::DeathSequenceState::Sinking;
  death->state_time = 0.4F;
  death->sink_duration = 1.6F;
  state = Render::GL::Wildlife::resolve_draw_state(ctx, 3.1F);
  EXPECT_TRUE(state.dead);
  EXPECT_FLOAT_EQ(state.death_progress, 1.0F);
  EXPECT_NEAR(state.sink_progress, 0.25F, 0.001F);
}

TEST(WildlifeGaitLatch, AGaitDoesNotDitherOnItsThreshold) {
  constexpr Render::GL::Wildlife::GaitThresholds k_thresholds{};

  Render::GL::Wildlife::DrawState state;
  state.seed = 0xA17E5EEDU;

  auto tier = Render::GL::Wildlife::GaitTier::Stand;
  int flips = 0;
  for (int frame = 0; frame < 120; ++frame) {
    state.time = static_cast<float>(frame) / 60.0F;
    (void)Render::GL::Wildlife::gait_speed(state);

    float const ratio = k_thresholds.walk + ((frame % 2 == 0) ? 0.0008F : -0.0008F);
    auto const next =
        Render::GL::Wildlife::resolve_gait_tier(state, ratio, k_thresholds);
    if (next != tier) {
      ++flips;
      tier = next;
    }
  }

  EXPECT_LE(flips, 1)
      << "a speed resting on the threshold must not flick the animal between "
         "standing and walking every frame";
}

TEST(WildlifeGaitLatch, ASheepKeepsItsHeadDownUntilItWalksOff) {
  Render::GL::Wildlife::DrawState state;
  state.seed = 0x5EEB5EEDU;
  state.grazing = true;

  int frame = 0;
  auto tick = [&state, &frame](bool moving) {
    state.time = static_cast<float>(frame++) / 60.0F;
    (void)Render::GL::Wildlife::gait_speed(state);
    return Render::GL::Wildlife::grazing_latched(state, moving);
  };

  for (int i = 0; i < 30; ++i) {
    ASSERT_TRUE(tick(false));
  }

  state.grazing = false;
  for (int i = 0; i < 6; ++i) {
    EXPECT_TRUE(tick(false))
        << "the head must not snap up for the moment between the herd deciding "
           "to move and the legs getting going";
  }
  EXPECT_FALSE(tick(true));

  for (int i = 0; i < 120; ++i) {
    (void)tick(false);
  }
  EXPECT_FALSE(tick(false))
      << "an animal that stops grazing and just stands there lifts its head";
}

} // namespace
