#include <QVector3D>

#include <gtest/gtest.h>

#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/combat_actions/combat_action_service.h"
#include "game/systems/combat_system.h"
#include "game/systems/combat_system/ridden_animal.h"
#include "game/systems/owner_registry.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/units/spawn_type.h"

namespace {

using namespace Engine::Core;
using namespace Game::Systems;
using Game::Units::SpawnType;

// The rider and his animal stand at the origin and face up the z axis.
class RiddenAnimalTest : public ::testing::Test {
protected:
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope{session};
  World& world = session.world();
  Entity* rider = nullptr;

  void SetUp() override {
    OwnerRegistry::instance().clear();
    rider = troop(SpawnType::RomanFieldCommander, 1, {}, 2000);
    rider->add_component<CommanderComponent>()->fpv_controlled = true;
  }

  auto troop(SpawnType type, int owner, const QVector3D& at, int health, int men = 1)
      -> Entity* {
    auto* entity = world.create_entity();
    auto* transform = entity->add_component<TransformComponent>(at.x(), at.y(), at.z());
    transform->scale = {0.5F, 0.5F, 0.5F};
    auto* unit = entity->add_component<UnitComponent>(health, health, 1.0F, 12.0F);
    unit->spawn_type = type;
    unit->owner_id = owner;
    unit->render_individuals_per_unit_override = men;
    entity->add_component<MovementComponent>();
    return entity;
  }

  auto gets_on(MountKind kind) -> Mount {
    Entity* animal = nullptr;
    if (kind == MountKind::Horse) {
      animal = world.create_entity();
      animal->add_component<TransformComponent>();
      world.emplace<SaddleHorseComponent>(animal->get_id());
    } else {
      animal = troop(SpawnType::Elephant, 1, {}, 6500);
    }
    float const scale = kind == MountKind::Horse ? SaddleHorseComponent::k_scale : 2.0F;
    animal->get_component<TransformComponent>()->scale = {scale, scale, scale};
    auto* ride = world.emplace<CommanderRideComponent>(rider->get_id());
    ride->mount = animal->get_id();
    ride->stage = CommanderRideComponent::Stage::Riding;
    return *mount_under(*rider);
  }

  // How fast the first of a company it runs into leaves the ground.
  auto goes_up_before(MountKind kind) -> float {
    auto const animal = gets_on(kind);
    auto* company =
        troop(SpawnType::Archer, 2, {0.0F, 0.0F, animal.half_length() + 0.2F}, 800, 8);
    EXPECT_GT(Combat::run_down(world, *rider, animal, animal.build().full_pace), 0);
    auto const* fallen =
        world.try_get<SoldierCasualtyAnimationComponent>(company->get_id());
    bool const launched = fallen != nullptr && !fallen->entries.empty() &&
                          fallen->entries.front().launched;
    return launched ? fallen->entries.front().launch_velocity_y : 0.0F;
  }

  static auto health_of(const Entity* entity) -> int {
    return entity->get_component<UnitComponent>()->health;
  }
};

} // namespace

TEST_F(RiddenAnimalTest, AtAGallopTheMenBeforeItGoUnderAndAtAWalkNobodyDoes) {
  auto const horse = gets_on(MountKind::Horse);
  float const nose = horse.half_length();
  auto* company = troop(SpawnType::Archer, 2, {0.0F, 0.0F, nose + 0.2F}, 800, 8);
  auto* behind = troop(SpawnType::Archer, 2, {0.0F, 0.0F, -nose - 0.4F}, 100);
  EXPECT_EQ(Combat::run_down(world, *rider, horse, 2.0F), 0);
  EXPECT_EQ(health_of(company), 800);
  EXPECT_GT(Combat::run_down(world, *rider, horse, horse.build().full_pace), 0);
  EXPECT_LT(health_of(company), 800);
  EXPECT_EQ(health_of(behind), 100) << "it has no eyes behind";
}

