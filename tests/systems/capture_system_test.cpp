#include <gtest/gtest.h>
#include <memory>

#include "game/core/component_gameplay.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/economy/capture_system.h"
#include "game/systems/owner_registry.h"
#include "game/systems/recruitment_rules.h"

namespace {

constexpr int k_defender = 1;
constexpr int k_attacker = 2;
constexpr int k_bystander = 3;
constexpr int k_ally = 4;

class CaptureSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_session = std::make_unique<Game::Session::SessionContext>();
    auto& owners = m_session->owners();
    owners.register_owner_with_id(
        k_defender, Game::Systems::OwnerType::Player, "Defender");
    owners.register_owner_with_id(k_attacker, Game::Systems::OwnerType::AI, "Attacker");
    owners.register_owner_with_id(
        k_bystander, Game::Systems::OwnerType::AI, "Bystander");
    owners.set_owner_team(k_defender, 1);
    owners.set_owner_team(k_attacker, 2);
    owners.set_owner_team(k_bystander, 3);
    owners.register_owner_with_id(k_ally, Game::Systems::OwnerType::AI, "Ally");
    owners.set_owner_team(k_ally, 1);
  }

  [[nodiscard]] auto world() -> Engine::Core::World& { return m_session->world(); }

  auto add_barracks(int owner_id, float x, float z) -> Engine::Core::Entity* {
    auto* entity = world().create_entity();
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::Barracks;
    unit->health = 500;
    unit->max_health = 500;
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    entity->add_component<Engine::Core::BuildingComponent>();
    return entity;
  }

  auto add_troop(int owner_id, float x, float z) -> Engine::Core::Entity* {
    auto* entity = world().create_entity();
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::Spearman;
    unit->health = 100;
    unit->max_health = 100;
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    return entity;
  }

  std::unique_ptr<Game::Session::SessionContext> m_session;
  Game::Systems::CaptureSystem m_system;
};

TEST_F(CaptureSystemTest, NeutralGarrisonIsIssuedOnlyOnFirstClaim) {
  auto* camp = add_barracks(Game::Core::NEUTRAL_OWNER_ID, 0.0F, 0.0F);
  camp->add_component<Engine::Core::RenderableComponent>();
  auto* troop = add_troop(k_defender, 1.0F, 0.0F);
  m_system.update(&world(), 120.0F);
  auto* production = camp->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(production, nullptr);
  EXPECT_EQ(production->manpower_available,
            Game::Systems::k_civilian_delivery_reserve_grant);
  production->manpower_available = 1;
  troop->get_component<Engine::Core::UnitComponent>()->owner_id = k_attacker;
  m_system.update(&world(), 120.0F);
  EXPECT_EQ(camp->get_component<Engine::Core::UnitComponent>()->owner_id, k_attacker);
  EXPECT_EQ(production->manpower_available, 1);
}

TEST_F(CaptureSystemTest, OpposingTiesCannotClaimANeutralPost) {
  auto* camp = add_barracks(Game::Core::NEUTRAL_OWNER_ID, 0.0F, 0.0F);
  add_troop(k_attacker, 1.0F, 0.0F);
  add_troop(k_defender, 2.0F, 0.0F);
  m_system.update(&world(), 120.0F);

  const auto* capture = camp->get_component<Engine::Core::CaptureComponent>();
  ASSERT_NE(capture, nullptr);
  EXPECT_TRUE(capture->contested);
  EXPECT_FALSE(capture->is_being_captured);
  EXPECT_EQ(camp->get_component<Engine::Core::UnitComponent>()->owner_id,
            Game::Core::NEUTRAL_OWNER_ID);

  // A stronger third army breaks the tie regardless of iteration order.
  add_troop(k_bystander, 1.0F, 1.0F);
  add_troop(k_bystander, 2.0F, 1.0F);
  m_system.update(&world(), 0.1F);
  EXPECT_FALSE(capture->contested);
  EXPECT_EQ(capture->capturing_player_id, k_bystander);
}

