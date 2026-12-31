#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <vector>

#include "core/component.h"
#include "core/world.h"
#include "formation/army_formation_planner.h"
#include "systems/formation_combat_geometry.h"
#include "systems/nation_registry.h"
#include "systems/troop_profile_service.h"
#include "tests/systems/formation_combat_geometry/fixture.h"
#include "units/factory.h"
#include "units/spawn_type.h"

namespace Tests::FormationGeometry {

TEST_F(FormationCombatGeometry, NationTroopProfileOwnsFormationShape) {
  Engine::Core::UnitComponent roman;
  roman.spawn_type = Game::Units::SpawnType::Spearman;
  roman.nation_id = Game::Systems::NationID::RomanRepublic;
  Game::Systems::TroopProfile roman_profile;
  roman_profile.individuals_per_unit = 26;
  roman_profile.max_units_per_row = 7;
  roman_profile.visuals.formation_spacing = 1.05F;
  roman_profile.doctrine = "rome";
  auto const roman_definition =
      Game::Systems::FormationCombat::resolve_definition(roman, roman_profile);

  Engine::Core::UnitComponent carthaginian = roman;
  carthaginian.nation_id = Game::Systems::NationID::Carthage;
  Game::Systems::TroopProfile carthage_profile = roman_profile;
  carthage_profile.individuals_per_unit = 28;
  carthage_profile.doctrine = "carthage";
  auto const carthage_definition = Game::Systems::FormationCombat::resolve_definition(
      carthaginian, carthage_profile);

  EXPECT_EQ(roman_definition.total_count, 26);
  EXPECT_EQ(roman_definition.max_per_row, 7);
  EXPECT_EQ(roman_definition.doctrine, "rome");
  EXPECT_EQ(carthage_definition.total_count, 28);
  EXPECT_EQ(carthage_definition.max_per_row, 7);
  EXPECT_EQ(carthage_definition.doctrine, "carthage");
}

TEST_F(FormationCombatGeometry, ShippedRostersKeepBodiesClearAtDifferentSquadSizes) {
  using Game::Systems::FormationCombat::resolve_layout;
  auto const& nations = Game::Systems::NationRegistry::instance().get_all_nations();
  ASSERT_FALSE(nations.empty());
  Game::Units::UnitFactoryRegistry factory;
  Game::Units::register_built_in_units(factory);
  Engine::Core::World world;
  int player_id = 0;
  for (auto const& nation : nations) {
    for (auto const& troop : nation.available_troops) {
      SCOPED_TRACE(nation.display_name + "/" + troop.display_name);
      auto const spawn = Game::Units::spawn_typeFromTroopType(troop.unit_type);
      auto const spawned = factory.create(
          spawn,
          world,
          {.player_id = ++player_id, .spawn_type = spawn, .nation_id = nation.id});
      ASSERT_NE(spawned, nullptr);
      auto* entity = world.get_entity(spawned->id());
      ASSERT_NE(entity, nullptr);
      auto* unit = entity->get_component<Engine::Core::UnitComponent>();
      ASSERT_NE(unit, nullptr);
      int const full_count =
          Game::Systems::FormationCombat::resolve_definition(*unit).total_count;
      EXPECT_EQ(resolve_layout(*entity).total_count, full_count);
      for (int const count : {1, std::max(1, full_count / 2), full_count}) {
        SCOPED_TRACE(count);
        unit->render_individuals_per_unit_override = count;
        auto const layout = resolve_layout(*entity);
        ASSERT_EQ(layout.all_slots.size(), static_cast<std::size_t>(count));
        if (count == 1) {
          EXPECT_FLOAT_EQ(layout.all_slots.front().local_x, 0.0F);
          EXPECT_FLOAT_EQ(layout.all_slots.front().local_z, 0.0F);
        }
        for (std::size_t i = 0; i < layout.all_slots.size(); ++i) {
          auto const& a = layout.all_slots[i];
          for (std::size_t j = i + 1; j < layout.all_slots.size(); ++j) {
            auto const& b = layout.all_slots[j];
            EXPECT_GE(std::hypot(a.local_x - b.local_x, a.local_z - b.local_z),
                      2.0F * layout.body_radius)
                << "soldiers " << a.index << " and " << b.index;
          }
        }
      }
    }
  }
}

TEST_F(FormationCombatGeometry, CompactSlingersFitInMixedArmyLineAndColumn) {
  using Game::Formation::ArmyFormationIntent;
  using Game::Formation::ArmyFormationPlanner;
  using Game::Systems::NationID;
  using Game::Units::TroopType;

  Engine::Core::World world;
  Game::Units::UnitFactoryRegistry factory;
  Game::Units::register_built_in_units(factory);
  std::vector<Engine::Core::EntityID> ids;
  for (auto const type : {TroopType::Slinger,
                          TroopType::Archer,
                          TroopType::Swordsman,
                          TroopType::HorseArcher,
                          TroopType::HorseSpearman}) {
    auto const spawn = Game::Units::spawn_typeFromTroopType(type);
    auto const spawned = factory.create(
        spawn,
        world,
        {.player_id = 1, .spawn_type = spawn, .nation_id = NationID::Carthage});
    ASSERT_NE(spawned, nullptr);
    ids.push_back(spawned->id());
  }
  auto const slinger_layout =
      Game::Systems::FormationCombat::resolve_layout(*world.get_entity(ids.front()));
  EXPECT_EQ(slinger_layout.total_count, 16);
  EXPECT_EQ(slinger_layout.rows, 3);
  EXPECT_EQ(slinger_layout.cols, 6);

  auto const members = ArmyFormationPlanner::collect_members(world, ids);
  ASSERT_EQ(members.size(), ids.size());
  auto area_for = [&](Engine::Core::EntityID id) {
    auto const member = std::ranges::find(
        members, id, &Game::Formation::ArmyFormationMember::entity_id);
    EXPECT_NE(member, members.end());
    return member == members.end() ? 0.0F : member->half_width * member->half_depth;
  };
  EXPECT_LT(area_for(ids[0]), 1.2F * area_for(ids[1]));
  EXPECT_LT(area_for(ids[0]), 1.2F * area_for(ids[2]));

  for (auto const intent : {ArmyFormationIntent::Line, ArmyFormationIntent::Column}) {
    Game::Formation::ArmyFormationRequest request;
    request.members = ids;
    request.intent = intent;
    request.resolve_terrain = false;
    auto const plan = ArmyFormationPlanner::plan(world, request);
    ASSERT_TRUE(plan.valid) << plan.rejection_reason;
    ASSERT_EQ(plan.slot_list.size(), ids.size());
    auto const [first, second] =
        ArmyFormationPlanner::first_overlap(plan.slot_list, 0.0F);
    EXPECT_EQ(first, -1) << "slots " << first << " and " << second << " overlap";
  }
}

TEST_F(FormationCombatGeometry, SlotPresenceRespectsCountOverridesAndSquadStrength) {
  Engine::Core::World world;
  auto* entity = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  for (bool nation_profile : {false, true}) {
    unit->uses_nation_formation_profile = nation_profile;
    for (int override_count : {0, 1, 12}) {
      unit->render_individuals_per_unit_override = override_count;
      for (int strength : {0, 1, 4}) {
        unit->squad_strength = strength;
        EXPECT_EQ(
            Game::Systems::FormationCombat::has_formation_slots(*entity),
            Game::Systems::FormationCombat::resolve_definition(*unit).total_count > 1);
      }
    }
  }
  entity->add_component<Engine::Core::BuildingComponent>();
  EXPECT_FALSE(Game::Systems::FormationCombat::has_formation_slots(*entity));
  entity->remove_component<Engine::Core::BuildingComponent>();
  entity->add_component<Engine::Core::ElephantComponent>();
  EXPECT_FALSE(Game::Systems::FormationCombat::has_formation_slots(*entity));
}

TEST_F(FormationCombatGeometry, NavigationUsesTheCompressedAuthoredWidth) {
  Engine::Core::World world;
  auto* entity = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  unit->render_individuals_per_unit_override = 30;
  namespace Geometry = Game::Systems::FormationCombat;
  auto const layout = Geometry::resolve_layout(*entity);
  float const scale = Geometry::minimum_formation_scale(layout);
  float const clearance = Geometry::formation_navigation_clearance(*entity);
  EXPECT_LE(clearance, Geometry::formation_lateral_half_extent(layout));
  for (auto const& slot : layout.live_slots) {
    EXPECT_LE(std::abs(slot.local_x) * scale + layout.body_radius, clearance + 1e-5F);
  }
  for (auto const& a : layout.live_slots) {
    for (auto const& b : layout.live_slots) {
      if (a.index != b.index) {
        EXPECT_GE(std::hypot(a.local_x - b.local_x, a.local_z - b.local_z) * scale,
                  layout.body_radius * 2.0F);
      }
    }
  }
}

TEST_F(FormationCombatGeometry, BuildersRingTheSiteTheyAreRaising) {
  Engine::Core::World world;
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  auto* unit =
      entity->add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 10.0F);
  auto* builder = entity->add_component<Engine::Core::BuilderProductionComponent>();
  transform->position = {6.0F, 0.0F, -4.0F};
  transform->rotation.y = 30.0F;
  transform->scale = {0.5F, 0.5F, 0.5F};
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->render_individuals_per_unit_override = 6;
  builder->in_progress = true;
  builder->at_construction_site = true;
  builder->has_construction_site = true;
  builder->product_type = "home";
  builder->construction_site_x = 6.0F;
  builder->construction_site_z = -4.0F;

