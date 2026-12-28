#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <random>
#include <tuple>
#include <vector>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_system/formation_crowd.h"

namespace {

using Game::Systems::Combat::BodyRoom;
using Game::Systems::Combat::CrowdBoard;
using Game::Systems::Combat::Passerby;
using Soldier = Engine::Core::FormationSoldierPresentation;

constexpr float k_spacing = 0.6F;

struct Field {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> companies;

  auto add(int owner, std::vector<Soldier> men) -> Engine::Core::EntityID {
    auto* entity = world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>(
        men.front().world_x, 0.0F, men.front().world_z);
    auto* unit =
        entity->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 1.0F);
    unit->owner_id = owner;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    auto* ranks = entity->add_component<Engine::Core::FormationPresentationComponent>();
    ranks->spacing = k_spacing;
    ranks->soldiers = std::move(men);
    companies.push_back(entity->get_id());
    return entity->get_id();
  }
  auto add_sheep(float x, float z) -> Engine::Core::EntityID {
    auto* entity = world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>(28, 28, 1.0F, 0.0F);
    unit->owner_id = 0;
    unit->spawn_type = Game::Units::SpawnType::Sheep;
    entity->add_component<Engine::Core::WildlifeComponent>();
    return entity->get_id();
  }
  [[nodiscard]] auto
  men_of(Engine::Core::EntityID id) const -> const std::vector<Soldier>& {
    return world.try_get<Engine::Core::FormationPresentationComponent>(id)->soldiers;
  }
};

auto man(std::uint16_t slot, float x, float z, float vx, float vz) -> Soldier {
  Soldier soldier;
  soldier.slot_index = slot;
  soldier.world_x = x;
  soldier.world_z = z;
  soldier.world_velocity_x = vx;
  soldier.world_velocity_z = vz;
  soldier.alive = true;
  soldier.world_motion_valid = true;
  return soldier;
}

// How near two men come to each other within `seconds`, tried moment by moment.
auto nearest(const Soldier& one, const Soldier& other, float seconds) -> float {
  float const gap_x = other.world_x - one.world_x;
  float const gap_z = other.world_z - one.world_z;
  float const closing_x = one.world_velocity_x - other.world_velocity_x;
  float const closing_z = one.world_velocity_z - other.world_velocity_z;
  float const met = Game::Systems::Combat::seconds_to_passing(
      (gap_x * closing_x) + (gap_z * closing_z),
      (closing_x * closing_x) + (closing_z * closing_z),
      seconds);
  return std::hypot(gap_x - (closing_x * met), gap_z - (closing_z * met));
}

auto places(std::vector<Passerby> const& others)
    -> std::vector<std::tuple<float, float>> {
  std::vector<std::tuple<float, float>> list;
  for (auto const& other : others) {
    list.emplace_back(other.x, other.z);
  }
  std::ranges::sort(list);
  return list;
}

TEST(CrowdBoard, FindsWhoeverAManWouldWalkIntoAndNobodyElse) {
  std::mt19937 dice(20261224U);
  std::uniform_real_distribution<float> middle(-9.0F, 9.0F);
  std::uniform_real_distribution<float> beside(-2.0F, 2.0F);
  std::uniform_real_distribution<float> pace(-1.8F, 1.8F);
  Field field;
  for (int company = 0; company < 14; ++company) {
    float const x = middle(dice);
    float const z = middle(dice);
    float const vx = pace(dice);
    float const vz = pace(dice);
    std::vector<Soldier> men;
    // More than are held against a man at once.
    for (std::uint16_t slot = 0U; slot < 37U; ++slot) {
      men.push_back(man(slot, x + beside(dice), z + beside(dice), vx, vz));
    }
    field.add(company % 3 == 0 ? 2 : 1, std::move(men));
  }
  CrowdBoard board;
  board.survey(field.world);

  float const room =
      2.0F * Game::Systems::Combat::soldier_room(k_spacing, false).radius;
  std::vector<Passerby> found;
  int met = 0;
  for (bool const fight : {false, true}) {
    float const seconds = fight ? 0.0F : 1.0F;
    for (auto const id : field.companies) {
      auto const* company = board.among_others(field.world, id);
      int const owner = field.world.try_get<Engine::Core::UnitComponent>(id)->owner_id;
      for (auto const& asking : field.men_of(id)) {
        std::vector<std::tuple<float, float>> surely;
        std::vector<std::tuple<float, float>> perhaps;
        for (auto const other_id : field.companies) {
          bool const friendly =
              field.world.try_get<Engine::Core::UnitComponent>(other_id)->owner_id ==
              owner;
          for (auto const& other : field.men_of(other_id)) {
            if (&other == &asking || !(friendly || fight)) {
              continue;
            }
            float const apart = nearest(asking, other, seconds);
            if (apart < room + 0.005F) {
              perhaps.emplace_back(other.world_x, other.world_z);
            }
            if (apart < room - 0.005F) {
              surely.emplace_back(other.world_x, other.world_z);
              EXPECT_TRUE(company != nullptr || other_id == id) << "nobody told him";
            }
          }
        }
        if (company == nullptr) {
          continue;
        }
        board.look_ahead(asking,
                         *company,
                         {.room = Game::Systems::Combat::soldier_room(k_spacing, false),
                          .seconds = seconds,
                          .enemies_too = fight},
                         found);
        auto const seen = places(found);
        std::ranges::sort(surely);
        std::ranges::sort(perhaps);
        EXPECT_TRUE(std::ranges::includes(seen, surely));
        EXPECT_TRUE(std::ranges::includes(perhaps, seen));
        met += static_cast<int>(seen.size());
      }
    }
  }
  EXPECT_GT(met, 500);
}

