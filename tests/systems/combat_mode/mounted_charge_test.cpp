#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>

#include "animation/clip_manifest.h"
#include "core/component.h"
#include "core/world.h"
#include "systems/combat_actions/body_impact.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_system/attack_processor.h"
#include "systems/combat_system/combat_hit_resolver.h"
#include "systems/combat_system/combat_state_processor.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/combat_system/damage_processor.h"
#include "systems/combat_system/mounted_charge_processor.h"
#include "systems/combat_system/spear_brace_processor.h"
#include "systems/formation_combat_geometry.h"
#include "systems/projectile_kind.h"
#include "tests/support/movement_test_access.h"
#include "tests/systems/combat_mode/fixture.h"
#include "units/spawn_type.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, SpearThrustInterruptsFastMountedTarget) {
  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* brace = commander->add_component<SpearBraceComponent>();
  brace->active = true;

  auto* cavalry = make_enemy_cavalry(*world, 0.0F, 2.4F);
  auto* movement = cavalry->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*cavalry, 0.0F, -6.0F);
  ASSERT_TRUE(movement->get_has_target());

  auto* cavalry_motion = cavalry->add_component<MotionPresentationComponent>();
  cavalry_motion->has_velocity = true;
  cavalry_motion->velocity_x = 0.0F;
  cavalry_motion->velocity_z = -5.5F;

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = commander->get_id(),
                   .target_id = cavalry->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RpgSpearThrust,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Spear,
                   .attack_family = CombatAttackFamily::Spear,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.0F, 2.4F),
                   .distance = 2.4F,
                   .local_forward = 2.4F},
       .damage_profile = {}});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_TRUE(result.interrupted_charge);
  EXPECT_GE(result.contact.relative_speed, 5.5F);
  EXPECT_FALSE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_vx(), 0.0F);
  EXPECT_FLOAT_EQ(movement->get_vz(), 0.0F);
  auto* stagger = cavalry->get_component<StaggerComponent>();
  ASSERT_NE(stagger, nullptr);
  EXPECT_EQ(stagger->tier, StaggerTier::Knockdown);
}

TEST_F(CombatModeTest, UnbracedSpearThrustDoesNotInterruptFastMountedTarget) {
  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* cavalry = make_enemy_cavalry(*world, 0.0F, 2.4F);
  auto* movement = cavalry->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*cavalry, 0.0F, -6.0F);
  ASSERT_TRUE(movement->get_has_target());

  auto* cavalry_motion = cavalry->add_component<MotionPresentationComponent>();
  cavalry_motion->has_velocity = true;
  cavalry_motion->velocity_x = 0.0F;
  cavalry_motion->velocity_z = -5.5F;

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = commander->get_id(),
                   .target_id = cavalry->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RpgSpearThrust,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Spear,
                   .attack_family = CombatAttackFamily::Spear,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.0F, 2.4F),
                   .distance = 2.4F,
                   .local_forward = 2.4F},
       .damage_profile = {}});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_FALSE(result.interrupted_charge);
  EXPECT_GE(result.contact.relative_speed, 5.5F);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_EQ(cavalry->get_component<StaggerComponent>(), nullptr);
}

TEST_F(CombatModeTest, HoldModeSpearBraceInterruptsFastMountedTarget) {
  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* hold = commander->add_component<HoldModeComponent>();
  hold->active = true;
  hold->kneel_entry_progress = 1.0F;

  Game::Systems::Combat::process_spear_brace_state(world.get(), 0.0F);
  auto* brace = commander->get_component<SpearBraceComponent>();
  ASSERT_NE(brace, nullptr);
  EXPECT_TRUE(brace->requested);
  EXPECT_TRUE(brace->active);
  EXPECT_EQ(brace->source, SpearBraceSource::HoldMode);

  auto* cavalry = make_enemy_cavalry(*world, 0.0F, 2.4F);
  auto* movement = cavalry->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*cavalry, 0.0F, -6.0F);
  ASSERT_TRUE(movement->get_has_target());

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = commander->get_id(),
                   .target_id = cavalry->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RpgSpearThrust,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Spear,
                   .attack_family = CombatAttackFamily::Spear,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.0F, 2.4F),
                   .distance = 2.4F,
                   .local_forward = 2.4F,
                   .relative_speed = 5.5F},
       .damage_profile = {}});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_TRUE(result.interrupted_charge);
  EXPECT_FALSE(movement->get_has_target());
  auto* stagger = cavalry->get_component<StaggerComponent>();
  ASSERT_NE(stagger, nullptr);
  EXPECT_EQ(stagger->tier, StaggerTier::Knockdown);
}

