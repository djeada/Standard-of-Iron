#include <gtest/gtest.h>

#include "app/commander/champion_foe.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/owner_registry.h"
#include "game/units/commander_catalog.h"
#include "game/units/commander_epithet.h"

namespace {

class ChampionFoeTest : public ::testing::Test {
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

  auto foe() -> std::optional<App::Core::ChampionFoe> {
    m_session.world().spatial_index().rebuild(m_session.world());
    return App::Core::find_champion_foe(m_session.world(), m_self->get_id());
  }

  Game::Session::SessionContext m_session;
  Game::Session::ScopedSession m_active{m_session};
  Engine::Core::Entity* m_self{nullptr};
  Engine::Core::RpgCommanderTargetComponent* m_targets{nullptr};
};

} // namespace

TEST_F(ChampionFoeTest, ARivalCommanderIsNamedWithHisEpithetAndLife) {
  auto* rival = make_rival(8.0F);
  rival->get_component<Engine::Core::CommanderComponent>()->posture = 25.0F;
  auto const seen = foe();
  ASSERT_TRUE(seen.has_value());
  EXPECT_EQ(seen->id, rival->get_id());
  EXPECT_EQ(seen->name, QStringLiteral("Hannibal Barca"));
  EXPECT_FALSE(seen->epithet.isEmpty());
  EXPECT_EQ(seen->health, 100);
  EXPECT_EQ(seen->max_health, 200);
  EXPECT_FLOAT_EQ(seen->poise, 0.75F);
  EXPECT_FLOAT_EQ(seen->distance, 8.0F);
}

TEST_F(ChampionFoeTest, OrdinaryTroopsFriendsAndDistantRivalsAreNotChampions) {
  make_unit(3.0F, 2, Game::Units::SpawnType::Swordsman);
  auto* friendly = make_unit(4.0F, 1, Game::Units::SpawnType::RomanVeteranConsul);
  friendly->add_component<Engine::Core::CommanderComponent>();
  make_rival(40.0F);
  EXPECT_FALSE(foe().has_value());
}

TEST_F(ChampionFoeTest, TheOneHeStruckOutranksANearerOne) {
  auto* struck = make_rival(12.0F);
  make_rival(5.0F);
  m_targets->recent_hit_target_id = struck->get_id();
  auto const seen = foe();
  ASSERT_TRUE(seen.has_value());
  EXPECT_EQ(seen->id, struck->get_id());
}

TEST_F(ChampionFoeTest, AFallenChampionKeepsHisNameAtNoHealth) {
  auto* rival = make_rival(3.0F);
  rival->get_component<Engine::Core::UnitComponent>()->health = 0;
  EXPECT_FALSE(foe().has_value()) << "a body he never fought is nobody's champion";
  m_targets->recent_hit_target_id = rival->get_id();
  auto const seen = foe();
  ASSERT_TRUE(seen.has_value());
  EXPECT_EQ(seen->health, 0);
}

TEST_F(ChampionFoeTest, AWarElephantCounts) {
  auto* elephant = make_unit(10.0F, 2, Game::Units::SpawnType::Elephant);
  auto const seen = foe();
  ASSERT_TRUE(seen.has_value());
  EXPECT_EQ(seen->id, elephant->get_id());
  EXPECT_LT(seen->poise, 0.0F) << "it has no guard to break";
}

TEST(CommanderEpithetTest, EveryCommanderInTheCatalogueHasOne) {
  for (auto const& definition : Game::Units::all_commander_definitions()) {
    EXPECT_STRNE(Game::Units::commander_epithet(definition.id), "") << definition.id;
  }
  EXPECT_STREQ(Game::Units::commander_epithet("nobody"), "");
}
