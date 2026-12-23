#include <QJsonArray>
#include <QJsonObject>
#include <QVector3D>

#include <gtest/gtest.h>
#include <map>
#include <vector>

#include "core/component_gameplay.h"
#include "core/world.h"
#include "formation/army_formation_registry.h"
#include "formation/army_formation_service.h"
#include "systems/nation_registry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/troop_profile_service.h"

namespace {

using Game::Formation::ArmyFormation;
using Game::Formation::ArmyFormationIntent;
using Game::Formation::ArmyFormationRegistry;
using Game::Formation::ArmyFormationRequest;
using Game::Formation::ArmyFormationRuntime;
using Game::Formation::ArmyFormationService;
using Game::Formation::k_invalid_group;
using Game::Systems::NationID;

auto add_unit(Engine::Core::World& world,
              Game::Units::SpawnType spawn_type,
              float x) -> Engine::Core::EntityID {
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  transform->position = {x, 0.0F, 0.0F};
  unit->spawn_type = spawn_type;
  unit->nation_id = NationID::RomanRepublic;
  unit->health = 100;
  unit->max_health = 100;
  return entity->get_id();
}

auto commit(Engine::Core::World& world,
            const std::vector<Engine::Core::EntityID>& units,
            ArmyFormationIntent intent = ArmyFormationIntent::Line) {
  ArmyFormationRequest request;
  request.members = units;
  request.anchor = QVector3D(0.0F, 0.0F, 12.0F);
  request.intent = intent;
  request.spacing = 1.5F;
  return ArmyFormationService::commit(world, request);
}

class ArmyFormationRegistryTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NavGrid::initialize(128, 128);
    auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
    if (pathfinder != nullptr) {
      pathfinder->update_navigation_grid();
    }
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    nations.register_nation({.id = NationID::RomanRepublic,
                             .display_name = "Roman Republic",
                             .doctrine = "rome"});
    Game::Systems::TroopProfileService::instance().clear();
    ArmyFormationRegistry::instance().clear();
  }

  void TearDown() override {
    ArmyFormationRegistry::instance().clear();
    Game::Systems::TroopProfileService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }
};

} // namespace

TEST_F(ArmyFormationRegistryTest, CommitCreatesOneGroupOwningEveryMember) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 5; ++i) {
    units.push_back(add_unit(
        world, Game::Units::SpawnType::Swordsman, static_cast<float>(i) - 2.0F));
  }

  auto const result = commit(world, units);
  ASSERT_TRUE(result.valid) << result.rejection_reason;
  ASSERT_NE(result.group_id, k_invalid_group);

  auto& registry = ArmyFormationRegistry::instance();
  EXPECT_EQ(registry.group_count(), 1U);

  const auto* formation = registry.find(result.group_id);
  ASSERT_NE(formation, nullptr);
  EXPECT_EQ(formation->members.size(), units.size());
  EXPECT_EQ(formation->doctrine, "rome");
  for (auto const unit : units) {
    EXPECT_EQ(registry.group_of(unit), result.group_id);
  }
}

TEST_F(ArmyFormationRegistryTest, RemovingAMemberLeavesAGapUntilTheRanksClose) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 5; ++i) {
    units.push_back(
        add_unit(world, Game::Units::SpawnType::Swordsman, static_cast<float>(i)));
  }
  auto const result = commit(world, units);
  ASSERT_TRUE(result.valid);

  auto& registry = ArmyFormationRegistry::instance();
  ASSERT_TRUE(registry.remove_member(units[2]));

  const auto* formation = registry.find(result.group_id);
  ASSERT_NE(formation, nullptr);
  EXPECT_EQ(formation->members.size(), units.size() - 1U);
  EXPECT_TRUE(formation->has_vacancy());
  EXPECT_EQ(registry.group_of(units[2]), k_invalid_group);
  EXPECT_EQ(formation->find_slot_for(units[2]), nullptr);

  ArmyFormationRuntime runtime;
  runtime.update(&world, 0.1F);
  formation = registry.find(result.group_id);
  ASSERT_NE(formation, nullptr);
  EXPECT_FALSE(formation->has_vacancy()) << "the survivors never closed the gap";
  EXPECT_EQ(formation->slot_list.size(), units.size() - 1U);
}

namespace {

// Where in the formation each troop stands, wherever that is marching to.
auto places_of(const ArmyFormation& formation)
    -> std::map<Engine::Core::EntityID, QVector3D> {
  std::map<Engine::Core::EntityID, QVector3D> places;
  for (const auto& slot : formation.slot_list) {
    places[slot.occupant] = slot.local_offset;
  }
  return places;
}

} // namespace

