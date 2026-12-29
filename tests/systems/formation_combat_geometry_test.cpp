#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "core/component.h"
#include "core/world.h"
#include "formation/army_formation_planner.h"
#include "formation/army_formation_registry.h"
#include "map/bridge_geometry.h"
#include "map/map_definition.h"
#include "map/scatter/world_prop_clearance_index.h"
#include "map/terrain_service.h"
#include "session/session_context.h"
#include "systems/builder_product_types.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_system/attack_processor.h"
#include "systems/combat_system/combat_action_processor.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/combat_system/damage_application.h"
#include "systems/combat_system/formation_contact_processor.h"
#include "systems/combat_system/formation_presentation_publisher.h"
#include "systems/combat_system/formation_soldier_walk.h"
#include "systems/combat_system/formation_terrain_constraint.h"
#include "systems/default_content.h"
#include "systems/formation_combat_geometry.h"
#include "systems/movement/movement_pipeline.h"
#include "systems/nation_registry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/rigid_bodies.h"
#include "systems/troop_profile_service.h"
#include "tests/support/movement_test_access.h"
#include "units/factory.h"

namespace {

auto add_spearmen(Engine::Core::World& world,
                  int owner,
                  float z,
                  float yaw) -> Engine::Core::Entity* {
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  auto* unit =
      entity->add_component<Engine::Core::UnitComponent>(120, 120, 2.5F, 15.0F);
  auto* attack = entity->add_component<Engine::Core::AttackComponent>();
  transform->position = {0.0F, 0.0F, z};
  transform->rotation.y = yaw;
  transform->scale = {0.55F, 0.55F, 0.55F};
  unit->owner_id = owner;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->render_individuals_per_unit_override = 12;
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->melee_range = 2.5F;
  return entity;
}

auto add_elephant(Engine::Core::World& world,
                  int owner,
                  float z) -> Engine::Core::Entity* {
  auto* entity = world.create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  auto* unit =
      entity->add_component<Engine::Core::UnitComponent>(300, 300, 3.5F, 35.0F);
  auto* attack = entity->add_component<Engine::Core::AttackComponent>();
  auto* elephant = entity->add_component<Engine::Core::ElephantComponent>();
  transform->position = {0.0F, 0.0F, z};
  transform->scale = {2.0F, 2.0F, 2.0F};
  unit->owner_id = owner;
  unit->spawn_type = Game::Units::SpawnType::Elephant;
  attack->can_melee = true;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->melee_range = 3.5F;
  elephant->trample_radius = 2.5F;
  return entity;
}

class FormationCombatGeometry : public ::testing::Test {
protected:
  static constexpr int k_map = 48;

  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    Game::Systems::TroopProfileService::instance().clear();
    Game::Systems::TroopProfileService::instance().prime();
    Game::Systems::NavGrid::initialize(k_map, k_map);
  }

  void TearDown() override { Game::Systems::NationRegistry::instance().clear(); }
};

} // namespace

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

TEST_F(FormationCombatGeometry, DamageCarrierRotatesOnlyAcrossClosestContactBand) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* action = attacker->add_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  std::vector<Engine::Core::FormationEngagementPair> const pairs{
      {.attacker_slot = 0,
       .target_slot = 0,
       .root_distance = 1.0F,
       .surface_gap = 0.10F},
      {.attacker_slot = 1,
       .target_slot = 0,
       .root_distance = 1.05F,
       .surface_gap = 0.15F},
      {.attacker_slot = 2,
       .target_slot = 0,
       .root_distance = 2.0F,
       .surface_gap = 1.10F},
  };

  for (std::uint8_t sequence = 0; sequence < 24; ++sequence) {
    action->melee_attack_sequence = sequence;
    auto const selected = Game::Systems::FormationCombat::select_damage_engagement_pair(
        *attacker, 99U, pairs);
    ASSERT_TRUE(selected.has_value());
    EXPECT_LT(selected->surface_gap, 0.30F);
    EXPECT_NE(selected->attacker_slot, 2U);
  }
}

TEST_F(FormationCombatGeometry, MeleeUsesVisibleFormationContactNotEntityRange) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);

  auto geometry = Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  ASSERT_TRUE(geometry.uses_formation_slots);
  EXPECT_GT(geometry.surface_gap, 0.5F);
  EXPECT_FALSE(Game::Systems::Combat::is_in_range(attacker, target, 2.5F));

  auto* target_transform = target->get_component<Engine::Core::TransformComponent>();
  target_transform->position.z = geometry.contact_center_distance;
  geometry = Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  EXPECT_NEAR(geometry.surface_gap, 0.0F, 0.0001F);
  EXPECT_FALSE(Game::Systems::Combat::is_in_range(attacker, target, 2.5F));

  target_transform->position.z = geometry.engagement_center_distance;
  geometry = Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  EXPECT_TRUE(geometry.formation_overlap_required);
  EXPECT_LT(geometry.center_distance, geometry.contact_center_distance);
  EXPECT_TRUE(Game::Systems::Combat::is_in_range(attacker, target, 2.5F));
}

TEST_F(FormationCombatGeometry, ElephantChasePenetratesDeepIntoInfantryFootprint) {
  Engine::Core::World world;
  auto* elephant = add_elephant(world, 1, 0.0F);
  auto* infantry = add_spearmen(world, 2, 10.0F, 180.0F);
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*elephant, *infantry);
  ASSERT_TRUE(geometry.uses_formation_slots);
  ASSERT_FALSE(geometry.formation_overlap_required);
  ASSERT_GT(geometry.engagement_center_distance, 0.0F);
  EXPECT_LT(geometry.engagement_center_distance, geometry.center_distance - 1.40F);
  EXPECT_NEAR(Game::Systems::FormationCombat::resolve_layout(*elephant).body_radius,
              2.30F,
              0.001F);

  auto* target = elephant->add_component<Engine::Core::AttackTargetComponent>();
  target->target_id = infantry->get_id();
  target->should_chase = true;
  elephant->get_component<Engine::Core::AttackComponent>()->time_since_last = 0.0F;
  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);

  auto* movement = elephant->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_TRUE(movement->get_has_target());
  auto const* target_transform =
      infantry->get_component<Engine::Core::TransformComponent>();
  float const queued_center_distance =
      std::hypot(target_transform->position.x - movement->get_target_x(),
                 target_transform->position.z - movement->get_target_y());
  float const expected_penetration_distance = geometry.engagement_center_distance;
  EXPECT_NEAR(queued_center_distance, expected_penetration_distance, 0.05F);
  EXPECT_LT(queued_center_distance, geometry.center_distance - 1.40F);

  auto* elephant_transform =
      elephant->get_component<Engine::Core::TransformComponent>();
  elephant_transform->position.z =
      target_transform->position.z - geometry.contact_center_distance;
  movement->stop();
  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FALSE(elephant->get_component<Engine::Core::AttackComponent>()->in_melee_lock);
}

TEST_F(FormationCombatGeometry, ElephantFightStateClearsWhenOpponentIsGone) {
  Engine::Core::World world;
  auto* elephant = add_elephant(world, 1, 0.0F);
  auto* infantry = add_spearmen(world, 2, 1.0F, 180.0F);
  infantry->get_component<Engine::Core::UnitComponent>()->health = 0;

  auto* attack = elephant->get_component<Engine::Core::AttackComponent>();
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = infantry->get_id();
  auto* target = elephant->add_component<Engine::Core::AttackTargetComponent>();
  target->target_id = infantry->get_id();
  target->should_chase = true;
  auto* combat = elephant->add_component<Engine::Core::CombatStateComponent>();
  combat->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat->state_time = 0.1F;
  combat->state_duration = 0.5F;
  auto* action = elephant->add_component<Engine::Core::RpgCommanderActionComponent>();
  action->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::RtsSwordStrike);
  action->active_target_id = infantry->get_id();
  action->action_running = true;

  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);
  Engine::Core::publish_creature_presentation(elephant, &world);

  EXPECT_FALSE(attack->in_melee_lock);
  EXPECT_EQ(elephant->get_component<Engine::Core::AttackTargetComponent>(), nullptr);
  EXPECT_EQ(combat->animation_state, Engine::Core::CombatAnimationState::Idle);
  EXPECT_EQ(action->combat_action_id, 0U);
  EXPECT_FALSE(action->action_running);
  auto const* presentation =
      elephant->get_component<Engine::Core::CreaturePresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  EXPECT_FALSE(presentation->is_attacking);
  EXPECT_FALSE(presentation->combat_active);
}

TEST_F(FormationCombatGeometry, DeepOverlapEngagesEveryLivingSoldier) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;

  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  Game::Systems::Combat::update_formation_contacts(&world);

  auto const* contact =
      attacker->get_component<Engine::Core::FormationContactComponent>();
  ASSERT_NE(contact, nullptr);
  EXPECT_TRUE(contact->in_contact);
  EXPECT_EQ(contact->target_id, target->get_id());
  ASSERT_EQ(contact->engaged_soldier_indices.size(), 12U);
  ASSERT_EQ(contact->engagement_pairs.size(), 12U);
  EXPECT_LE(Game::Systems::FormationCombat::contact_geometry(*attacker, *target)
                .center_distance,
            geometry.engagement_center_distance + 0.001F);

  auto const* presentation =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_EQ(presentation->soldiers.size(), 12U);
  EXPECT_EQ(presentation->target_id, target->get_id());
  EXPECT_TRUE(presentation->target_alive);
  EXPECT_TRUE(presentation->melee_ordered);
  EXPECT_FALSE(presentation->allow_full_body_hit_reaction);
  for (auto const& directive : presentation->soldiers) {
    auto const pair =
        std::find_if(contact->engagement_pairs.begin(),
                     contact->engagement_pairs.end(),
                     [&](auto const& candidate) {
                       return candidate.attacker_slot == directive.slot_index;
                     });
    EXPECT_EQ(directive.opponent_id == target->get_id(),
              pair != contact->engagement_pairs.end());
    if (pair != contact->engagement_pairs.end()) {
      EXPECT_NE(directive.action, Engine::Core::FormationSoldierAction::FollowUnit);
      EXPECT_NE(directive.combat_role, Engine::Core::FormationSoldierCombatRole::None);
      EXPECT_EQ(directive.target_slot, pair->target_slot);
      EXPECT_EQ(directive.engagement_surface_gap, pair->surface_gap);
      if (directive.engagement_surface_gap >
          attacker->get_component<Engine::Core::AttackComponent>()->melee_range) {
        EXPECT_EQ(directive.combat_role,
                  Engine::Core::FormationSoldierCombatRole::Ready);
      }
    }
  }
  EXPECT_TRUE(std::any_of(presentation->soldiers.begin() + 1,
                          presentation->soldiers.end(),
                          [&](auto const& soldier) {
                            return soldier.combat_role !=
                                   presentation->soldiers.front().combat_role;
                          }))
      << "a fully engaged formation should not animate as one synchronized block";
}

