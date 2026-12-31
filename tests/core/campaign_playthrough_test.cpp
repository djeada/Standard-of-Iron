// Plays every campaign mission to its end with a scripted general (campaign_general.h)
// and no display. SOI_PLAYTHROUGH_NARRATE=1 prints the course of the battle.

#include <algorithm>
#include <cstdlib>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "game/core/wall_walk_geometry.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/systems/ai_system.h"
#include "game/systems/ai_system/ai_types.h"
#include "game/systems/default_content.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/undead_awakening_system.h"
#include "tests/core/campaign_general.h"
#include "tests/core/campaign_playthrough_harness.h"

namespace {

using namespace Playthrough;

constexpr char k_campaign[] = "second_punic_war";
constexpr float k_cap_seconds = 30.0F * 60.0F;

class CampaignPlaythroughTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::GlobalStatsRegistry::instance().clear();
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Map::VisibilityService::instance().reset();
    Game::Systems::GlobalStatsRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  static auto play(const char* mission_id, Plan plan) -> Report {
    Mission mission;
    if (!mission.load(QString::fromLatin1(k_campaign),
                      QString::fromLatin1(mission_id))) {
      ADD_FAILURE() << mission_id << " did not load: " << mission.error().toStdString();
      return {};
    }
    if (narrating()) {
      std::printf("== %s\n", mission_id);
    }
    Report report = mission.run(std::move(plan), k_cap_seconds);
    std::printf("[playthrough] %s %s\n", mission_id, report.line().c_str());
    std::printf("[playthrough] %s objectives: %s\n",
                mission_id,
                report.objectives.join(QStringLiteral(", ")).toStdString().c_str());
    return report;
  }

  static void expect_victory(const Report& report) {
    EXPECT_EQ(report.outcome.toStdString(), "victory")
        << report.line() << "\n defeat: " << report.defeat_description.toStdString();
    EXPECT_TRUE(report.defeat_rule.isEmpty()) << report.defeat_rule.toStdString();
  }
};

TEST_F(CampaignPlaythroughTest, BothBridgeArcherCompaniesCanManTheWallAtTheOpening) {
  Mission mission;
  ASSERT_TRUE(mission.load_file(
      QStringLiteral("assets/missions/hold_the_sepulcher_bridge.json")))
      << mission.error().toStdString();
  auto archers = mission.local_of_type({SpawnType::Archer});
  ASSERT_EQ(archers.size(), 2U);
  std::ranges::sort(archers, {}, [&](auto id) { return mission.position(id).x; });
  EXPECT_NEAR(mission.position(archers.front()).x, 31.0F, 0.5F);
  EXPECT_NEAR(mission.position(archers.back()).x, 65.0F, 0.5F);
  const auto spears = mission.local_of_type({SpawnType::Spearman});
  ASSERT_EQ(spears.size(), 2U);
  for (auto id : spears) {
    EXPECT_GT(mission.position(id).z, 61.0F);
  }
  // Descend via the camp-side ramps to man the two stretches beside the gate.
  constexpr G west{39.0F, 62.0F};
  constexpr G east{57.0F, 62.0F};
  mission.run({{.label = "man both walls",
                .act =
                    [&](Mission& m) {
                      EXPECT_TRUE(m.move({archers.front()}, west));
                      EXPECT_TRUE(m.move({archers.back()}, east));
                    },
                .next_due = 0.5F}},
              30.0F);
  auto& world = mission.world();
  for (auto id : archers) {
    auto const post = id == archers.front() ? west : east;
    auto const* movement = world.try_get<Engine::Core::MovementComponent>(id);
    auto const* ranks = world.try_get<Engine::Core::FormationPresentationComponent>(id);
    ASSERT_NE(movement, nullptr);
    ASSERT_NE(ranks, nullptr);
    EXPECT_FALSE(movement->get_sent_to());
    EXPECT_NEAR(mission.position(id).x, post.x, 0.5F);
    ASSERT_FALSE(ranks->soldiers.empty());
    for (auto const& man : ranks->soldiers) {
      ASSERT_TRUE(man.alive);
      EXPECT_GT(man.elevation, 3.0F) << man.slot_index;
      EXPECT_NEAR(man.world_z,
                  mission.to_world(post).z() + Game::Systems::WallWalk::k_deck_lane,
                  0.1F)
          << man.slot_index;
    }
  }
}