TEST_F(CombatModeTest, GuardModeSpearBraceRequiresPoseEntryBeforeActive) {
  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* guard = commander->add_component<GuardModeComponent>();
  guard->active = true;

  Game::Systems::Combat::process_spear_brace_state(world.get(), 0.10F);

  auto* brace = commander->get_component<SpearBraceComponent>();
  ASSERT_NE(brace, nullptr);
  EXPECT_TRUE(brace->requested);
  EXPECT_FALSE(brace->active);
  EXPECT_EQ(brace->source, SpearBraceSource::GuardMode);
  EXPECT_GT(brace->pose_progress, 0.0F);
  EXPECT_LT(brace->pose_progress, 0.85F);

  Game::Systems::Combat::process_spear_brace_state(world.get(), 0.20F);
  EXPECT_TRUE(brace->active);
  EXPECT_FLOAT_EQ(brace->pose_progress, 1.0F);
}

TEST_F(CombatModeTest, DerivedSpearBraceExitsWhenGuardIntentEnds) {
  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* guard = commander->add_component<GuardModeComponent>();
  guard->active = true;
  Game::Systems::Combat::process_spear_brace_state(world.get(), 0.30F);

  auto* brace = commander->get_component<SpearBraceComponent>();
  ASSERT_NE(brace, nullptr);
  ASSERT_TRUE(brace->active);

  guard->active = false;
  Game::Systems::Combat::process_spear_brace_state(world.get(), 0.05F);

  EXPECT_FALSE(brace->requested);
  EXPECT_FALSE(brace->active);
  EXPECT_GT(brace->pose_progress, 0.0F);

  Game::Systems::Combat::process_spear_brace_state(world.get(), 0.20F);
  EXPECT_FLOAT_EQ(brace->pose_progress, 0.0F);
}

TEST_F(CombatModeTest, SpearThrustDoesNotInterruptSlowMountedTarget) {
  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* brace = commander->add_component<SpearBraceComponent>();
  brace->active = true;

  auto* cavalry = make_enemy_cavalry(*world, 0.0F, 2.4F);
  auto* movement = cavalry->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*cavalry, 0.0F, -6.0F);
  ASSERT_TRUE(movement->get_has_target());

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = commander->get_id(),
                   .target_id = cavalry->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RpgSpearThrust,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Spear,
                   .attack_family = CombatAttackFamily::Spear,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.0F, 2.4F),
                   .distance = 2.4F,
                   .local_forward = 2.4F,
                   .relative_speed = 2.0F},
       .damage_profile = {}});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_FALSE(result.interrupted_charge);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_EQ(cavalry->get_component<StaggerComponent>(), nullptr);
}

TEST_F(CombatModeTest, MountedChargeImpactDefinitionUsesMountFamily) {
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::MountedChargeImpact);
  ASSERT_NE(definition, nullptr);

  EXPECT_EQ(definition->weapon_family,
            Game::Systems::CombatActions::WeaponFamily::Mount);
  EXPECT_EQ(definition->attack_direction, AttackDirection::Thrust);
  EXPECT_GT(definition->damage.base_multiplier, 1.0F);
  EXPECT_GT(definition->max_targets, 1);
  EXPECT_FALSE(definition->events.empty());
  EXPECT_EQ(definition->authored_clip_id, Animation::k_humanoid_riding_charge_clip);
}

