#include <algorithm>
#include <cmath>
#include <functional>
#include <gtest/gtest.h>
#include <vector>

#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/mission/mission_haunting.h"
#include "game/systems/combat_system/damage_application.h"
#include "game/systems/undead_awakening_system.h"
#include "tests/core/campaign_playthrough_harness.h"

namespace {

using namespace Engine::Core;

// The authored officer of the Iron Sepulcher, hurried along.
class MissionHauntingTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_mission.load_file("assets/missions/iron_sepulcher_watch.json"))
        << m_mission.error().toStdString();
    ASSERT_FALSE(m_mission.commander().empty());
    commander<CommanderComponent>()->fpv_controlled = true;
    auto const& authored = m_mission.campaign().current_mission_definition()->haunting;
    ASSERT_TRUE(authored.has_value());
    m_definition = *authored;
    m_definition.first_visit = 1.0F;
    m_definition.returns_after = 2.0F;
    m_definition.call_every = 4.0F;
    m_definition.reach_seconds = 3.0F;
    m_haunting.bind(m_definition, m_mission.world(), Playthrough::k_local_owner);
  }

  template <typename Component>
  auto commander() -> Component* {
    return m_mission.world().try_get<Component>(m_mission.commander().front());
  }

  void play(float seconds, const std::function<void()>& act = {}) {
    m_mission.set_step_observer([this, act](Playthrough::Mission&, float dt) {
      commander<UnitComponent>()->health = commander<UnitComponent>()->max_health;
      auto const update = m_haunting.advance(dt);
      if (!update.announcement.isEmpty()) {
        m_heard.append(update.announcement);
      }
      m_gold += update.gold;
      if (act) {
        act();
      }
    });
    (void)m_mission.run({}, m_mission.seconds() + seconds);
  }

  void play_until_he_comes(int times) {
    for (int i = 0; i < 160 && heard(m_definition.arrives) < times; ++i) {
      play(0.25F);
    }
  }

  auto heard(const QString& line) const -> int {
    return static_cast<int>(m_heard.count(line));
  }

  auto caller_id() const -> EntityID {
    return static_cast<EntityID>(
        m_haunting.serialize()["caller_id"].toVariant().toULongLong());
  }

  auto caller() -> UnitComponent* {
    return m_mission.world().try_get<UnitComponent>(caller_id());
  }

  auto dead_companies() -> int {
    int count = 0;
    for (auto [id, unit] : m_mission.world().view<const UnitComponent>()) {
      (void)id;
      count += unit.owner_id == m_definition.owner_id && unit.health > 0 ? 1 : 0;
    }
    return count;
  }

  void lose_a_man() {
    auto const squad = m_mission.army().front();
    auto* unit = m_mission.world().try_get<UnitComponent>(squad);
    unit->health = unit->max_health / 2;
  }

  Playthrough::Mission m_mission;
  Game::Mission::HauntingDefinition m_definition;
  Game::Mission::MissionHaunting m_haunting;
  QStringList m_heard;
  int m_gold = 0;
};

TEST_F(MissionHauntingTest, HeIsDrivenOffTwiceAndLiesStillTheThirdTime) {
  auto const outcome = m_mission.outcome();
  play_until_he_comes(1);
  for (std::size_t visit = 0; visit < m_definition.leaves_at.size(); ++visit) {
    ASSERT_NE(caller(), nullptr);
    EXPECT_EQ(caller()->owner_id, m_definition.owner_id);
    if (visit == 0) {
      using Game::Systems::Combat::apply_unit_damage;
      auto* body = m_mission.world().get_entity(caller_id());
      auto const mark = [&](EntityID by) {
        return apply_unit_damage(&m_mission.world(), body, 100, by, {}).applied_damage;
      };
      EXPECT_LT(mark(m_mission.army().front()) * 5, mark(m_mission.commander().front()))
          << "he is the commander's to put down, not the squads'";
    }
    int const wounded = static_cast<int>(static_cast<float>(m_definition.health) *
                                         m_definition.leaves_at[visit]) -
                        1;
    caller()->health = wounded;
    play(0.25F);
    EXPECT_EQ(caller(), nullptr) << "beaten for now, he goes at once";
    play_until_he_comes(static_cast<int>(visit) + 2);
    ASSERT_NE(caller(), nullptr);
    EXPECT_LE(caller()->health, wounded) << "he does not heal in the dark";
  }
  EXPECT_EQ(heard(m_definition.leaves), 2);
  EXPECT_EQ(heard(m_definition.arrives), 3);
  EXPECT_EQ(m_gold, 0);
  ASSERT_NE(caller(), nullptr);
  caller()->health = 0;
  play(2.0F);
  EXPECT_EQ(heard(m_definition.ends), 1);
  EXPECT_EQ(m_gold, m_definition.gold);
  lose_a_man();
  play(12.0F);
  EXPECT_EQ(heard(m_definition.called), 0) << "nobody is left to call the names";
  EXPECT_TRUE(m_haunting.status().isEmpty());
  EXPECT_EQ(m_mission.outcome(), outcome) << "he decides nothing but the night";
}