TEST_F(CaptureSystemTest, TiesFreezeProgressAndLeavingTheRingWarnsOfDecay) {
  auto* camp = add_barracks(Game::Core::NEUTRAL_OWNER_ID, 0.0F, 0.0F);
  auto* claimant = add_troop(k_defender, 1.0F, 0.0F);
  m_system.update(&world(), 1.0F);
  const auto* capture = camp->get_component<Engine::Core::CaptureComponent>();
  ASSERT_NE(capture, nullptr);
  const float first = capture->capture_progress;
  ASSERT_GT(first, 0.0F);

  auto* rival = add_troop(k_attacker, 1.0F, 1.0F);
  m_system.update(&world(), 1.0F);
  EXPECT_TRUE(capture->contested);
  EXPECT_FALSE(capture->receding);
  EXPECT_FLOAT_EQ(capture->capture_progress, first);

  rival->get_component<Engine::Core::TransformComponent>()->position.x = 9.0F;
  m_system.update(&world(), 0.1F);
  EXPECT_FALSE(capture->contested);
  EXPECT_GT(capture->capture_progress, first);

  claimant->get_component<Engine::Core::TransformComponent>()->position.x = 9.0F;
  m_system.update(&world(), 0.1F);
  EXPECT_TRUE(capture->receding);
  EXPECT_LT(capture->capture_progress, first);
  m_system.update(&world(), 1.0F);
  EXPECT_FALSE(capture->receding);
  EXPECT_FALSE(capture->is_being_captured);
}

TEST_F(CaptureSystemTest, TheStrongestBesiegerIsTheOneCapturing) {
  auto* barracks = add_barracks(k_defender, 0.0F, 0.0F);
  for (int i = 0; i < 4; ++i) {
    add_troop(k_attacker, 1.0F + static_cast<float>(i), 0.0F);
  }
  add_troop(k_bystander, 2.0F, 1.0F);

  m_system.update(&world(), 0.1F);

  auto* capture = barracks->get_component<Engine::Core::CaptureComponent>();
  ASSERT_NE(capture, nullptr);
  EXPECT_TRUE(capture->is_being_captured);
  EXPECT_EQ(capture->capturing_player_id, k_attacker)
      << "the owner with the most troops in the ring takes the barracks";
}

TEST_F(CaptureSystemTest, DefendersInTheRingHoldTheBarracks) {
  auto* barracks = add_barracks(k_defender, 0.0F, 0.0F);
  for (int i = 0; i < 3; ++i) {
    add_troop(k_attacker, 1.0F + static_cast<float>(i), 0.0F);
    add_troop(k_defender, 0.0F, 1.0F + static_cast<float>(i));
  }

  m_system.update(&world(), 0.1F);

  auto* capture = barracks->get_component<Engine::Core::CaptureComponent>();
  ASSERT_NE(capture, nullptr);
  EXPECT_FALSE(capture->is_being_captured)
      << "an equal garrison must deny the three-to-one advantage a capture needs";
}

TEST_F(CaptureSystemTest, TheDefendersOwnWallsAreNotItsGarrison) {
  auto* barracks = add_barracks(k_defender, 0.0F, 0.0F);
  for (int i = 0; i < 4; ++i) {
    auto* wall = add_troop(k_defender, -3.0F + (2.0F * static_cast<float>(i)), 6.0F);
    wall->get_component<Engine::Core::UnitComponent>()->spawn_type =
        Game::Units::SpawnType::WallSegment;
    wall->add_component<Engine::Core::BuildingComponent>();
  }
  add_troop(k_attacker, 2.0F, 0.0F);

  m_system.update(&world(), 0.1F);

  auto* capture = barracks->get_component<Engine::Core::CaptureComponent>();
  ASSERT_NE(capture, nullptr);
  EXPECT_TRUE(capture->is_being_captured)
      << "a hall inside its own curtain could only be taken by an army three times "
         "the price of the wall";
}

TEST_F(CaptureSystemTest, TroopsOutsideTheRingDoNotCount) {
  auto* barracks = add_barracks(k_defender, 0.0F, 0.0F);
  for (int i = 0; i < 6; ++i) {
    add_troop(k_attacker, 40.0F + static_cast<float>(i), 40.0F);
  }

  m_system.update(&world(), 0.1F);

  auto* capture = barracks->get_component<Engine::Core::CaptureComponent>();
  ASSERT_NE(capture, nullptr);
  EXPECT_FALSE(capture->is_being_captured);
}