TEST_F(FormationCombatGeometry, EngagedSoldiersTakeTurnsStrikingAndDefending) {
  using Role = Engine::Core::FormationSoldierCombatRole;
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 0.5F, 180.0F);
  attacker->add_component<Engine::Core::AttackTargetComponent>()->target_id =
      target->get_id();

  std::array<bool, 12> struck{};
  std::array<bool, 12> defended{};
  bool varied_roles = false;
  for (int tick = 0; tick < 360; ++tick) {
    Game::Systems::Combat::update_formation_contacts(&world, 1.0F / 30.0F);
    auto const* presentation =
        attacker->get_component<Engine::Core::FormationPresentationComponent>();
    ASSERT_NE(presentation, nullptr);
    ASSERT_EQ(presentation->soldiers.size(), struck.size());
    for (auto const& soldier : presentation->soldiers) {
      struck[soldier.slot_index] |= soldier.combat_role == Role::LeadStrike ||
                                    soldier.combat_role == Role::SupportStrike;
      defended[soldier.slot_index] |=
          soldier.combat_role == Role::Guard || soldier.combat_role == Role::StepOut;
      varied_roles |= soldier.combat_role != presentation->soldiers.front().combat_role;
    }
  }
  EXPECT_TRUE(varied_roles) << "the entire rank must not swing in unison";
  for (std::size_t slot = 0; slot < struck.size(); ++slot) {
    EXPECT_TRUE(struck[slot]) << "soldier " << slot << " never took a swing";
    EXPECT_TRUE(defended[slot]) << "soldier " << slot << " never defended";
  }
}

TEST_F(FormationCombatGeometry, EngagementWaitsForFormationFootprintsToMerge) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 6.0F, 180.0F);

  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  auto const attacker_layout =
      Game::Systems::FormationCombat::resolve_layout(*attacker);
  auto const target_layout = Game::Systems::FormationCombat::resolve_layout(*target);
  float const minimum_spacing =
      std::min(attacker_layout.spacing, target_layout.spacing);

  EXPECT_LT(geometry.engagement_center_distance,
            geometry.contact_center_distance - minimum_spacing * 0.45F);
  EXPECT_LE(geometry.engagement_center_distance, minimum_spacing * 0.5F);

  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;
  auto const engaged =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  EXPECT_TRUE(
      Game::Systems::FormationCombat::contact_is_active(*attacker, *target, engaged));
  EXPECT_LE(engaged.center_distance, minimum_spacing * 0.5F);
}

TEST_F(FormationCombatGeometry, SettledCombatSlotsDoNotSlideOnAnIndependentClock) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 6.0F, 180.0F);
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;
  attacker->add_component<Engine::Core::AttackTargetComponent>()->target_id =
      target->get_id();

  constexpr float dt = 1.0F / 30.0F;
  for (int frame = 0; frame < 90; ++frame) {
    Game::Systems::Combat::update_formation_contacts(&world, dt);
  }
  auto const* presentation =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  auto const settled = presentation->soldiers;
  ASSERT_FALSE(settled.empty());
  for (int frame = 0; frame < 60; ++frame) {
    Game::Systems::Combat::update_formation_contacts(&world, dt);
    for (std::size_t i = 0; i < settled.size(); ++i) {
      auto const& soldier = presentation->soldiers[i];
      EXPECT_NEAR(soldier.local_x, settled[i].local_x, 0.001F);
      EXPECT_NEAR(soldier.local_z, settled[i].local_z, 0.001F);
      EXPECT_LT(std::hypot(soldier.contact_offset_x, soldier.contact_offset_z),
                presentation->spacing * 0.30F);
    }
  }
}

TEST_F(FormationCombatGeometry, LastLivingFormationBodyPublishesOwnedHitReaction) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto* attacker_unit = attacker->get_component<Engine::Core::UnitComponent>();
  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();
  attacker_unit->render_individuals_per_unit_override = 2;
  target_unit->render_individuals_per_unit_override = 2;
  attacker_unit->health = attacker_unit->max_health / 2;
  target_unit->health = target_unit->max_health / 2;
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;

  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  Game::Systems::Combat::update_formation_contacts(&world);

  auto const* presentation =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  EXPECT_EQ(std::count_if(presentation->soldiers.begin(),
                          presentation->soldiers.end(),
                          [](auto const& soldier) { return soldier.alive; }),
            1);
  EXPECT_TRUE(presentation->allow_full_body_hit_reaction);
}

TEST_F(FormationCombatGeometry, PresentationPublishesStableSlotsBeforeContact) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 6.0F, 180.0F);
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();

  Game::Systems::Combat::update_formation_contacts(&world);

  auto const* presentation =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_EQ(presentation->soldiers.size(), 12U);
  for (std::size_t index = 0; index < presentation->soldiers.size(); ++index) {
    auto const& directive = presentation->soldiers[index];
    EXPECT_EQ(directive.slot_index, index);
    EXPECT_TRUE(directive.alive);
    EXPECT_EQ(directive.action, Engine::Core::FormationSoldierAction::MeleeReady);
  }
}

TEST_F(FormationCombatGeometry,
       TargetDeathPublishesFollowThroughWithoutNewAttackPermission) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  auto* combat = attacker->add_component<Engine::Core::CombatStateComponent>();
  combat->animation_state = Engine::Core::CombatAnimationState::Strike;

  Game::Systems::Combat::update_formation_contacts(&world);
  auto const* before =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(before, nullptr);
  auto const engaged_before = static_cast<std::size_t>(std::count_if(
      before->soldiers.begin(), before->soldiers.end(), [](auto const& soldier) {
        return soldier.action == Engine::Core::FormationSoldierAction::MeleeEngaged;
      }));
  ASSERT_GT(engaged_before, 0U);

  target->get_component<Engine::Core::UnitComponent>()->health = 0;
  Game::Systems::Combat::update_formation_contacts(&world);

  auto const* after =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(after, nullptr);
  auto const follow_through = static_cast<std::size_t>(std::count_if(
      after->soldiers.begin(), after->soldiers.end(), [](auto const& soldier) {
        return soldier.action ==
               Engine::Core::FormationSoldierAction::MeleeFollowThrough;
      }));
  EXPECT_EQ(follow_through, engaged_before);
}

TEST(CreaturePresentation, PublishesOneCombatContractForEveryCreaturePipeline) {
  for (auto const spawn_type : {Game::Units::SpawnType::Spearman,
                                Game::Units::SpawnType::MountedSwordsman,
                                Game::Units::SpawnType::Elephant}) {
    Engine::Core::World world;
    auto* entity = world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>();
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->spawn_type = spawn_type;
    auto* attack = entity->add_component<Engine::Core::AttackComponent>();
    attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
    auto* combat = entity->add_component<Engine::Core::CombatStateComponent>();
    combat->animation_state = Engine::Core::CombatAnimationState::Strike;
    combat->attack_family = Engine::Core::CombatAttackFamily::Spear;
    combat->state_time = 0.15F;
    combat->state_duration = 0.30F;

    Engine::Core::publish_creature_presentation(entity, &world);

    auto const* presentation =
        entity->get_component<Engine::Core::CreaturePresentationComponent>();
    ASSERT_NE(presentation, nullptr);
    EXPECT_TRUE(presentation->snapshot_valid);
    EXPECT_TRUE(presentation->combat_active);
    EXPECT_TRUE(presentation->is_attacking);
    EXPECT_TRUE(presentation->is_melee);
    EXPECT_EQ(presentation->combat_phase, Engine::Core::CombatAnimationState::Strike);
    EXPECT_FLOAT_EQ(presentation->combat_phase_progress, 0.5F);
  }
}

TEST(CreaturePresentation, FormationAggregateHitCannotPublishAFullBodyInterrupt) {
  Engine::Core::World world;
  auto* entity = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* formation =
      entity->add_component<Engine::Core::FormationPresentationComponent>();
  formation->allow_full_body_hit_reaction = false;
  auto* hit = entity->add_component<Engine::Core::HitFeedbackComponent>();
  hit->is_reacting = true;
  hit->reaction_intensity = 1.0F;

  Engine::Core::publish_creature_presentation(entity, &world);

  auto const* presentation =
      entity->get_component<Engine::Core::CreaturePresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  EXPECT_FALSE(presentation->allow_full_body_hit_reaction);
  EXPECT_FALSE(presentation->is_hit_reacting);
  EXPECT_FLOAT_EQ(presentation->hit_reaction_intensity, 0.0F);
}

TEST_F(FormationCombatGeometry, UnequalFormationsGiveEveryAttackerAnOpponentLane) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  target->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Swordsman;
  target->get_component<Engine::Core::TransformComponent>()->scale = {0.6F, 0.6F, 0.6F};
  target->get_component<Engine::Core::UnitComponent>()->health = 40;
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;

  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  Game::Systems::Combat::update_formation_contacts(&world);

  auto const* contact =
      attacker->get_component<Engine::Core::FormationContactComponent>();
  ASSERT_NE(contact, nullptr);
  ASSERT_TRUE(contact->in_contact);
  ASSERT_EQ(contact->engagement_pairs.size(), 12U);
  std::vector<std::uint16_t> target_slots;
  for (auto const& pair : contact->engagement_pairs) {
    EXPECT_EQ(std::count(contact->engaged_soldier_indices.begin(),
                         contact->engaged_soldier_indices.end(),
                         pair.attacker_slot),
              1);
    target_slots.push_back(pair.target_slot);
  }
  std::sort(target_slots.begin(), target_slots.end());
  target_slots.erase(std::unique(target_slots.begin(), target_slots.end()),
                     target_slots.end());
  EXPECT_LT(target_slots.size(), contact->engagement_pairs.size())
      << "opponent lanes may be shared when the target has fewer survivors";
}

