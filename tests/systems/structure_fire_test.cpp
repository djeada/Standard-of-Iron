#include <gtest/gtest.h>

#include "core/component_gameplay.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "session/session_context.h"
#include "systems/combat_system/attack_processor.h"
#include "systems/combat_system/combat_hit_resolver.h"
#include "systems/combat_system/combat_status_effect_processor.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/combat_system/damage_application.h"
#include "systems/combat_system/structure_combat.h"
#include "systems/combat_system/structure_fire.h"
#include "systems/owner_registry.h"
#include "systems/projectile_kind.h"
#include "units/spawn_type.h"

namespace {

using namespace Engine::Core;
using Game::Systems::ProjectileKind;
namespace Combat = Game::Systems::Combat;

auto add_attacker(World& world,
                  Game::Units::SpawnType type,
                  float x = 0.0F,
                  float z = -6.0F) -> Entity* {
  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(x, 0.0F, z);
  auto* unit = entity->add_component<UnitComponent>(200, 200, 1.0F, 18.0F);
  unit->owner_id = 1;
  unit->spawn_type = type;
  entity->add_component<AttackComponent>();
  return entity;
}

auto add_structure(World& world, int health = 1000) -> Entity* {
  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit = entity->add_component<UnitComponent>(health, health, 0.0F, 12.0F);
  unit->owner_id = 2;
  unit->spawn_type = Game::Units::SpawnType::Barracks;
  entity->add_component<BuildingComponent>();
  return entity;
}

void hit_structure(World& world,
                   Entity& attacker,
                   Entity& structure,
                   ProjectileKind kind,
                   int damage) {
  (void)Combat::resolve_projectile_impact_hit(
      &world,
      {.contact = {.attacker_id = attacker.get_id(),
                   .target_id = structure.get_id(),
                   .from_projectile = true,
                   .projectile_kind = kind},
       .explicit_raw_damage = damage});
}

class StructureFireTest : public ::testing::Test {
protected:
  World world;
};

TEST_F(StructureFireTest, MeleeDamageNeverIgnitesAStructure) {
  auto* attacker = add_attacker(world, Game::Units::SpawnType::Swordsman);
  auto* structure = add_structure(world);

  for (int blow = 0; blow < 40; ++blow) {
    Combat::apply_unit_damage(&world, structure, 60, attacker->get_id());
  }

  EXPECT_FALSE(Combat::structure_is_burning(*structure));
  EXPECT_EQ(structure->get_component<StructureFireComponent>(), nullptr);
}

TEST_F(StructureFireTest, PlainSiegeStonesDamageWithoutFire) {
  auto* catapult = add_attacker(world, Game::Units::SpawnType::Catapult);
  auto* structure = add_structure(world);

  hit_structure(world, *catapult, *structure, ProjectileKind::Stone, 150);

  EXPECT_LT(structure->get_component<UnitComponent>()->health, 1000);
  EXPECT_FALSE(Combat::structure_is_burning(*structure));
  EXPECT_EQ(structure->get_component<StructureFireComponent>(), nullptr);
}

TEST_F(StructureFireTest, FlamingStoneIgnitesTheStructureItHits) {
  auto* catapult = add_attacker(world, Game::Units::SpawnType::Catapult);
  auto* structure = add_structure(world);

  hit_structure(world, *catapult, *structure, ProjectileKind::FlamingStone, 150);

  ASSERT_TRUE(Combat::structure_is_burning(*structure));
  (void)Combat::process_combat_status_effects(&world, 0.7F);
  EXPECT_GT(Combat::structure_fire_intensity(*structure), 0.0F);
}

TEST_F(StructureFireTest, DragonBreathIgnitesTheFaceOfALargeBuildingOnFirstHit) {
  auto* dragon = add_attacker(world, Game::Units::SpawnType::IronDragon);
  auto* structure = add_structure(world, 4000);
  structure->get_component<TransformComponent>()->rotation.y = 25.0F;
  auto const face = Combat::structure_impact_point(*structure, {-8.0F, 0.0F, -12.0F});
  // A small blast on the face cannot reach the centre of the barracks.
  auto const hit = Combat::resolve_projectile_area_impact_hit(
      &world,
      {.attacker_id = dragon->get_id(),
       .primary_target_id = structure->get_id(),
       .impact_point = face,
       .projectile_kind = ProjectileKind::Fireball,
       .explicit_raw_damage = 60,
       .radius = 0.25F});
  ASSERT_EQ(hit.applied_hits, 1);
  ASSERT_TRUE(Combat::structure_is_burning(*structure));
  EXPECT_EQ(structure->get_component<UnitComponent>()->health, 3940);

  (void)Combat::process_combat_status_effects(&world, 1.0F);
  EXPECT_LT(structure->get_component<UnitComponent>()->health, 3940);
  auto const* fire = structure->get_component<StructureFireComponent>();
  ASSERT_NE(fire, nullptr);
  EXPECT_EQ(fire->attacker_id, dragon->get_id());
  auto const age = fire->ignition_elapsed;
  auto const accumulated = fire->tick_accumulator;
  hit_structure(world, *dragon, *structure, ProjectileKind::Fireball, 60);
  EXPECT_FLOAT_EQ(fire->remaining_duration, Combat::k_structure_fire_duration);
  EXPECT_FLOAT_EQ(fire->ignition_elapsed, age);
  EXPECT_FLOAT_EQ(fire->tick_accumulator, accumulated);
}

TEST(DragonFireTest, SplashSparesFriendlyNeutralHiddenAndWardedBuildings) {
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope(session);
  auto& world = session.world();
  for (int owner : {1, 3}) {
    session.owners().register_owner_with_id(owner, Game::Systems::OwnerType::AI);
    session.owners().set_owner_team(owner, 1);
  }
  auto* dragon = add_attacker(world, Game::Units::SpawnType::IronDragon);
  auto* own = add_structure(world);
  own->get_component<UnitComponent>()->owner_id = 1;
  auto* ally = add_structure(world);
  ally->get_component<UnitComponent>()->owner_id = 3;
  auto* hidden = add_structure(world);
  hidden->add_component<ForestCoverComponent>()->concealed = true;
  auto* neutral = add_structure(world);
  neutral->get_component<UnitComponent>()->owner_id = Game::Core::NEUTRAL_OWNER_ID;
  auto* warded = add_structure(world);
  warded->add_component<CaptureComponent>()->capture_blocked = true;
  auto* enemy = add_structure(world);

  auto const hit = Combat::resolve_projectile_area_impact_hit(
      &world,
      {.attacker_id = dragon->get_id(),
       .projectile_kind = ProjectileKind::Fireball,
       .explicit_raw_damage = 60,
       .radius = 3.4F,
       .splash_damage_multiplier = 0.8F});
  ASSERT_EQ(hit.applied_hits, 1);
  EXPECT_TRUE(Combat::structure_is_burning(*enemy));
  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 952);
  for (auto* spared : {own, ally, hidden, neutral, warded}) {
    EXPECT_EQ(spared->get_component<UnitComponent>()->health, 1000);
    EXPECT_FALSE(Combat::structure_is_burning(*spared));
  }
}