TEST_F(CombatModeTest, MountedChargeBodyImpactFindsForwardContact) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* forward_target = make_enemy_soldier(*world, 0.25F, 1.0F);
  auto* side_target = make_enemy_soldier(*world, 20.0F, 1.0F);
  forward_target->get_component<TransformComponent>()->scale = {1.0F, 1.0F, 1.0F};
  side_target->get_component<TransformComponent>()->scale = {1.0F, 1.0F, 1.0F};
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::MountedChargeImpact);
  ASSERT_NE(definition, nullptr);

  auto const forward_contact = Game::Systems::CombatActions::find_body_impact_contact(
      *world, *attacker, *definition, forward_target->get_id());
  EXPECT_EQ(forward_contact.target_id, forward_target->get_id());

  std::array<EntityID, 1> ignored_forward{forward_target->get_id()};
  auto const side_contact = Game::Systems::CombatActions::find_body_impact_contact(
      *world, *attacker, *definition, side_target->get_id(), ignored_forward);
  EXPECT_EQ(side_contact.target_id, 0U)
      << "local_forward=" << side_contact.local_forward
      << " local_right=" << side_contact.local_right
      << " distance=" << side_contact.distance
      << " radius=" << definition->hit_shape.radius;
}

TEST_F(CombatModeTest, MountedChargeImpactKnocksDownAtHighSpeed) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 1.2F);
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::MountedChargeImpact);
  ASSERT_NE(definition, nullptr);

  auto result = Game::Systems::Combat::resolve_mounted_charge_impact_hit(
      world.get(),
      {.contact =
           {.attacker_id = attacker->get_id(),
            .target_id = target->get_id(),
            .action_id =
                Game::Systems::CombatActions::CombatActionId::MountedChargeImpact,
            .weapon_family = Game::Systems::CombatActions::WeaponFamily::Mount,
            .attack_family = CombatAttackFamily::None,
            .attack_direction = AttackDirection::Thrust,
            .contact_point = QVector3D(0.0F, 0.0F, 1.2F),
            .distance = 1.2F,
            .relative_speed = 6.5F},
       .damage_profile = definition->damage,
       .explicit_raw_damage = 20});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_TRUE(result.interrupted_charge);
  EXPECT_EQ(result.raw_damage, 25);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 75);
  auto* stagger = target->get_component<StaggerComponent>();
  ASSERT_NE(stagger, nullptr);
  EXPECT_EQ(stagger->tier, StaggerTier::Knockdown);
}

TEST_F(CombatModeTest, MountedChargeImpactAtLowSpeedDoesNotStagger) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 1.2F);
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::MountedChargeImpact);
  ASSERT_NE(definition, nullptr);

  auto result = Game::Systems::Combat::resolve_mounted_charge_impact_hit(
      world.get(),
      {.contact =
           {.attacker_id = attacker->get_id(),
            .target_id = target->get_id(),
            .action_id =
                Game::Systems::CombatActions::CombatActionId::MountedChargeImpact,
            .weapon_family = Game::Systems::CombatActions::WeaponFamily::Mount,
            .attack_family = CombatAttackFamily::None,
            .attack_direction = AttackDirection::Thrust,
            .contact_point = QVector3D(0.0F, 0.0F, 1.2F),
            .distance = 1.2F,
            .relative_speed = 2.0F},
       .damage_profile = definition->damage,
       .explicit_raw_damage = 20});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_FALSE(result.interrupted_charge);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 75);
  EXPECT_EQ(target->get_component<StaggerComponent>(), nullptr);
}

