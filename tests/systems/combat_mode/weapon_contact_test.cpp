#include <QVector3D>

#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <utility>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "core/component.h"
#include "core/world.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_actions/weapon_trace.h"
#include "systems/combat_system/combat_hit_resolver.h"
#include "systems/formation_combat_geometry.h"
#include "systems/rpg_combat_system/rpg_commander_damage.h"
#include "systems/rpg_combat_system/rpg_targeting.h"
#include "tests/systems/combat_mode/fixture.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, TimedWeaponTraceHasNoSegmentOutsideAuthoredWindow) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(definition, nullptr);

  auto const segment =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *commander,
          *definition,
          {.previous_normalized_time = 0.12F, .current_normalized_time = 0.24F});

  EXPECT_FALSE(segment.valid);
}

TEST_F(CombatModeTest, TimedSwordTraceUsesBakedSocketSegmentWhenAvailable) {
  auto const* blob = Render::Creature::Bpat::BpatRegistry::instance().blob(
      Render::Creature::Bpat::k_species_humanoid_sword);
  if (blob == nullptr) {
    GTEST_SKIP() << "baked humanoid sword BPAT asset not loaded";
  }

  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(definition, nullptr);

  auto const segment =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *commander,
          *definition,
          {.previous_normalized_time = 0.44F, .current_normalized_time = 0.52F});

  ASSERT_TRUE(segment.valid);
  EXPECT_EQ(segment.source,
            Game::Systems::CombatActions::WeaponTraceSegmentSource::BakedSocket);
  EXPECT_GT((segment.current_base - segment.previous_base).length(), 0.005F);
  EXPECT_NEAR((segment.current_tip - segment.current_base).length(), 0.84F, 0.08F);
}

TEST_F(CombatModeTest, TimedSpearTraceUsesBakedShaftSegmentWhenAvailable) {
  auto const* blob = Render::Creature::Bpat::BpatRegistry::instance().blob(
      Render::Creature::Bpat::k_species_humanoid_spear);
  if (blob == nullptr) {
    GTEST_SKIP() << "baked humanoid spear BPAT asset not loaded";
  }

  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* forward_enemy = make_enemy_soldier(*world, 0.30F, 2.25F);
  auto* broad_shape_enemy = make_enemy_soldier(*world, 0.80F, 2.45F);
  ASSERT_NE(forward_enemy, nullptr);
  ASSERT_NE(broad_shape_enemy, nullptr);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSpearThrust);
  ASSERT_NE(definition, nullptr);

  auto const segment =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *commander,
          *definition,
          {.previous_normalized_time = 0.44F, .current_normalized_time = 0.52F});
  ASSERT_TRUE(segment.valid);
  EXPECT_EQ(segment.source,
            Game::Systems::CombatActions::WeaponTraceSegmentSource::BakedSocket);
  EXPECT_NEAR((segment.current_tip - segment.current_base).length(), 1.23F, 0.05F);

  auto const forward_contact = Game::Systems::CombatActions::find_weapon_trace_contact(
      *world,
      *commander,
      *definition,
      {.previous_normalized_time = 0.44F, .current_normalized_time = 0.52F},
      forward_enemy->get_id());
  EXPECT_EQ(forward_contact.target_id, forward_enemy->get_id())
      << "segment previous_base=" << segment.previous_base.x() << ","
      << segment.previous_base.y() << "," << segment.previous_base.z()
      << " previous_tip=" << segment.previous_tip.x() << "," << segment.previous_tip.y()
      << "," << segment.previous_tip.z() << " current_base=" << segment.current_base.x()
      << "," << segment.current_base.y() << "," << segment.current_base.z()
      << " current_tip=" << segment.current_tip.x() << "," << segment.current_tip.y()
      << "," << segment.current_tip.z();

  std::array<EntityID, 1> const ignored_forward{forward_enemy->get_id()};
  auto const broad_shape_contact =
      Game::Systems::CombatActions::find_weapon_trace_contact(
          *world,
          *commander,
          *definition,
          {.previous_normalized_time = 0.44F, .current_normalized_time = 0.52F},
          broad_shape_enemy->get_id(),
          ignored_forward);
  EXPECT_EQ(broad_shape_contact.target_id, 0U)
      << "local_forward=" << broad_shape_contact.local_forward
      << " local_right=" << broad_shape_contact.local_right;
}