// The army stays at home until so many waves are broken.
auto home_until_cleared(int waves) {
  return [waves](Mission& m) -> std::optional<G> {
    return m.waves_cleared() < waves ? std::optional(m.home()) : std::nullopt;
  };
}

// Whoever is not across yet walks to the bank and boards the raft there.
auto ferry(std::function<bool(Mission&)> when,
           std::function<Ids(Mission&)> waiting,
           G bank) -> Step {
  return {"raft the army over",
          std::move(when),
          [waiting = std::move(waiting), bank](Mission& m) {
            constexpr float k_quay = 10.0F;
            const Ids everybody = waiting(m);
            const Ids there = m.near(everybody, bank, k_quay);
            m.move(m.idle(m.all_but(everybody, there)), bank);
            if (!there.empty()) {
              m.cross_by_raft(there);
            }
          },
          5.0F};
}

// Keep the watch on the walls while the legions intercept the opening assaults.
auto defend_the_city(int waves_before_sortie = 5) -> Plan {
  const auto legions = [](Mission& m) {
    Ids ids = m.army();
    std::erase_if(ids, [&](EntityID id) {
      return m.world()
          .get_entity(id)
          ->has_component<Engine::Core::GuardModeComponent>();
    });
    return ids;
  };
  const auto intercept = [waves_before_sortie](Mission& m) -> std::optional<G> {
    if (m.waves_cleared() >= waves_before_sortie) {
      return std::nullopt;
    }
    Ids attackers = m.enemy_troops();
    std::erase_if(attackers, [&](EntityID id) {
      return !m.world().has<Engine::Core::AssaultWaveComponent>(id);
    });
    const auto nearest = m.nearest(attackers, m.home());
    return nearest ? m.position(*nearest) : m.home();
  };
  return Plan{fill_the_ranks()} +
         general({.companies = legions, .waits_at = intercept, .home_guard = 0});
}

auto gather_quota(int wood, int stone, int iron) -> Step {
  auto assigned = std::make_shared<std::map<EntityID, std::string>>();
  return {
      "builders gather the road stores",
      always(),
      [wood, stone, iron, assigned](Mission& m) {
        using Game::Systems::ResourceType;
        struct Need {
          const char* product;
          double behind;
        };
        std::vector<Need> needs = {
            {"cut_tree", 1.0 - m.harvested(ResourceType::Wood) / double(wood)},
            {"collect_stone", 1.0 - m.harvested(ResourceType::Stone) / double(stone)},
            {"collect_iron_ore", 1.0 - m.harvested(ResourceType::Iron) / double(iron)}};
        std::stable_sort(needs.begin(), needs.end(), [](const Need& a, const Need& b) {
          return a.behind > b.behind;
        });
        const Ids builders = m.local_of_type({SpawnType::Builder});
        for (std::size_t i = 0; i < builders.size(); ++i) {

          const std::size_t pick = i < 2 ? 0 : std::min<std::size_t>(i - 1, 2);
          auto& current = (*assigned)[builders[i]];
          if (needs[pick].behind > 0.0 && current != needs[pick].product &&
              m.auto_gather({builders[i]}, needs[pick].product)) {
            current = needs[pick].product;
          }
        }
      },
      45.0F};
}

} // namespace