TEST_F(StructureFireTest, GroundFireCannotStackASoldierBurnOnABuilding) {
  auto* dragon = add_attacker(world, Game::Units::SpawnType::IronDragon);
  auto* structure = add_structure(world);
  hit_structure(world, *dragon, *structure, ProjectileKind::Fireball, 60);
  auto* patch = world.create_entity();
  patch->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* fire = patch->add_component<FirePatchComponent>();
  fire->attacker_id = dragon->get_id();
  fire->attacker_owner_id = 1;
  fire->centre_only = true;

  EXPECT_FALSE(Combat::apply_fire_patch_contact_effect(&world, *patch, *structure));
  EXPECT_EQ(structure->get_component<BurningStatusComponent>(), nullptr);
  EXPECT_TRUE(Combat::structure_is_burning(*structure));
}

TEST_F(StructureFireTest, DragonFliesPastAWallToTargetAnExposedBuilding) {
  auto* dragon = add_attacker(world, Game::Units::SpawnType::IronDragon);
  auto* attack = dragon->get_component<AttackComponent>();
  attack->range = 7.5F;
  attack->can_melee = false;
  attack->can_ranged = true;
  attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attack->current_mode = attack->preferred_mode;
  auto* wall = add_structure(world);
  wall->get_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::WallSegment;
  wall->get_component<TransformComponent>()->position.z = -3.0F;
  auto* barracks = add_structure(world);

  auto const query = Combat::build_combat_query_context(&world);
  Combat::process_attacks(&world, query, 0.05F);
  auto const* order = dragon->get_component<AttackTargetComponent>();
  ASSERT_NE(order, nullptr);
  EXPECT_EQ(order->target_id, barracks->get_id());
}

TEST_F(StructureFireTest, IncendiaryChipDamageBelowThresholdDoesNotIgnite) {
  auto* priest = add_attacker(world, Game::Units::SpawnType::GravePriest);
  auto* structure = add_structure(world, 4000);

  hit_structure(world, *priest, *structure, ProjectileKind::Fireball, 20);

  auto const* fire = structure->get_component<StructureFireComponent>();
  ASSERT_NE(fire, nullptr);
  EXPECT_FALSE(fire->is_burning());
  EXPECT_FALSE(Combat::structure_is_burning(*structure));
}