TEST_F(ArmyFormationRegistryTest, CallingATroopAwayMovesNobodyElse) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 5; ++i) {
    units.push_back(
        add_unit(world, Game::Units::SpawnType::Swordsman, static_cast<float>(i)));
  }
  auto const result = commit(world, units);
  ASSERT_TRUE(result.valid);
  auto& registry = ArmyFormationRegistry::instance();
  auto expected = places_of(*registry.find(result.group_id));
  ASSERT_EQ(expected.size(), units.size());

  ArmyFormationService::release(world, {units[2]});
  expected.erase(units[2]);

  ArmyFormationRuntime runtime;
  for (int tick = 0; tick < 20; ++tick) {
    runtime.update(&world, 0.1F);
  }
  const auto* formation = registry.find(result.group_id);
  ASSERT_NE(formation, nullptr);
  EXPECT_FALSE(formation->has_member(units[2]));
  EXPECT_EQ(registry.group_of(units[2]), k_invalid_group);
  EXPECT_EQ(places_of(*formation), expected) << "a troop without an order moved";
}

TEST_F(ArmyFormationRegistryTest, FormingUpWithPartOfAnotherArmyLeavesItsRestInPlace) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> army;
  for (int i = 0; i < 6; ++i) {
    army.push_back(
        add_unit(world, Game::Units::SpawnType::Swordsman, static_cast<float>(i)));
  }
  auto const own = add_unit(world, Game::Units::SpawnType::Swordsman, 30.0F);
  auto const result = commit(world, army);
  ASSERT_TRUE(result.valid);
  auto& registry = ArmyFormationRegistry::instance();
  auto expected = places_of(*registry.find(result.group_id));

  auto const taken = commit(world, {own, army[1], army[4]});
  ASSERT_TRUE(taken.valid);
  ASSERT_NE(taken.group_id, result.group_id);
  expected.erase(army[1]);
  expected.erase(army[4]);

  ArmyFormationRuntime runtime;
  runtime.update(&world, 0.1F);
  const auto* rest = registry.find(result.group_id);
  ASSERT_NE(rest, nullptr);
  EXPECT_EQ(rest->members.size(), 4U);
  EXPECT_EQ(places_of(*rest), expected) << "a troop without an order moved";
}

TEST_F(ArmyFormationRegistryTest, EmptyingAGroupRemovesIt) {

  Engine::Core::World world;
  auto const first = add_unit(world, Game::Units::SpawnType::Swordsman, 0.0F);
  auto const second = add_unit(world, Game::Units::SpawnType::Swordsman, 1.0F);
  auto const result = commit(world, {first, second});
  ASSERT_TRUE(result.valid);

  auto& registry = ArmyFormationRegistry::instance();
  ASSERT_TRUE(registry.remove_member(first));
  ASSERT_NE(registry.find(result.group_id), nullptr);

  ASSERT_TRUE(registry.remove_member(second));
  EXPECT_EQ(registry.find(result.group_id), nullptr);
  EXPECT_EQ(registry.group_count(), 0U);
}

TEST_F(ArmyFormationRegistryTest, ASingleUnitOrderCommitsNoGroup) {

  Engine::Core::World world;
  auto const only = add_unit(world, Game::Units::SpawnType::Swordsman, 0.0F);
  auto const result = commit(world, {only});
  EXPECT_TRUE(result.valid);

  auto& registry = ArmyFormationRegistry::instance();
  EXPECT_EQ(registry.group_count(), 0U);
  EXPECT_EQ(registry.group_of(only), k_invalid_group);
  EXPECT_FALSE(registry.remove_member(only));
}

TEST_F(ArmyFormationRegistryTest, RuntimePrunesDestroyedMembers) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 4; ++i) {
    units.push_back(
        add_unit(world, Game::Units::SpawnType::Swordsman, static_cast<float>(i)));
  }
  auto const result = commit(world, units);
  ASSERT_TRUE(result.valid);

  auto* casualty = world.get_entity(units.back());
  ASSERT_NE(casualty, nullptr);
  casualty->get_component<Engine::Core::UnitComponent>()->health = 0;

  ArmyFormationRuntime runtime;
  runtime.update(&world, 0.1F);

  const auto* formation = ArmyFormationRegistry::instance().find(result.group_id);
  ASSERT_NE(formation, nullptr);
  EXPECT_EQ(formation->members.size(), units.size() - 1U);
  EXPECT_FALSE(formation->has_member(units.back()));
}