TEST_F(FormationCombatGeometry, EngagementLeasePersistsUntilTargetDeath) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  auto* target_transform = target->get_component<Engine::Core::TransformComponent>();
  target_transform->position.z = geometry.engagement_center_distance;
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  Game::Systems::Combat::update_formation_contacts(&world);

  target_transform->position.z += 5.0F;
  Game::Systems::Combat::update_formation_contacts(&world);
  auto const* contact =
      attacker->get_component<Engine::Core::FormationContactComponent>();
  ASSERT_NE(contact, nullptr);
  EXPECT_TRUE(contact->in_contact);
  EXPECT_TRUE(Game::Systems::Combat::is_in_range(attacker, target, 2.5F));

  target->get_component<Engine::Core::UnitComponent>()->health = 0;
  Game::Systems::Combat::update_formation_contacts(&world);
  EXPECT_FALSE(contact->in_contact);
  EXPECT_FALSE(Game::Systems::Combat::is_in_range(attacker, target, 2.5F));
}

TEST_F(FormationCombatGeometry,
       ReinforcementJoinsAnExistingFormationFightAtTheSharedCenter) {
  Engine::Core::World world;
  auto* primary = add_spearmen(world, 1, -6.0F, 0.0F);
  auto* defender = add_spearmen(world, 2, 0.0F, 180.0F);
  auto* reinforcement = add_spearmen(world, 1, 6.0F, 180.0F);

  auto const primary_geometry =
      Game::Systems::FormationCombat::contact_geometry(*primary, *defender);
  primary->get_component<Engine::Core::TransformComponent>()->position.z =
      -primary_geometry.engagement_center_distance;
  auto const reinforcement_geometry =
      Game::Systems::FormationCombat::contact_geometry(*reinforcement, *defender);
  reinforcement->get_component<Engine::Core::TransformComponent>()->position.z =
      reinforcement_geometry.engagement_center_distance;

  auto* primary_attack = primary->get_component<Engine::Core::AttackComponent>();
  auto* defender_attack = defender->get_component<Engine::Core::AttackComponent>();
  primary_attack->in_melee_lock = true;
  primary_attack->melee_lock_target_id = defender->get_id();
  defender_attack->in_melee_lock = true;
  defender_attack->melee_lock_target_id = primary->get_id();

  auto const shared_center_geometry =
      Game::Systems::FormationCombat::contact_geometry(*reinforcement, *defender);
  EXPECT_LE(shared_center_geometry.center_distance,
            shared_center_geometry.engagement_center_distance + 0.001F);
  EXPECT_TRUE(Game::Systems::FormationCombat::contact_is_active(
      *reinforcement, *defender, shared_center_geometry));

  auto* reinforcement_attack =
      reinforcement->get_component<Engine::Core::AttackComponent>();
  reinforcement_attack->melee_cooldown = 0.0F;
  reinforcement_attack->time_since_last = 1.0F;
  auto* target_ref =
      reinforcement->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = defender->get_id();
  target_ref->should_chase = true;
  auto* movement = reinforcement->add_component<Engine::Core::MovementComponent>();
  MovementTestAccess::walk_to(*reinforcement, 0.0F, 0.0F);
  movement->set_manual_velocity(0.0F, -2.0F);

  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);
  Game::Systems::Combat::update_formation_contacts(&world);

  EXPECT_TRUE(reinforcement_attack->in_melee_lock);
  EXPECT_EQ(reinforcement_attack->melee_lock_target_id, defender->get_id());
  EXPECT_FALSE(movement->get_has_target());
  EXPECT_EQ(defender_attack->melee_lock_target_id, primary->get_id())
      << "joining a fight must not steal the defender's existing commitment";
  auto const* contact =
      reinforcement->get_component<Engine::Core::FormationContactComponent>();
  ASSERT_NE(contact, nullptr);
  EXPECT_TRUE(contact->in_contact);
  EXPECT_EQ(contact->engagement_pairs.size(), 12U);
  auto const* presentation =
      reinforcement->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  EXPECT_TRUE(presentation->melee_ordered);
  EXPECT_TRUE(std::all_of(
      presentation->soldiers.begin(),
      presentation->soldiers.end(),
      [defender](auto const& soldier) {
        return !soldier.alive ||
               (soldier.opponent_id == defender->get_id() &&
                soldier.combat_role != Engine::Core::FormationSoldierCombatRole::None &&
                soldier.action != Engine::Core::FormationSoldierAction::FollowUnit);
      }));
}

TEST_F(FormationCombatGeometry, ChargeLockAtVisibleOverlapTransitionsToMeleeContact) {
  Engine::Core::World world;
  auto* cavalry = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* infantry = add_spearmen(world, 2, 3.0F, 180.0F);
  cavalry->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::MountedSwordsman;

  auto initial = Game::Systems::FormationCombat::contact_geometry(*cavalry, *infantry);
  auto* infantry_transform =
      infantry->get_component<Engine::Core::TransformComponent>();

  infantry_transform->position.z =
      initial.contact_center_distance - initial.contact_tolerance * 0.5F;
  auto const overlap =
      Game::Systems::FormationCombat::contact_geometry(*cavalry, *infantry);
  ASSERT_TRUE(overlap.formation_overlap_required);
  ASSERT_GT(overlap.center_distance, overlap.engagement_center_distance);
  ASSERT_LE(overlap.surface_gap, 0.0F);
  ASSERT_GT(overlap.surface_gap, -overlap.contact_tolerance);
  EXPECT_FALSE(
      Game::Systems::FormationCombat::contact_is_active(*cavalry, *infantry, overlap));

  auto* attack = cavalry->get_component<Engine::Core::AttackComponent>();
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = infantry->get_id();

  EXPECT_TRUE(
      Game::Systems::FormationCombat::contact_is_active(*cavalry, *infantry, overlap));
  EXPECT_TRUE(Game::Systems::Combat::is_in_range(cavalry, infantry, 2.5F));
}

TEST_F(FormationCombatGeometry, CavalryStoppedBySpearsStillClosesIntoTheRanks) {
  Engine::Core::World world;
  auto* cavalry = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* wall = add_spearmen(world, 2, 3.0F, 180.0F);
  cavalry->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::MountedSwordsman;
  wall->add_component<Engine::Core::HoldModeComponent>();
  cavalry->add_component<Engine::Core::MountedChargeComponent>()
      ->last_impact_target_id = wall->get_id();

  // Within reach of a weapon, but with open ground between the ranks.
  auto const apart = Game::Systems::FormationCombat::contact_geometry(*cavalry, *wall);
  wall->get_component<Engine::Core::TransformComponent>()->position.z =
      apart.contact_center_distance + 0.5F;
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*cavalry, *wall);
  ASSERT_TRUE(geometry.formation_overlap_required);
  ASSERT_GT(geometry.surface_gap, 0.0F);

  EXPECT_FALSE(
      Game::Systems::FormationCombat::contact_is_active(*cavalry, *wall, geometry));
  EXPECT_FALSE(
      Game::Systems::FormationCombat::contact_is_active(*wall, *cavalry, geometry));
}

TEST_F(FormationCombatGeometry, RtsMeleeLockSurvivesSeparationUntilTargetDeath) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  auto* target_transform = target->get_component<Engine::Core::TransformComponent>();
  target_transform->position.z = geometry.engagement_center_distance;
  auto* attack = attacker->get_component<Engine::Core::AttackComponent>();
  attack->time_since_last = attack->melee_cooldown;
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  target_ref->should_chase = true;

  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);
  ASSERT_TRUE(attack->in_melee_lock);
  ASSERT_EQ(attack->melee_lock_target_id, target->get_id());

  target_transform->position.z += 8.0F;
  attack->time_since_last = 0.0F;
  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);
  EXPECT_TRUE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, target->get_id());

  target->get_component<Engine::Core::UnitComponent>()->health = 0;
  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);
  EXPECT_FALSE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, 0U);
}

TEST_F(FormationCombatGeometry, MovementAndFacingAreFrozenDuringRtsMeleeLock) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 12.0F);
  auto* target = add_spearmen(world, 2, 1.0F, 180.0F);
  auto* attack = attacker->get_component<Engine::Core::AttackComponent>();
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = target->get_id();
  auto* movement = attacker->add_component<Engine::Core::MovementComponent>();
  MovementTestAccess::walk_to(*attacker, 5.0F, 5.0F);
  movement->set_manual_velocity(2.0F, 1.0F);
  auto* transform = attacker->get_component<Engine::Core::TransformComponent>();
  QVector3D const initial_position(
      transform->position.x, transform->position.y, transform->position.z);
  float const initial_yaw = transform->rotation.y;
  transform->desired_yaw = 90.0F;
  transform->has_desired_yaw = true;

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.25F);

  EXPECT_FALSE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_vx(), 0.0F);
  EXPECT_FLOAT_EQ(movement->get_vz(), 0.0F);
  EXPECT_FLOAT_EQ(transform->position.x, initial_position.x());
  EXPECT_FLOAT_EQ(transform->position.z, initial_position.z());
  EXPECT_FLOAT_EQ(transform->rotation.y, initial_yaw);
  EXPECT_FALSE(transform->has_desired_yaw);
}

