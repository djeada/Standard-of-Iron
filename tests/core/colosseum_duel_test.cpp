#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <vector>

#include "game/command/command_queue.h"
#include "game/command/commander_input.h"
#include "game/commander/rampage_system.h"
#include "game/core/arena_entrant.h"
#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_structures.h"
#include "game/core/duellist.h"
#include "game/core/height_over_ground.h"
#include "game/core/own_strength.h"
#include "game/core/rampager.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/owner_registry.h"
#include "game/units/combat_role.h"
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

  // Everybody alive who has come to kill him.
  auto enemies() -> std::vector<EntityID> {
    std::vector<EntityID> found;
    auto const& owners = m_mission.session().owners();
    for (auto [id, unit] : m_mission.world().view<const UnitComponent>()) {
      if (unit.health > 0 && Game::Units::is_combatant_spawn(unit.spawn_type) &&
          owners.are_enemies(unit.owner_id, Playthrough::k_local_owner)) {
        found.push_back(id);
      }
    }
    return found;
  }

  // Runs the mission on until this bout is under way, with everybody before it beaten.
  void skip_to_bout(int bout) {
    m_mission.set_step_observer([this, bout](Playthrough::Mission& mission, float) {
      steer({});
      if (mission.waves_cleared() < bout - 1) {
        for (auto const id : enemies()) {
          of<UnitComponent>(id)->health = 0;
        }
      }
    });
    auto const patience = m_mission.seconds() + 120.0F;
    while (m_mission.outcome().isEmpty() && m_mission.seconds() < patience &&
           (m_mission.waves_cleared() < bout - 1 || enemies().empty())) {
      (void)m_mission.run({}, m_mission.seconds() + 0.25F);
    }
    ASSERT_TRUE(m_mission.outcome().isEmpty()) << m_mission.outcome().toStdString();
    ASSERT_EQ(m_mission.waves_cleared(), bout - 1);
    ASSERT_FALSE(enemies().empty());
  }

  // Puts Scipio on the benches of the stands, out of reach of anybody who stays below.
  void put_him_on_the_stands() {
    auto* transform = of<TransformComponent>(m_player);
    transform->position.x = 14.0F;
    transform->position.z = -20.0F;
    float const bench =
        Game::Systems::LedGround::building_elevation(14.0F, -20.0F, 30.0F);
    ASSERT_GT(bench, 2.0F) << "there are no stands here";
    of<CommanderComponent>(m_player)->jump_height_offset = bench;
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

  void defeat_scipio(int bout) {
    ASSERT_NO_FATAL_FAILURE(skip_to_bout(bout));
    (void)m_mission.run({}, m_mission.seconds() + 5.0F);
    of<UnitComponent>(m_player)->health = 0;
    m_mission.set_step_observer({});
  }

  void check_entrances(int champions);
  void check_stands(int bouts);
  void check_gateway(int bouts);
  void check_outside(int bouts);

  Playthrough::Mission m_mission;
  EntityID m_player{NULL_ENTITY};
  std::uint64_t m_sequence{0};
};

} // namespace

void ColosseumDuel::check_entrances(int champions) {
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
    if (he == NULL_ENTITY || (champions == 1 && m_mission.waves_cleared() > 0)) {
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
      for (auto const id : enemies()) {
        of<UnitComponent>(id)->health = 0;
      }
    }
  });
  if (champions == 1) {
    // Stop after the first salute and defeat, before the next entrance.
    for (int step = 1; step <= 110 && m_mission.waves_cleared() == 0; ++step) {
      (void)m_mission.run({}, static_cast<float>(step));
    }
  } else {
    (void)m_mission.run({}, 110.0F);
  }

  EXPECT_EQ(m_mission.waves_cleared(), champions);
  ASSERT_EQ(entries.size(), static_cast<std::size_t>(champions));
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

TEST_F(ColosseumDuel, FirstChampionEntersThroughOpenDoorsAndSalutes) {
  check_entrances(1);
}

TEST_F(ColosseumDuel, EveryChampionWalksInThroughOpenDoorsAndSalutesHisMan) {
  check_entrances(3);
}

