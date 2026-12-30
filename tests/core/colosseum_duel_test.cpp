#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <vector>

#include "game/command/command_queue.h"
#include "game/command/commander_input.h"
#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_structures.h"
#include "game/core/duellist.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/navigation/walkability.h"
#include "game/util/planar_math.h"
#include "tests/core/campaign_playthrough_harness.h"

namespace {

using namespace Engine::Core;
using Frame = Game::Command::CommanderInputFrame;
using Game::Command::CommanderAction;

// The mission as it ships, with a script in the player's place.
class ColosseumDuel : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(
        m_mission.load_file(QStringLiteral("assets/missions/colosseum_duels.json")))
        << m_mission.error().toStdString();
    ASSERT_FALSE(m_mission.commander().empty());
    m_player = m_mission.commander().front();
    act(CommanderAction::EnterControl, 0.0F);
  }

  void act(CommanderAction action, float view_yaw) {
    m_mission.session().commands().log().submit(
        Game::Command::Source::LocalPlayer,
        Playthrough::k_local_owner,
        Game::Command::CommanderActionRecord{.action = action, .view_yaw = view_yaw});
  }

  void steer(Frame frame) {
    frame.commander = m_player;
    frame.sequence = ++m_sequence;
    m_mission.session().commands().log().submit(
        Game::Command::Source::LocalPlayer, Playthrough::k_local_owner, frame);
  }

  template <typename Component>
  auto of(EntityID id) -> Component* {
    return m_mission.world().try_get<Component>(id);
  }

  auto challenger() -> EntityID {
    auto const rivals = m_mission.enemy_commanders();
    return rivals.empty() ? NULL_ENTITY : rivals.front();
  }

  auto at(EntityID id) -> Game::Systems::PlanarPoint {
    auto const& position = of<TransformComponent>(id)->position;
    return {.x = position.x, .z = position.z};
  }

  // How far the doors nearest to him stand open, and how far off they are.
  struct Doors {
    float away{std::numeric_limits<float>::max()};
    float open{0.0F};
  };
  auto nearest_doors(EntityID id) -> Doors {
    Doors nearest;
    for (auto [gate, doors, transform] :
         m_mission.world().view<const GateComponent, const TransformComponent>()) {
      Game::Systems::PlanarPoint const here{.x = transform.position.x,
                                            .z = transform.position.z};
      float const away = Game::Systems::planar_length(at(id) - here);
      if (away < nearest.away) {
        nearest = {.away = away, .open = doors.open_amount};
      }
    }
    return nearest;
  }

  Playthrough::Mission m_mission;
  EntityID m_player{NULL_ENTITY};
  std::uint64_t m_sequence{0};
};

} // namespace

TEST_F(ColosseumDuel, EveryChampionWalksInThroughOpenDoorsAndSalutesHisMan) {
  struct Entry {
    EntityID champion{NULL_ENTITY};
    float set_out{0.0F};
    float open_when_he_passed{1.0F};
    float stopped_from_mark{99.0F};
    float turned_from_player{180.0F};
    std::vector<DuelStance> stances;
  };
  std::vector<Entry> entries;
  m_mission.set_step_observer([&](Playthrough::Mission&, float) {
    steer({});
    auto const he = challenger();
    if (he == NULL_ENTITY) {
      return;
    }
    auto* duellist = of<DuellistComponent>(he);
    ASSERT_NE(duellist, nullptr);
    if (entries.empty() || entries.back().champion != he) {
      entries.push_back(
          {.champion = he, .set_out = Game::Systems::planar_length(at(he))});
    }
    auto& entry = entries.back();
    if (entry.stances.empty() || entry.stances.back() != duellist->stance) {
      entry.stances.push_back(duellist->stance);
    }
    auto const doors = nearest_doors(he);
    if (doors.away < 0.6F) {
      entry.open_when_he_passed = std::min(entry.open_when_he_passed, doors.open);
    }
    if (duellist->stance == DuelStance::Salute) {
      auto const mark =
          Game::Systems::PlanarPoint{.x = duellist->mark_x, .z = duellist->mark_z};
      entry.stopped_from_mark = Game::Systems::planar_length(mark - at(he));
      auto const way = at(m_player) - at(he);
      entry.turned_from_player = std::abs(Game::Systems::signed_yaw_delta(
          of<TransformComponent>(he)->rotation.y,
          Game::Systems::yaw_degrees_from_direction(way.x, way.z)));
    }
    if (duellist->stance == DuelStance::Measure) {
      of<UnitComponent>(he)->health = 0;
    }
  });
  (void)m_mission.run({}, 150.0F);

  EXPECT_EQ(m_mission.outcome(), "victory");
  ASSERT_EQ(entries.size(), 3U);
  for (auto const& entry : entries) {
    SCOPED_TRACE(&entry - entries.data());
    EXPECT_GT(entry.set_out, 24.0F) << "he appeared out of thin air on the sand";
    EXPECT_GT(entry.open_when_he_passed, 0.8F) << "he walked through shut doors";
    EXPECT_LT(entry.stopped_from_mark, 0.6F);
    EXPECT_LT(entry.turned_from_player, 5.0F);
    ASSERT_GE(entry.stances.size(), 3U);
    EXPECT_EQ(entry.stances[0], DuelStance::Entrance);
    EXPECT_EQ(entry.stances[1], DuelStance::Salute);
    EXPECT_EQ(entry.stances[2], DuelStance::Measure);
  }
}