TEST_F(CombatModeTest, TimedMountedSwordTraceUsesBakedRidingSocketSegment) {
  auto const* blob = Render::Creature::Bpat::BpatRegistry::instance().blob(
      Render::Creature::Bpat::k_species_humanoid_sword);
  if (blob == nullptr) {
    GTEST_SKIP() << "baked humanoid sword BPAT asset not loaded";
  }

  auto* commander = make_fpv_mounted_sword_commander(*world, 0.0F, 0.0F);
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::MountedSwordSlash);
  ASSERT_NE(definition, nullptr);

  auto const segment =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *commander,
          *definition,
          {.previous_normalized_time = 0.34F, .current_normalized_time = 0.48F});

  ASSERT_TRUE(segment.valid);
  EXPECT_EQ(segment.source,
            Game::Systems::CombatActions::WeaponTraceSegmentSource::BakedSocket);
  EXPECT_GT((segment.current_base - segment.previous_base).length(), 0.005F);
  EXPECT_NEAR((segment.current_tip - segment.current_base).length(), 0.84F, 0.08F);
}

TEST_F(CombatModeTest, TimedMountedSpearTraceUsesBakedMountedClipSockets) {
  auto* commander = make_fpv_mounted_spear_commander(*world, 0.0F, 0.0F);
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::MountedSpearThrust);
  ASSERT_NE(definition, nullptr);

  auto const segment =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *commander,
          *definition,
          {.previous_normalized_time = 0.30F, .current_normalized_time = 0.48F});

  ASSERT_TRUE(segment.valid);
  EXPECT_EQ(segment.source,
            Game::Systems::CombatActions::WeaponTraceSegmentSource::BakedSocket);
  EXPECT_GT((segment.current_base - segment.previous_base).length(), 0.005F);
  EXPECT_NEAR((segment.current_tip - segment.current_base).length(), 1.23F, 0.05F);
}

TEST_F(CombatModeTest, BakedWeaponTrajectoriesMatchInfantryAndMountedRoles) {
  auto const* infantry_definition =
      Game::Systems::CombatActions::find_combat_action_definition(
          Game::Systems::CombatActions::CombatActionId::RpgSpearThrust);
  auto const* mounted_definition =
      Game::Systems::CombatActions::find_combat_action_definition(
          Game::Systems::CombatActions::CombatActionId::MountedSpearThrust);
  auto const* sword_definition =
      Game::Systems::CombatActions::find_combat_action_definition(
          Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(infantry_definition, nullptr);
  ASSERT_NE(mounted_definition, nullptr);
  ASSERT_NE(sword_definition, nullptr);

  auto* infantry = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* mounted = make_fpv_mounted_spear_commander(*world, 4.0F, 0.0F);
  auto* swordsman = make_fpv_commander(*world, 8.0F, 0.0F);
  auto const infantry_trace =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *infantry,
          *infantry_definition,
          {.previous_normalized_time = 0.32F, .current_normalized_time = 0.50F});
  auto const mounted_trace =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *mounted,
          *mounted_definition,
          {.previous_normalized_time = 0.30F, .current_normalized_time = 0.50F});
  auto const sword_trace =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *swordsman,
          *sword_definition,
          {.previous_normalized_time = 0.34F, .current_normalized_time = 0.58F});
  ASSERT_TRUE(infantry_trace.valid);
  ASSERT_TRUE(mounted_trace.valid);
  ASSERT_TRUE(sword_trace.valid);

  QVector3D const infantry_shaft =
      infantry_trace.current_tip - infantry_trace.current_base;
  QVector3D const mounted_shaft =
      mounted_trace.current_tip - mounted_trace.current_base;
  QVector3D const sword_tip_travel = sword_trace.current_tip - sword_trace.previous_tip;
  EXPECT_GT(infantry_shaft.z(), 1.15F)
      << infantry_shaft.x() << "," << infantry_shaft.y() << "," << infantry_shaft.z();
  EXPECT_GT(infantry_shaft.y(), 0.02F)
      << infantry_shaft.x() << "," << infantry_shaft.y() << "," << infantry_shaft.z();
  EXPECT_GT((infantry_trace.current_tip - infantry_trace.previous_tip).length(), 0.04F);
  EXPECT_GT(mounted_shaft.z(), 1.12F)
      << mounted_shaft.x() << "," << mounted_shaft.y() << "," << mounted_shaft.z();
  EXPECT_LT(mounted_shaft.y(), -0.12F)
      << mounted_shaft.x() << "," << mounted_shaft.y() << "," << mounted_shaft.z();
  EXPECT_GT(sword_tip_travel.length(), 0.55F)
      << sword_tip_travel.x() << "," << sword_tip_travel.y() << ","
      << sword_tip_travel.z();
  EXPECT_GT(std::abs(sword_tip_travel.x()), 0.35F)
      << sword_tip_travel.x() << "," << sword_tip_travel.y() << ","
      << sword_tip_travel.z();
}