TEST_F(CombatModeTest, RunningRtsCavalryChargeKillsAndLaunchesInfantryOnce) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 1.2F);
  auto* target_unit = target->get_component<UnitComponent>();
  target_unit->render_individuals_per_unit_override = 8;
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::MountedChargeImpact);
  ASSERT_NE(definition, nullptr);

  auto result = Game::Systems::Combat::resolve_mounted_charge_impact_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .action_id = definition->id,
                   .weapon_family = definition->weapon_family,
                   .relative_speed = 6.5F},
       .damage_profile = definition->damage,
       .explicit_raw_damage = 18});

  EXPECT_TRUE(result.applied());
  EXPECT_EQ(target_unit->health, 75);
  auto* casualties = target->get_component<SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 2U);
  EXPECT_TRUE(std::all_of(casualties->entries.begin(),
                          casualties->entries.end(),
                          [](auto const& entry) { return entry.launched; }));
  EXPECT_TRUE(std::all_of(
      casualties->entries.begin(), casualties->entries.end(), [](auto const& entry) {
        return std::hypot(entry.launch_velocity_x, entry.launch_velocity_z) >= 5.0F &&
               entry.launch_velocity_y >= 6.8F && entry.launch_pitch_speed >= 235.0F &&
               std::abs(entry.launch_roll_speed) >= 95.0F;
      }));
  EXPECT_LT(casualties->entries[0].launch_velocity_x *
                casualties->entries[1].launch_velocity_x,
            0.0F);
}

TEST_F(CombatModeTest, CatapultStoneLaunchesInfantryCasualties) {
  auto* catapult = world->create_entity();
  catapult->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* catapult_unit = catapult->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  catapult_unit->owner_id = 1;
  catapult_unit->spawn_type = Game::Units::SpawnType::Catapult;

  auto* target = make_enemy_soldier(*world, 0.0F, 8.0F);
  auto* target_unit = target->get_component<UnitComponent>();
  target_unit->render_individuals_per_unit_override = 8;

  auto result = Game::Systems::Combat::resolve_projectile_impact_hit(
      world.get(),
      {.contact = {.attacker_id = catapult->get_id(),
                   .target_id = target->get_id(),
                   .from_projectile = true,
                   .projectile_kind = Game::Systems::ProjectileKind::Stone},
       .explicit_raw_damage = 25});

  EXPECT_TRUE(result.applied());
  auto* casualties = target->get_component<SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 2U);
  EXPECT_TRUE(std::all_of(casualties->entries.begin(),
                          casualties->entries.end(),
                          [](auto const& entry) { return entry.launched; }));
  EXPECT_TRUE(std::all_of(
      casualties->entries.begin(), casualties->entries.end(), [](auto const& entry) {
        return std::hypot(entry.launch_velocity_x, entry.launch_velocity_z) >= 5.0F &&
               entry.launch_velocity_y >= 6.8F;
      }));
}

TEST_F(CombatModeTest, ElephantMeleeAttackLaunchesInfantryCasualties) {
  auto* elephant = world->create_entity();
  elephant->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* elephant_unit = elephant->add_component<UnitComponent>(300, 300, 1.0F, 12.0F);
  elephant_unit->owner_id = 1;
  elephant_unit->spawn_type = Game::Units::SpawnType::Elephant;

  auto* target = make_enemy_soldier(*world, 0.0F, 1.5F);
  auto* target_unit = target->get_component<UnitComponent>();
  target_unit->render_individuals_per_unit_override = 8;

  Game::Systems::Combat::deal_damage(world.get(), target, 25, elephant->get_id());

  auto* casualties = target->get_component<SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 2U);
  EXPECT_TRUE(std::all_of(casualties->entries.begin(),
                          casualties->entries.end(),
                          [](auto const& entry) { return entry.launched; }));
}