TEST_F(FormationCombatGeometry, PlayerOrdersCannotCancelALiveMeleeOpponent) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 1.0F, 180.0F);
  auto* replacement = add_spearmen(world, 2, 4.0F, 180.0F);
  auto* attack = attacker->get_component<Engine::Core::AttackComponent>();
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = target->get_id();
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  target_ref->should_chase = true;

  Game::Systems::CommandService::move_unit(
      world, attacker->get_id(), QVector3D(20.0F, 0.0F, 20.0F));
  EXPECT_TRUE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, target->get_id());
  EXPECT_EQ(attacker->get_component<Engine::Core::AttackTargetComponent>()->target_id,
            target->get_id());
  auto const* movement = attacker->get_component<Engine::Core::MovementComponent>();
  EXPECT_TRUE(movement == nullptr || !movement->get_has_target());

  Game::Systems::CommandService::attack_target(
      world, {attacker->get_id()}, replacement->get_id(), true);
  EXPECT_TRUE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, target->get_id());
  EXPECT_EQ(attacker->get_component<Engine::Core::AttackTargetComponent>()->target_id,
            target->get_id());

  target->get_component<Engine::Core::UnitComponent>()->health = 0;
  Game::Systems::CommandService::attack_target(
      world, {attacker->get_id()}, replacement->get_id(), true);
  EXPECT_FALSE(attack->in_melee_lock);
  EXPECT_EQ(attacker->get_component<Engine::Core::AttackTargetComponent>()->target_id,
            replacement->get_id());
}

TEST_F(FormationCombatGeometry, AuthoredImpactDamagesAtVisibleFormationContact) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;

  auto* attack = attacker->get_component<Engine::Core::AttackComponent>();
  attack->melee_damage = 10;
  attack->melee_cooldown = 1.0F;
  attack->time_since_last = 1.0F;
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  target_ref->should_chase = false;

  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);
  auto* action = attacker->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();
  int const initial_health = target_unit->health;
  Game::Systems::Combat::process_authored_combat_action(
      &world,
      *attacker,
      attacker->get_component<Engine::Core::CombatStateComponent>(),
      0.45F);

  EXPECT_LT(target_unit->health, initial_health);
  EXPECT_EQ(action->last_hit_target_id, target->get_id());
}

TEST_F(FormationCombatGeometry, ContactMaintenanceRunsDuringWeaponCooldown) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.contact_center_distance + 0.15F;

  auto* attack = attacker->get_component<Engine::Core::AttackComponent>();
  attack->melee_cooldown = 1.0F;
  attack->time_since_last = 0.0F;
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  target_ref->should_chase = true;

  Game::Systems::Combat::process_attacks(
      &world, Game::Systems::Combat::build_combat_query_context(&world), 0.016F);

  auto const* movement = attacker->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_EQ(attacker->get_component<Engine::Core::RpgCommanderActionComponent>(),
            nullptr);
}

TEST_F(FormationCombatGeometry, CasualtyCleanupNeverReusesADeadSoldierIdentity) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto const initial =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      initial.contact_center_distance;

  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();
  auto const full_layout = Game::Systems::FormationCombat::resolve_layout(*target);
  int const retired_front_rank = full_layout.cols;
  int const expected_survivors = full_layout.total_count - retired_front_rank;
  target_unit->health =
      target_unit->max_health * expected_survivors / full_layout.total_count;
  auto* casualties =
      target->add_component<Engine::Core::SoldierCasualtyAnimationComponent>();
  for (std::uint16_t slot = 0; slot < retired_front_rank; ++slot) {
    Engine::Core::SoldierCasualtyAnimationComponent::Entry entry;
    entry.slot_index = slot;
    casualties->entries.push_back(entry);
  }

  auto layout = Game::Systems::FormationCombat::resolve_layout(*target);
  EXPECT_EQ(layout.live_slots.size(), static_cast<std::size_t>(expected_survivors));
  EXPECT_EQ(layout.occupied_slots.size(), 12U);
  auto geometry = Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  EXPECT_LE(geometry.surface_gap, geometry.contact_tolerance);

  casualties->entries.clear();
  layout = Game::Systems::FormationCombat::resolve_layout(*target);
  EXPECT_EQ(layout.occupied_slots.size(), layout.live_slots.size());
  ASSERT_FALSE(layout.live_slots.empty());
  EXPECT_EQ(layout.live_slots.front().index, retired_front_rank);
  for (auto const& slot : layout.live_slots) {
    EXPECT_GE(slot.index, retired_front_rank);
  }
  geometry = Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  EXPECT_GT(geometry.surface_gap, geometry.contact_tolerance);
}

TEST_F(FormationCombatGeometry, FormationHitDoesNotSteerTheSharedRoot) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto* transform = target->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->has_desired_yaw = false;

  Game::Systems::Combat::apply_hit_feedback(target, attacker->get_id(), &world);

  EXPECT_FALSE(transform->has_desired_yaw);
  auto const* feedback = target->get_component<Engine::Core::HitFeedbackComponent>();
  ASSERT_NE(feedback, nullptr);
  EXPECT_TRUE(feedback->is_reacting);
  EXPECT_EQ(feedback->source_attacker_id, attacker->get_id());
}

TEST_F(FormationCombatGeometry, DefenderPublishesEveryIncomingMeleeFront) {
  Engine::Core::World world;
  auto* defender = add_spearmen(world, 2, 0.0F, 180.0F);
  auto* front_attacker = add_spearmen(world, 1, -3.0F, 0.0F);
  auto* flank_attacker = add_spearmen(world, 1, 0.0F, -90.0F);

  auto const front_geometry =
      Game::Systems::FormationCombat::contact_geometry(*front_attacker, *defender);
  front_attacker->get_component<Engine::Core::TransformComponent>()->position.z =
      -front_geometry.engagement_center_distance;

  auto* flank_transform =
      flank_attacker->get_component<Engine::Core::TransformComponent>();
  flank_transform->position.x = 2.0F;
  flank_transform->position.z = 0.0F;
  auto* flank_attack = flank_attacker->get_component<Engine::Core::AttackComponent>();
  ASSERT_NE(flank_attack, nullptr);
  flank_attack->in_melee_lock = true;
  flank_attack->melee_lock_target_id = defender->get_id();

  for (auto* attacker : {front_attacker, flank_attacker}) {
    auto* target = attacker->add_component<Engine::Core::AttackTargetComponent>();
    target->target_id = defender->get_id();
    target->should_chase = true;
  }

  Game::Systems::Combat::update_formation_contacts(&world, 1.0F / 60.0F);

  auto const* contact =
      defender->get_component<Engine::Core::FormationContactComponent>();
  ASSERT_NE(contact, nullptr);
  ASSERT_EQ(contact->fronts.size(), 2U);
  EXPECT_TRUE(std::all_of(
      contact->fronts.begin(), contact->fronts.end(), [](auto const& front) {
        return !front.outgoing && front.in_contact && !front.engagement_pairs.empty();
      }));

  auto const* presentation =
      defender->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  EXPECT_TRUE(presentation->melee_ordered);
  EXPECT_TRUE(std::any_of(presentation->soldiers.begin(),
                          presentation->soldiers.end(),
                          [front_attacker](auto const& soldier) {
                            return soldier.opponent_id == front_attacker->get_id();
                          }));
  EXPECT_TRUE(std::any_of(presentation->soldiers.begin(),
                          presentation->soldiers.end(),
                          [flank_attacker](auto const& soldier) {
                            return soldier.opponent_id == flank_attacker->get_id();
                          }));
}

TEST_F(FormationCombatGeometry, ACasualtyLeavesEverySurvivorWhereItStood) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* stats = unit->get_component<Engine::Core::UnitComponent>();

  auto const before = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_EQ(before.live_slots.size(), 12U);

  auto const casualties =
      Game::Systems::Combat::apply_unit_damage(&world, unit, 10, 0U);
  ASSERT_EQ(casualties.queued_soldier_casualties, 1);
  ASSERT_GT(stats->health, 0);

  auto const after = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_EQ(after.live_slots.size(), 11U);

  for (auto const& survivor : after.live_slots) {
    auto const previous = std::find_if(
        before.live_slots.begin(),
        before.live_slots.end(),
        [&survivor](auto const& slot) { return slot.index == survivor.index; });
    ASSERT_NE(previous, before.live_slots.end());
    EXPECT_FLOAT_EQ(survivor.local_x, previous->local_x)
        << "slot " << survivor.index << " slid sideways when a comrade fell";
    EXPECT_FLOAT_EQ(survivor.local_z, previous->local_z)
        << "slot " << survivor.index << " slid forward when a comrade fell";
  }
}

TEST_F(FormationCombatGeometry, RepeatedCasualtiesNeverReorderTheSurvivingRanks) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* stats = unit->get_component<Engine::Core::UnitComponent>();

  int const cols = Game::Systems::FormationCombat::resolve_layout(*unit).cols;
  while (stats->health > 10) {
    auto const before = Game::Systems::FormationCombat::resolve_layout(*unit);
    Game::Systems::Combat::apply_unit_damage(&world, unit, 10, 0U);
    auto const after = Game::Systems::FormationCombat::resolve_layout(*unit);
    if (static_cast<int>(after.live_slots.size()) <= cols) {
      break;
    }
    for (auto const& survivor : after.live_slots) {
      auto const previous = std::find_if(
          before.live_slots.begin(),
          before.live_slots.end(),
          [&survivor](auto const& slot) { return slot.index == survivor.index; });
      ASSERT_NE(previous, before.live_slots.end());
      EXPECT_FLOAT_EQ(survivor.local_x, previous->local_x);
      EXPECT_FLOAT_EQ(survivor.local_z, previous->local_z);
    }
  }
}

TEST_F(FormationCombatGeometry, PublishedPresentationHoldsSlotsAcrossACasualty) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 6.0F, 180.0F);
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();

  Game::Systems::Combat::update_formation_contacts(&world);
  auto const before =
      target->get_component<Engine::Core::FormationPresentationComponent>()->soldiers;
  ASSERT_EQ(before.size(), 12U);

  Game::Systems::Combat::apply_unit_damage(&world, target, 10, attacker->get_id());
  Game::Systems::Combat::update_formation_contacts(&world);

  auto const* after =
      target->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(after, nullptr);
  ASSERT_EQ(after->soldiers.size(), before.size());

  std::size_t fallen = 0U;
  for (std::size_t index = 0; index < after->soldiers.size(); ++index) {
    EXPECT_EQ(after->soldiers[index].slot_index, before[index].slot_index);
    if (!after->soldiers[index].alive) {
      ++fallen;
      continue;
    }

    EXPECT_NEAR(after->soldiers[index].local_x, before[index].local_x, 1e-4F)
        << "published slot " << index << " moved when a comrade fell";
    EXPECT_NEAR(after->soldiers[index].local_z, before[index].local_z, 1e-4F)
        << "published slot " << index << " moved when a comrade fell";
  }
  EXPECT_EQ(fallen, 1U);
}

