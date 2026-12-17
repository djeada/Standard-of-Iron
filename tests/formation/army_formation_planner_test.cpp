#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <unordered_set>
#include <vector>

#include "core/component_core.h"
#include "core/world.h"
#include "formation/army_formation_planner.h"
#include "formation/army_formation_registry.h"
#include "formation/army_formation_service.h"
#include "formation/formation_doctrine.h"
#include "systems/nation_registry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/troop_profile_service.h"

namespace {

using Game::Formation::ArmyFormationIntent;
using Game::Formation::ArmyFormationPlan;
using Game::Formation::ArmyFormationPlanner;
using Game::Formation::ArmyFormationRegistry;
using Game::Formation::ArmyFormationRequest;
using Game::Formation::ArmyFormationService;
using Game::Formation::ArmyRole;
using Game::Formation::FlankPreference;
using Game::Formation::SlotStatus;
using Game::Systems::NationID;

auto add_unit(Engine::Core::World& world,
              Game::Units::SpawnType spawn_type,
              NationID nation_id,
              float x,
              float z = 0.0F) -> Engine::Core::EntityID {
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  transform->position = {x, 0.0F, z};
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  return entity->get_id();
}

auto slot_of(const ArmyFormationPlan& plan,
             Engine::Core::EntityID id) -> const Game::Formation::FormationSlot* {
  return plan.slot_for(id);
}

auto local_depth(const ArmyFormationPlan& plan, Engine::Core::EntityID id) -> float {
  const auto* slot = slot_of(plan, id);
  return slot == nullptr ? 0.0F : slot->local_offset.z();
}

auto local_lateral(const ArmyFormationPlan& plan, Engine::Core::EntityID id) -> float {
  const auto* slot = slot_of(plan, id);
  return slot == nullptr ? 0.0F : slot->local_offset.x();
}

auto lateral_span(const ArmyFormationPlan& plan) -> float {
  if (plan.slot_list.empty()) {
    return 0.0F;
  }
  auto const [min_it, max_it] = std::minmax_element(
      plan.slot_list.begin(), plan.slot_list.end(), [](const auto& a, const auto& b) {
        return a.local_offset.x() < b.local_offset.x();
      });
  return max_it->local_offset.x() - min_it->local_offset.x();
}

auto plan_for(Engine::Core::World& world,
              const std::vector<Engine::Core::EntityID>& units,
              ArmyFormationIntent intent,
              const QVector3D& anchor = QVector3D(0.0F, 0.0F, 20.0F),
              float facing = 0.0F) -> ArmyFormationPlan {
  ArmyFormationRequest request;
  request.members = units;
  request.anchor = anchor;
  request.facing = facing;
  request.intent = intent;
  request.spacing = 1.5F;
  return ArmyFormationPlanner::plan(world, request);
}

class ArmyFormationPlannerTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NavGrid::initialize(256, 256);
    auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
    if (pathfinder != nullptr) {
      pathfinder->update_navigation_grid();
    }

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    nations.register_nation({.id = NationID::RomanRepublic,
                             .display_name = "Roman Republic",
                             .doctrine = "rome"});
    nations.register_nation(
        {.id = NationID::Carthage, .display_name = "Carthage", .doctrine = "carthage"});
    nations.register_nation({.id = NationID::IronSepulcher,
                             .display_name = "The Iron Sepulcher",
                             .doctrine = "iron_sepulcher"});
    Game::Systems::TroopProfileService::instance().clear();
    Game::Formation::DoctrineRegistry::instance().reset_to_defaults();
    ArmyFormationRegistry::instance().clear();
  }

  void TearDown() override {
    ArmyFormationRegistry::instance().clear();
    Game::Systems::TroopProfileService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }
};

} // namespace