TEST_F(CombatModeTest, HeldSpearsBraceAndKillHalfOfChargingCavalry) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* attacker_unit = attacker->get_component<UnitComponent>();
  attacker_unit->render_individuals_per_unit_override = 10;
  auto* target = make_enemy_soldier(*world, 0.0F, 1.2F);
  auto* target_unit = target->get_component<UnitComponent>();
  target_unit->spawn_type = Game::Units::SpawnType::Spearman;
  target_unit->render_individuals_per_unit_override = 10;
  target->add_component<HoldModeComponent>();
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::MountedChargeImpact);
  ASSERT_NE(definition, nullptr);

  auto result = Game::Systems::Combat::resolve_mounted_charge_impact_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .action_id = definition->id,
                   .weapon_family = definition->weapon_family,
                   .relative_speed = 6.5F},
       .damage_profile = definition->damage,
       .explicit_raw_damage = 18});

  EXPECT_TRUE(result.applied());
  EXPECT_EQ(attacker_unit->health, 50);
  EXPECT_EQ(target_unit->health, 100);
  auto* casualties = attacker->get_component<SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 5U);
  EXPECT_TRUE(result.interrupted_charge);
  EXPECT_TRUE(std::none_of(casualties->entries.begin(),
                           casualties->entries.end(),
                           [](auto const& entry) { return entry.launched; }));
}

TEST_F(CombatModeTest, HeldSpearsCheckAnOrderedChargeAtTheFirstOccupiedRank) {
  auto* riders = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* mounted_unit = riders->get_component<UnitComponent>();
  mounted_unit->render_individuals_per_unit_override = 6;
  auto* movement = riders->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*riders, 0.0F, 10.0F);
  movement->set_manual_velocity(0.0F, 6.5F);
  auto* ranks = riders->add_component<FormationPresentationComponent>();
  ranks->soldiers.resize(6);
  ranks->soldiers.back().world_velocity_z = 6.5F;
  auto* wall = make_enemy_soldier(*world, 0.0F, 3.2F);
  auto* defenders = wall->get_component<UnitComponent>();
  defenders->spawn_type = Game::Units::SpawnType::Spearman;
  defenders->render_individuals_per_unit_override = 12;
  wall->get_component<TransformComponent>()->rotation.y = 180.0F;
  auto* order = riders->add_component<AttackTargetComponent>();
  order->target_id = wall->get_id();
  order->should_chase = true;

  // Without set spears the ordinary body hit is still out of reach.
  auto const* impact = CombatActions::find_combat_action_definition(
      CombatActions::CombatActionId::MountedChargeImpact);
  ASSERT_NE(impact, nullptr);
  EXPECT_EQ(CombatActions::find_body_impact_contact(*world, *riders, *impact).target_id,
            0U);
  wall->add_component<HoldModeComponent>();
  auto const geometry = FormationCombat::contact_geometry(*riders, *wall);
  ASSERT_TRUE(geometry.uses_formation_slots);
  ASSERT_GT(geometry.surface_gap, 0.0F);
  ASSERT_GT(geometry.center_distance,
            impact->hit_shape.reach + impact->hit_shape.radius);
  ASSERT_TRUE(
      Combat::request_mounted_charge(*riders, MountedChargeIntentSource::Player));

  Combat::process_combat_state(world.get(), 1.0F / 60.0F);

  auto const* charge = riders->get_component<MountedChargeComponent>();
  ASSERT_NE(charge, nullptr);
  EXPECT_EQ(charge->state, MountedChargeState::Cooldown) << geometry.surface_gap;
  EXPECT_EQ(charge->last_cancel_reason, MountedChargeCancelReason::Interrupted);
  EXPECT_EQ(charge->last_impact_target_id, wall->get_id());
  EXPECT_FALSE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_vz(), 0.0F);
  EXPECT_FLOAT_EQ(ranks->soldiers.back().world_velocity_z, 0.0F);
  EXPECT_FLOAT_EQ(movement->get_goal_y(), 0.0F);
  EXPECT_EQ(mounted_unit->health, 50);
  EXPECT_EQ(defenders->health, 100);

  auto const query_context = Combat::build_combat_query_context(world.get());
  Combat::process_attacks(world.get(), query_context, 1.0F / 60.0F);
  // The survivors press on into the ranks, without a second impact.
  EXPECT_TRUE(movement->get_has_target());
  Combat::process_combat_state(world.get(), 0.35F);
  EXPECT_EQ(mounted_unit->health, 50);
  EXPECT_EQ(defenders->health, 100);
}