  auto const layout = Game::Systems::FormationCombat::resolve_layout(*entity);
  ASSERT_EQ(layout.live_slots.size(), 6U);

  float min_bearing = 360.0F;
  float max_bearing = -360.0F;
  for (auto const& slot : layout.live_slots) {
    float const dx = slot.world_x - 6.0F;
    float const dz = slot.world_z + 4.0F;
    EXPECT_GT(std::max(std::abs(dx), std::abs(dz)), 2.1F);
    float const bearing = std::atan2(dx, dz) * 180.0F / 3.14159265F;
    min_bearing = std::min(min_bearing, bearing);
    max_bearing = std::max(max_bearing, bearing);
  }
  EXPECT_GT(max_bearing - min_bearing, 180.0F);
}

TEST_F(FormationCombatGeometry,
       TraversalAnchorsDriveSpatialQueriesWithoutPresentation) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 3.0F, 90.0F);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_FALSE(layout.live_slots.empty());
  auto* traversal =
      unit->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  Engine::Core::UnitTraversalSlotState slot;
  slot.slot_index = layout.live_slots.front().index;
  slot.current_local_x = 1.25F;
  slot.current_local_z = -2.5F;
  slot.alive = true;
  traversal->slot_states.push_back(slot);

  auto const anchors =
      Game::Systems::FormationCombat::soldier_spatial_anchors(*unit, layout);

  ASSERT_FALSE(anchors.empty());
  EXPECT_EQ(anchors.front().source,
            Game::Systems::FormationCombat::SoldierAnchorSource::TraversalLayout);
  EXPECT_FLOAT_EQ(anchors.front().local_x, 1.25F);
  EXPECT_FLOAT_EQ(anchors.front().local_z, -2.5F);
  EXPECT_NEAR(anchors.front().world_x, -2.5F, 0.0001F);
  EXPECT_NEAR(anchors.front().world_z, 1.75F, 0.0001F);
}