TEST_F(ArmyFormationPlannerTest, PlacesEveryEligibleMemberExactlyOnce) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  Game::Units::SpawnType const spawns[] = {Game::Units::SpawnType::Swordsman,
                                           Game::Units::SpawnType::Spearman,
                                           Game::Units::SpawnType::Archer,
                                           Game::Units::SpawnType::MountedSwordsman,
                                           Game::Units::SpawnType::HorseArcher,
                                           Game::Units::SpawnType::Catapult,
                                           Game::Units::SpawnType::Elephant,
                                           Game::Units::SpawnType::Healer,
                                           Game::Units::SpawnType::Builder};
  float x = -8.0F;
  for (auto spawn : spawns) {
    units.push_back(add_unit(world, spawn, NationID::RomanRepublic, x));
    x += 2.0F;
  }

  auto const plan = plan_for(world, units, ArmyFormationIntent::FactionDefault);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;
  ASSERT_EQ(plan.slot_list.size(), units.size());

  std::unordered_set<Engine::Core::EntityID> seen;
  for (const auto& slot : plan.slot_list) {
    EXPECT_NE(slot.occupant, 0U);
    EXPECT_TRUE(seen.insert(slot.occupant).second) << "duplicate " << slot.occupant;
  }
  EXPECT_EQ(seen.size(), units.size());
}

TEST_F(ArmyFormationPlannerTest, RangedTroopsSitBehindTheMeleeFront) {
  Engine::Core::World world;
  auto const spear =
      add_unit(world, Game::Units::SpawnType::Spearman, NationID::RomanRepublic, -2.0F);
  auto const sword =
      add_unit(world, Game::Units::SpawnType::Swordsman, NationID::RomanRepublic, 0.0F);
  auto const archer =
      add_unit(world, Game::Units::SpawnType::Archer, NationID::RomanRepublic, 2.0F);

  auto const plan =
      plan_for(world, {spear, sword, archer}, ArmyFormationIntent::FactionDefault);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;

  EXPECT_GT(local_depth(plan, spear), local_depth(plan, archer));
  EXPECT_GT(local_depth(plan, sword), local_depth(plan, archer));
}

TEST_F(ArmyFormationPlannerTest, SiegeEnginesAreNotPlacedInTheFrontRank) {
  Engine::Core::World world;
  auto const sword = add_unit(
      world, Game::Units::SpawnType::Swordsman, NationID::RomanRepublic, -2.0F);
  auto const catapult =
      add_unit(world, Game::Units::SpawnType::Catapult, NationID::RomanRepublic, 0.0F);
  auto const ballista =
      add_unit(world, Game::Units::SpawnType::Ballista, NationID::RomanRepublic, 2.0F);

  auto const plan =
      plan_for(world, {sword, catapult, ballista}, ArmyFormationIntent::SiegeEscort);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;

  EXPECT_GT(local_depth(plan, sword), local_depth(plan, catapult));
  EXPECT_GT(local_depth(plan, sword), local_depth(plan, ballista));
  EXPECT_EQ(slot_of(plan, catapult)->role, ArmyRole::Siege);
}

TEST_F(ArmyFormationPlannerTest, CavalryIsSplitOntoBothFlanks) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 4; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 2.0F));
  }
  auto const left_horse = add_unit(
      world, Game::Units::SpawnType::MountedSwordsman, NationID::RomanRepublic, -10.0F);
  auto const right_horse = add_unit(
      world, Game::Units::SpawnType::MountedSwordsman, NationID::RomanRepublic, 10.0F);
  units.push_back(left_horse);
  units.push_back(right_horse);

  auto const plan = plan_for(world, units, ArmyFormationIntent::FactionDefault);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;

  EXPECT_LT(local_lateral(plan, left_horse), 0.0F);
  EXPECT_GT(local_lateral(plan, right_horse), 0.0F);
  EXPECT_EQ(slot_of(plan, left_horse)->role, ArmyRole::LeftFlank);
  EXPECT_EQ(slot_of(plan, right_horse)->role, ArmyRole::RightFlank);
}