TEST(CrowdBoard, WhoeverHardlyMovesIsTakenWhereHeStands) {
  using Game::Systems::Combat::seconds_to_passing;
  auto const carried = [](float pace) {
    return pace * seconds_to_passing(0.4F * pace, pace * pace, 1.0F);
  };
  EXPECT_NEAR(carried(1.5F), 0.4F, 1.0e-4F) << "they meet where they are bound for";
  EXPECT_LT(carried(0.05F), 0.01F);
}

TEST(CrowdBoard, ACompanyWithNobodyNearIsLeftAlone) {
  Field field;
  auto const lonely = field.add(1, {man(0U, 0.0F, 0.0F, 1.5F, 0.0F)});
  auto const near = field.add(1, {man(0U, 40.0F, 0.0F, 1.5F, 0.0F)});
  auto const coming = field.add(1, {man(0U, 43.0F, 0.0F, -1.5F, 0.0F)});
  CrowdBoard board;
  board.survey(field.world);
  EXPECT_EQ(board.among_others(field.world, lonely), nullptr);
  EXPECT_NE(board.among_others(field.world, near), nullptr);
  EXPECT_NE(board.among_others(field.world, coming), nullptr);
}

TEST(CrowdBoard, AFriendWhoMovesWakesTheCompanyBesideHim) {
  Field field;
  auto const resting = field.add(1, {man(0U, 0.0F, 0.0F, 0.0F, 0.0F)});
  auto const beside = field.add(1, {man(0U, 0.3F, 0.0F, 0.0F, 0.0F)});
  CrowdBoard board;
  auto const key = [&] {
    board.survey(field.world);
    return board.among_others(field.world, resting)->others_places;
  };
  auto const before = key();
  EXPECT_EQ(key(), before);
  auto& friendly =
      field.world.try_get<Engine::Core::FormationPresentationComponent>(beside)
          ->soldiers.front();
  friendly.world_x += 0.001F;
  EXPECT_EQ(key(), before) << "he only shifted his weight";
  friendly.world_x += 0.1F;
  EXPECT_NE(key(), before);
}

TEST(CrowdBoard, EverybodyMakesWayForASheep) {
  Field field;
  auto const roman = field.add(1, {man(0U, 0.0F, 0.0F, 1.5F, 0.0F)});
  auto const punic = field.add(2, {man(0U, 2.0F, 0.1F, -1.5F, 0.0F)});
  auto const sheep = field.add_sheep(1.0F, 0.0F);
  CrowdBoard board;
  board.survey(field.world);
  EXPECT_NE(board.among_others(field.world, sheep), nullptr);
  std::vector<Passerby> found;
  for (auto const id : {roman, punic}) {
    auto const* company = board.among_others(field.world, id);
    ASSERT_NE(company, nullptr);
    board.look_ahead(field.men_of(id).front(),
                     *company,
                     {.room = Game::Systems::Combat::soldier_room(k_spacing, false)},
                     found);
    ASSERT_EQ(found.size(), 1U) << "the sheep, and no enemy";
    EXPECT_FLOAT_EQ(found.front().x, 1.0F);
    EXPECT_GT(std::hypot(found.front().spine_x, found.front().spine_z), 0.1F)
        << "it is longer than it is wide";
  }
}

} // namespace