TEST_F(StructureFireTest, SustainedIncendiaryDamageEventuallyIgnites) {
  auto* priest = add_attacker(world, Game::Units::SpawnType::GravePriest);
  auto* structure = add_structure(world, 1000);

  for (int hit = 0; hit < 8 && !Combat::structure_is_burning(*structure); ++hit) {
    hit_structure(world, *priest, *structure, ProjectileKind::Fireball, 60);
  }

  EXPECT_TRUE(Combat::structure_is_burning(*structure));
}

TEST_F(StructureFireTest, IgnitionProgressDecaysWhenTheFireNeverCatches) {
  auto* priest = add_attacker(world, Game::Units::SpawnType::GravePriest);
  auto* structure = add_structure(world, 4000);

  hit_structure(world, *priest, *structure, ProjectileKind::Fireball, 20);
  ASSERT_NE(structure->get_component<StructureFireComponent>(), nullptr);

  for (int step = 0; step < 40; ++step) {
    (void)Combat::process_combat_status_effects(&world, 0.5F);
  }

  EXPECT_EQ(structure->get_component<StructureFireComponent>(), nullptr);
}

TEST_F(StructureFireTest, FireBurnsOutAfterItsDuration) {
  auto* catapult = add_attacker(world, Game::Units::SpawnType::Catapult);
  auto* structure = add_structure(world, 100000);

  hit_structure(world, *catapult, *structure, ProjectileKind::FlamingStone, 20000);
  ASSERT_TRUE(Combat::structure_is_burning(*structure));

  for (int step = 0; step < 40 && Combat::structure_is_burning(*structure); ++step) {
    (void)Combat::process_combat_status_effects(&world, 0.5F);
  }

  EXPECT_FALSE(Combat::structure_is_burning(*structure));
  EXPECT_EQ(Combat::structure_fire_intensity(*structure), 0.0F);
}

TEST_F(StructureFireTest, FireStopsWhenTheStructureCollapses) {
  auto* catapult = add_attacker(world, Game::Units::SpawnType::Catapult);
  auto* structure = add_structure(world);

  hit_structure(world, *catapult, *structure, ProjectileKind::FlamingStone, 150);
  ASSERT_TRUE(Combat::structure_is_burning(*structure));

  structure->get_component<UnitComponent>()->health = 0;
  (void)Combat::process_combat_status_effects(&world, 0.1F);

  EXPECT_FALSE(Combat::structure_is_burning(*structure));
  EXPECT_EQ(structure->get_component<StructureFireComponent>(), nullptr);
  EXPECT_EQ(Combat::structure_fire_intensity(*structure), 0.0F);
}

TEST_F(StructureFireTest, FireStopsWhenTheStructureIsRemovedByScript) {
  auto* catapult = add_attacker(world, Game::Units::SpawnType::Catapult);
  auto* structure = add_structure(world);

  hit_structure(world, *catapult, *structure, ProjectileKind::FlamingStone, 150);
  ASSERT_TRUE(Combat::structure_is_burning(*structure));

  structure->add_component<PendingRemovalComponent>();
  (void)Combat::process_combat_status_effects(&world, 0.1F);

  EXPECT_EQ(structure->get_component<StructureFireComponent>(), nullptr);
}

TEST_F(StructureFireTest, BurningStructureTakesFireDamageOverTime) {
  auto* catapult = add_attacker(world, Game::Units::SpawnType::Catapult);
  auto* structure = add_structure(world);

  hit_structure(world, *catapult, *structure, ProjectileKind::FlamingStone, 150);
  int const health_after_impact = structure->get_component<UnitComponent>()->health;

  (void)Combat::process_combat_status_effects(&world, 1.6F);

  EXPECT_LT(structure->get_component<UnitComponent>()->health, health_after_impact);
}

TEST_F(StructureFireTest, StructuresDoNotGainSoldierBurningStatus) {
  auto* priest = add_attacker(world, Game::Units::SpawnType::GravePriest);
  auto* special = priest->add_component<SpecialAttackComponent>();
  special->projectile_kind = ProjectileKind::Fireball;
  special->burn_duration = 1.5F;
  special->burn_tick_interval = 0.5F;
  special->burn_damage_per_tick = 2;
  auto* structure = add_structure(world);

  hit_structure(world, *priest, *structure, ProjectileKind::Fireball, 150);

  EXPECT_EQ(structure->get_component<BurningStatusComponent>(), nullptr);
}

} // namespace
