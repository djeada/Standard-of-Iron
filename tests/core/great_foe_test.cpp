#include <gtest/gtest.h>
#include <vector>

#include "app/world/great_foe.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/owner_registry.h"
#include "game/units/commander_catalog.h"
#include "game/units/commander_epithet.h"

namespace {

using App::World::GreatFoe;
using App::World::GreatFoeWatch;

class GreatFoeTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& owners = m_session.owners();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "player");
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "enemy");
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);
    m_self = make_unit(0.0F, 1, Game::Units::SpawnType::RomanFieldCommander);
    m_self->add_component<Engine::Core::CommanderComponent>();
    m_targets = m_self->add_component<Engine::Core::RpgCommanderTargetComponent>();
  }

  auto
  make_unit(float z, int owner, Game::Units::SpawnType type) -> Engine::Core::Entity* {
    auto* entity = m_session.world().create_entity();
    entity->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->health = 100;
    unit->max_health = 200;
    unit->owner_id = owner;
    unit->spawn_type = type;
    return entity;
  }

  auto make_rival(float z) -> Engine::Core::Entity* {
    auto* rival = make_unit(z, 2, Game::Units::SpawnType::CarthageSwordCommander);
    auto* commander = rival->add_component<Engine::Core::CommanderComponent>();
    commander->commander_id = "carthage_sword_commander";
    commander->display_name = "Hannibal Barca";
    return rival;
  }

  auto
  troops(float z, int owner, Game::Units::SpawnType type) -> Engine::Core::Entity* {
    auto* entity = make_unit(z, owner, type);
    entity->add_component<Engine::Core::AttackTargetComponent>();
    return entity;
  }

  static void send(Engine::Core::Entity* who, const Engine::Core::Entity* against) {
    who->get_component<Engine::Core::AttackTargetComponent>()->target_id =
        against->get_id();
  }

  // What the tablet shows after so many seconds, in person or looking down on the army.
  auto seen(bool in_person, float seconds = 0.0F) -> const std::optional<GreatFoe>& {
    m_session.world().spatial_index().rebuild(m_session.world());
    return m_watch.look(
        {.world = m_session.world(),
         .owner_id = 1,
         .led_commander = in_person ? m_self->get_id() : Engine::Core::NULL_ENTITY,
         .selection = m_selection},
        seconds);
  }

  Game::Session::SessionContext m_session;
  Game::Session::ScopedSession m_active{m_session};
  Engine::Core::Entity* m_self{nullptr};
  Engine::Core::RpgCommanderTargetComponent* m_targets{nullptr};
  std::vector<Engine::Core::EntityID> m_selection;
  GreatFoeWatch m_watch;
};

} // namespace

TEST_F(GreatFoeTest, ARivalCommanderIsNamedWithHisEpithetAndLife) {
  auto* rival = make_rival(8.0F);
  rival->get_component<Engine::Core::CommanderComponent>()->posture = 25.0F;
  auto const foe = seen(true);
  ASSERT_TRUE(foe.has_value());
  EXPECT_EQ(foe->id, rival->get_id());
  EXPECT_EQ(foe->name, QStringLiteral("Hannibal Barca"));
  EXPECT_FALSE(foe->epithet.isEmpty());
  EXPECT_EQ(foe->health, 100);
  EXPECT_EQ(foe->max_health, 200);
  EXPECT_FLOAT_EQ(foe->guard, 0.75F);
}

TEST_F(GreatFoeTest, OrdinaryTroopsFriendsAndDistantRivalsHaveNoTablet) {
  auto* common = make_unit(3.0F, 2, Game::Units::SpawnType::Swordsman);
  auto* friendly = make_unit(4.0F, 1, Game::Units::SpawnType::RomanVeteranConsul);
  friendly->add_component<Engine::Core::CommanderComponent>();
  make_rival(40.0F);
  EXPECT_FALSE(seen(true).has_value());
  m_targets->explicit_lock_target_id = common->get_id();
  ASSERT_TRUE(seen(true).has_value()) << "he picked this one out himself";
  EXPECT_EQ(seen(true)->id, common->get_id());
}