TEST_F(CombatModeTest, SameSpearWallRequiresAFreshRunUpAfterACheckedCharge) {
  auto* riders = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* unit = riders->get_component<UnitComponent>();
  unit->render_individuals_per_unit_override = 8;
  auto* movement = riders->add_component<MovementComponent>();
  auto* wall = make_enemy_soldier(*world, 0.0F, 1.2F);
  wall->get_component<UnitComponent>()->spawn_type = Game::Units::SpawnType::Spearman;
  wall->add_component<HoldModeComponent>();
  auto gallop = [&] {
    movement->set_manual_velocity(0.0F, 6.5F);
    Combat::process_combat_state(world.get(), 1.0F / 60.0F);
  };
  gallop();
  ASSERT_EQ(unit->health, 50);
  auto const* charge = riders->get_component<MountedChargeComponent>();
  ASSERT_NE(charge, nullptr);
  Combat::process_combat_state(world.get(), charge->cooldown_duration + 0.05F);
  ASSERT_EQ(charge->state, MountedChargeState::Ready);

  // The melee pursuit can reissue a fast move without a new approach.
  gallop();
  EXPECT_EQ(unit->health, 50);
  EXPECT_EQ(charge->state, MountedChargeState::Ready);

  EXPECT_FALSE(charge->intent_requested);
  auto* position = riders->get_component<TransformComponent>();
  position->position.z = -9.0F;
  gallop();
  position->position.z = 0.0F;
  gallop();
  EXPECT_EQ(unit->health, 25);
  EXPECT_EQ(charge->state, MountedChargeState::Cooldown);
}

TEST_F(CombatModeTest, HorseArchersCannotEnterMountedChargeImpact) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  attacker->get_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::HorseArcher;

  EXPECT_FALSE(Game::Systems::Combat::request_mounted_charge(
      *attacker, MountedChargeIntentSource::Player));
  EXPECT_EQ(attacker->get_component<MountedChargeComponent>(), nullptr);
}

TEST_F(CombatModeTest, MountedChargeActionDealsBodyImpactDuringActiveWindow) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 1.1F);
  auto* attacker_motion = attacker->add_component<MotionPresentationComponent>();
  attacker_motion->has_velocity = true;
  attacker_motion->velocity_x = 0.0F;
  attacker_motion->velocity_z = 6.5F;

  auto* combat_state = attacker->add_component<CombatStateComponent>();
  combat_state->animation_state = CombatAnimationState::Strike;
  combat_state->state_time = 0.0F;
  combat_state->state_duration = 0.30F;

  auto* action = start_authored_action_at(
      attacker,
      Game::Systems::CombatActions::CombatActionId::MountedChargeImpact,
      0.18F);
  action->active_target_id = target->get_id();

  Game::Systems::Combat::process_combat_state(world.get(), 0.04F);

  EXPECT_EQ(target->get_component<UnitComponent>()->health, 75);
  EXPECT_EQ(action->last_hit_target_id, target->get_id());
  EXPECT_EQ(action->last_damage, 25);
  EXPECT_EQ(action->hit_target_count, 1U);
  auto* stagger = target->get_component<StaggerComponent>();
  ASSERT_NE(stagger, nullptr);
  EXPECT_EQ(stagger->tier, StaggerTier::Knockdown);

  Game::Systems::Combat::process_combat_state(world.get(), 0.05F);

  EXPECT_EQ(target->get_component<UnitComponent>()->health, 75);
  EXPECT_EQ(action->hit_target_count, 1U);
}