TEST_F(ColosseumDuel, ABoutSavedHalfWayIsFoughtOnAfterTheLoad) {
  int struck = 0;
  std::uint8_t stroke = 0;
  m_mission.set_step_observer([&](Playthrough::Mission&, float) {
    steer({});
    if (auto* mine = of<UnitComponent>(m_player); mine != nullptr) {
      mine->health = mine->max_health;
    }
    auto const he = challenger();
    auto const* action =
        he == NULL_ENTITY ? nullptr : of<RpgCommanderActionComponent>(he);
    if (action != nullptr && action->melee_attack_sequence != stroke) {
      stroke = action->melee_attack_sequence;
      ++struck;
    }
  });
  (void)m_mission.run({}, 25.0F);
  auto const he = challenger();
  ASSERT_NE(he, NULL_ENTITY);
  ASSERT_GT(struck, 0) << "the bout had not begun";
  of<UnitComponent>(he)->health /= 2;
  auto const before = *of<DuellistComponent>(he);
  auto const health = of<UnitComponent>(he)->health;
  auto const stood = at(he);
  ASSERT_TRUE(before.on_guard());

  m_mission.save_and_reload();

  ASSERT_EQ(challenger(), he);
  auto const* after = of<DuellistComponent>(he);
  ASSERT_NE(after, nullptr) << "he came back as an ordinary commander";
  EXPECT_EQ(after->stance, before.stance);
  EXPECT_EQ(after->beat, before.beat);
  EXPECT_EQ(of<UnitComponent>(he)->health, health);
  EXPECT_LT(Game::Systems::planar_length(at(he) - stood), 0.01F);

  // He fights on, falls, and the next one walks in as if nothing had happened.
  act(CommanderAction::EnterControl, 0.0F);
  struck = 0;
  (void)m_mission.run({}, m_mission.seconds() + 12.0F);
  EXPECT_GE(struck, 2) << "he stood about after the load";
  of<UnitComponent>(he)->health = 0;
  (void)m_mission.run({}, m_mission.seconds() + 25.0F);
  EXPECT_EQ(m_mission.waves_cleared(), 1);
  auto const next = challenger();
  ASSERT_NE(next, NULL_ENTITY);
  EXPECT_NE(next, he);
  EXPECT_NE(of<DuellistComponent>(next), nullptr);
}

TEST_F(ColosseumDuel, AManWhoNeverLetsUpIsAnsweredAndCannotDriveHimIntoAWall) {
  struct Tally {
    int guards = 0;
    int blows = 0;
    int wounds = 0;
    bool guarding = false;
    std::uint8_t stroke = 0;
    int health = 0;
  } his;
  int scipio_hurt = 0;
  int in_a_wall = 0;
  float next_blow = 0.0F;
  float fought = 0.0F;
  bool looked = false;
  m_mission.set_step_observer([&](Playthrough::Mission&, float dt) {
    auto const he = challenger();
    if (he == NULL_ENTITY || !of<DuellistComponent>(he)->on_guard()) {
      steer({});
      return;
    }
    fought += dt;
    auto* mine = of<UnitComponent>(m_player);
    scipio_hurt += mine->health < mine->max_health ? 1 : 0;
    mine->health = mine->max_health;
    auto* theirs = of<UnitComponent>(he);
    his.wounds += his.health > theirs->health ? 1 : 0;
    his.health = theirs->health = theirs->max_health;
    auto const* guard = of<CommanderGuardComponent>(he);
    bool const guarding = guard != nullptr && guard->active;
    his.guards += guarding && !his.guarding ? 1 : 0;
    his.guarding = guarding;
    if (auto const* action = of<RpgCommanderActionComponent>(he);
        action != nullptr && action->melee_attack_sequence != his.stroke) {
      his.stroke = action->melee_attack_sequence;
      ++his.blows;
    }
    auto const here = at(he);
    in_a_wall +=
        Game::Systems::Walkability::can_stand(
            {here.x, 0.0F, here.z},
            Game::Systems::motor_profile_for(*m_mission.world().get_entity(he)))
            ? 0
            : 1;

    auto const way = at(he) - at(m_player);
    float const gap = Game::Systems::planar_length(way);
    Frame frame;
    frame.view_yaw = Game::Systems::yaw_degrees_from_direction(way.x, way.z);
    if (!looked) {
      act(CommanderAction::ToggleLockOn, frame.view_yaw);
      looked = true;
    }
    frame.set(Frame::Forward, gap > 1.1F);
    next_blow -= dt;
    if (gap < 1.8F && next_blow <= 0.0F) {
      frame.set(Frame::PrimaryPressed, true);
      frame.set(Frame::PrimaryHeld, true);
      next_blow = 0.2F;
    }
    steer(frame);
  });
  (void)m_mission.run({}, 75.0F);

  ASSERT_GT(fought, 40.0F);
  EXPECT_GE(his.guards, 3) << "he never covered himself";
  EXPECT_GE(his.blows, 8) << "he let himself be driven round the arena";
  EXPECT_GE(his.wounds, 5) << "nothing got through to him";
  EXPECT_GE(scipio_hurt, 3) << "his blows never landed";
  EXPECT_EQ(in_a_wall, 0)
      << "he was knocked into the masonry, where no step of his counts";
}