TEST_F(ArmyFormationPlannerTest, RomeAndCarthageProduceDistinctLinesForTheSameArmy) {
  auto build = [](Engine::Core::World& world, NationID nation) {
    std::vector<Engine::Core::EntityID> units;
    for (int i = 0; i < 6; ++i) {
      units.push_back(add_unit(world,
                               Game::Units::SpawnType::Swordsman,
                               nation,
                               static_cast<float>(i) - 3.0F));
    }
    for (int i = 0; i < 3; ++i) {
      units.push_back(add_unit(world,
                               Game::Units::SpawnType::Archer,
                               nation,
                               static_cast<float>(i) - 1.0F,
                               -3.0F));
    }
    return units;
  };

  Engine::Core::World roman_world;
  auto const roman_units = build(roman_world, NationID::RomanRepublic);
  auto const roman_plan = plan_for(roman_world, roman_units, ArmyFormationIntent::Line);

  Engine::Core::World carthage_world;
  auto const carthage_units = build(carthage_world, NationID::Carthage);
  auto const carthage_plan =
      plan_for(carthage_world, carthage_units, ArmyFormationIntent::Line);

  ASSERT_TRUE(roman_plan.valid);
  ASSERT_TRUE(carthage_plan.valid);
  EXPECT_EQ(roman_plan.doctrine, "rome");
  EXPECT_EQ(carthage_plan.doctrine, "carthage");
  EXPECT_GT(lateral_span(carthage_plan), lateral_span(roman_plan));
}

TEST_F(ArmyFormationPlannerTest, IronSepulcherPutsExpendableTroopsInFront) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  auto const skeleton = add_unit(
      world, Game::Units::SpawnType::SkeletonSwordsman, NationID::IronSepulcher, -2.0F);
  auto const priest = add_unit(
      world, Game::Units::SpawnType::GravePriest, NationID::IronSepulcher, 0.0F);
  auto const skeleton_archer = add_unit(
      world, Game::Units::SpawnType::SkeletonArcher, NationID::IronSepulcher, 2.0F);
  units = {skeleton, priest, skeleton_archer};

  auto const plan = plan_for(world, units, ArmyFormationIntent::FactionDefault);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;
  EXPECT_EQ(plan.doctrine, "iron_sepulcher");
  EXPECT_GT(local_depth(plan, skeleton), local_depth(plan, priest));
  EXPECT_GT(local_depth(plan, skeleton), local_depth(plan, skeleton_archer));
}

TEST_F(ArmyFormationPlannerTest, LineIntentIsWiderThanColumnIntent) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 10; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 5.0F));
  }

  auto const line = plan_for(world, units, ArmyFormationIntent::Line);
  auto const column = plan_for(world, units, ArmyFormationIntent::Column);
  ASSERT_TRUE(line.valid);
  ASSERT_TRUE(column.valid);
  EXPECT_GT(line.frontage, column.frontage);
  EXPECT_GT(column.depth, line.depth);
}

TEST_F(ArmyFormationPlannerTest, ExplicitFrontageOverridesTheTemplateWidth) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 8; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 4.0F));
  }

  ArmyFormationRequest request;
  request.members = units;
  request.anchor = QVector3D(0.0F, 0.0F, 20.0F);
  request.intent = ArmyFormationIntent::Line;
  request.spacing = 1.5F;
  request.frontage = 30.0F;
  request.resolve_terrain = false;

  auto const plan = ArmyFormationPlanner::plan(world, request);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;
  EXPECT_NEAR(plan.frontage, 30.0F, 1.0F);
}

TEST_F(ArmyFormationPlannerTest, FlankPreferenceMovesTheCavalryWeight) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 4; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 2.0F));
  }
  std::vector<Engine::Core::EntityID> horses;
  for (int i = 0; i < 6; ++i) {
    horses.push_back(add_unit(world,
                              Game::Units::SpawnType::MountedSwordsman,
                              NationID::RomanRepublic,
                              static_cast<float>(i) * 2.0F - 6.0F,
                              -4.0F));
  }
  units.insert(units.end(), horses.begin(), horses.end());

  auto count_side = [&](FlankPreference preference, float sign) {
    ArmyFormationRequest request;
    request.members = units;
    request.anchor = QVector3D(0.0F, 0.0F, 20.0F);
    request.intent = ArmyFormationIntent::FactionDefault;
    request.spacing = 1.5F;
    request.resolve_terrain = false;
    request.options.flank_preference = preference;
    auto const plan = ArmyFormationPlanner::plan(world, request);
    int count = 0;
    for (auto const horse : horses) {
      const auto* slot = plan.slot_for(horse);
      if (slot != nullptr && slot->local_offset.x() * sign > 0.0F) {
        ++count;
      }
    }
    return count;
  };

  EXPECT_GT(count_side(FlankPreference::StrongRight, 1.0F),
            count_side(FlankPreference::StrongLeft, 1.0F));
}