TEST_F(CombatModeTest, MovingCavalryStartsMountedChargeImpactAction) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* movement = attacker->add_component<MovementComponent>();
  movement->set_manual_velocity(0.0F, 6.5F);
  auto* target = make_enemy_soldier(*world, 0.0F, 1.1F);

  EXPECT_EQ(attacker->get_component<CombatStateComponent>(), nullptr);
  EXPECT_EQ(attacker->get_component<RpgCommanderActionComponent>(), nullptr);

  Game::Systems::Combat::process_combat_state(world.get(), 0.12F);

  auto* combat_state = attacker->get_component<CombatStateComponent>();
  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  auto* charge = attacker->get_component<MountedChargeComponent>();
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(action, nullptr);
  ASSERT_NE(charge, nullptr);
  EXPECT_EQ(combat_state->animation_state, CombatAnimationState::Strike);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::MountedChargeImpact));
  EXPECT_EQ(action->active_target_id, target->get_id());
  EXPECT_EQ(action->last_hit_target_id, 0U);
  EXPECT_EQ(action->hit_target_count, 0U);
  EXPECT_EQ(charge->state, MountedChargeState::Charging);
  EXPECT_EQ(charge->active_target_id, target->get_id());

  Game::Systems::Combat::process_combat_state(world.get(), 0.18F);

  EXPECT_EQ(charge->state, MountedChargeState::ImpactActive);
  EXPECT_EQ(action->last_hit_target_id, target->get_id());
  EXPECT_EQ(action->hit_target_count, 1U);
  EXPECT_EQ(charge->last_impact_target_id, target->get_id());
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 75);
}

TEST_F(CombatModeTest, MountedChargeRuntimeBlocksImmediateRestartUntilCooldown) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* movement = attacker->add_component<MovementComponent>();
  movement->set_manual_velocity(0.0F, 6.5F);
  auto* target = make_enemy_soldier(*world, 0.0F, 1.1F);
  auto* target_unit = target->get_component<UnitComponent>();
  ASSERT_NE(target_unit, nullptr);

  Game::Systems::Combat::process_combat_state(world.get(), 0.12F);
  Game::Systems::Combat::process_combat_state(world.get(), 0.35F);

  auto* charge = attacker->get_component<MountedChargeComponent>();
  ASSERT_NE(charge, nullptr);
  EXPECT_EQ(target_unit->health, 75);
  EXPECT_EQ(charge->state, MountedChargeState::ImpactActive);

  Game::Systems::Combat::process_combat_state(world.get(), 1.20F);

  EXPECT_EQ(target_unit->health, 75);
  EXPECT_EQ(charge->state, MountedChargeState::Cooldown);
  EXPECT_GT(charge->cooldown_remaining, 0.0F);

  Game::Systems::Combat::process_combat_state(world.get(), 0.10F);

  EXPECT_EQ(target_unit->health, 75);
  EXPECT_EQ(charge->state, MountedChargeState::Cooldown);

  for (int i = 0; i < 64 && target_unit->health == 75; ++i) {
    Game::Systems::Combat::process_combat_state(world.get(), 0.02F);
  }

  EXPECT_LT(target_unit->health, 75);
  EXPECT_EQ(charge->last_impact_target_id, target->get_id());
}

TEST_F(CombatModeTest, PlayerChargeIntentWaitsForBodyContact) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* commander = attacker->add_component<CommanderComponent>();
  commander->fpv_controlled = true;
  auto* movement = attacker->add_component<MovementComponent>();
  movement->set_manual_velocity(0.0F, 6.5F);
  auto* charge = attacker->add_component<MountedChargeComponent>();
  charge->auto_contact_enabled = false;

  ASSERT_TRUE(Game::Systems::Combat::request_mounted_charge(
      *attacker, MountedChargeIntentSource::Player));
  Game::Systems::Combat::process_combat_state(world.get(), 0.05F);

  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  EXPECT_EQ(action, nullptr);
  EXPECT_EQ(charge->state, MountedChargeState::Ready);
  EXPECT_EQ(charge->intent_source, MountedChargeIntentSource::Player);
  EXPECT_EQ(charge->active_target_id, 0U);
  EXPECT_TRUE(charge->intent_requested);
}