TEST_F(FormationCombatGeometry, FinalSurvivorsUseACompactCenteredLayout) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* unit_stats = unit->get_component<Engine::Core::UnitComponent>();
  unit_stats->health = 20;

  auto const layout = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_EQ(layout.live_slots.size(), 2U);
  EXPECT_EQ(layout.live_slots[0].index, 10U);
  EXPECT_EQ(layout.live_slots[1].index, 11U);

  float const dx = layout.live_slots[1].local_x - layout.live_slots[0].local_x;
  float const dz = layout.live_slots[1].local_z - layout.live_slots[0].local_z;
  EXPECT_LE(std::hypot(dx, dz), layout.spacing * 1.5F);
  EXPECT_NEAR((layout.live_slots[0].local_x + layout.live_slots[1].local_x) * 0.5F,
              0.0F,
              layout.spacing * 0.25F);
  EXPECT_NEAR((layout.live_slots[0].local_z + layout.live_slots[1].local_z) * 0.5F,
              0.0F,
              layout.spacing * 0.25F);
}

TEST_F(FormationCombatGeometry,
       CasualtyWithoutPresentationKeepsItsLastLivingLayoutAnchor) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const before = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_FALSE(before.live_slots.empty());
  auto const expected = before.live_slots.front();

  auto const result = Game::Systems::Combat::apply_unit_damage(&world, unit, 10, 0U);
  ASSERT_EQ(result.queued_soldier_casualties, 1);
  auto const* casualties =
      unit->get_component<Engine::Core::SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 1U);
  auto const& casualty = casualties->entries.front();
  EXPECT_TRUE(casualty.has_local_anchor);
  EXPECT_EQ(casualty.slot_index, expected.index);
  EXPECT_FLOAT_EQ(casualty.local_x, expected.local_x);
  EXPECT_FLOAT_EQ(casualty.local_z, expected.local_z);
  EXPECT_FLOAT_EQ(casualty.local_yaw, expected.local_yaw);
}

TEST_F(FormationCombatGeometry, CasualtyFreezesAtItsTraversalAnchor) {
  Engine::Core::World world;
  auto* unit = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const before = Game::Systems::FormationCombat::resolve_layout(*unit);
  ASSERT_FALSE(before.live_slots.empty());
  auto const slot_index = before.live_slots.front().index;
  auto* traversal =
      unit->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  traversal->slot_states.push_back({.slot_index = slot_index,
                                    .current_local_x = -0.75F,
                                    .current_local_z = 3.5F,
                                    .alive = true});

  auto const result = Game::Systems::Combat::apply_unit_damage(&world, unit, 10, 0U);

  ASSERT_EQ(result.queued_soldier_casualties, 1);
  auto const* casualties =
      unit->get_component<Engine::Core::SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 1U);
  EXPECT_EQ(casualties->entries.front().slot_index, slot_index);
  EXPECT_FLOAT_EQ(casualties->entries.front().local_x, -0.75F);
  EXPECT_FLOAT_EQ(casualties->entries.front().local_z, 3.5F);
}

namespace {

[[nodiscard]] auto largest_presented_step(
    const std::vector<Engine::Core::FormationSoldierPresentation>& previous,
    const std::vector<Engine::Core::FormationSoldierPresentation>& current) -> float {
  float largest = 0.0F;
  for (std::size_t i = 0; i < current.size() && i < previous.size(); ++i) {
    if (!current[i].alive || !previous[i].alive) {
      continue;
    }
    largest = std::max(largest,
                       std::hypot(current[i].local_x - previous[i].local_x,
                                  current[i].local_z - previous[i].local_z));
  }
  return largest;
}

} // namespace

TEST_F(FormationCombatGeometry, SoldiersWalkIntoContactInsteadOfSnapping) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 6.0F, 180.0F);
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_engage_close_speed = 3.2F;

  Game::Systems::Combat::update_formation_contacts(&world, k_dt);
  auto const* presentation =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_EQ(presentation->soldiers.size(), 12U);
  auto previous = presentation->soldiers;

  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;

  float largest_step = 0.0F;
  for (int tick = 0; tick < 90; ++tick) {
    Game::Systems::Combat::update_formation_contacts(&world, k_dt);
    largest_step = std::max(largest_step,
                            largest_presented_step(previous, presentation->soldiers));
    previous = presentation->soldiers;
  }
  EXPECT_LE(largest_step, k_engage_close_speed * k_dt + 1.0e-3F)
      << "a soldier walks to its contact point; it is never moved faster than "
         "the engage close speed in one tick";

  auto const* contact =
      attacker->get_component<Engine::Core::FormationContactComponent>();
  ASSERT_NE(contact, nullptr);
  EXPECT_TRUE(contact->in_contact);
  float furthest_offset = 0.0F;
  for (auto const& soldier : presentation->soldiers) {
    furthest_offset =
        std::max(furthest_offset,
                 std::hypot(soldier.contact_offset_x, soldier.contact_offset_z));
  }
  EXPECT_GT(furthest_offset, 0.01F)
      << "the rate limit slows the step into contact; it must not cancel it";
}

TEST_F(FormationCombatGeometry, ACasualtyFallsWhereItFought) {
  Engine::Core::World world;
  auto* attacker = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* target = add_spearmen(world, 2, 3.0F, 180.0F);
  auto* target_ref = attacker->add_component<Engine::Core::AttackTargetComponent>();
  target_ref->target_id = target->get_id();
  auto const geometry =
      Game::Systems::FormationCombat::contact_geometry(*attacker, *target);
  target->get_component<Engine::Core::TransformComponent>()->position.z =
      geometry.engagement_center_distance;
  constexpr float k_dt = 1.0F / 60.0F;
  for (int tick = 0; tick < 120; ++tick) {
    Game::Systems::Combat::update_formation_contacts(&world, k_dt);
  }
  auto const* presentation =
      attacker->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_EQ(presentation->soldiers.size(), 12U);

  std::size_t victim = presentation->soldiers.size();
  float victim_offset = 0.0F;
  for (std::size_t i = 0; i < presentation->soldiers.size(); ++i) {
    auto const& soldier = presentation->soldiers[i];
    float const offset = std::hypot(soldier.contact_offset_x, soldier.contact_offset_z);
    if (soldier.alive && offset > victim_offset) {
      victim = i;
      victim_offset = offset;
    }
  }
  ASSERT_LT(victim, presentation->soldiers.size());
  ASSERT_GT(victim_offset, 0.01F) << "the test needs a soldier standing off its slot";
  auto const before = presentation->soldiers[victim];

  auto* roster = Engine::Core::get_or_add_component<
      Engine::Core::FormationRosterPresentationComponent>(attacker);
  ASSERT_NE(roster, nullptr);
  roster->total_count = 12;
  roster->alive.assign(12, 1U);
  roster->alive[victim] = 0U;
  roster->live_count = 11;
  ++roster->revision;
  Game::Systems::Combat::update_formation_contacts(&world, k_dt);

  auto const& after = presentation->soldiers[victim];
  EXPECT_FALSE(after.alive);
  EXPECT_NEAR(after.local_x, before.local_x, 1.0e-3F)
      << "the body must not snap back to its formation slot on death";
  EXPECT_NEAR(after.local_z, before.local_z, 1.0e-3F);
  EXPECT_NEAR(after.local_yaw, before.local_yaw, 1.0e-3F);
}

TEST_F(FormationCombatGeometry, BuilderWorkPostsStayFixedWhenTheCrewRootTurns) {
  Engine::Core::World world;
  auto* entity = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Builder;
  auto* builder = entity->add_component<Engine::Core::BuilderProductionComponent>();
  builder->in_progress = true;
  builder->at_construction_site = true;
  builder->has_construction_site = true;
  builder->product_type = "home";
  builder->construction_site_x = 1.0F;
  builder->construction_site_z = 2.0F;
  auto const before = Game::Systems::FormationCombat::resolve_layout(*entity);
  auto* root = entity->get_component<Engine::Core::TransformComponent>();
  root->rotation.y = 125.0F;
  root->position.x += 0.25F;
  auto const after = Game::Systems::FormationCombat::resolve_layout(*entity);
  ASSERT_EQ(before.live_slots.size(), after.live_slots.size());
  ASSERT_FALSE(after.live_slots.empty());
  for (std::size_t i = 0; i < after.live_slots.size(); ++i) {
    EXPECT_NEAR(before.live_slots[i].world_x, after.live_slots[i].world_x, 0.001F);
    EXPECT_NEAR(before.live_slots[i].world_z, after.live_slots[i].world_z, 0.001F);
  }
}

TEST_F(FormationCombatGeometry, AStrandedBuilderWalksInsteadOfTeleportingToHisPost) {
  Engine::Core::TransformComponent root;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = -14.0F;
  previous.world_yaw = 90.0F;
  formation.soldiers = {previous};
  std::vector<Game::Systems::Combat::Passerby> others;
  for (bool reform : {false, true}) {
    auto next = previous;
    next.local_x = 0.0F;
    next.local_z = 0.0F;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .squad_speed = 2.0F,
                                                .march_speed = 2.0F,
                                                .spacing = 0.6F,
                                                .external_reform = reform,
                                                .walking_to_work_posts = true,
                                                .worker = true,
                                                .delta_time = 0.05F},
                                               &previous,
                                               next);
    EXPECT_LE(
        std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z),
        0.1001F);
    EXPECT_LT(next.world_x, -13.0F);
  }
}