TEST_F(ArmyFormationPlannerTest, SiegeEscortIsRejectedWithoutSiegeEngines) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 4; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 2.0F));
  }

  auto const plan = plan_for(world, units, ArmyFormationIntent::SiegeEscort);
  EXPECT_FALSE(plan.valid);
  EXPECT_FALSE(plan.rejection_reason.empty());
}

TEST_F(ArmyFormationPlannerTest, EncirclementIsRejectedWithoutCavalry) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 5; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 2.0F));
  }

  auto const plan = plan_for(world, units, ArmyFormationIntent::Encirclement);
  EXPECT_FALSE(plan.valid);
  EXPECT_NE(plan.rejection_reason.find("cavalry"), std::string::npos);
}

TEST_F(ArmyFormationPlannerTest, MajorityDoctrineWinsForMixedSelections) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 5; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::Carthage,
                             static_cast<float>(i)));
  }
  units.push_back(add_unit(
      world, Game::Units::SpawnType::Swordsman, NationID::RomanRepublic, -4.0F));

  auto const plan = plan_for(world, units, ArmyFormationIntent::FactionDefault);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;
  EXPECT_EQ(plan.doctrine, "carthage");
}

TEST_F(ArmyFormationPlannerTest, CompositeByRoleIgnoresFactionBlocks) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 3; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::Carthage,
                             static_cast<float>(i)));
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Archer,
                             NationID::RomanRepublic,
                             static_cast<float>(i),
                             -4.0F));
  }

  ArmyFormationRequest request;
  request.members = units;
  request.anchor = QVector3D(0.0F, 0.0F, 20.0F);
  request.intent = ArmyFormationIntent::FactionDefault;
  request.spacing = 1.5F;
  request.resolve_terrain = false;
  request.options.mixed_policy = Game::Formation::MixedDoctrinePolicy::CompositeByRole;

  auto const plan = ArmyFormationPlanner::plan(world, request);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;
  EXPECT_EQ(plan.doctrine, Game::Formation::k_neutral_doctrine);
}

TEST_F(ArmyFormationPlannerTest, CommanderDoctrinePolicyFollowsTheCommander) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 4; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::Carthage,
                             static_cast<float>(i)));
  }
  units.push_back(add_unit(world,
                           Game::Units::SpawnType::RomanVeteranConsul,
                           NationID::RomanRepublic,
                           -4.0F));

  ArmyFormationRequest request;
  request.members = units;
  request.anchor = QVector3D(0.0F, 0.0F, 20.0F);
  request.intent = ArmyFormationIntent::FactionDefault;
  request.spacing = 1.5F;
  request.resolve_terrain = false;
  request.options.mixed_policy =
      Game::Formation::MixedDoctrinePolicy::CommanderDoctrine;

  auto const plan = ArmyFormationPlanner::plan(world, request);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;
  EXPECT_EQ(plan.doctrine, "rome");
}

TEST_F(ArmyFormationPlannerTest, BlockedSlotsNeverCollapseOntoOneFallbackPoint) {
  Game::Systems::NavGrid::initialize(64, 64);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 6; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Archer,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 3.0F));
  }

  QVector3D const target(16.0F, 0.0F, 16.0F);
  auto const centre = Game::Systems::NavGrid::world_to_grid(target.x(), target.z());
  for (int dz = -2; dz <= 2; ++dz) {
    for (int dx = -2; dx <= 2; ++dx) {
      if (dx == 0 && dz == 0) {
        continue;
      }
      pathfinder->set_obstacle(centre.x + dx, centre.y + dz, true);
    }
  }

  auto const plan = plan_for(world, units, ArmyFormationIntent::Line, target);

  std::vector<QVector3D> placed;
  for (const auto& slot : plan.slot_list) {
    if (slot.status == SlotStatus::Blocked) {
      continue;
    }
    for (const auto& other : placed) {
      float const dx = other.x() - slot.world_position.x();
      float const dz = other.z() - slot.world_position.z();
      EXPECT_GT(std::sqrt(dx * dx + dz * dz), 0.4F)
          << "two placed slots share a position";
    }
    placed.push_back(slot.world_position);
  }
}