TEST_F(CombatModeTest, MountedChargeCancelsAfterSustainedSpeedLoss) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* movement = attacker->add_component<MovementComponent>();
  movement->set_manual_velocity(0.0F, 6.5F);
  auto* charge = attacker->add_component<MountedChargeComponent>();
  charge->auto_contact_enabled = false;
  charge->speed_loss_grace = 0.12F;

  ASSERT_TRUE(Game::Systems::Combat::request_mounted_charge(
      *attacker, MountedChargeIntentSource::AI));
  Game::Systems::Combat::process_combat_state(world.get(), 0.05F);
  ASSERT_EQ(charge->state, MountedChargeState::Ready);

  movement->set_manual_velocity(0.0F, 0.0F);
  Game::Systems::Combat::process_combat_state(world.get(), 0.06F);
  EXPECT_EQ(charge->state, MountedChargeState::Ready);
  Game::Systems::Combat::process_combat_state(world.get(), 0.07F);

  EXPECT_EQ(charge->state, MountedChargeState::Cooldown);
  EXPECT_EQ(charge->last_cancel_reason, MountedChargeCancelReason::SpeedLost);
  EXPECT_EQ(attacker->get_component<RpgCommanderActionComponent>(), nullptr);
}

TEST_F(CombatModeTest, MountedChargeIntentSurvivesWindingUpFromStandstill) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* movement = attacker->add_component<MovementComponent>();
  movement->set_manual_velocity(0.0F, 0.4F);
  auto* charge = attacker->add_component<MountedChargeComponent>();
  charge->auto_contact_enabled = false;

  ASSERT_TRUE(Game::Systems::Combat::request_mounted_charge(
      *attacker, MountedChargeIntentSource::Player));
  for (float const speed : {0.8F, 1.2F, 1.6F, 2.0F}) {
    movement->set_manual_velocity(0.0F, speed);
    Game::Systems::Combat::process_combat_state(world.get(), 0.1F);
    EXPECT_EQ(charge->state, MountedChargeState::Ready) << "at " << speed << " m/s";
    EXPECT_TRUE(charge->intent_requested) << "at " << speed << " m/s";
  }

  Game::Systems::Combat::process_combat_state(world.get(), 0.1F);
  Game::Systems::Combat::process_combat_state(world.get(), 0.1F);
  EXPECT_EQ(charge->state, MountedChargeState::Cooldown)
      << "holding below the cancel speed without gaining any is still a lost charge";
  EXPECT_EQ(charge->last_cancel_reason, MountedChargeCancelReason::SpeedLost);
}

TEST_F(CombatModeTest, AiChargeIntentArmsAgainstForwardTargetBeforeContact) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* movement = attacker->add_component<MovementComponent>();
  movement->set_manual_velocity(0.0F, 6.5F);
  auto* target = make_enemy_soldier(*world, 0.0F, 6.0F);
  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = target->get_id();

  Game::Systems::Combat::process_combat_state(world.get(), 0.05F);

  auto* charge = attacker->get_component<MountedChargeComponent>();
  ASSERT_NE(charge, nullptr);
  EXPECT_EQ(charge->state, MountedChargeState::Ready);
  EXPECT_EQ(charge->intent_source, MountedChargeIntentSource::AI);
  EXPECT_EQ(charge->active_target_id, 0U);
  EXPECT_TRUE(charge->intent_requested);
}

TEST_F(CombatModeTest, MountedChargeRuntimeMinSpeedCanDelayChargeStart) {
  auto* attacker = make_mounted_attacker(*world, 0.0F, 0.0F);
  auto* movement = attacker->add_component<MovementComponent>();
  movement->set_manual_velocity(0.0F, 6.5F);
  auto* charge = attacker->add_component<MountedChargeComponent>();
  charge->min_start_speed = 7.0F;
  auto* target = make_enemy_soldier(*world, 0.0F, 1.1F);

  Game::Systems::Combat::process_combat_state(world.get(), 0.12F);

  EXPECT_EQ(attacker->get_component<CombatStateComponent>(), nullptr);
  EXPECT_EQ(attacker->get_component<RpgCommanderActionComponent>(), nullptr);
  EXPECT_EQ(charge->state, MountedChargeState::Ready);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 100);
}

} // namespace Tests::CombatMode