TEST_F(FormationCombatGeometry,
       AStrandedSoldierWalksBackInsteadOfTeleportingToHisSlot) {
  Engine::Core::TransformComponent root;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = -14.0F;
  previous.world_yaw = 90.0F;
  formation.soldiers = {previous};
  std::vector<Game::Systems::Combat::Passerby> others;
  for (bool mounted : {false, true}) {
    auto next = previous;
    next.local_x = 0.0F;
    next.local_z = 0.0F;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .squad_speed = 2.0F,
                                                .march_speed = 2.0F,
                                                .spacing = 0.6F,
                                                .mounted = mounted,
                                                .delta_time = 0.05F},
                                               &previous,
                                               next);
    float const step =
        std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z);
    EXPECT_GT(step, 0.0F) << "a stranded soldier still makes for his slot";
    EXPECT_LT(step, 0.5F) << "but he walks there instead of appearing in it";
    EXPECT_LT(next.world_x, -13.0F);
  }
}

TEST_F(FormationCombatGeometry, MarchingThroughCrowdingKeepsFeetAndGazeSteady) {
  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_speed = 1.5F;
  Engine::Core::TransformComponent root;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_z = previous.goal_z = 2.0F;
  previous.goal_valid = true;
  previous.world_velocity_z = k_speed;
  float lateral_travel = 0.0F;
  float total_turn = 0.0F;
  for (int tick = 0; tick < 60; ++tick) {
    // At the edge of a crowded lane the formation's turn and the side
    // with room for this slot can both change on successive ticks.
    formation.motion_root_yaw = root.rotation.y;
    formation.motion_root_z = root.position.z;
    root.rotation.y = tick % 2 == 0 ? 0.6F : 0.0F;
    root.position.z += k_speed * k_dt;
    auto next = previous;
    next.local_x = tick % 2 == 0 ? 0.1F : -0.1F;
    next.local_z = 2.0F;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = {},
                                                .squad_speed = k_speed,
                                                .march_speed = k_speed,
                                                .spacing = 0.6F,
                                                .position_is_authored = true,
                                                .delta_time = k_dt},
                                               &previous,
                                               next);
    lateral_travel += std::abs(next.world_x - previous.world_x);
    total_turn += std::abs(next.world_yaw - previous.world_yaw);
    previous = next;
  }
  EXPECT_NEAR(previous.world_z, 2.0F + k_speed, 0.05F);
  EXPECT_LT(lateral_travel, 1.0F);
  EXPECT_LT(total_turn, 30.0F);
}

TEST_F(FormationCombatGeometry,
       ASoldierPinnedBehindABoulderNeverTeleportsOrSinksIntoIt) {
  Game::Map::MapDefinition map;
  map.grid.width = k_map;
  map.grid.height = k_map;
  map.grid.tile_size = 1.0F;
  map.biome.procedural_boulders_enabled = false;
  map.biome.procedural_iron_ore_enabled = false;
  map.biome.procedural_trees_enabled = false;
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map);
  Game::Map::WorldProp boulder;
  boulder.type = Game::Map::WorldProp::Type::Boulder;
  boulder.scale = 1.6F;
  ASSERT_NE(terrain.add_world_prop_at_world(boulder, 0.0F, 0.0F), 0U);
  Game::Systems::NavGrid::initialize(k_map, k_map);
  Game::Systems::NavGrid::get_pathfinder()->update_navigation_grid();
  auto const props = Game::Map::shared_world_prop_clearance_index();
  ASSERT_TRUE(props->overlaps(0.0F, 0.0F, 0.25F));

  Engine::Core::TransformComponent root;
  root.position = {0.0F, 0.0F, 5.0F};
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_x = root.position.x;
  formation.motion_root_z = root.position.z;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = 0.0F;
  previous.world_z = -3.5F;
  std::vector<Game::Systems::Combat::Passerby> others;
  float worst_step = 0.0F;
  float worst_depth = 0.0F;
  for (int tick = 0; tick < 900; ++tick) {
    formation.soldiers = {previous};
    auto next = previous;
    next.local_x = 0.0F;
    next.local_z = 0.0F;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .obstacles = props->ground().boxes(),
                                                .squad_speed = 1.5F,
                                                .march_speed = 1.5F,
                                                .spacing = 0.6F,
                                                .delta_time = 1.0F / 60.0F},
                                               &previous,
                                               next);
    worst_step = std::max(
        worst_step,
        std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z));
    worst_depth =
        std::max(worst_depth, props->overlap_depth(next.world_x, next.world_z, 0.2F));
    previous = next;
  }
  terrain.clear();
  Game::Systems::NavGrid::initialize(k_map, k_map);
  EXPECT_LT(worst_step, 0.1F) << "the soldier must walk, not appear in his slot";
  EXPECT_LT(worst_depth, 0.05F) << "and he never sinks into the boulder";
  EXPECT_LT(std::hypot(previous.world_x - root.position.x,
                       previous.world_z - root.position.z),
            0.05F)
      << "and he finds his way round it to his slot";
  EXPECT_LT(std::hypot(previous.world_velocity_x, previous.world_velocity_z), 0.05F)
      << "where he comes to rest";
}

TEST_F(FormationCombatGeometry, AMarchingSoldierWalksRoundABoulderInHisFile) {
  Game::Map::MapDefinition map;
  map.grid.width = k_map;
  map.grid.height = k_map;
  map.grid.tile_size = 1.0F;
  map.biome.procedural_boulders_enabled = false;
  map.biome.procedural_iron_ore_enabled = false;
  map.biome.procedural_trees_enabled = false;
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map);
  Game::Map::WorldProp boulder;
  boulder.type = Game::Map::WorldProp::Type::Boulder;
  boulder.scale = 1.6F;
  ASSERT_NE(terrain.add_world_prop_at_world(boulder, 0.0F, 0.0F), 0U);
  Game::Systems::NavGrid::initialize(k_map, k_map);
  Game::Systems::NavGrid::get_pathfinder()->update_navigation_grid();
  auto const props = Game::Map::shared_world_prop_clearance_index();

  constexpr float k_dt = 1.0F / 30.0F;
  constexpr float k_speed = 1.5F;
  for (float const file_x : {0.0F, 0.05F, -0.3F, 0.6F}) {
    Engine::Core::TransformComponent root;
    root.position = {0.0F, 0.0F, -6.0F};
    Engine::Core::FormationPresentationComponent formation;
    formation.motion_root_valid = true;
    formation.motion_root_x = root.position.x;
    formation.motion_root_z = root.position.z;
    Engine::Core::FormationSoldierPresentation previous;
    previous.alive = true;
    previous.world_motion_valid = true;
    previous.world_x = file_x;
    previous.world_z = root.position.z;
    std::vector<Game::Systems::Combat::Passerby> others;
    float worst_step = 0.0F;
    float worst_depth = 0.0F;
    float worst_lag = 0.0F;
    for (int tick = 0; tick < 360; ++tick) {
      formation.motion_root_x = root.position.x;
      formation.motion_root_z = root.position.z;
      root.position.z += k_speed * k_dt;
      formation.soldiers = {previous};
      auto next = previous;
      next.relocation_blocked = false;
      next.local_x = file_x;
      next.local_z = 0.0F;
      Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                  .formation = formation,
                                                  .in_the_way = others,
                                                  .obstacles = props->ground().boxes(),
                                                  .squad_speed = k_speed,
                                                  .march_speed = k_speed,
                                                  .spacing = 0.6F,
                                                  .position_is_authored = true,
                                                  .delta_time = k_dt},
                                                 &previous,
                                                 next);
      worst_step = std::max(
          worst_step,
          std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z));
      worst_depth =
          std::max(worst_depth, props->overlap_depth(next.world_x, next.world_z, 0.2F));
      float const lag =
          std::hypot(next.world_x - file_x, next.world_z - root.position.z);
      worst_lag = std::max(worst_lag, lag);
      previous = next;
    }
    float const final_lag =
        std::hypot(previous.world_x - file_x, previous.world_z - root.position.z);
    EXPECT_LT(worst_step, 0.2F) << "file " << file_x << ": he walks, never jumps";
    EXPECT_LT(worst_depth, 0.05F) << "file " << file_x << ": he stays out of the rock";
    EXPECT_LT(worst_lag, 2.0F) << "file " << file_x << ": he keeps up round the rock";
    EXPECT_LT(final_lag, 0.1F) << "file " << file_x << ": and is back in his slot";
  }
  terrain.clear();
  Game::Systems::NavGrid::initialize(k_map, k_map);
}