TEST_F(RiddenAnimalTest, AHorseShovesAManAside) {
  auto const up = goes_up_before(MountKind::Horse);
  EXPECT_GT(up, 1.0F);
  EXPECT_LT(up, 5.0F);
}

TEST_F(RiddenAnimalTest, AnElephantTossesHim) {
  EXPECT_GT(goes_up_before(MountKind::Elephant), 6.5F);
}

TEST_F(RiddenAnimalTest, EveryManCostsAHorsePaceUntilItHasNoneToSpare) {
  auto const horse = gets_on(MountKind::Horse);
  for (int i = 0; i < 12; ++i) {
    troop(SpawnType::Archer, 2, {0.0F, 0.0F, horse.half_length() + 0.1F}, 100);
  }
  auto const& build = horse.build();
  auto const spare = (build.full_pace - build.tramples_from) / build.pace_per_man;
  auto const men = Combat::run_down(world, *rider, horse, build.full_pace);
  EXPECT_GE(men, 1);
  EXPECT_LE(static_cast<float>(men), spare + 1.0F);
}

TEST_F(RiddenAnimalTest, NoHorseGoesOntoALevelledSpear) {
  auto const horse = gets_on(MountKind::Horse);
  auto* spearman =
      troop(SpawnType::Spearman, 2, {0.0F, 0.0F, horse.half_length() + 0.2F}, 100);
  spearman->get_component<TransformComponent>()->rotation.y = 180.0F;
  spearman->add_component<SpearBraceComponent>()->active = true;
  EXPECT_EQ(Combat::run_down(world, *rider, horse, horse.build().full_pace), 0);
  EXPECT_EQ(health_of(spearman), 100);
  auto const* thrown = rider->get_component<StaggerComponent>();
  ASSERT_NE(thrown, nullptr);
  EXPECT_EQ(thrown->tier, StaggerTier::Knockdown);

  rider->remove_component<StaggerComponent>();
  spearman->get_component<TransformComponent>()->rotation.y = 0.0F;
  EXPECT_EQ(Combat::run_down(world, *rider, horse, horse.build().full_pace), 1)
      << "he has his back to it";
}

TEST_F(RiddenAnimalTest, ASpearFindsTheRiderASwordTheHorseAndAnArrowWhatItMeets) {
  auto const horse = gets_on(MountKind::Horse);
  auto* spear = troop(SpawnType::Spearman, 2, {0.8F, 0.0F, 0.0F}, 100);
  auto* sword = troop(SpawnType::Swordsman, 2, {0.8F, 0.0F, 0.0F}, 100);
  auto* cavalry = troop(SpawnType::MountedSwordsman, 2, {0.8F, 0.0F, 0.0F}, 100);
  EXPECT_FALSE(Combat::finds_the_animal(horse, spear, {}));
  EXPECT_TRUE(Combat::finds_the_animal(horse, sword, {}));
  EXPECT_FALSE(Combat::finds_the_animal(horse, cavalry, {}));
  auto const arrow = [](float height) {
    return Combat::HitManner{.contact_point = QVector3D(0.0F, height, 0.0F),
                             .projectile_multiplier = 1.0F};
  };
  EXPECT_TRUE(Combat::finds_the_animal(horse, nullptr, arrow(0.6F)));
  EXPECT_FALSE(Combat::finds_the_animal(horse, nullptr, arrow(1.6F)));
}

TEST_F(RiddenAnimalTest, OnlyABlowThatWouldFindHimIsAnnouncedToHim) {
  auto const announced = [&](SpawnType type) {
    auto* foe = troop(type, 2, {0.8F, 0.0F, 0.0F}, 100);
    foe->add_component<AttackTargetComponent>()->target_id = rider->get_id();
    return RpgCombat::incoming_strike(*foe, rider->get_id()).has_value();
  };
  EXPECT_TRUE(announced(SpawnType::Swordsman)) << "on foot";
  gets_on(MountKind::Horse);
  EXPECT_FALSE(announced(SpawnType::Swordsman));
  EXPECT_TRUE(announced(SpawnType::Spearman));
  gets_on(MountKind::Elephant);
  EXPECT_FALSE(announced(SpawnType::Spearman));
}