// The bridges lead to the hill fort. The river town lies beyond the eastern branch,
// which only a raft crosses.
TEST_F(CampaignPlaythroughTest, CrossingTheRhoneIsWinnable) {
  static constexpr G k_near_bank{450.0F, 231.0F};
  const auto over_there = [](Mission& m, EntityID id) {
    const G at = m.position(id);
    return at.x > 256.0F && at.z > 252.0F;
  };
  const auto landed = [=](Mission& m) {
    Ids ids = m.army();
    std::erase_if(ids, [&](EntityID id) { return !over_there(m, id); });
    return ids;
  };
  const auto waiting = [=](Mission& m) {
    Ids ids = m.army();
    std::ranges::copy(m.commander(), std::back_inserter(ids));
    std::erase_if(ids, [&](EntityID id) { return over_there(m, id); });
    return ids;
  };
  const auto fort_stands = [](Mission& m) {
    return m.commander_alive(2);
  };
  const auto fort_fallen = [](Mission& m) {
    return !m.commander_alive(2);
  };
  const auto army_is_over = once([=](Mission& m) {
    return fort_fallen(m) && landed(m).size() > waiting(m).size() * 4;
  });
  expect_victory(play(
      "crossing_the_rhone",
      Plan{fill_the_ranks(), ferry(fort_fallen, waiting, k_near_bank)} +
          general({.order = {2}, .home_guard = 0, .relief = 3}, fort_stands) +
          general({.order = {3}, .companies = landed, .home_guard = 0, .relief = 3},
                  army_is_over)));
}

TEST_F(CampaignPlaythroughTest, CrossingTheAlpsIsWinnable) {
  // Keep two companies at camp and send the rest up the passes in threes
  // so reinforcements reach the column before the final counterattack.
  expect_victory(play("crossing_the_alps",
                      Plan{fill_the_ranks(), gather_quota(400, 175, 135)} +
                          general({.order = {2, 3, 4}, .home_guard = 2, .relief = 3})));
}

TEST_F(CampaignPlaythroughTest, BattleOfTicinoIsWinnable) {
  expect_victory(
      play("battle_of_ticino", Plan{fill_the_ranks()} + general({.order = {2, 3}})));
}

TEST_F(CampaignPlaythroughTest, BattleOfTrebiaIsWinnable) {
  expect_victory(
      play("battle_of_trebia",
           Plan{fill_the_ranks()} +
               general({.order = {3, 2}, .waits_at = home_until_cleared(2)})));
}

// The army lies on the ridge above the lake road until the consul rides past below it.
TEST_F(CampaignPlaythroughTest, BattleOfTrasimeneIsWinnable) {
  static constexpr G k_ridge{326.0F, 207.0F};
  static constexpr G k_road_below{326.0F, 180.0F};
  static constexpr int k_flaminius = 2;
  const auto consul = [](Mission& m) -> std::optional<EntityID> {
    for (const auto id : m.enemy_commanders()) {
      if (m.unit(id)->owner_id == k_flaminius) {
        return id;
      }
    }
    return std::nullopt;
  };
  const auto below_us = [consul](Mission& m) {
    const auto id = consul(m);
    return id && (m.unit(*id)->health < m.unit(*id)->max_health ||
                  Mission::distance(m.position(*id), k_road_below) < 32.0F);
  };
  Step strike{"strike at the consul",
              below_us,
              [consul](Mission& m) {
                const EntityID prey = *consul(m);
                Ids everybody = m.army();
                std::ranges::copy(m.commander(), std::back_inserter(everybody));
                std::erase_if(everybody,
                              [&](EntityID id) { return m.prey_of(id) == prey; });
                m.attack(everybody, prey);
              },
              4.0F};
  const auto hold_ridge = [](Mission& m) -> std::optional<G> {
    return m.commander_alive(k_flaminius) ? std::optional(k_ridge) : std::nullopt;
  };
  const auto hunting = [](Mission& m) { return !m.enemy_commanders().empty(); };
  // Give the detached company a fresh order even if it is still marching
  // towards the ridge. After the last kill, reinforce both yards instead
  // of recalling the rest of the army across the lake road.
  const auto occupy = [hunting](Mission& m) {
    const bool reinforce = !hunting(m);
    Ids available = m.army();
    for (const auto camp : m.enemy_barracks()) {
      if (!m.was_enemy_camp(camp) || m.commander_alive(m.unit(camp)->owner_id)) {
        continue;
      }
      const G yard = m.position(camp);
      // The barracks face opposite sides of the lake road. Stand five
      // metres off the building, inside its capture radius.
      const float approach = yard.x < k_road_below.x ? -5.0F : 5.0F;
      for (const G post : {G{yard.x, yard.z + approach},
                           G{yard.x - 5.0F, yard.z},
                           G{yard.x + 5.0F, yard.z}}) {
        const auto id = m.nearest(available, yard);
        if (!id) {
          return;
        }
        std::erase(available, *id);
        const auto to = m.destination(*id);
        const float gap = Mission::distance(to.value_or(m.position(*id)), yard);
        if (gap > 7.0F || (to && gap < 3.0F)) {
          m.move({*id}, post);
        }
        if (!reinforce) {
          break;
        }
      }
    }
  };
  expect_victory(play(
      "battle_of_trasimene",
      Plan{fill_the_ranks(), std::move(strike)} +
          general({.waits_at = hold_ridge, .home_guard = 0}, hunting) +
          Plan{{"hold both Roman camp yards", always(), occupy, 4.0F}}));
}