TEST_F(FormationCombatGeometry, SoldiersBesideABuildingNeverStandInsideOrBeyondIt) {
  std::vector<Game::Systems::TurnedBox> const wall{
      {.center_x = 2.0F, .center_z = 0.0F, .half_x = 1.0F, .half_z = 20.0F}};
  constexpr float k_dt = 1.0F / 30.0F;
  constexpr float k_speed = 1.5F;
  std::vector<Game::Systems::Combat::Passerby> others;
  for (bool const authored : {true, false}) {
    Engine::Core::TransformComponent root;
    root.position = {0.0F, 0.0F, -6.0F};
    Engine::Core::FormationPresentationComponent formation;
    formation.motion_root_valid = true;
    std::vector<Engine::Core::FormationSoldierPresentation> soldiers;
    for (int file = -3; file <= 3; ++file) {
      Engine::Core::FormationSoldierPresentation soldier;
      soldier.alive = true;
      soldier.world_motion_valid = true;
      soldier.slot_index = static_cast<std::uint16_t>(file + 3);
      soldier.local_x = static_cast<float>(file) * 0.6F;
      soldier.world_x = std::min(soldier.local_x, 0.5F);
      soldier.world_z = root.position.z;
      soldiers.push_back(soldier);
    }
    float deepest = -100.0F;
    float worst_step = 0.0F;
    for (int tick = 0; tick < 240; ++tick) {
      formation.motion_root_x = root.position.x;
      formation.motion_root_z = root.position.z;
      root.position.z += k_speed * k_dt;
      formation.soldiers = soldiers;
      auto const& before = formation.soldiers;
      for (std::size_t i = 0; i < soldiers.size(); ++i) {
        auto next = before[i];
        next.relocation_blocked = false;
        next.local_x = (static_cast<float>(i) - 3.0F) * 0.6F;
        next.local_z = 0.0F;
        Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                    .formation = formation,
                                                    .in_the_way = others,
                                                    .walls = wall,
                                                    .squad_speed = k_speed,
                                                    .march_speed = k_speed,
                                                    .spacing = 0.6F,
                                                    .position_is_authored = authored,
                                                    .delta_time = k_dt},
                                                   &before[i],
                                                   next);
        deepest = std::max(deepest, next.world_x - 1.0F);
        worst_step = std::max(worst_step,
                              std::hypot(next.world_x - before[i].world_x,
                                         next.world_z - before[i].world_z));
        soldiers[i] = next;
      }
    }
    EXPECT_LT(deepest, -0.2F) << "authored " << authored
                              << ": every man keeps clear of the wall face";
    EXPECT_LT(worst_step, 0.2F) << "authored " << authored;
    for (std::size_t i = 1; i < soldiers.size(); ++i) {
      EXPECT_GT(soldiers[i].world_x, soldiers[i - 1].world_x - 0.01F)
          << "authored " << authored << ": files keep their order";
    }
    EXPECT_NEAR(soldiers.front().world_x, -1.8F, 0.05F)
        << "authored " << authored << ": the open flank is untouched";
  }

  Engine::Core::TransformComponent root;
  Engine::Core::FormationPresentationComponent formation;
  Engine::Core::FormationSoldierPresentation fresh;
  fresh.alive = true;
  fresh.local_x = 1.8F;
  Game::Systems::Combat::walk_formation_slot({.actor = root,
                                              .formation = formation,
                                              .in_the_way = others,
                                              .walls = wall,
                                              .spacing = 0.6F,
                                              .delta_time = k_dt},
                                             nullptr,
                                             fresh);
  EXPECT_LT(fresh.world_x, 0.8F)
      << "a man who appears beside a wall appears outside it";
}

TEST_F(FormationCombatGeometry, ARejoiningRiderCannotRunThroughANewWall) {
  std::vector<Game::Systems::TurnedBox> const wall{{.half_x = 0.05F, .half_z = 2.0F}};
  std::vector<Game::Systems::Combat::Passerby> others;
  Engine::Core::TransformComponent root;
  root.position.x = 4.0F;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_x = root.position.x;
  constexpr float k_radius = 0.55F;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = -0.61F;
  previous.world_yaw = 90.0F;
  previous.world_velocity_x = 4.0F;
  previous.rejoining = true;
  previous.held_seconds = 1.0F;
  previous.route_x = root.position.x;
  // Hold a stale leg for the whole run to exercise local avoidance even
  // without a navigation grid update.
  previous.route_hold = 12.0F;
  for (int tick = 0; tick < 240; ++tick) {
    Engine::Core::FormationSoldierPresentation next;
    next.alive = true;
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .walls = wall,
                                                .march_speed = 3.0F,
                                                .spacing = 1.0F,
                                                .body_radius = k_radius,
                                                .mounted = true,
                                                .delta_time = 0.05F},
                                               &previous,
                                               next);
    float const gap =
        Game::Systems::segment_box_gap({previous.world_x, previous.world_z},
                                       {next.world_x, next.world_z},
                                       wall.front().half_x,
                                       wall.front().half_z);
    ASSERT_GE(gap, k_radius - 1.0e-3F) << "tick " << tick;
    previous = next;
  }
  EXPECT_GT(previous.world_x, 3.0F) << "a clear detour brings him back to his unit";
}

TEST_F(FormationCombatGeometry, AFormationCanCrossAnObliqueBridgeButNotItsRails) {
  using namespace Game::Systems;
  Game::Map::Bridge const bridge{
      .start = {-6.0F, 0.0F, -8.0F}, .end = {6.0F, 0.0F, 8.0F}, .width = 8.0F};
  std::vector<TurnedBox> rails;
  Combat::append_bridge_rails(bridge, 1.0F, rails);
  ASSERT_FALSE(rails.empty());
  constexpr float k_radius = 0.5F;
  PlanarPoint const axis{0.6F, 0.8F};
  PlanarPoint const across{0.8F, -0.6F};
  for (float const side : {-1.0F, 1.0F}) {
    auto const entry = axis * (-12.0F * side);
    for (float const file : {-2.8F, 0.0F, 2.8F}) {
      auto const offset = across * file;
      EXPECT_FLOAT_EQ(
          first_blockage(rails, offset + entry, offset - entry, k_radius).open, 1.0F);
    }
    for (float const along : {-10.5F, -9.0F, 0.0F, 9.0F, 10.5F}) {
      auto const at = axis * along;
      auto const hit = first_blockage(rails, at, at + across * (side * 6.0F), k_radius);
      auto const profile = Game::Map::bridge_profile_at(bridge, 1.0F, along + 10.0F);
      float const limit = profile.rail_centre - profile.rail_half_thickness - k_radius;
      EXPECT_LE(hit.open * 6.0F, limit + 1.0e-3F);
      EXPECT_GE(hit.open * 6.0F, limit - 0.25F);
    }
  }
}

TEST_F(FormationCombatGeometry, AWorkerEscapesACrowdedPostBetweenTwoFaces) {
  using namespace Game::Systems;
  std::vector<TurnedBox> const both{
      {.center_x = -0.5F, .half_x = 0.45F, .half_z = 0.65F},
      {.center_x = 0.5F, .half_x = 0.45F, .half_z = 0.65F}};
  std::vector<Combat::Passerby> others;
  Engine::Core::TransformComponent root;
  root.position.z = 3.0F;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_z = root.position.z;
  // A pair of new wings, or one wing and a parked cart. Resolving each
  // separately just alternates between the two occupied faces.
  for (bool const cart : {false, true}) {
    Combat::SlotWalk walk{.actor = root,
                          .formation = formation,
                          .in_the_way = others,
                          .walls = both,
                          .march_speed = 2.0F,
                          .spacing = 0.65F,
                          .body_radius = 0.3F,
                          .walking_to_work_posts = true,
                          .worker = true,
                          .delta_time = 0.05F};
    if (cart) {
      walk.walls = Boxes(both).first(1);
      walk.obstacles = Boxes(both).last(1);
    }
    Engine::Core::FormationSoldierPresentation previous;
    previous.alive = true;
    previous.world_motion_valid = true;
    for (int tick = 0; tick < 30; ++tick) {
      Engine::Core::FormationSoldierPresentation next;
      next.alive = true;
      next.local_z = -root.position.z;
      Combat::walk_formation_slot(walk, &previous, next);
      PlanarPoint const at{next.world_x, next.world_z};
      ASSERT_GE(1.0e-3F, deepest_overlap(both, at, walk.body_radius));
      EXPECT_LT(planar_length(at), 1.5F);
      previous = next;
    }
  }
}

TEST_F(FormationCombatGeometry, AChargingFileKeepsPaceAlongAWallItsSlotsLieBehind) {
  std::vector<Game::Systems::TurnedBox> const wall{
      {.center_x = 2.0F, .center_z = 0.0F, .half_x = 1.0F, .half_z = 20.0F}};
  constexpr float k_dt = 1.0F / 30.0F;
  constexpr float k_speed = 1.5F;
  std::vector<Game::Systems::Combat::Passerby> others;
  for (bool const closed : {false, true}) {
    Engine::Core::TransformComponent root;
    root.position = {0.0F, 0.0F, -6.0F};
    Engine::Core::FormationPresentationComponent formation;
    formation.motion_root_valid = true;
    std::vector<Engine::Core::FormationSoldierPresentation> soldiers;
    for (int file = -3; file <= 3; ++file) {
      Engine::Core::FormationSoldierPresentation soldier;
      soldier.alive = true;
      soldier.world_motion_valid = true;
      soldier.slot_index = static_cast<std::uint16_t>(file + 3);
      soldier.local_x = static_cast<float>(file) * 0.6F;
      soldier.world_x = std::min(soldier.local_x, 0.5F);
      soldier.world_z = root.position.z;
      soldiers.push_back(soldier);
    }
    float deepest = -100.0F;
    for (int tick = 0; tick < 240; ++tick) {
      formation.motion_root_x = root.position.x;
      formation.motion_root_z = root.position.z;
      root.position.z += k_speed * k_dt;
      formation.soldiers = soldiers;
      auto const& before = formation.soldiers;
      for (std::size_t i = 0; i < soldiers.size(); ++i) {
        auto next = before[i];
        next.relocation_blocked = false;
        next.local_x = (static_cast<float>(i) - 3.0F) * 0.6F;
        next.local_z = 0.0F;
        Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                    .formation = formation,
                                                    .in_the_way = others,
                                                    .walls = wall,
                                                    .squad_speed = k_speed,
                                                    .march_speed = k_speed,
                                                    .spacing = 0.6F,
                                                    .engaged = true,
                                                    .closed_with_target = closed,
                                                    .delta_time = k_dt},
                                                   &before[i],
                                                   next);
        deepest = std::max(deepest, next.world_x - 1.0F);
        soldiers[i] = next;
      }
    }
    EXPECT_LT(deepest, 0.0F) << "closed " << closed << ": nobody steps into the wall";
    for (auto const& soldier : soldiers) {
      if (closed && soldier.slot_index >= 5U) {
        EXPECT_GT(soldier.world_z, -5.0F)
            << "file " << soldier.slot_index
            << " stood still against the wall his contact slot lies in";
        continue;
      }
      EXPECT_GT(soldier.world_z, root.position.z - 1.0F)
          << "closed " << closed << ": file " << soldier.slot_index
          << " was left standing against the wall";
    }
  }
}