TEST_F(FormationCombatGeometry, PresentationFactsComposeOverTraversalAnchors) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_FALSE(layout.live_slots.empty());
  auto const slot_index = layout.live_slots.front().index;
  auto* traversal =
      unit->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  traversal->slot_states.push_back({.slot_index = slot_index,
                                    .current_local_x = 8.0F,
                                    .current_local_z = 9.0F,
                                    .alive = true});
  auto* presentation =
      unit->add_component<Engine::Core::FormationPresentationComponent>();
  presentation->soldiers.push_back({.slot_index = slot_index,
                                    .local_x = -1.5F,
                                    .local_z = 2.25F,
                                    .local_yaw = 31.0F,
                                    .alive = true});

  auto const anchors =
      Game::Systems::FormationCombat::soldier_spatial_anchors(*unit, layout);

  ASSERT_FALSE(anchors.empty());
  EXPECT_EQ(anchors.front().source,
            Game::Systems::FormationCombat::SoldierAnchorSource::PresentationFacts);
  EXPECT_FLOAT_EQ(anchors.front().local_x, -1.5F);
  EXPECT_FLOAT_EQ(anchors.front().local_z, 2.25F);
  EXPECT_FLOAT_EQ(anchors.front().local_yaw, 31.0F);
}

TEST_F(FormationCombatGeometry, ABlastFollowsTheMenWhoRanAheadOfTheirUnit) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_FALSE(layout.live_slots.empty());
  auto* presentation =
      unit->add_component<Engine::Core::FormationPresentationComponent>();
  for (auto const& slot : layout.live_slots) {
    presentation->soldiers.push_back({.slot_index = slot.index,
                                      .local_x = slot.local_x,
                                      .local_z = slot.local_z + 5.0F,
                                      .alive = true});
  }

  auto const struck = Game::Systems::FormationCombat::man_in_the_middle(*unit, 0.0F);
  ASSERT_TRUE(struck.has_value());
  EXPECT_NEAR(struck->z(), 5.0F, 1.0F);
  EXPECT_TRUE(Game::Systems::FormationCombat::blast_reaches(*unit, *struck, 1.0F));
  EXPECT_TRUE(Game::Systems::FormationCombat::blast_reaches(*unit, {}, 1.0F))
      << "a blast on the unit's own position must always count";
  EXPECT_FALSE(Game::Systems::FormationCombat::blast_reaches(
      *unit, QVector3D(0.0F, 0.0F, -6.0F), 1.0F));
}