TEST_F(ArmyFormationRegistryTest, ASingleTroopOrderedAwayLeavesItsArmy) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 3; ++i) {
    units.push_back(
        add_unit(world, Game::Units::SpawnType::Swordsman, static_cast<float>(i)));
  }
  auto const army = commit(world, units);
  ASSERT_TRUE(army.valid);

  ASSERT_TRUE(commit(world, {units.front()}).valid);

  auto& registry = ArmyFormationRegistry::instance();
  EXPECT_EQ(registry.group_of(units.front()), k_invalid_group);
  EXPECT_EQ(registry.group_of(units.back()), army.group_id);
}

TEST_F(ArmyFormationRegistryTest, GroupStateSurvivesASaveLoadRoundTrip) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 6; ++i) {
    units.push_back(add_unit(
        world, Game::Units::SpawnType::Swordsman, static_cast<float>(i) - 3.0F));
  }
  auto const result = commit(world, units, ArmyFormationIntent::Defensive);
  ASSERT_TRUE(result.valid);

  auto& registry = ArmyFormationRegistry::instance();
  const auto* before = registry.find(result.group_id);
  ASSERT_NE(before, nullptr);
  auto const expected_members = before->members;
  auto const expected_slots = before->slot_list.size();
  auto const expected_doctrine = before->doctrine;
  auto const expected_intent = before->intent;
  auto const expected_anchor = before->anchor;

  auto const json = registry.to_json();
  registry.clear();
  ASSERT_EQ(registry.group_count(), 0U);

  registry.from_json(json);
  const auto* after = registry.find(result.group_id);
  ASSERT_NE(after, nullptr);
  EXPECT_EQ(after->members, expected_members);
  EXPECT_EQ(after->slot_list.size(), expected_slots);
  EXPECT_EQ(after->doctrine, expected_doctrine);
  EXPECT_EQ(after->intent, expected_intent);
  EXPECT_FLOAT_EQ(after->anchor.x(), expected_anchor.x());
  EXPECT_FLOAT_EQ(after->anchor.z(), expected_anchor.z());
  for (auto const unit : expected_members) {
    EXPECT_EQ(registry.group_of(unit), result.group_id);
  }
}

TEST_F(ArmyFormationRegistryTest, AMarchingGroupKeepsItsOrderAcrossASaveLoad) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 6; ++i) {
    units.push_back(add_unit(
        world, Game::Units::SpawnType::Swordsman, static_cast<float>(i) - 3.0F));
  }
  auto const result = commit(world, units, ArmyFormationIntent::Defensive);
  ASSERT_TRUE(result.valid);

  auto& registry = ArmyFormationRegistry::instance();
  auto* marching = registry.find(result.group_id);
  ASSERT_NE(marching, nullptr);
  marching->route = {QVector3D(10.0F, 0.0F, 5.0F), QVector3D(40.0F, 0.0F, 25.0F)};
  marching->goal_facing = 125.0F;
  marching->requested_spacing = 1.25F;

  auto const json = registry.to_json();
  registry.clear();
  registry.from_json(json);

  const auto* after = registry.find(result.group_id);
  ASSERT_NE(after, nullptr);
  ASSERT_EQ(after->route.size(), 2U) << "the group forgot where it was going";
  EXPECT_FLOAT_EQ(after->route.front().x(), 10.0F);
  EXPECT_FLOAT_EQ(after->goal().z(), 25.0F);
  EXPECT_FLOAT_EQ(after->goal_facing, 125.0F);
  EXPECT_FLOAT_EQ(after->requested_spacing, 1.25F);
}

TEST_F(ArmyFormationRegistryTest, ASaveFromBeforeRoutesStillMarchesToItsGoal) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 4; ++i) {
    units.push_back(add_unit(
        world, Game::Units::SpawnType::Swordsman, static_cast<float>(i) - 2.0F));
  }
  auto const result = commit(world, units);
  ASSERT_TRUE(result.valid);

  auto& registry = ArmyFormationRegistry::instance();
  auto json = registry.to_json();
  auto groups = json["groups"].toArray();
  ASSERT_EQ(groups.size(), 1);
  auto group = groups[0].toObject();
  group.remove("route");
  group.remove("goal_facing");
  group.remove("requested_spacing");
  group["has_destination"] = true;
  group["destination"] = QJsonArray{30.0, 0.0, 15.0};
  group["destination_facing"] = 90.0;
  groups[0] = group;
  json["groups"] = groups;
  registry.clear();
  registry.from_json(json);

  const auto* after = registry.find(result.group_id);
  ASSERT_NE(after, nullptr);
  ASSERT_TRUE(after->is_marching());
  EXPECT_FLOAT_EQ(after->goal().x(), 30.0F);
  EXPECT_FLOAT_EQ(after->goal().z(), 15.0F);
  EXPECT_FLOAT_EQ(after->goal_facing, 90.0F);
}