TEST_F(CombatModeTest, BakedInfantryWeaponTracesIncludeMotionDuringActiveWindow) {
  auto const* spear_definition =
      Game::Systems::CombatActions::find_combat_action_definition(
          Game::Systems::CombatActions::CombatActionId::RpgSpearThrust);
  auto const* sword_definition =
      Game::Systems::CombatActions::find_combat_action_definition(
          Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(spear_definition, nullptr);
  ASSERT_NE(sword_definition, nullptr);

  auto* spearman = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* swordsman = make_fpv_commander(*world, 4.0F, 0.0F);
  auto moving_intervals = [](Engine::Core::Entity& entity, auto const& definition) {
    int moving = 0;
    int valid = 0;
    for (int sample = 1; sample <= 20; ++sample) {
      float const current = static_cast<float>(sample) / 20.0F;
      float const previous = static_cast<float>(sample - 1) / 20.0F;
      auto const trace =
          Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
              entity,
              definition,
              {.previous_normalized_time = previous,
               .current_normalized_time = current});
      if (!trace.valid) {
        continue;
      }
      ++valid;
      float const tip_travel = (trace.current_tip - trace.previous_tip).length();
      float const base_travel = (trace.current_base - trace.previous_base).length();
      if (tip_travel > 0.025F || base_travel > 0.015F) {
        ++moving;
      }
    }
    return std::pair{moving, valid};
  };

  auto const [spear_moving, spear_valid] =
      moving_intervals(*spearman, *spear_definition);
  auto const [sword_moving, sword_valid] =
      moving_intervals(*swordsman, *sword_definition);
  ASSERT_GE(spear_valid, 4);
  ASSERT_GE(sword_valid, 4);
  EXPECT_GE(spear_moving, 2) << "moving/valid intervals=" << spear_moving << "/"
                             << spear_valid;
  EXPECT_GE(sword_moving, sword_valid - 1)
      << "moving/valid intervals=" << sword_moving << "/" << sword_valid;
}

TEST_F(CombatModeTest, TimedSwordTraceRejectsBroadConeTargetOutsideBladeSegment) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* broad_shape_enemy = make_enemy_soldier(*world, 1.50F, 1.20F);
  ASSERT_NE(broad_shape_enemy, nullptr);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(definition, nullptr);

  auto const contact = Game::Systems::CombatActions::find_weapon_trace_contact(
      *world,
      *commander,
      *definition,
      {.previous_normalized_time = 0.44F, .current_normalized_time = 0.52F},
      broad_shape_enemy->get_id());

  EXPECT_EQ(contact.target_id, 0U) << "local_forward=" << contact.local_forward
                                   << " local_right=" << contact.local_right;
}