TEST_F(RiddenAnimalTest, NobodyReachesUpIntoAHowdah) {
  auto const elephant = gets_on(MountKind::Elephant);
  for (auto const type : {SpawnType::Spearman, SpawnType::Swordsman}) {
    EXPECT_TRUE(Combat::finds_the_animal(
        elephant, troop(type, 2, {1.0F, 0.0F, 0.0F}, 100), {}));
  }
}

TEST_F(RiddenAnimalTest, AHorseTakesItsWoundsAndGoesDownWithTheLastOne) {
  auto const horse = gets_on(MountKind::Horse);
  auto* foe = troop(SpawnType::Swordsman, 2, {0.8F, 0.0F, 0.0F}, 100);
  auto const* fares = world.try_get<SaddleHorseComponent>(horse.id);
  EXPECT_EQ(Combat::strike_animal(world, *rider, horse, 100, foe, {}), 100);
  EXPECT_EQ(fares->health, SaddleHorseComponent::k_health - 100);
  EXPECT_FALSE(world.has<DeathAnimationComponent>(horse.id));
  EXPECT_EQ(Combat::strike_animal(world, *rider, horse, 5000, foe, {}),
            SaddleHorseComponent::k_health - 100);
  EXPECT_EQ(fares->health, 0);
  EXPECT_TRUE(world.has<DeathAnimationComponent>(horse.id));
  EXPECT_FALSE(mount_at(world.registry(), horse.id)) << "nobody rides a dead horse";
}

TEST_F(RiddenAnimalTest, AnElephantStampsOnThoseBeforeItOneStampAtATime) {
  auto const elephant = gets_on(MountKind::Elephant);
  float const breast = elephant.half_length();
  auto* before = troop(SpawnType::Swordsman, 2, {0.0F, 0.0F, breast + 0.6F}, 800);
  auto* behind = troop(SpawnType::Swordsman, 2, {0.0F, 0.0F, -breast - 0.6F}, 800);
  auto* own = troop(SpawnType::Swordsman, 1, {0.3F, 0.0F, breast + 0.6F}, 800);
  EXPECT_TRUE(Combat::begin_stamp(world, elephant.id));
  EXPECT_FALSE(Combat::begin_stamp(world, elephant.id)) << "its foot is still up";
  Combat::land_stamp(world, *rider, elephant);
  EXPECT_LT(health_of(before), 800);
  EXPECT_EQ(health_of(behind), 800);
  EXPECT_EQ(health_of(own), 800);
}

TEST_F(RiddenAnimalTest, HisAttackKeyBringsItsFootDownInTheRunOfABattle) {
  auto const elephant = gets_on(MountKind::Elephant);
  world.get_entity(elephant.id)->add_component<AttackComponent>();
  rider->get_component<CommanderComponent>()->advanced_combat_enabled = true;
  rider->add_component<AttackComponent>()->can_melee = true;
  auto* before =
      troop(SpawnType::Swordsman, 2, {0.0F, 0.0F, elephant.half_length() + 0.6F}, 800);
  CombatSystem combat;
  auto const seconds_pass = [&](float seconds) {
    constexpr float k_dt = 1.0F / 60.0F;
    for (float t = 0.0F; t < seconds; t += k_dt) {
      combat.update(&world, k_dt);
    }
  };
  seconds_pass(1.5F);
  EXPECT_EQ(health_of(before), 800) << "it goes for nobody by itself";
  auto const asked = CombatActions::CombatActionService::request_attack(
      world, {.attacker_id = rider->get_id()});
  EXPECT_EQ(asked.outcome, CombatIntentOutcome::Accepted);
  seconds_pass(1.5F);
  EXPECT_LT(health_of(before), 800);
}