TEST_F(FormationCombatGeometry, RestingCompanyPublishesEnteringAndLeavingAnArmy) {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession scope(session);
  auto& world = session.world();
  Game::Systems::NavGrid::initialize(k_map, k_map);
  auto* company = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const publish = [&] {
    Game::Systems::Combat::publish_formation_presentation(world, 1.0F / 30.0F);
  };
  for (int tick = 0; tick < 300; ++tick) {
    publish();
  }
  auto const* pose =
      company->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(pose, nullptr);
  ASSERT_NE(pose->rest_key, 0U);
  EXPECT_FALSE(pose->in_army_formation);
  auto const revision = pose->revision;
  auto& formations = Game::Formation::ArmyFormationRegistry::for_world(world);
  auto const group = formations.create_group(
      "rome", Game::Formation::ArmyFormationIntent::Line, {company->get_id()});
  publish();
  EXPECT_TRUE(pose->in_army_formation);
  EXPECT_GT(pose->revision, revision);
  auto const grouped_revision = pose->revision;
  formations.remove_group(group);
  publish();
  EXPECT_FALSE(pose->in_army_formation);
  EXPECT_GT(pose->revision, grouped_revision);
}

TEST_F(FormationCombatGeometry, FirstPublicationChecksADistantTraversalSlot) {
  Engine::Core::World world;
  auto* company = add_spearmen(world, 1, 0.0F, 0.0F);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*company);
  ASSERT_FALSE(layout.live_slots.empty());
  auto const index = layout.live_slots.front().index;
  auto* traversal =
      company->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  traversal->slot_states.push_back(
      {.slot_index = index, .current_local_x = 16.0F, .alive = true});
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  Game::Systems::BuildingFootprint const wall(16.0F, 0.0F, 1.0F, 3.0F, 1, 987657);
  buildings.register_footprint(wall);
  Game::Systems::Combat::publish_formation_presentation(world, 0.05F);
  buildings.unregister_building(wall.entity_id);
  auto const* pose =
      company->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(pose, nullptr);
  ASSERT_LT(index, pose->soldiers.size());
  auto const& man = pose->soldiers[index];
  ASSERT_TRUE(man.world_motion_valid);
  EXPECT_LE(man.world_x, 15.5F - layout.body_radius);
}

TEST_F(FormationCombatGeometry, ANewBuildingMovesBuildersOutOfItsFootprint) {
  Engine::Core::World world;
  auto* crew = add_spearmen(world, 1, 0.0F, 0.0F);
  crew->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Builder;
  Game::Systems::Combat::publish_formation_presentation(world, 0.05F);
  auto const* pose =
      crew->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(pose, nullptr);
  ASSERT_FALSE(pose->soldiers.empty());
  auto const& man = pose->soldiers.front();
  ASSERT_TRUE(man.world_motion_valid);
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  Game::Systems::BuildingFootprint const post(
      man.world_x, man.world_z, 0.2F, 0.2F, 1, 987656);
  buildings.register_footprint(post);
  Game::Systems::Combat::publish_formation_presentation(world, 0.05F);
  buildings.unregister_building(post.entity_id);
  EXPECT_TRUE(pose->soldiers.front().near_building);
  for (auto const& worker : pose->soldiers) {
    if (worker.alive) {
      EXPECT_GE(Game::Systems::body_box_of(post).distance_to(
                    {worker.world_x, worker.world_z}),
                0.27F);
    }
  }
}

TEST_F(FormationCombatGeometry, SoldiersOnAFarmKeepTheirFootingWithoutFalling) {
  Engine::Core::World world;
  auto* company = add_spearmen(world, 1, 0.0F, 0.0F);
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  constexpr Engine::Core::EntityID farm = 987655;
  buildings.register_building(farm, "farm", 0.0F, 0.0F, 1);
  auto const publish = [&] {
    Game::Systems::Combat::publish_formation_presentation(world, 1.0F / 30.0F);
  };
  for (int tick = 0; tick < 3; ++tick) {
    publish();
    auto const* pose =
        company->get_component<Engine::Core::FormationPresentationComponent>();
    if (pose == nullptr) {
      buildings.unregister_building(farm);
      FAIL() << "the formation was not published";
    }
    int supported = 0;
    for (auto const& man : pose->soldiers) {
      if (man.alive && man.world_motion_valid && man.on_building_floor) {
        ++supported;
        EXPECT_GT(man.elevation, 0.0F);
        EXPECT_FLOAT_EQ(man.height_above_ground(), 0.0F);
        EXPECT_TRUE(man.near_building);
      }
    }
    EXPECT_GT(supported, 0) << "tick " << tick;
  }
  buildings.unregister_building(farm);
  publish();
  auto const* pose =
      company->get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(pose, nullptr);
  for (auto const& man : pose->soldiers) {
    EXPECT_FALSE(man.on_building_floor);
    EXPECT_FALSE(man.near_building);
    EXPECT_FLOAT_EQ(man.elevation, 0.0F);
  }
}

TEST_F(FormationCombatGeometry, ACompanyRestsBesideAWagonAndMakesRoomWhenItComes) {
  constexpr float k_dt = 1.0F / 30.0F;
  Engine::Core::World world;
  auto* company = add_spearmen(world, 1, 0.0F, 0.0F);
  auto* wagon = world.create_entity();
  auto* cart = wagon->add_component<Engine::Core::TransformComponent>();
  cart->position = {5.0F, 0.0F, 0.0F};
  auto* unit = wagon->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 1.0F);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::SupplyWagon;

  auto const settle = [&] {
    for (int tick = 0; tick < 300; ++tick) {
      Game::Systems::Combat::publish_formation_presentation(world, k_dt);
    }
    return company->get_component<Engine::Core::FormationPresentationComponent>();
  };
  auto const* ranks = settle();
  ASSERT_NE(ranks, nullptr);
  ASSERT_FALSE(ranks->soldiers.empty());
  EXPECT_NE(ranks->rest_key, 0U) << "a wagon that stands keeps nobody on his feet";
  auto const seen = ranks->revision;
  Game::Systems::Combat::publish_formation_presentation(world, k_dt);
  EXPECT_EQ(ranks->revision, seen);

  cart->position.x = 1.0F;
  ranks = settle();
  auto const grounds = Game::Systems::standing_grounds(world);
  ASSERT_EQ(grounds.size(), 1U);
  for (auto const& soldier : ranks->soldiers) {
    EXPECT_FALSE(grounds.front().holds({.x = soldier.world_x, .z = soldier.world_z}))
        << "man " << soldier.slot_index << " stands in the wagon";
  }
  EXPECT_NE(ranks->rest_key, 0U) << "and they rest again where they have room";
}

TEST_F(FormationCombatGeometry, RepairAndDismantlePostsSurroundTheTargetBuilding) {
  Engine::Core::World world;
  auto* entity = add_spearmen(world, 1, 0.0F, 0.0F);
  entity->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Builder;
  auto* builder = entity->add_component<Engine::Core::BuilderProductionComponent>();
  builder->in_progress = true;
  builder->at_construction_site = true;
  builder->has_construction_site = true;
  builder->product_type = "home";
  builder->construction_site_x = 5.0F;
  builder->construction_site_z = 2.0F;
  builder->construction_site_rotation_y = 40.0F;
  auto const expected = Game::Systems::FormationCombat::resolve_layout(*entity);

  auto* home = world.create_entity();
  auto* target = home->add_component<Engine::Core::TransformComponent>();
  target->position = {5.0F, 0.0F, 2.0F};
  target->rotation.y = 40.0F;
  home->add_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Home;
  builder->structure_task_entity_id = home->get_id();
  builder->construction_site_x = 0.0F;
  builder->construction_site_z = 0.0F;
  builder->construction_site_rotation_y = 0.0F;
  for (auto const job : {Game::Systems::k_builder_product_repair,
                         Game::Systems::k_builder_product_dismantle}) {
    builder->product_type = job;
    auto const actual = Game::Systems::FormationCombat::resolve_layout(*entity);
    ASSERT_EQ(expected.live_slots.size(), actual.live_slots.size());
    for (std::size_t i = 0; i < actual.live_slots.size(); ++i) {
      EXPECT_NEAR(expected.live_slots[i].world_x, actual.live_slots[i].world_x, 0.001F);
      EXPECT_NEAR(expected.live_slots[i].world_z, actual.live_slots[i].world_z, 0.001F);
    }
  }
}

TEST_F(FormationCombatGeometry, ABuilderWalksAroundABuildingToReachHisPost) {
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  constexpr Engine::Core::EntityID obstacle = 987654;
  buildings.register_footprint({0.0F, 0.0F, 4.0F, 4.0F, 1, obstacle});
  Game::Systems::NavGrid::get_pathfinder()->update_navigation_grid();
  Engine::Core::TransformComponent root;
  root.position.x = -6.0F;
  Engine::Core::FormationPresentationComponent formation;
  formation.motion_root_valid = true;
  formation.motion_root_x = root.position.x;
  Engine::Core::FormationSoldierPresentation previous;
  previous.alive = true;
  previous.world_motion_valid = true;
  previous.world_x = -6.0F;
  previous.world_yaw = 90.0F;
  std::vector<Game::Systems::Combat::Passerby> others;
  auto const walls = buildings.solid_bodies().boxes();
  float max_step = 0.0F;
  bool crossed_building = false;
  for (int i = 0; i < 1200; ++i) {
    Engine::Core::FormationSoldierPresentation next;
    next.alive = true;
    next.local_x = 12.0F;
    formation.soldiers = {previous};
    Game::Systems::Combat::walk_formation_slot({.actor = root,
                                                .formation = formation,
                                                .in_the_way = others,
                                                .walls = walls,
                                                .squad_speed = 2.0F,
                                                .march_speed = 2.0F,
                                                .spacing = 0.6F,
                                                .walking_to_work_posts = true,
                                                .worker = true,
                                                .delta_time = 0.05F},
                                               &previous,
                                               next);
    max_step = std::max(
        max_step,
        std::hypot(next.world_x - previous.world_x, next.world_z - previous.world_z));
    crossed_building = crossed_building ||
                       (std::abs(next.world_x) < 2.0F && std::abs(next.world_z) < 2.0F);
    previous = next;
  }
  buildings.unregister_building(obstacle);
  EXPECT_LE(max_step, 0.1001F);
  EXPECT_FALSE(crossed_building);
  EXPECT_NEAR(previous.world_x, 6.0F, 0.2F);
  EXPECT_NEAR(previous.world_z, 0.0F, 0.2F);
}
