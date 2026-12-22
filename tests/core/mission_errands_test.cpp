#include <QSet>

#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <map>
#include <string>
#include <utility>

#include "game/core/commander_flight.h"
#include "game/core/component_commander.h"
#include "game/map/terrain_service.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/units/commander_weapon_catalog.h"
#include "tests/core/campaign_playthrough_harness.h"

namespace {

using namespace Engine::Core;
namespace LedGround = Game::Systems::LedGround;

// What a commander covers in a second when he runs across a town, allowing for
// corners, carts and the breath he has to get back.
constexpr float k_errand_pace = 3.6F;
constexpr float k_height_slack = 1.2F;

struct Standing {
  QString state;
  std::map<int, std::pair<bool, int>> goals;

  auto operator==(const Standing&) const -> bool = default;
};

auto standing(Playthrough::Mission& mission) -> Standing {
  Standing now{.state = mission.outcome(), .goals = {}};
  for (const auto& goal : mission.victory().optional_objectives()) {
    now.goals[goal.source_index] = {goal.complete, goal.progress};
  }
  return now;
}

class CityErrands : public ::testing::TestWithParam<const char*> {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_mission.load("second_punic_war", QString::fromLatin1(GetParam())))
        << m_mission.error().toStdString();
    ASSERT_FALSE(m_mission.commander().empty());
    commander_data()->fpv_controlled = true;
  }

  auto commander() -> EntityID { return m_mission.commander().front(); }
  auto commander_data() -> CommanderComponent* {
    return m_mission.world().try_get<CommanderComponent>(commander());
  }

  void stand_at(const QVector3D& place) {
    auto* transform = m_mission.world().try_get<TransformComponent>(commander());
    auto const& ground = Game::Session::session_for(m_mission.world()).terrain();
    float const street = ground.resolve_surface_world_y(place.x(), place.z());
    transform->position = {place.x(), street, place.z()};
    commander_data()->jump_height_offset = place.y() - street;
  }

  Playthrough::Mission m_mission;
};

TEST_P(CityErrands, EveryErrandCanBeRunOnTheRealStreets) {
  auto const& errands = m_mission.campaign().current_mission_definition()->errands;
  ASSERT_GE(errands.size(), 3U);
  auto& ground = Game::Session::session_for(m_mission.world()).terrain();
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  auto const* start = m_mission.world().try_get<TransformComponent>(commander());
  QVector3D const home(start->position.x, 0.0F, start->position.z);
  QSet<QString> ids;

  for (auto const& errand : errands) {
    SCOPED_TRACE(errand.id.toStdString());
    EXPECT_FALSE(ids.contains(errand.id));
    ids.insert(errand.id);
    if (!errand.weapon.isEmpty()) {
      EXPECT_NE(Game::Units::CommanderWeaponCatalog::instance().find(
                    errand.weapon.toStdString()),
                nullptr);
    }
    std::vector<QVector3D> places;
    for (auto const& point : errand.route) {
      places.push_back(m_mission.to_world({point.x, point.z}));
    }
    if (errand.height > 0.0F) {
      float const street =
          ground.resolve_surface_world_y(places.front().x(), places.front().z());
      float const roof = LedGround::contact(places.front().x(),
                                            places.front().z(),
                                            LedGround::k_body_radius,
                                            street + errand.height + 1.0F)
                             .support;
      EXPECT_NEAR(roof - street, errand.height, k_height_slack)
          << "nothing to stand on up there";
      continue;
    }
    if (errand.thief) {
      places.push_back(places.front());
    }
    float longest_leg = 0.0F;
    QVector3D from = home;
    for (auto const& place : places) {
      auto const goal = Game::Systems::NavGrid::world_to_grid(place.x(), place.z());
      auto const path = pathfinder->find_path(
          Game::Systems::NavGrid::world_to_grid(from.x(), from.z()), goal);
      ASSERT_FALSE(path.empty());
      EXPECT_LE(std::hypot(path.back().x - goal.x, path.back().y - goal.y), 1.5F)
          << "no way through to (" << place.x() << ", " << place.z() << ")";
      if (from != home) {
        longest_leg = std::max(longest_leg, static_cast<float>(path.size()));
      }
      from = place;
    }
    if (!errand.thief) {
      EXPECT_LE(longest_leg / k_errand_pace, errand.seconds);
    }
  }
}

TEST_P(CityErrands, ErrandsPayAndNeverTouchVictoryOrDefeat) {
  constexpr float k_play_seconds = 12.0F;
  auto const purse = [](Playthrough::Mission& mission) {
    return mission.session().economy().get(Playthrough::k_local_owner,
                                           Game::Systems::ResourceType::Gold);
  };
  Standing untouched;
  int unpaid = 0;
  {
    Playthrough::Mission idle;
    ASSERT_TRUE(idle.load("second_punic_war", QString::fromLatin1(GetParam())));
    (void)idle.run({}, k_play_seconds);
    untouched = standing(idle);
    unpaid = purse(idle);
  }

  auto const definition = *m_mission.campaign().current_mission_definition();
  int gold = 0;
  for (auto const& errand : definition.errands) {
    gold += errand.gold;
  }

  m_mission.set_step_observer([this](Playthrough::Mission& mission, float) {
    auto const open = mission.runtime().waves().side_tasks();
    if (!open.isEmpty()) {
      auto const row = open.front().toMap();
      QVector3D const place(row["x"].toFloat(), row["y"].toFloat(), row["z"].toFloat());
      stand_at(place);
      auto& world = mission.world();
      auto* loot = world.get_system<Game::Systems::CommanderLootSystem>();
      if (loot->nearest_drop(place, 0.5F) != nullptr) {
        (void)loot->take(world, *world.get_entity(commander()), {});
      }
    }
  });
  (void)m_mission.run({}, k_play_seconds);

  EXPECT_TRUE(m_mission.runtime().waves().side_tasks().isEmpty())
      << "an errand is still open";
  EXPECT_EQ(purse(m_mission), unpaid + gold);
  auto const* loot = m_mission.world().get_system<Game::Systems::CommanderLootSystem>();
  ASSERT_NE(loot, nullptr);
  for (auto const& errand : definition.errands) {
    if (errand.weapon.isEmpty()) {
      continue;
    }
    auto const& bag = loot->bag(Playthrough::k_local_owner);
    EXPECT_TRUE(std::ranges::any_of(bag, [&](auto const& carried) {
      return carried.item == errand.weapon.toStdString();
    })) << errand.weapon.toStdString();
  }
  EXPECT_EQ(standing(m_mission), untouched)
      << "an errand counted towards the outcome of the mission";
}

INSTANTIATE_TEST_SUITE_P(Cities,
                         CityErrands,
                         ::testing::Values("hannibal_ad_portas",
                                           "hannibal_comes_home"));

} // namespace