TEST_F(FormationCombatGeometry, EngagementPairsMeasureComposedTraversalAnchors) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 20.0F, 0.0F);
  auto const attacker_layout =
      Game::Systems::FormationCombat::resolve_layout(*attacker);
  auto const target_layout = Game::Systems::FormationCombat::resolve_layout(*target);
  ASSERT_FALSE(attacker_layout.live_slots.empty());
  ASSERT_FALSE(target_layout.live_slots.empty());
  auto const attacker_slot = attacker_layout.live_slots.front().index;
  auto const target_slot = target_layout.live_slots.front().index;
  auto* attacker_traversal =
      attacker->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  attacker_traversal->slot_states.push_back({.slot_index = attacker_slot,
                                             .current_local_x = 0.0F,
                                             .current_local_z = 10.0F,
                                             .alive = true});
  auto* target_traversal =
      target->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  target_traversal->slot_states.push_back({.slot_index = target_slot,
                                           .current_local_x = 0.0F,
                                           .current_local_z = -10.0F,
                                           .alive = true});

  auto const pairs = Game::Systems::FormationCombat::engagement_pairs(
      *attacker, *target, attacker_layout, target_layout);
  auto const pair = std::find_if(pairs.begin(), pairs.end(), [attacker_slot](auto& p) {
    return p.attacker_slot == attacker_slot;
  });

  ASSERT_NE(pair, pairs.end());
  EXPECT_EQ(pair->target_slot, target_slot);
  EXPECT_NEAR(pair->root_distance, 0.0F, 0.0001F);
}

TEST_F(FormationCombatGeometry, CompactFixtureOverrideKeepsProfileFrontage) {
  Engine::Core::UnitComponent unit;
  unit.spawn_type = Game::Units::SpawnType::Spearman;
  unit.nation_id = Game::Systems::NationID::RomanRepublic;
  unit.render_individuals_per_unit_override = 3;
  Game::Systems::TroopProfile profile;
  profile.individuals_per_unit = 26;
  profile.max_units_per_row = 7;
  profile.visuals.formation_spacing = 1.05F;

  auto const definition =
      Game::Systems::FormationCombat::resolve_definition(unit, profile);

  EXPECT_EQ(definition.total_count, 3);
  EXPECT_EQ(definition.max_per_row, 3);
}

} // namespace Tests::FormationGeometry