TEST_F(ArmyFormationPlannerTest, SlotsAroundAnObstacleAreMarkedAdjustedNotBlocked) {
  Game::Systems::NavGrid::initialize(64, 64);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 5; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 2.0F));
  }

  QVector3D const target(20.0F, 0.0F, 20.0F);
  auto const centre = Game::Systems::NavGrid::world_to_grid(target.x(), target.z());
  pathfinder->set_obstacle(centre.x, centre.y, true);
  pathfinder->set_obstacle(centre.x + 1, centre.y, true);

  auto const plan = plan_for(world, units, ArmyFormationIntent::Line, target);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;
  EXPECT_LT(plan.blocked_count, static_cast<int>(units.size()));
  for (const auto& slot : plan.slot_list) {
    if (slot.status == SlotStatus::Blocked) {
      continue;
    }
    EXPECT_TRUE(
        Game::Systems::NavGrid::is_world_position_walkable(slot.world_position));
  }
}

TEST_F(ArmyFormationPlannerTest, FacingRotatesTheWholeDeployment) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 6; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 3.0F));
  }

  QVector3D const anchor(0.0F, 0.0F, 0.0F);
  auto const north = plan_for(world, units, ArmyFormationIntent::Line, anchor, 0.0F);
  auto const east = plan_for(world, units, ArmyFormationIntent::Line, anchor, 90.0F);
  ASSERT_TRUE(north.valid);
  ASSERT_TRUE(east.valid);

  auto extent = [](const ArmyFormationPlan& plan, bool use_x) {
    float lo = 0.0F;
    float hi = 0.0F;
    for (const auto& slot : plan.slot_list) {
      float const value = use_x ? slot.world_position.x() : slot.world_position.z();
      lo = std::min(lo, value);
      hi = std::max(hi, value);
    }
    return hi - lo;
  };

  EXPECT_GT(extent(north, true), extent(north, false));
  EXPECT_GT(extent(east, false), extent(east, true));
  for (const auto& slot : east.slot_list) {
    EXPECT_FLOAT_EQ(slot.facing, 90.0F);
  }
}

TEST_F(ArmyFormationPlannerTest, ServiceReportsWhyAnIntentIsUnavailable) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 4; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) - 2.0F));
  }

  EXPECT_TRUE(
      ArmyFormationService::availability(world, units, ArmyFormationIntent::Line)
          .empty());
  EXPECT_FALSE(
      ArmyFormationService::availability(world, units, ArmyFormationIntent::SiegeEscort)
          .empty());
}

TEST_F(ArmyFormationPlannerTest, ColumnWithNoCoreMembersDoesNotDivideByZero) {
  Engine::Core::World world;
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < 2; ++i) {
    units.push_back(add_unit(world,
                             Game::Units::SpawnType::Swordsman,
                             NationID::RomanRepublic,
                             static_cast<float>(i) * 2.0F));
  }
  for (float const scale : {0.3F, 0.5F, 0.7F, 1.0F, 1.5F}) {
    ArmyFormationRequest request;
    request.members = units;
    request.anchor = QVector3D(0.0F, 0.0F, 20.0F);
    request.intent = ArmyFormationIntent::Column;
    request.spacing = 1.5F;
    request.options.frontage_scale = scale;
    auto const plan = ArmyFormationPlanner::plan(world, request);
    EXPECT_TRUE(plan.valid) << plan.rejection_reason;
    EXPECT_EQ(plan.slot_list.size(), units.size());
  }
}