TEST_F(CaptureSystemTest, EachBarracksIsJudgedByItsOwnNeighbourhood) {
  auto* near_barracks = add_barracks(k_defender, 0.0F, 0.0F);
  auto* far_barracks = add_barracks(k_defender, 100.0F, 100.0F);
  for (int i = 0; i < 4; ++i) {
    add_troop(k_attacker, 1.0F + static_cast<float>(i), 0.0F);
  }

  m_system.update(&world(), 0.1F);

  EXPECT_TRUE(near_barracks->get_component<Engine::Core::CaptureComponent>()
                  ->is_being_captured);
  EXPECT_FALSE(
      far_barracks->get_component<Engine::Core::CaptureComponent>()->is_being_captured)
      << "one pass over the units must still keep each barracks' ring separate";
}

TEST_F(CaptureSystemTest, MovingAndDyingTroopsChangeTheNextCaptureTally) {
  auto* barracks = add_barracks(k_defender, 0.0F, 0.0F);
  auto* troop = add_troop(k_attacker, 8.0F, 0.0F);
  m_system.update(&world(), 0.1F);
  auto* capture = barracks->get_component<Engine::Core::CaptureComponent>();
  ASSERT_NE(capture, nullptr);
  EXPECT_TRUE(capture->is_being_captured);

  troop->get_component<Engine::Core::TransformComponent>()->position.x = 8.1F;
  m_system.update(&world(), 0.1F);
  EXPECT_FALSE(capture->is_being_captured);

  troop->get_component<Engine::Core::TransformComponent>()->position.x = 0.0F;
  troop->get_component<Engine::Core::UnitComponent>()->health = 0;
  m_system.update(&world(), 0.1F);
  EXPECT_FALSE(capture->is_being_captured);
}

TEST_F(CaptureSystemTest, AnAllySentToHoldABarracksNeverTakesIt) {
  auto* barracks = add_barracks(k_defender, 0.0F, 0.0F);
  for (int i = 0; i < 6; ++i) {
    add_troop(k_ally, 1.0F + static_cast<float>(i), 0.0F);
  }

  for (int tick = 0; tick < 200; ++tick) {
    m_system.update(&world(), 0.1F);
  }

  EXPECT_EQ(barracks->get_component<Engine::Core::UnitComponent>()->owner_id,
            k_defender)
      << "an ally answering a call to defend took the barracks and defeated its owner";
  EXPECT_FALSE(
      barracks->get_component<Engine::Core::CaptureComponent>()->is_being_captured);
}

TEST_F(CaptureSystemTest, AlliedTroopsInTheRingCountAsDefenders) {
  auto* barracks = add_barracks(k_defender, 0.0F, 0.0F);
  for (int i = 0; i < 3; ++i) {
    add_troop(k_attacker, 1.0F + static_cast<float>(i), 0.0F);
  }
  add_troop(k_ally, 0.0F, 1.0F);
  add_troop(k_ally, 0.0F, 2.0F);

  m_system.update(&world(), 0.1F);

  EXPECT_FALSE(
      barracks->get_component<Engine::Core::CaptureComponent>()->is_being_captured)
      << "two allied soldiers deny three attackers the three-to-one advantage";
}

} // namespace

TEST_F(CaptureSystemTest, ADestroyedBarracksCannotBeCaptured) {
  auto* barracks = add_barracks(k_defender, 0.0F, 0.0F);
  for (int i = 0; i < 4; ++i) {
    add_troop(k_attacker, 1.0F + static_cast<float>(i), 0.0F);
  }
  barracks->get_component<Engine::Core::UnitComponent>()->health = 0;
  barracks->add_component<Engine::Core::DeathAnimationComponent>()->profile =
      Engine::Core::DeathSequenceProfile::Structure;

  for (int tick = 0; tick < 200; ++tick) {
    m_system.update(&world(), 0.1F);
  }

  EXPECT_EQ(barracks->get_component<Engine::Core::UnitComponent>()->owner_id,
            k_defender)
      << "a collapsing barracks is rubble; it goes away rather than changing hands";
  auto const* capture = barracks->get_component<Engine::Core::CaptureComponent>();
  EXPECT_TRUE(capture == nullptr || !capture->is_being_captured);
}