TEST_F(ArmyFormationRegistryTest, OrderingAStandingArmyOnKeepsEveryoneInPlace) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 8; ++i) {
    units.push_back(add_unit(
        world, Game::Units::SpawnType::Swordsman, static_cast<float>(i) - 4.0F));
  }
  auto const first = commit(world, units);
  ASSERT_TRUE(first.valid);
  auto& registry = ArmyFormationRegistry::instance();
  for (const auto& slot : registry.find(first.group_id)->slot_list) {
    auto* transform = world.try_get<Engine::Core::TransformComponent>(slot.occupant);
    transform->position = {slot.world_position.x(), 0.0F, slot.world_position.z()};
  }

  auto const order =
      ArmyFormationService::standing_order(world, units, QVector3D(0.0F, 0.0F, 40.0F));
  EXPECT_EQ(order.intent, ArmyFormationIntent::Line);
  EXPECT_FLOAT_EQ(order.spacing, 1.5F);
  auto const second = ArmyFormationService::commit(world, order);
  ASSERT_TRUE(second.valid);

  ASSERT_EQ(first.stable_slot_ids.size(), second.stable_slot_ids.size());
  for (std::size_t i = 0; i < first.stable_slot_ids.size(); ++i) {
    EXPECT_EQ(first.stable_slot_ids[i], second.stable_slot_ids[i])
        << "unit index " << i;
  }
}

TEST_F(ArmyFormationRegistryTest, AnArmyKeepsTheWidthItWasGiven) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 8; ++i) {
    units.push_back(add_unit(
        world, Game::Units::SpawnType::Swordsman, static_cast<float>(i) - 4.0F));
  }
  ArmyFormationRequest request;
  request.members = units;
  request.anchor = QVector3D(0.0F, 0.0F, 12.0F);
  request.intent = ArmyFormationIntent::Line;
  request.spacing = 1.5F;
  request.frontage = 9.0F;
  ASSERT_TRUE(ArmyFormationService::commit(world, request).valid);

  auto const order =
      ArmyFormationService::standing_order(world, units, QVector3D(0.0F, 0.0F, 40.0F));
  EXPECT_FLOAT_EQ(order.frontage, 9.0F)
      << "the next click forgot the width drawn for the army";
}

TEST_F(ArmyFormationRegistryTest, ClosingTheRanksTwiceDoesNotSpreadThem) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 9; ++i) {
    units.push_back(add_unit(
        world, Game::Units::SpawnType::Swordsman, static_cast<float>(i) - 4.0F));
  }
  auto const result = commit(world, units);
  ASSERT_TRUE(result.valid);
  auto& registry = ArmyFormationRegistry::instance();
  float const spacing = registry.find(result.group_id)->spacing;

  ASSERT_TRUE(ArmyFormationRuntime::reform(world, result.group_id));
  ASSERT_TRUE(ArmyFormationRuntime::reform(world, result.group_id));
  EXPECT_FLOAT_EQ(registry.find(result.group_id)->spacing, spacing);
}

TEST_F(ArmyFormationRegistryTest, CommittingASecondSelectionMovesUnitsBetweenGroups) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> first_units;
  for (int i = 0; i < 4; ++i) {
    first_units.push_back(
        add_unit(world, Game::Units::SpawnType::Swordsman, static_cast<float>(i)));
  }
  auto const first = commit(world, first_units);
  ASSERT_TRUE(first.valid);

  std::vector<Engine::Core::EntityID> second_units = {first_units[0], first_units[1]};
  for (int i = 0; i < 2; ++i) {
    second_units.push_back(
        add_unit(world, Game::Units::SpawnType::Archer, static_cast<float>(i) + 10.0F));
  }

  ArmyFormationRequest request;
  request.members = second_units;
  request.anchor = QVector3D(20.0F, 0.0F, 20.0F);
  request.intent = ArmyFormationIntent::Line;
  request.spacing = 1.5F;
  auto const second = ArmyFormationService::commit(world, request);
  ASSERT_TRUE(second.valid);

  auto& registry = ArmyFormationRegistry::instance();
  for (auto const unit : second_units) {
    EXPECT_EQ(registry.group_of(unit), second.group_id);
  }
}