namespace {

using Game::Units::SpawnType;

auto infantry(Engine::Core::World& world,
              int count,
              NationID nation = NationID::RomanRepublic)
    -> std::vector<Engine::Core::EntityID> {
  std::vector<Engine::Core::EntityID> units;
  for (int i = 0; i < count; ++i) {
    units.push_back(add_unit(world,
                             i % 2 == 0 ? SpawnType::Swordsman : SpawnType::Spearman,
                             nation,
                             static_cast<float>(i % 4) * 6.0F - 9.0F,
                             -static_cast<float>(i / 4) * 5.0F));
  }
  return units;
}

auto distinct_rounded(const ArmyFormationPlan& plan,
                      bool lateral,
                      float step) -> std::vector<float> {
  std::vector<float> values;
  for (const auto& slot : plan.slot_list) {
    float const v = lateral ? slot.local_offset.x() : slot.local_offset.z();
    float const r = std::round(v / step) * step;
    if (std::none_of(values.begin(), values.end(), [&](float seen) {
          return std::abs(seen - r) < step * 0.5F;
        })) {
      values.push_back(r);
    }
  }
  std::sort(values.begin(), values.end());
  return values;
}

auto depth_span(const ArmyFormationPlan& plan) -> float {
  auto const depths = distinct_rounded(plan, false, 0.1F);
  return depths.empty() ? 0.0F : depths.back() - depths.front();
}

} // namespace

TEST_F(ArmyFormationPlannerTest, ALineIsOneBroadRankOfFighters) {
  for (int const count : {3, 5, 8, 12}) {
    Engine::Core::World world;
    auto const units = infantry(world, count);
    auto const plan = plan_for(world, units, ArmyFormationIntent::Line);
    ASSERT_TRUE(plan.valid) << plan.rejection_reason;
    // Even a doctrine that holds a reserve behind its battle array puts every
    // fighter into the line.
    EXPECT_EQ(distinct_rounded(plan, false, 0.5F).size(), 1U)
        << count << " fighters in a line stand in one rank";
    EXPECT_GT(lateral_span(plan), depth_span(plan) * 4.0F + 1.0F);
  }
}

TEST_F(ArmyFormationPlannerTest, TheFactionArrayIsDeeperThanTheLineAndChequered) {
  Engine::Core::World line_world;
  auto const line_units = infantry(line_world, 8);
  auto const line = plan_for(line_world, line_units, ArmyFormationIntent::Line);

  Engine::Core::World array_world;
  auto const array_units = infantry(array_world, 8);
  auto const array =
      plan_for(array_world, array_units, ArmyFormationIntent::FactionDefault);
  ASSERT_TRUE(line.valid && array.valid);

  EXPECT_GT(depth_span(array), depth_span(line) + 2.0F);
  EXPECT_LT(lateral_span(array), lateral_span(line));

  // Each troop of the second rank stands behind a gap of the first.
  float const front_z = distinct_rounded(array, false, 0.5F).back();
  std::vector<float> front;
  std::vector<float> second;
  for (const auto& slot : array.slot_list) {
    (std::abs(slot.local_offset.z() - front_z) < 0.5F ? front : second)
        .push_back(slot.local_offset.x());
  }
  ASSERT_FALSE(front.empty());
  ASSERT_FALSE(second.empty());
  for (float const x : second) {
    float nearest = 1.0e9F;
    for (float const ahead : front) {
      nearest = std::min(nearest, std::abs(ahead - x));
    }
    EXPECT_GT(nearest, 1.0F) << "a second-rank troop hides straight behind one ahead";
  }
}

TEST_F(ArmyFormationPlannerTest, AColumnMarchesOnStraightFiles) {
  Engine::Core::World world;
  auto units = infantry(world, 9);
  units.push_back(add_unit(
      world, SpawnType::MountedSwordsman, NationID::RomanRepublic, 0.0F, 6.0F));
  auto const plan = plan_for(world, units, ArmyFormationIntent::Column);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;
  EXPECT_LE(distinct_rounded(plan, true, 0.25F).size(), 3U)
      << "horse and foot share the same few files";
  EXPECT_GT(depth_span(plan), lateral_span(plan) * 1.5F);
}