TEST_F(CombatModeTest, RpgTargetingUsesExactPresentedFormationSoldierPose) {
  auto* formation = make_enemy_soldier(*world, 10.0F, 10.0F);
  auto* formation_unit = formation->get_component<UnitComponent>();
  ASSERT_NE(formation_unit, nullptr);
  formation_unit->render_individuals_per_unit_override = 6;

  auto* presentation = formation->add_component<FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  presentation->soldiers.resize(6);
  presentation->soldiers[0].slot_index = 0;
  presentation->soldiers[0].alive = true;
  presentation->soldiers[0].local_x = 1.25F;
  presentation->soldiers[0].local_z = -7.5F;
  presentation->soldiers[0].local_yaw = 37.0F;

  auto const target = Game::Systems::RpgCombat::resolve_soldier_target(*formation, 0U);

  ASSERT_TRUE(target.has_value());
  EXPECT_EQ(target->soldier_slot, 0U);
  EXPECT_NEAR(target->position.x(), 11.25F, 0.0001F);
  EXPECT_NEAR(target->position.z(), 2.5F, 0.0001F);
  EXPECT_NEAR(target->yaw_degrees, 37.0F, 0.0001F);
}

TEST_F(CombatModeTest, RpgTargetingUsesTraversalPoseWithoutPresentationFacts) {
  auto* formation = make_enemy_soldier(*world, 10.0F, 10.0F);
  auto* formation_unit = formation->get_component<UnitComponent>();
  ASSERT_NE(formation_unit, nullptr);
  formation_unit->render_individuals_per_unit_override = 6;
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*formation);
  ASSERT_FALSE(layout.live_slots.empty());
  auto* traversal =
      formation->add_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  traversal->slot_states.push_back({.slot_index = layout.live_slots.front().index,
                                    .current_local_x = -2.0F,
                                    .current_local_z = 4.5F,
                                    .alive = true});

  auto const target = Game::Systems::RpgCombat::resolve_soldier_target(
      *formation, layout.live_slots.front().index);

  ASSERT_TRUE(target.has_value());
  EXPECT_NEAR(target->position.x(), 8.0F, 0.0001F);
  EXPECT_NEAR(target->position.z(), 14.5F, 0.0001F);
}

TEST_F(CombatModeTest, TimedTraceFollowsVisibleFormationDamageCarrier) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* attacker = make_enemy_soldier(*world, 0.0F, -3.45F);
  auto* attacker_unit = attacker->get_component<UnitComponent>();
  ASSERT_NE(attacker_unit, nullptr);
  attacker_unit->render_individuals_per_unit_override = 6;

  auto* presentation = attacker->add_component<FormationPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  presentation->soldiers.resize(6);
  for (std::uint16_t slot = 0; slot < presentation->soldiers.size(); ++slot) {
    presentation->soldiers[slot].slot_index = slot;
    presentation->soldiers[slot].alive = true;
  }
  auto& carrier = presentation->soldiers[0];
  carrier.local_z = 2.0F;
  carrier.local_yaw = 0.0F;
  carrier.opponent_id = commander->get_id();
  carrier.damage_carrier = true;

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RtsSwordStrike);
  ASSERT_NE(definition, nullptr);

  auto const root_segment =
      Game::Systems::CombatActions::sample_authored_weapon_trace_segment(
          *attacker,
          *definition,
          {.previous_normalized_time = 0.40F, .current_normalized_time = 0.56F});
  ASSERT_TRUE(root_segment.valid);
  EXPECT_LT(root_segment.current_tip.z(), -1.0F);

  auto const contact = Game::Systems::CombatActions::find_weapon_trace_contact(
      *world,
      *attacker,
      *definition,
      {.previous_normalized_time = 0.40F, .current_normalized_time = 0.56F},
      commander->get_id());

  EXPECT_EQ(contact.target_id, commander->get_id());
  EXPECT_EQ(contact.attacker_soldier_slot, 0U);
}