TEST_F(GreatFoeTest, TheOneHeStruckOutranksANearerOne) {
  auto* struck = make_rival(12.0F);
  make_rival(5.0F);
  m_targets->recent_hit_target_id = struck->get_id();
  ASSERT_TRUE(seen(true).has_value());
  EXPECT_EQ(seen(true)->id, struck->get_id());
}

TEST_F(GreatFoeTest, TheFallenIsNamedALittleLongerAndThenTheNextOne) {
  auto* rival = make_rival(3.0F);
  auto* next = make_rival(9.0F);
  ASSERT_EQ(seen(true)->id, rival->get_id());
  rival->get_component<Engine::Core::UnitComponent>()->health = 0;
  m_session.world().destroy_entity(rival->get_id());
  ASSERT_TRUE(seen(true, 0.1F).has_value());
  EXPECT_EQ(seen(true)->health, 0) << "the verdict has to be read";
  EXPECT_EQ(seen(true, 2.0F)->id, next->get_id());
}

TEST_F(GreatFoeTest, AWarElephantCounts) {
  auto* elephant = make_unit(10.0F, 2, Game::Units::SpawnType::Elephant);
  ASSERT_TRUE(seen(true).has_value());
  EXPECT_EQ(seen(true)->id, elephant->get_id());
  EXPECT_LT(seen(true)->guard, 0.0F) << "it has no guard to break";
}

TEST_F(GreatFoeTest, ABarracksUnderAttackIsNamedWhileItIsAttacked) {
  auto* barracks = make_unit(30.0F, 2, Game::Units::SpawnType::Barracks);
  barracks->add_component<Engine::Core::BuildingComponent>();
  auto* men = troops(28.0F, 1, Game::Units::SpawnType::Swordsman);
  EXPECT_FALSE(seen(false).has_value()) << "nobody has touched it";
  send(men, barracks);
  ASSERT_TRUE(seen(false).has_value());
  EXPECT_EQ(seen(false)->id, barracks->get_id());
  EXPECT_TRUE(seen(false)->building);
  men->get_component<Engine::Core::AttackTargetComponent>()->target_id = 0;
  EXPECT_TRUE(seen(false, 1.0F).has_value()) << "the attack only paused";
  EXPECT_FALSE(seen(false, 5.0F).has_value());
}

TEST_F(GreatFoeTest, WhatTheSelectedMenWereSentAgainstComesFirst) {
  auto* barracks = make_unit(30.0F, 2, Game::Units::SpawnType::Barracks);
  barracks->add_component<Engine::Core::BuildingComponent>();
  auto* rival = make_rival(20.0F);
  for (int i = 0; i < 3; ++i) {
    send(troops(19.0F, 1, Game::Units::SpawnType::Swordsman), rival);
  }
  auto* chosen = troops(28.0F, 1, Game::Units::SpawnType::Swordsman);
  send(chosen, barracks);
  EXPECT_EQ(seen(false)->id, rival->get_id());
  m_selection = {chosen->get_id()};
  EXPECT_EQ(seen(false)->id, barracks->get_id());
}

TEST_F(GreatFoeTest, TheDragonOutranksEverybodyAndShowsWhereHeChanges) {
  auto* rival = make_rival(20.0F);
  send(troops(19.0F, 1, Game::Units::SpawnType::Swordsman), rival);
  auto* dragon = make_unit(40.0F, 2, Game::Units::SpawnType::IronDragon);
  dragon->add_component<Engine::Core::UndeadComponent>()->warden_phase = 2;
  ASSERT_TRUE(seen(false).has_value());
  EXPECT_EQ(seen(false)->id, dragon->get_id());
  EXPECT_EQ(seen(false)->phase, 2);
  EXPECT_EQ(seen(false)->joints.size(), 2U);
}

TEST(CommanderEpithetTest, EveryCommanderInTheCatalogueHasOne) {
  for (auto const& definition : Game::Units::all_commander_definitions()) {
    EXPECT_STRNE(Game::Units::commander_epithet(definition.id), "") << definition.id;
  }
  EXPECT_STREQ(Game::Units::commander_epithet("nobody"), "");
}