TEST_F(ArmyFormationPlannerTest, DefensiveClosesUpFacingOutAtEverySize) {
  for (int const count : {3, 4, 5, 6, 9, 12}) {
    Engine::Core::World world;
    auto const units = infantry(world, count);
    auto const plan = plan_for(world, units, ArmyFormationIntent::Defensive);
    ASSERT_TRUE(plan.valid) << plan.rejection_reason;
    bool faces_front = false;
    bool faces_back = false;
    for (const auto& slot : plan.slot_list) {
      float const facing = std::remainder(slot.local_facing, 360.0F);
      faces_front = faces_front || std::abs(facing) < 45.0F;
      faces_back = faces_back || std::abs(facing) > 100.0F;
    }
    EXPECT_TRUE(faces_front && faces_back)
        << count << " defenders do not cover front and rear";
    EXPECT_GT(lateral_span(plan), 1.0F) << count << " defenders stood in one file";
    EXPECT_GT(depth_span(plan), 1.0F) << count << " defenders stood in one rank";
  }
}

TEST_F(ArmyFormationPlannerTest, AnAssaultTapersToAPointAtEverySize) {
  for (int const count : {3, 4, 6, 10}) {
    Engine::Core::World world;
    auto const units = infantry(world, count);
    auto const plan = plan_for(world, units, ArmyFormationIntent::Assault);
    ASSERT_TRUE(plan.valid) << plan.rejection_reason;
    auto const depths = distinct_rounded(plan, false, 0.5F);
    ASSERT_GE(depths.size(), 2U) << count;
    int at_point = 0;
    int behind = 0;
    for (const auto& slot : plan.slot_list) {
      at_point += std::abs(slot.local_offset.z() - depths.back()) < 0.5F ? 1 : 0;
      behind +=
          std::abs(slot.local_offset.z() - depths[depths.size() - 2U]) < 0.5F ? 1 : 0;
    }
    EXPECT_EQ(at_point, 1) << count << " troops: the wedge has no single point";
    EXPECT_GE(behind, 2) << count;
  }
}

TEST_F(ArmyFormationPlannerTest, EncirclementHornsCurlForwardOffTheEndsOfTheLine) {
  Engine::Core::World world;
  auto units = infantry(world, 6);
  auto const left =
      add_unit(world, SpawnType::MountedSwordsman, NationID::RomanRepublic, -30.0F);
  auto const right =
      add_unit(world, SpawnType::MountedSwordsman, NationID::RomanRepublic, 30.0F);
  units.push_back(left);
  units.push_back(right);
  auto const plan = plan_for(world, units, ArmyFormationIntent::Encirclement);
  ASSERT_TRUE(plan.valid) << plan.rejection_reason;

  float centre_z = 1.0e9F;
  float end_z = -1.0e9F;
  float widest_foot = 0.0F;
  for (const auto& slot : plan.slot_list) {
    if (slot.occupant == left || slot.occupant == right) {
      continue;
    }
    widest_foot = std::max(widest_foot, std::abs(slot.local_offset.x()));
    if (std::abs(slot.local_offset.x()) < widest_foot * 0.5F + 1.0F) {
      centre_z = std::min(centre_z, slot.local_offset.z());
    }
    end_z = std::max(end_z, slot.local_offset.z());
  }
  EXPECT_GT(end_z, centre_z + 1.0F) << "the line does not bow";
  for (auto const horn : {left, right}) {
    EXPECT_GE(local_depth(plan, horn), end_z - 0.5F) << "a horn lags behind the line";
    EXPECT_LT(std::abs(local_lateral(plan, horn)), widest_foot * 2.0F)
        << "a horn has ridden off on its own";
  }
  EXPECT_LT(local_lateral(plan, left), 0.0F);
  EXPECT_GT(local_lateral(plan, right), 0.0F);
}