TEST_F(ColosseumDuel, NobodyPinsAChampionInTheGateHeComesThrough) {
  float deepest = 0.0F;
  float next_blow = 0.0F;
  float waited = 0.0F;
  bool out = false;
  m_mission.set_step_observer([&](Playthrough::Mission&, float dt) {
    auto* mine = of<UnitComponent>(m_player);
    mine->health = mine->max_health;
    auto const he = challenger();
    if (he == NULL_ENTITY) {
      steer({});
      return;
    }
    // Scipio waits for him behind the doors and hacks at him as he comes.
    if (waited == 0.0F) {
      auto& mine_at = of<TransformComponent>(m_player)->position;
      mine_at.x = 0.0F;
      mine_at.z = 24.0F;
    }
    waited += dt;
    out = out || at(he).z < 17.0F;
    deepest = out ? std::max(deepest, at(he).z) : deepest;
    auto const way = at(he) - at(m_player);
    Frame frame;
    frame.view_yaw = Game::Systems::yaw_degrees_from_direction(way.x, way.z);
    frame.set(Frame::Forward, true);
    next_blow -= dt;
    if (Game::Systems::planar_length(way) < 1.8F && next_blow <= 0.0F) {
      frame.set(Frame::PrimaryPressed, true);
      frame.set(Frame::PrimaryHeld, true);
      next_blow = 0.3F;
    }
    if (!out) {
      EXPECT_LT(waited, 9.0F) << "he is stuck in his gate at z " << at(he).z;
    }
    steer(frame);
  });
  (void)m_mission.run({}, 40.0F);
  EXPECT_TRUE(out) << "he never came out onto the sand";
  EXPECT_LT(deepest, 21.0F) << "he was driven back up the passage";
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

TEST_F(ColosseumDuel, HannibalAndHisElephantsEachHaveAGateOfTheirOwn) {
  struct Beast {
    EntityID id{NULL_ENTITY};
    Game::Systems::PlanarPoint from;
    float open_when_it_passed{1.0F};
    float came_as_near_as{99.0F};
  };
  ASSERT_NO_FATAL_FAILURE(skip_to_bout(3));
  std::vector<Beast> beasts;
  auto const all = enemies();
  EXPECT_EQ(all.size(), 3U);
  for (auto const id : all) {
    if (of<UnitComponent>(id)->spawn_type == Game::Units::SpawnType::Elephant) {
      beasts.push_back({.id = id, .from = at(id)});
    }
  }
  ASSERT_EQ(beasts.size(), 2U);
  m_mission.set_step_observer([&](Playthrough::Mission&, float) {
    steer({});
    auto* mine = of<UnitComponent>(m_player);
    mine->health = mine->max_health;
    for (auto& beast : beasts) {
      if (auto const doors = nearest_doors(beast.id); doors.away < 0.6F) {
        beast.open_when_it_passed = std::min(beast.open_when_it_passed, doors.open);
      }
      beast.came_as_near_as =
          std::min(beast.came_as_near_as,
                   Game::Systems::planar_length(at(beast.id) - at(m_player)));
    }
  });
  (void)m_mission.run({}, m_mission.seconds() + 20.0F);

  auto const he = challenger();
  ASSERT_NE(he, NULL_ENTITY);
  EXPECT_NE(of<DuellistComponent>(he), nullptr);
  EXPECT_GT(Game::Systems::planar_length(beasts[0].from - beasts[1].from), 40.0F)
      << "they came in by the same gate";
  for (auto const& beast : beasts) {
    SCOPED_TRACE(&beast - beasts.data());
    EXPECT_GT(Game::Systems::planar_length(beast.from), 23.0F);
    EXPECT_GT(beast.open_when_it_passed, 0.8F);
    EXPECT_LT(beast.came_as_near_as, 4.5F) << "it never went for him";
    EXPECT_EQ(of<DuellistComponent>(beast.id), nullptr);
    EXPECT_FALSE(m_mission.world().has<ArenaEntrantComponent>(beast.id));
  }
}

TEST_F(ColosseumDuel, TheLastBoutIsAgainstTheDead) {
  ASSERT_NO_FATAL_FAILURE(skip_to_bout(4));
  std::map<Game::Units::SpawnType, int> there;
  for (auto const id : enemies()) {
    auto const* unit = of<UnitComponent>(id);
    ++there[unit->spawn_type];
    EXPECT_NE(of<UndeadComponent>(id), nullptr);
    if (unit->spawn_type != Game::Units::SpawnType::GravePriest) {
      EXPECT_EQ(unit->render_individuals_per_unit_override, 1);
    }
  }
  EXPECT_EQ(there[Game::Units::SpawnType::SkeletonSwordsman], 10);
  EXPECT_EQ(there[Game::Units::SpawnType::SkeletonArcher], 5);
  EXPECT_EQ(there[Game::Units::SpawnType::GravePriest], 3);
  EXPECT_NE(m_mission.outcome(), "victory");
  for (auto const id : enemies()) {
    of<UnitComponent>(id)->health = 0;
  }
  (void)m_mission.run({}, m_mission.seconds() + 8.0F);
  EXPECT_EQ(m_mission.outcome(), "victory");
}

void ColosseumDuel::check_stands(int bouts) {
  for (int bout = 1; bout <= bouts; ++bout) {
    SCOPED_TRACE(bout);
    ASSERT_NO_FATAL_FAILURE(skip_to_bout(bout));
    (void)m_mission.run({}, m_mission.seconds() + 12.0F);
    put_him_on_the_stands();
    int wounds = 0;
    float highest = 0.0F;
    m_mission.set_step_observer([&](Playthrough::Mission& mission, float) {
      steer({});
      auto* mine = of<UnitComponent>(m_player);
      wounds += mine->health < mine->max_health ? 1 : 0;
      mine->health = mine->max_health;
      for (auto const id : enemies()) {
        highest = std::max(highest, height_over_ground(mission.world().registry(), id));
      }
    });
    (void)m_mission.run({}, m_mission.seconds() + 25.0F);
    EXPECT_GE(wounds, 2) << "they left him alone up there";
    bool const shoots = bout == 2;
    EXPECT_EQ(highest > 2.0F, !shoots)
        << (shoots ? "an archer has no need to climb" : "nobody climbed after him");
    // Back on the sand, for the next bout.
    of<CommanderComponent>(m_player)->jump_height_offset = 0.0F;
    of<TransformComponent>(m_player)->position.x = 0.0F;
    of<TransformComponent>(m_player)->position.z = 0.0F;
  }
}

TEST_F(ColosseumDuel, FirstChallengerFollowsOntoTheStands) {
  check_stands(1);
}

TEST_F(ColosseumDuel, NobodyIsSafeFromThemOnTheStands) {
  check_stands(4);
}

void ColosseumDuel::check_gateway(int bouts) {
  for (int bout = 1; bout <= bouts; ++bout) {
    SCOPED_TRACE(bout);
    ASSERT_NO_FATAL_FAILURE(skip_to_bout(bout));
    (void)m_mission.run({}, m_mission.seconds() + 12.0F);
    // Between the walls of a gateway, as deep as he can go.
    of<TransformComponent>(m_player)->position.x = 0.0F;
    of<TransformComponent>(m_player)->position.z = 24.3F;
    int wounds = 0;
    m_mission.set_step_observer([&](Playthrough::Mission&, float) {
      steer({});
      auto* mine = of<UnitComponent>(m_player);
      wounds += mine->health < mine->max_health ? 1 : 0;
      mine->health = mine->max_health;
    });
    (void)m_mission.run({}, m_mission.seconds() + 25.0F);
    EXPECT_GE(wounds, 2) << "they left him alone in there";
    of<TransformComponent>(m_player)->position.z = 0.0F;
    wounds = 0;
    (void)m_mission.run({}, m_mission.seconds() + 14.0F);
    EXPECT_GE(wounds, 1) << "they stayed behind in the gateway";
  }
}

TEST_F(ColosseumDuel, FirstChallengerFightsInTheGatewayAndReturns) {
  check_gateway(1);
}

TEST_F(ColosseumDuel, NorWithHisBackToAGate) {
  check_gateway(4);
}

void ColosseumDuel::check_outside(int bouts) {
  for (int bout = 1; bout <= bouts; ++bout) {
    SCOPED_TRACE(bout);
    ASSERT_NO_FATAL_FAILURE(skip_to_bout(bout));
    (void)m_mission.run({}, m_mission.seconds() + 12.0F);
    // He goes over the top of the stands and away.
    of<TransformComponent>(m_player)->position.x = 20.0F;
    of<TransformComponent>(m_player)->position.z = -42.0F;
    int wounds = 0;
    m_mission.set_step_observer([&](Playthrough::Mission&, float) {
      steer({});
      auto* mine = of<UnitComponent>(m_player);
      wounds += mine->health < mine->max_health ? 1 : 0;
      mine->health = mine->max_health;
    });
    (void)m_mission.run({}, m_mission.seconds() + 32.0F);
    EXPECT_GE(wounds, 2) << "he got away from them";

    of<TransformComponent>(m_player)->position.x = 0.0F;
    of<TransformComponent>(m_player)->position.z = 0.0F;
    // The short check ends as soon as the first challenger is back on the
    // sand. Keep the four-bout playthrough on its original timeline.
    constexpr float k_inside = 24.0F;
    const float deadline = m_mission.seconds() + 45.0F;
    if (bouts == 1) {
      auto const rival = challenger();
      ASSERT_NE(rival, NULL_ENTITY);
      while (m_mission.outcome().isEmpty() && m_mission.seconds() < deadline &&
             challenger() == rival &&
             Game::Systems::planar_length(at(rival)) >= k_inside) {
        (void)m_mission.run({}, std::min(deadline, m_mission.seconds() + 1.0F));
      }
      ASSERT_EQ(challenger(), rival);
    } else {
      (void)m_mission.run({}, deadline);
    }
    for (auto const id : enemies()) {
      if (Game::Systems::has_soft_body(*of<UnitComponent>(id))) {
        EXPECT_LT(Game::Systems::planar_length(at(id)), k_inside)
            << "one of them never found the way in again";
      }
    }
  }
}

TEST_F(ColosseumDuel, FirstChallengerPursuesOutsideAndComesBack) {
  check_outside(1);
}

TEST_F(ColosseumDuel, NorOutsideAndTheyComeInAgainByTheGates) {
  check_outside(4);
}

TEST_F(ColosseumDuel, TheMissionSaysHowHardAFighterHits) {
  ASSERT_NO_FATAL_FAILURE(skip_to_bout(3));
  (void)m_mission.run({}, m_mission.seconds() + 2.0F);
  // An aura or a new level of his kind must not put it back.
  for (auto const id : enemies()) {
    auto const* own = of<OwnStrengthComponent>(id);
    ASSERT_NE(own, nullptr);
    EXPECT_EQ(of<AttackComponent>(id)->melee_damage, own->damage);
  }
}

TEST_F(ColosseumDuel, TheDeadStartTheirRampageWhenScipioFalls) {
  ASSERT_NO_FATAL_FAILURE(defeat_scipio(4));
  auto& world = m_mission.world();
  for (int tick = 0; tick < 5 * 60; ++tick) {
    world.update(1.0F / 60.0F);
    if (Game::Commander::the_dead_run_amok(world)) {
      EXPECT_TRUE(Game::Commander::scene_of_the_rampage(world, {}).has_value());
      return;
    }
  }
  FAIL() << "The dead never turned on the spectators";
}

TEST_F(ColosseumDuel, OnceScipioHasFallenTheDeadGoForThePublic) {
  ASSERT_NO_FATAL_FAILURE(defeat_scipio(4));
  auto& world = m_mission.world();
  // The mission is over, but not for them.
  for (int tick = 0; tick < 40 * 60; ++tick) {
    world.update(1.0F / 60.0F);
  }
  int up_there = 0;
  int blows = 0;
  for (auto const id : enemies()) {
    up_there += height_over_ground(world.registry(), id) > 1.3F ? 1 : 0;
    auto const* rage = of<RampagerComponent>(id);
    blows += rage != nullptr ? rage->blows : 0;
  }
  EXPECT_GE(up_there, 12);
  EXPECT_GE(blows, 40);
  EXPECT_TRUE(Game::Commander::the_dead_run_amok(world));
  auto const scene = Game::Commander::scene_of_the_rampage(world, {});
  ASSERT_TRUE(scene.has_value());
  EXPECT_GT(scene->place.y(), 1.0F) << "the lens looks at the empty sand";
}

TEST_F(ColosseumDuel, TheirChampionsLeaveThePublicAlone) {
  ASSERT_NO_FATAL_FAILURE(defeat_scipio(3));
  auto& world = m_mission.world();
  for (int tick = 0; tick < 10 * 60; ++tick) {
    world.update(1.0F / 60.0F);
  }
  EXPECT_FALSE(Game::Commander::the_dead_run_amok(world));
}