TEST_F(CampaignPlaythroughTest, BattleOfCannaeIsWinnable) {
  expect_victory(
      play("battle_of_cannae",
           Plan{fill_the_ranks()} + general({.order = {4, 2, 3},
                                             .waits_at = home_until_cleared(1),
                                             .home_guard = 6})));
}

TEST_F(CampaignPlaythroughTest, CampaniaCampaignIsWinnable) {
  expect_victory(
      play("campania_campaign",
           Plan{fill_the_ranks()} + general({.order = {4, 2, 3},
                                             .waits_at = home_until_cleared(3),
                                             .home_guard = 6})));
}

// The dead come first: those at the ruins behind the camp, whose hoard pays for the
// push, then those at the desert shrine, who would march on the camp as soon as the
// army left.
TEST_F(CampaignPlaythroughTest, BattleOfZamaIsWinnable) {
  if (std::getenv("SOI_ZAMA") != nullptr && std::atoi(std::getenv("SOI_ZAMA")) == 1) {
  const auto rally = [](Mission& m) -> std::optional<G> {
    const auto* the_dead = m.world().get_system<Game::Systems::UndeadAwakeningSystem>();
    if (!the_dead->is_shrine_purified(QStringLiteral("sepulcher_vanguard"))) {
      return G{119.0F, 609.0F};
    }
    if (m.waves_cleared() < 3) {
      return m.home();
    }
    return std::nullopt;
  };
  // Once the last wave has broken, the guard can join the march east.
  const auto defending = [](Mission& m) {
    return m.waves_cleared() < 6;
  };
  const auto advancing = [=](Mission& m) {
    return !defending(m);
  };
  expect_victory(play(
      "battle_of_zama",
      Plan{fill_the_ranks()} +
          general({.order = {5}, .waits_at = rally, .home_guard = 8}, defending) +
          general({.order = {5, 3, 2, 4}, .home_guard = 0, .relief = 1}, advancing)));
    return;
  }
  if (std::getenv("SOI_ZAMA") != nullptr && std::atoi(std::getenv("SOI_ZAMA")) == 2) {
  const auto rally = [](Mission& m) -> std::optional<G> {
    const auto* the_dead = m.world().get_system<Game::Systems::UndeadAwakeningSystem>();
    if (!the_dead->is_shrine_purified(QStringLiteral("sepulcher_vanguard"))) {
      return G{119.0F, 609.0F};
    }
    if (m.waves_cleared() < 4) {
      return m.home();
    }
    return std::nullopt;
  };
  // Once the last wave has broken, the guard can join the march east.
  const auto defending = [](Mission& m) {
    return m.waves_cleared() < 6;
  };
  const auto advancing = [=](Mission& m) {
    return !defending(m);
  };
  expect_victory(play(
      "battle_of_zama",
      Plan{fill_the_ranks()} +
          general({.order = {5}, .waits_at = rally, .home_guard = 8}, defending) +
          general({.order = {5, 3, 2, 4}, .home_guard = 0, .relief = 1}, advancing)));
    return;
  }
  if (std::getenv("SOI_ZAMA") != nullptr && std::atoi(std::getenv("SOI_ZAMA")) == 3) {
  const auto rally = [](Mission& m) -> std::optional<G> {
    const auto* the_dead = m.world().get_system<Game::Systems::UndeadAwakeningSystem>();
    if (!the_dead->is_shrine_purified(QStringLiteral("sepulcher_vanguard"))) {
      return G{119.0F, 609.0F};
    }
    if (m.waves_cleared() < 6) {
      return m.home();
    }
    return std::nullopt;
  };
  // Once the last wave has broken, the guard can join the march east.
  const auto defending = [](Mission& m) {
    return m.waves_cleared() < 6;
  };
  const auto advancing = [=](Mission& m) {
    return !defending(m);
  };
  expect_victory(play(
      "battle_of_zama",
      Plan{fill_the_ranks()} +
          general({.order = {5}, .waits_at = rally, .home_guard = 8}, defending) +
          general({.order = {5, 3, 2, 4}, .home_guard = 0, .relief = 1}, advancing)));
    return;
  }
  if (std::getenv("SOI_ZAMA") != nullptr && std::atoi(std::getenv("SOI_ZAMA")) == 4) {
  // Break the two risings at the sepulcher and leave the distant desert
  // shrine alone. Cross the south road to take the Roman rear guard first.
  const auto sepulcher = [](Mission& m) -> std::optional<G> {
    const auto* dead = m.world().get_system<Game::Systems::UndeadAwakeningSystem>();
    if (!dead->is_shrine_purified(QStringLiteral("sepulcher_vanguard"))) {
      return G{119.0F, 609.0F};
    }
    return std::nullopt;
  };
  expect_victory(play(
      "battle_of_zama",
      Plan{fill_the_ranks()} +
          general({.order = {4, 2, 3, 5}, .waits_at = sepulcher, .home_guard = 10,
                   .relief = 3})));
    return;
  }
  if (std::getenv("SOI_ZAMA") != nullptr && std::atoi(std::getenv("SOI_ZAMA")) == 5) {
  const auto unpurified = [](Mission& m) -> std::optional<G> {
    static const std::pair<QString, G> k_shrines[] = {
        {QStringLiteral("sepulcher_vanguard"), {119.0F, 609.0F}},
        {QStringLiteral("zama_desert_shrine"), {108.0F, 173.0F}}};
    const auto* the_dead = m.world().get_system<Game::Systems::UndeadAwakeningSystem>();
    for (const auto& [zone, place] : k_shrines) {
      if (!the_dead->is_shrine_purified(zone)) {
        return place;
      }
    }
    return std::nullopt;
  };
  // Guard home while the column clears the shrines and takes the northern camp.
  // Its recruits can then march east to the Numidians and south through Scipio's
  // town instead of crossing the map to reinforce the old camp.
  const auto north_stands = [](Mission& m) {
    return m.commander_alive(5);
  };
  const auto north_fallen = [=](Mission& m) {
    return !north_stands(m);
  };
  expect_victory(play(
      "battle_of_zama",
      Plan{fill_the_ranks()} +
          general({.order = {5}, .waits_at = unpurified, .home_guard = 8},
                  north_stands) +
          general({.order = {3, 2, 4}, .home_guard = 0, .relief = 1}, north_fallen)));
    return;
  }
  FAIL() << "Choose a campaign strategy";
}