TEST_F(ArmyFormationPlannerTest, ThreeFightersMakeTheShapeTheyAreGiven) {
  // Small armies used to hold two of three troops back as a reserve, so a
  // line of three was a single file and a wedge of three a column.
  Engine::Core::World line_world;
  auto const line_units = infantry(line_world, 3);
  auto const line = plan_for(line_world, line_units, ArmyFormationIntent::Line);
  ASSERT_TRUE(line.valid);
  EXPECT_EQ(distinct_rounded(line, false, 0.5F).size(), 1U);

  Engine::Core::World wedge_world;
  auto const wedge_units = infantry(wedge_world, 3);
  auto const wedge = plan_for(wedge_world, wedge_units, ArmyFormationIntent::Assault);
  ASSERT_TRUE(wedge.valid);
  EXPECT_EQ(distinct_rounded(wedge, false, 0.5F).size(), 2U);
  EXPECT_GT(lateral_span(wedge), 1.0F);
}

TEST_F(ArmyFormationPlannerTest, TheStartingArmyKeepsEveryShapesOutline) {
  // A skirmish start hands out one squad of swords, one of missiles, the
  // commander, a healer and three building crews. Each role used to draw
  // ranks of its own behind the lone sword squad, so every shape the panel
  // offered came out as the same single file.
  auto const starting_army = [](Engine::Core::World& world) {
    std::vector<Engine::Core::EntityID> units;
    float x = -12.0F;
    for (auto const type : {SpawnType::Builder,
                            SpawnType::Swordsman,
                            SpawnType::Builder,
                            SpawnType::Slinger,
                            SpawnType::CarthageSwordCommander,
                            SpawnType::Healer,
                            SpawnType::Builder}) {
      units.push_back(add_unit(world, type, NationID::Carthage, x, -6.0F));
      x += 4.0F;
    }
    return units;
  };

  Engine::Core::World line_world;
  auto const line =
      plan_for(line_world, starting_army(line_world), ArmyFormationIntent::Line);
  Engine::Core::World column_world;
  auto const column =
      plan_for(column_world, starting_army(column_world), ArmyFormationIntent::Column);
  Engine::Core::World wedge_world;
  auto const wedge =
      plan_for(wedge_world, starting_army(wedge_world), ArmyFormationIntent::Assault);
  ASSERT_TRUE(line.valid && column.valid && wedge.valid);

  EXPECT_GT(lateral_span(line), depth_span(line) * 2.0F) << "the line is not broad";
  EXPECT_GT(depth_span(column), lateral_span(column) * 2.0F)
      << "the column is not long";
  EXPECT_GT(lateral_span(line), lateral_span(column) * 3.0F);

  auto const depths = distinct_rounded(wedge, false, 0.5F);
  ASSERT_GE(depths.size(), 3U) << "the wedge has no taper";
  int at_point = 0;
  for (const auto& slot : wedge.slot_list) {
    at_point += std::abs(slot.local_offset.z() - depths.back()) < 0.5F ? 1 : 0;
  }
  EXPECT_EQ(at_point, 1);
  EXPECT_GT(lateral_span(wedge), depth_span(wedge) * 0.5F) << "the wedge is a file";
}

TEST_F(ArmyFormationPlannerTest, ChangingFormationDropsTheOldShapesManoeuvre) {
  Engine::Core::World world;
  auto const units = infantry(world, 6);
  ArmyFormationRequest request;
  request.members = units;
  request.anchor = QVector3D(0.0F, 0.0F, 20.0F);
  request.intent = ArmyFormationIntent::Line;
  request.spacing = 1.5F;
  auto const first = ArmyFormationService::commit(world, request);
  ASSERT_TRUE(first.valid) << first.rejection_reason;
  auto* formation = ArmyFormationRegistry::for_world(world).find(first.group_id);
  ASSERT_NE(formation, nullptr);
  formation->manoeuvre.wheel_ordered = true;
  formation->manoeuvre.centre_yield = 3.0F;

  request.intent = ArmyFormationIntent::Column;
  auto const second = ArmyFormationService::commit(world, request);
  ASSERT_TRUE(second.valid) << second.rejection_reason;
  formation = ArmyFormationRegistry::for_world(world).find(second.group_id);
  ASSERT_NE(formation, nullptr);
  EXPECT_EQ(formation->intent, ArmyFormationIntent::Column);
  EXPECT_FALSE(formation->manoeuvre.wheel_ordered);
  EXPECT_FLOAT_EQ(formation->manoeuvre.centre_yield, 0.0F);
}