TEST_F(CombatModeTest, WarningGuardAndImpactUseTheSoldierSwingingAtTheCommander) {
  namespace Combat = Game::Systems::RpgCombat;
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* health = commander->add_component<RpgHealthComponent>();
  health->active = true;
  auto* guard = commander->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->damage_multiplier = 0.0F;
  auto* attacker = make_enemy_soldier(*world, 0.0F, -2.5F);
  attacker->get_component<UnitComponent>()->render_individuals_per_unit_override = 6;
  auto* ranks = attacker->add_component<FormationPresentationComponent>();
  ranks->soldiers.resize(6);
  for (std::uint16_t i = 0; i < ranks->soldiers.size(); ++i) {
    ranks->soldiers[i].slot_index = i;
    ranks->soldiers[i].alive = true;
  }
  auto& carrier = ranks->soldiers[2];
  carrier.damage_carrier = true;
  carrier.opponent_id = commander->get_id();
  carrier.local_z = 4.0F;

  auto const front = Combat::incoming_strike(*attacker, commander->get_id());
  ASSERT_TRUE(front);
  EXPECT_EQ(front->source.soldier_slot, 2U);
  EXPECT_GT(front->source.position.z(), 0.0F);
  auto const block = Combat::deal_damage_to_rpg_commander(
      world.get(), commander, 12, attacker->get_id(), {}, QVector3D(0.0F, 1.0F, 0.2F));
  EXPECT_TRUE(block.blocked());
  EXPECT_NEAR(health->last_blow.bearing_degrees, 0.0F, 0.01F);

  attacker->get_component<TransformComponent>()->position.z = 2.5F;
  carrier.local_z = -4.0F;
  auto const rear = Combat::incoming_strike(*attacker, commander->get_id());
  ASSERT_TRUE(rear);
  EXPECT_LT(rear->source.position.z(), 0.0F);
  auto const hit = Combat::deal_damage_to_rpg_commander(
      world.get(), commander, 12, attacker->get_id());
  EXPECT_GT(hit.effective_damage, 0);
  EXPECT_FALSE(hit.blocked());
  EXPECT_NEAR(std::abs(health->last_blow.bearing_degrees), 180.0F, 0.01F);
}

TEST_F(CombatModeTest, CombatHitResolverRoutesCommanderActionContactToUnitDamage) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* attack = commander->get_component<AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->melee_damage = 14;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = commander->get_id(),
                   .target_id = enemy->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Sword,
                   .attack_family = CombatAttackFamily::Sword,
                   .attack_direction = AttackDirection::LeftSlash,
                   .contact_point = QVector3D(0.0F, 0.0F, 1.4F),
                   .distance = 1.4F,
                   .local_forward = 1.4F},
       .damage_profile = {}});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_EQ(result.raw_damage, 14);
  EXPECT_FLOAT_EQ(result.contact.relative_speed, 0.0F);
  EXPECT_EQ(result.contact.action_id,
            Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  EXPECT_EQ(result.contact.weapon_family,
            Game::Systems::CombatActions::WeaponFamily::Sword);
  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 86);
}

TEST_F(CombatModeTest, CombatHitResolverAppliesAuthoredDamageMultiplier) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* attack = commander->get_component<AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->melee_damage = 14;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordFinisher);
  ASSERT_NE(definition, nullptr);

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = commander->get_id(),
                   .target_id = enemy->get_id(),
                   .action_id = definition->id,
                   .weapon_family = definition->weapon_family,
                   .attack_family = definition->attack_family,
                   .attack_direction = definition->attack_direction,
                   .contact_point = QVector3D(0.0F, 0.0F, 1.4F),
                   .distance = 1.4F,
                   .local_forward = 1.4F},
       .damage_profile = definition->damage});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_EQ(result.raw_damage, 21);
  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 79);
}

TEST_F(CombatModeTest, CombatHitResolverDerivesRelativeSpeedFromMotionState) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* attacker_motion = commander->add_component<MotionPresentationComponent>();
  attacker_motion->has_velocity = true;
  attacker_motion->velocity_x = 3.0F;
  attacker_motion->velocity_z = 4.0F;

  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);
  auto* target_motion = enemy->add_component<MotionPresentationComponent>();
  target_motion->has_velocity = true;
  target_motion->velocity_x = 0.0F;
  target_motion->velocity_z = 0.0F;

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = commander->get_id(),
                   .target_id = enemy->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Sword,
                   .attack_family = CombatAttackFamily::Sword,
                   .attack_direction = AttackDirection::LeftSlash},
       .damage_profile = {}});

  EXPECT_TRUE(result.attempted);
  EXPECT_FLOAT_EQ(result.contact.relative_speed, 5.0F);
}

} // namespace Tests::CombatMode