TEST_F(MissionHauntingTest, TheArmyCanWoundHimButOnlyFabiusCanFinishHim) {
  using Game::Systems::Combat::apply_unit_damage;
  commander<CommanderComponent>()->fpv_controlled = false;
  EXPECT_EQ(m_haunting.advance(1.0F).announcement, m_definition.arrives);
  ASSERT_NE(caller(), nullptr);
  auto* body = m_mission.world().get_entity(caller_id());
  auto const hit = [&](EntityID by) {
    return apply_unit_damage(&m_mission.world(), body, 100, by, {});
  };
  caller()->health = 4;
  EXPECT_EQ(hit(m_mission.army().front()).new_health, 1);
  EXPECT_EQ(hit(m_mission.army().front()).applied_damage, 0);
  EXPECT_TRUE(hit(m_mission.commander().front()).killed);
  auto const update = m_haunting.advance(0.1F);
  EXPECT_EQ(update.gold, m_definition.gold);
  EXPECT_EQ(update.announcement, m_definition.ends);
  EXPECT_EQ(m_haunting.advance(1.0F).gold, 0);
}

TEST_F(MissionHauntingTest, OnlyOneRecallOfTheDragonsFallenGuardEvenAcrossASave) {
  auto& world = m_mission.world();
  auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  ASSERT_NE(undead, nullptr);
  auto const shrine = QStringLiteral("shrine_sentinels");
  auto const spot = undead->shrine_world_position(shrine);
  auto* at = commander<TransformComponent>();
  at->position.x = spot.x();
  at->position.z = spot.z();
  undead->update(&world, 0.1F);
  for (auto [id, unit] : world.view<UnitComponent>()) {
    (void)id;
    if (unit.owner_id == m_definition.owner_id &&
        Game::Units::is_combatant_spawn(unit.spawn_type)) {
      unit.health = 0;
    }
  }
  undead->update(&world, 0.1F);
  undead->update(&world, 9.0F);
  ASSERT_EQ(undead->dragon_shrine(world, m_definition.owner_id), shrine);

  // The dragon summons him early, even while the player is issuing orders.
  commander<CommanderComponent>()->fpv_controlled = false;
  (void)m_haunting.advance(0.1F);
  ASSERT_NE(caller(), nullptr);
  (void)m_haunting.advance(4.0F);
  auto const saved = m_haunting.serialize();
  EXPECT_DOUBLE_EQ(saved["recall_clock"].toDouble(), 6.0);
  int const before = dead_companies();
  m_haunting.restore(saved);
  (void)m_haunting.advance(6.1F);
  EXPECT_EQ(dead_companies(), before + 2);
  m_haunting.restore(m_haunting.serialize());
  (void)m_haunting.advance(12.0F);
  EXPECT_EQ(dead_companies(), before + 2);
}

TEST_F(MissionHauntingTest, ANameCalledRisesUnlessTheCommanderReachesTheBody) {
  play(2.0F);
  lose_a_man();
  auto const squad = m_mission.army().front();
  auto const at = m_mission.world().try_get<TransformComponent>(squad)->position;
  auto stand_off = [this, at] {
    auto* place = commander<TransformComponent>();
    place->position.x = at.x + 14.0F;
    place->position.z = at.z;
  };
  play(0.5F, stand_off);
  for (int i = 0; i < 12 && heard(m_definition.called) == 0; ++i) {
    play(0.5F, stand_off);
  }
  ASSERT_EQ(heard(m_definition.called), 1);

  // The clock and the place outlive a save.
  auto const saved = m_haunting.serialize();
  Game::Mission::MissionHaunting loaded;
  loaded.bind(m_definition, m_mission.world(), Playthrough::k_local_owner);
  loaded.restore(saved);
  EXPECT_EQ(loaded.status(), m_haunting.status());

  int const before = dead_companies();
  commander<CommanderComponent>()->fpv_controlled = false;
  play(3.5F, stand_off);
  EXPECT_EQ(heard(m_definition.answers), 1);
  EXPECT_GE(dead_companies(), before + 1);
  bool found = false;
  for (auto [id, unit, look] :
       m_mission.world().view<const UnitComponent, const RenderableComponent>()) {
    (void)id;
    if (unit.owner_id == m_definition.owner_id &&
        look.uniform_owner_id == Playthrough::k_local_owner) {
      EXPECT_TRUE(
          look.renderer_id.starts_with("troops/iron_sepulcher/skeleton_legionary"));
      found = true;
    }
  }
  EXPECT_TRUE(found);

  loaded.restore(saved);
  auto const grave = loaded.status().front().toMap();
  auto* place = commander<TransformComponent>();
  place->position.x = grave["x"].toFloat();
  place->position.z = grave["z"].toFloat();
  EXPECT_EQ(loaded.advance(0.1F).announcement, m_definition.laid_to_rest);
}

} // namespace