// Once the Colline assault breaks, the legions are already on the Anio road.
// Strike the camp before the next wave draws them back to the Esquiline.
TEST_F(CampaignPlaythroughTest, HannibalAdPortasIsWinnable) {
  expect_victory(play("hannibal_ad_portas", defend_the_city(2)));
}

TEST_F(CampaignPlaythroughTest, HannibalComesHomeIsWinnable) {
  expect_victory(play("hannibal_comes_home", defend_the_city()));
}

namespace {

constexpr int k_victumulae_garrison = 2;

struct GarrisonWatch {
  struct Track {
    G last;
    float last_dx = 0.0F;
    float last_dz = 0.0F;
    bool has_last = false;
    bool has_step = false;
    G goal;
    G previous_goal;
    float goal_since = -1.0F;
    bool has_goal = false;
    bool has_previous_goal = false;
  };
  std::map<EntityID, Track> tracks;
  int reversals = 0;
  int window_reversals = 0;
  int archer_reversals = 0;
  int window_archer_reversals = 0;
  int order_flips = 0;
  int window_order_flips = 0;
  int peak_troops = 0;
  int recruited = 0;
  std::set<EntityID> seen;
  bool first_sample = true;
};

auto is_garrison_foot(const Engine::Core::UnitComponent& u) -> bool {
  return u.owner_id == k_victumulae_garrison && u.health > 0 &&
         (u.spawn_type == SpawnType::Swordsman || u.spawn_type == SpawnType::Spearman);
}

auto watch_the_garrison(std::shared_ptr<GarrisonWatch> watch) -> Step {
  Step step{
      "watch the garrison", always(), [watch](Mission& m) {
        constexpr float k_step = 0.6F;
        int troops = 0;
        for (auto [id, u] : m.world().view<const Engine::Core::UnitComponent>()) {
          if (u.owner_id != k_victumulae_garrison || u.health <= 0 ||
              !Game::Units::is_troop_spawn(u.spawn_type)) {
            continue;
          }
          ++troops;
          const bool soldier = u.spawn_type != SpawnType::Civilian &&
                               u.spawn_type != SpawnType::Builder &&
                               !m.world().has<Engine::Core::AssaultWaveComponent>(id);
          if (soldier && watch->seen.insert(id).second && !watch->first_sample) {
            ++watch->recruited;
          }
          const bool archer = u.spawn_type == SpawnType::Archer;
          if (!is_garrison_foot(u) && !archer) {
            continue;
          }
          auto& track = watch->tracks[id];
          const G at = m.position(id);
          if (track.has_last) {
            const float dx = at.x - track.last.x;
            const float dz = at.z - track.last.z;
            const float len = std::hypot(dx, dz);
            if (len >= k_step) {
              if (track.has_step) {
                const float prev = std::hypot(track.last_dx, track.last_dz);
                if ((dx * track.last_dx + dz * track.last_dz) < -0.5F * len * prev) {
                  ++(archer ? watch->archer_reversals : watch->reversals);
                  ++(archer ? watch->window_archer_reversals : watch->window_reversals);
                }
              }
              track.last_dx = dx;
              track.last_dz = dz;
              track.has_step = true;
            }
          }
          track.last = at;
          track.has_last = true;

          constexpr float k_same_goal = 2.0F;
          constexpr float k_flip_window = 10.0F;
          if (auto const* mv = m.world().try_get<Engine::Core::MovementComponent>(id);
              mv != nullptr && mv->get_has_target()) {
            const G goal =
                m.to_grid(QVector3D(mv->get_goal_x(), 0.0F, mv->get_goal_y()));
            if (!track.has_goal || Mission::distance(goal, track.goal) > k_same_goal) {
              if (track.has_previous_goal &&
                  Mission::distance(goal, track.previous_goal) <= k_same_goal &&
                  m.seconds() - track.goal_since <= k_flip_window) {
                ++watch->order_flips;
                ++watch->window_order_flips;
                if (narrating()) {
                  auto const* target =
                      m.world().try_get<Engine::Core::AttackTargetComponent>(id);
                  std::printf(
                      "  [%5.0fs] flip o2 %s %llu at (%.0f,%.0f): "
                      "(%.0f,%.0f) -> (%.0f,%.0f) -> back, target %s\n",
                      m.seconds(),
                      std::string(Game::Units::spawn_type_name(u.spawn_type)).c_str(),
                      static_cast<unsigned long long>(id),
                      at.x,
                      at.z,
                      track.previous_goal.x,
                      track.previous_goal.z,
                      track.goal.x,
                      track.goal.z,
                      target != nullptr && target->target_id != 0 &&
                              m.alive(target->target_id)
                          ? std::string(Game::Units::spawn_type_name(
                                            m.unit(target->target_id)->spawn_type))
                                .c_str()
                          : "-");
                }
              }
              track.previous_goal = track.goal;
              track.has_previous_goal = track.has_goal;
              track.goal = goal;
              track.goal_since = m.seconds();
              track.has_goal = true;
            }
          }
        }
        watch->first_sample = false;
        watch->peak_troops = std::max(watch->peak_troops, troops);
      }};
  step.every = 1.0F;
  return step;
}

auto report_the_garrison(std::shared_ptr<GarrisonWatch> watch) -> Step {
  Step step{
      "report the garrison", always(), [watch](Mission& m) {
        if (!narrating()) {
          watch->window_reversals = 0;
          watch->window_archer_reversals = 0;
          watch->window_order_flips = 0;
          return;
        }
        int troops = 0;
        int foot = 0;
        int fighting = 0;
        for (auto [id, u] : m.world().view<const Engine::Core::UnitComponent>()) {
          if (u.owner_id != k_victumulae_garrison || u.health <= 0 ||
              !Game::Units::is_troop_spawn(u.spawn_type)) {
            continue;
          }
          ++troops;
          foot += is_garrison_foot(u) ? 1 : 0;
          if (auto const* target =
                  m.world().try_get<Engine::Core::AttackTargetComponent>(id);
              target != nullptr && target->target_id != 0) {
            ++fighting;
          }
        }
        QString production = QStringLiteral("-");
        for (auto [id, u, prod] :
             m.world()
                 .view<const Engine::Core::UnitComponent,
                       const Engine::Core::ProductionComponent>()) {
          if (u.owner_id == k_victumulae_garrison && u.health > 0 &&
              u.spawn_type == SpawnType::Barracks) {
            production = QStringLiteral("%1 %2 q%3 made%4 manpower%5/%6")
                             .arg(QString::fromStdString(std::string(
                                 Game::Units::spawn_type_name(u.spawn_type))))
                             .arg(prod.in_progress ? "busy" : "idle")
                             .arg(prod.production_queue.size())
                             .arg(prod.produced_count)
                             .arg(prod.manpower_available)
                             .arg(prod.manpower_ceiling);
          }
        }
        QString ai_line = QStringLiteral("-");
        if (auto* ai = m.world().get_system<Game::Systems::AISystem>()) {
          if (auto const* ctx = ai->plan_for(k_victumulae_garrison)) {
            ai_line = QStringLiteral("state%1 builders%2 headroom%3 recruitable%4")
                          .arg(static_cast<int>(ctx->state))
                          .arg(ctx->builder_count)
                          .arg(ctx->population_headroom())
                          .arg(ctx->recruitment_manpower_available);
          }
        }
        const auto& purse = m.session().economy();
        std::printf(
            "  [%5.0fs] garrison troops=%d foot=%d fighting=%d "
            "reversals/30s=%d archer_reversals/30s=%d flips/30s=%d recruited=%d | %s | "
            "%s | gold%d food%d wood%d iron%d\n",
            m.seconds(),
            troops,
            foot,
            fighting,
            watch->window_reversals,
            watch->window_archer_reversals,
            watch->window_order_flips,
            watch->recruited,
            production.toStdString().c_str(),
            ai_line.toStdString().c_str(),
            purse.get(k_victumulae_garrison, Game::Systems::ResourceType::Gold),
            purse.get(k_victumulae_garrison, Game::Systems::ResourceType::Food),
            purse.get(k_victumulae_garrison, Game::Systems::ResourceType::Wood),
            purse.get(k_victumulae_garrison, Game::Systems::ResourceType::Iron));
        watch->window_reversals = 0;
        watch->window_archer_reversals = 0;
        watch->window_order_flips = 0;
      }};
  step.every = 30.0F;
  return step;
}

auto victumulae_gate(Mission& m, float min_z) -> std::optional<EntityID> {
  std::optional<EntityID> best;
  float best_z = -1.0F;
  for (auto [id, u] : m.world().view<const Engine::Core::UnitComponent>()) {
    if (u.owner_id != k_victumulae_garrison || u.health <= 0 ||
        u.spawn_type != SpawnType::WallGate) {
      continue;
    }
    const float z = m.position(id).z;
    if (z >= min_z && z > best_z) {
      best_z = z;
      best = id;
    }
  }
  return best;
}

auto storming_party(Mission& m) -> Ids {
  return m.except_types(
      m.army(),
      {SpawnType::Ram, SpawnType::SiegeTower, SpawnType::Healer, SpawnType::Builder});
}

auto victumulae_assault() -> Plan {
  return {
      {"raise a ram",
       at(1.0F),
       [](Mission& m) {
         const Ids builders = m.local_of_type({SpawnType::Builder});
         m.build(Ids(builders.begin(),
                     builders.begin() + std::min<std::size_t>(2, builders.size())),
                 "ram",
                 {86.0F, 124.0F});
       }},
      {"raise a siege tower beside it",
       at(3.0F),
       [](Mission& m) {
         const Ids builders = m.local_of_type({SpawnType::Builder});
         if (builders.size() > 2) {
           m.build(Ids(builders.begin() + 2, builders.end()),
                   "siege_tower",
                   {72.0F, 124.0F});
         }
       }},
      {"roll the engines at the south ring",
       [](Mission& m) {
         return !m.local_of_type({SpawnType::Ram}).empty() &&
                !m.local_of_type({SpawnType::SiegeTower}).empty();
       },
       [](Mission& m) {
         if (auto gate = victumulae_gate(m, 70.0F)) {
           m.attack(m.local_of_type({SpawnType::Ram}), *gate);
         }
         m.move(m.local_of_type({SpawnType::SiegeTower}), {72.0F, 84.3F});
         m.attack_move(m.except_types(storming_party(m), {SpawnType::Archer}),
                       {80.0F, 92.0F});
         m.attack_move(m.local_of_type({SpawnType::Archer}), {80.0F, 98.0F});
       }},
      {"pour through the south ring",
       [](Mission& m) {
         return m.seconds() > 60.0F && !victumulae_gate(m, 70.0F).has_value();
       },
       [](Mission& m) { m.attack_move(storming_party(m), {80.0F, 66.0F}); },
       10.0F},
      {"break the citadel gate",
       [](Mission& m) {
         return m.seconds() > 60.0F && !victumulae_gate(m, 70.0F).has_value() &&
                victumulae_gate(m, 40.0F).has_value();
       },
       [](Mission& m) {
         if (auto gate = victumulae_gate(m, 40.0F)) {
           m.attack(m.local_of_type({SpawnType::Ram}), *gate);
         }
       },
       15.0F},
      {"storm the citadel yard",
       [](Mission& m) {
         return m.seconds() > 60.0F && !victumulae_gate(m, 40.0F).has_value();
       },
       [](Mission& m) { m.attack_move(storming_party(m), {80.0F, 38.0F}); },
       10.0F},
  };
}

} // namespace

TEST_F(CampaignPlaythroughTest,
       VictumulaeGarrisonDefendsWithoutDitheringAndKeepsRecruiting) {
  auto watch = std::make_shared<GarrisonWatch>();
  Plan plan = victumulae_assault();
  plan.push_back(watch_the_garrison(watch));
  plan.push_back(report_the_garrison(watch));
  const Report report = play("storming_of_victumulae", std::move(plan));
  std::printf("[playthrough] storming_of_victumulae garrison reversals=%d "
              "archer_reversals=%d order_flips=%d recruited=%d peak_troops=%d\n",
              watch->reversals,
              watch->archer_reversals,
              watch->order_flips,
              watch->recruited,
              watch->peak_troops);

  EXPECT_GE(report.stages_complete, 2) << report.line();
  EXPECT_GE(watch->recruited, 5)
      << "the garrison stood idle in its barracks while the town was stormed";
  EXPECT_LE(watch->order_flips, 15)
      << "companies were sent back and forth between two posts";
}
