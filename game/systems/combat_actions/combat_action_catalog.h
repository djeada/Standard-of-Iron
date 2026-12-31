#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "combat_action_definition.h"

namespace Game::Systems::CombatActions::Catalog {

using Event = CombatActionEvent;
using EventType = CombatActionEventType;
using Action = CombatActionId;
using Direction = Engine::Core::AttackDirection;
using Clip = Animation::SwordAttackAnimation;

// A strike driven by a weapon trace has no separate activation event.
// Army strikes also publish ActiveStart at that same instant.
constexpr auto trace(float windup, float begin, float end, float recover, float exit) {
  return std::array{Event{EventType::WindupStart, windup},
                    Event{EventType::WeaponTraceStart, begin},
                    Event{EventType::WeaponTraceEnd, end},
                    Event{EventType::RecoveryStart, recover},
                    Event{EventType::ExitSafe, exit}};
}

constexpr auto
army_trace(float windup, float begin, float end, float recover, float exit) {
  const auto events = trace(windup, begin, end, recover, exit);
  return std::array{events[0],
                    Event{EventType::ActiveStart, begin},
                    events[1],
                    events[2],
                    events[3],
                    events[4]};
}

inline constexpr auto k_rpg_slash = trace(0.09F, 0.38F, 0.58F, 0.74F, 0.92F);
inline constexpr auto k_rpg_overhead = trace(0.10F, 0.44F, 0.60F, 0.80F, 0.94F);
inline constexpr auto k_rpg_thrust = trace(0.08F, 0.34F, 0.50F, 0.70F, 0.90F);
inline constexpr auto k_rpg_finisher = trace(0.06F, 0.50F, 0.68F, 0.84F, 0.96F);
inline constexpr auto k_rpg_spear_thrust = trace(0.10F, 0.32F, 0.52F, 0.72F, 0.92F);
inline constexpr auto k_rpg_spear_sweep = trace(0.12F, 0.40F, 0.62F, 0.80F, 0.94F);
inline constexpr auto k_rpg_spear_finisher = trace(0.08F, 0.48F, 0.66F, 0.82F, 0.96F);
inline constexpr std::array<Event, 5> k_bow{{
    {EventType::WindupStart, 0.08F},
    {EventType::ActiveStart, 0.30F},
    {EventType::ProjectileRelease, 0.46F},
    {EventType::RecoveryStart, 0.70F},
    {EventType::ExitSafe, 0.90F},
}};
inline constexpr auto k_mounted_sword_slash = trace(0.08F, 0.30F, 0.54F, 0.76F, 0.92F);
inline constexpr auto k_mounted_spear_thrust = trace(0.08F, 0.26F, 0.48F, 0.72F, 0.90F);
inline constexpr std::array<Event, 4> k_mounted_charge_impact{{
    {EventType::WindupStart, 0.05F},
    {EventType::ActiveStart, 0.20F},
    {EventType::RecoveryStart, 0.72F},
    {EventType::ExitSafe, 0.90F},
}};
inline constexpr auto k_rts_melee = army_trace(0.08F, 0.40F, 0.56F, 0.72F, 0.92F);
inline constexpr auto k_rts_heavy_overhead =
    army_trace(0.05F, 0.56F, 0.70F, 0.82F, 0.96F);
inline constexpr std::array<Event, 5> k_rts_elephant_stomp{{
    {EventType::WindupStart, 0.06F},
    {EventType::ActiveStart, 0.46F},
    {EventType::WeaponTraceEnd, 0.58F},
    {EventType::RecoveryStart, 0.72F},
    {EventType::ExitSafe, 0.92F},
}};

constexpr auto family_for(WeaponFamily weapon) -> Engine::Core::CombatAttackFamily {
  using Family = Engine::Core::CombatAttackFamily;
  switch (weapon) {
  case WeaponFamily::Sword:
    return Family::Sword;
  case WeaponFamily::Spear:
    return Family::Spear;
  case WeaponFamily::Bow:
    return Family::Bow;
  default:
    return Family::None;
  }
}

constexpr auto strike(WeaponFamily weapon,
                      CombatActionDefinition action) -> CombatActionDefinition {
  action.weapon_family = weapon;
  action.attack_family = family_for(weapon);
  for (const auto& event : action.events) {
    if (event.type == EventType::ProjectileRelease) {
      action.requires_projectile_release = true;
    }
  }
  return action;
}

constexpr auto
commander(WeaponFamily weapon,
          CombatActionDefinition action,
          float heavy_cost =
              Engine::Core::CombatStateComponent::k_stamina_cost_commander_heavy_attack)
    -> CombatActionDefinition {
  action.commander_only = true;
  action.light_stamina_cost =
      Engine::Core::CombatStateComponent::k_stamina_cost_commander_light_attack;
  action.heavy_stamina_cost = heavy_cost;
  return strike(weapon, action);
}

// Keep the authored order, which differs from the serialized action ids.
inline constexpr std::array k_definitions{
    commander(WeaponFamily::Sword,
              {
                  .id = Action::RpgSwordSlashLeft,
                  .sword_clip = Clip::RpgSlashLeft,
                  .attack_direction = Direction::LeftSlash,
                  .damage = {.base_multiplier = 1.0F,
                             .posture_damage = 8.0F,
                             .guard_pressure = 12.0F},
                  .hit_shape = {.reach = 1.8F, .radius = 0.42F},
                  .duration_seconds = 0.72F,
                  .events = k_rpg_slash,
                  .max_targets = 2,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .next_light = Action::RpgSwordSlashRight,
                  .next_heavy = Action::CommanderSwordLauncher,
                  .next_jump = Action::CommanderSwordAirLight,
                  .step = 0.90F,
                  .target_assist = {.acquisition_range = 2.6F,
                                    .cone_degrees = 55.0F,
                                    .maximum_turn_degrees = 30.0F,
                                    .magnetism_distance = 0.45F},
                  .reaction = {.stagger_seconds = 0.12F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::RpgSwordSlashRight,
                  .sword_clip = Clip::RpgSlashRight,
                  .attack_direction = Direction::RightSlash,
                  .damage = {.base_multiplier = 1.0F,
                             .posture_damage = 8.0F,
                             .guard_pressure = 12.0F},
                  .hit_shape = {.reach = 1.8F, .radius = 0.42F},
                  .duration_seconds = 0.72F,
                  .events = k_rpg_slash,
                  .max_targets = 2,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .next_light = Action::CommanderSwordSpin,
                  .next_heavy = Action::RpgSwordFinisher,
                  .next_jump = Action::CommanderSwordAirLight,
                  .step = 1.05F,
                  .target_assist = {.acquisition_range = 2.8F,
                                    .cone_degrees = 60.0F,
                                    .maximum_turn_degrees = 32.0F,
                                    .magnetism_distance = 0.5F},
                  .reaction = {.stagger_seconds = 0.14F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::RpgSwordOverhead,
                  .sword_clip = Clip::RpgOverhead,
                  .attack_direction = Direction::Overhead,
                  .damage = {.base_multiplier = 1.4F,
                             .posture_damage = 12.0F,
                             .guard_pressure = 16.0F},
                  .hit_shape = {.reach = 1.9F, .radius = 0.36F},
                  .duration_seconds = 0.88F,
                  .events = k_rpg_overhead,
                  .max_targets = 3,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .role = CommanderActionRole::Finisher,
                  .step = 1.30F,
                  .target_assist = {.acquisition_range = 3.2F,
                                    .cone_degrees = 42.0F,
                                    .maximum_turn_degrees = 22.0F,
                                    .magnetism_distance = 0.75F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.42F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::RpgSwordThrust,
                  .sword_clip = Clip::RpgThrust,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.0F,
                             .posture_damage = 10.0F,
                             .guard_pressure = 14.0F},
                  .hit_shape = {.reach = 2.05F, .radius = 0.28F},
                  .duration_seconds = 0.60F,
                  .events = k_rpg_thrust,
                  .max_targets = 2,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .next_light = Action::RpgSwordSlashLeft,
                  .next_heavy = Action::CommanderSwordLauncher,
                  .step = 1.25F,
                  .target_assist = {.acquisition_range = 3.1F,
                                    .cone_degrees = 36.0F,
                                    .maximum_turn_degrees = 34.0F,
                                    .magnetism_distance = 0.8F},
                  .reaction = {.stagger_seconds = 0.16F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::RpgSwordFinisher,
                  .sword_clip = Clip::RpgFinisher,
                  .attack_direction = Direction::HeavyOverhead,
                  .damage = {.base_multiplier = 1.5F,
                             .posture_damage = 18.0F,
                             .guard_pressure = 30.0F},
                  .hit_shape = {.reach = 2.0F, .radius = 0.48F},
                  .duration_seconds = 1.15F,
                  .events = k_rpg_finisher,
                  .max_targets = 5,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .role = CommanderActionRole::Finisher,
                  .step = 1.60F,
                  .target_assist = {.acquisition_range = 3.4F,
                                    .cone_degrees = 65.0F,
                                    .maximum_turn_degrees = 28.0F,
                                    .magnetism_distance = 0.9F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::Knockback,
                               .stagger_seconds = 0.75F,
                               .radial_radius = 2.4F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::CommanderSwordSpin,
                  .sword_clip = Clip::RpgSlashRight,
                  .attack_direction = Direction::RightSlash,
                  .damage = {.base_multiplier = 1.25F,
                             .posture_damage = 16.0F,
                             .guard_pressure = 22.0F},
                  .hit_shape = {.reach = 2.35F, .radius = 0.72F},
                  .duration_seconds = 0.92F,
                  .authored_clip_id = Animation::k_humanoid_rpg_sword_spin_clip,
                  .events = k_rpg_spear_sweep,
                  .max_targets = 6,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .role = CommanderActionRole::Finisher,
                  .next_light = Action::RpgSwordFinisher,
                  .next_heavy = Action::RpgSwordFinisher,
                  .next_jump = Action::CommanderSwordAirLight,
                  .step = 0.70F,
                  .target_assist = {.acquisition_range = 3.0F,
                                    .cone_degrees = 120.0F,
                                    .maximum_turn_degrees = 18.0F,
                                    .magnetism_distance = 0.35F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.38F,
                               .radial_radius = 2.6F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::CommanderSwordLauncher,
                  .sword_clip = Clip::RpgOverhead,
                  .attack_direction = Direction::Overhead,
                  .damage = {.base_multiplier = 1.2F,
                             .posture_damage = 24.0F,
                             .guard_pressure = 28.0F},
                  .hit_shape = {.reach = 2.1F, .radius = 0.46F},
                  .duration_seconds = 0.86F,
                  .events = k_rpg_overhead,
                  .max_targets = 3,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .role = CommanderActionRole::Launcher,
                  .next_jump = Action::CommanderSwordAirLight,
                  .step = 0.75F,
                  .target_assist = {.acquisition_range = 2.8F,
                                    .cone_degrees = 48.0F,
                                    .maximum_turn_degrees = 32.0F,
                                    .magnetism_distance = 0.6F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::Knockback,
                               .stagger_seconds = 0.65F,
                               .launch_impulse = 6.5F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::CommanderSwordGapCloser,
                  .sword_clip = Clip::RpgThrust,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.35F,
                             .posture_damage = 18.0F,
                             .guard_pressure = 24.0F},
                  .hit_shape = {.reach = 2.4F, .radius = 0.34F},
                  .duration_seconds = 0.78F,
                  .events = k_rpg_thrust,
                  .max_targets = 3,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .role = CommanderActionRole::GapCloser,
                  .next_light = Action::RpgSwordSlashLeft,
                  .next_heavy = Action::RpgSwordFinisher,
                  .step = 3.10F,
                  .target_assist = {.acquisition_range = 5.0F,
                                    .cone_degrees = 42.0F,
                                    .maximum_turn_degrees = 40.0F,
                                    .magnetism_distance = 1.2F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.4F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::CommanderSwordAirLight,
                  .sword_clip = Clip::RpgSlashLeft,
                  .attack_direction = Direction::LeftSlash,
                  .damage = {.base_multiplier = 1.15F,
                             .posture_damage = 14.0F,
                             .guard_pressure = 16.0F},
                  .hit_shape = {.reach = 2.1F, .radius = 0.55F},
                  .duration_seconds = 0.62F,
                  .events = k_rpg_slash,
                  .max_targets = 4,
                  .locomotion = ActionLocomotionRequirement::Airborne,
                  .role = CommanderActionRole::Aerial,
                  .next_light = Action::CommanderSwordAirReverse,
                  .next_heavy = Action::CommanderSwordDive,
                  .step = 0.80F,
                  .target_assist = {.acquisition_range = 3.0F,
                                    .cone_degrees = 70.0F,
                                    .maximum_turn_degrees = 35.0F,
                                    .magnetism_distance = 0.7F},
                  .reaction = {.stagger_seconds = 0.2F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::CommanderSwordAirReverse,
                  .sword_clip = Clip::RpgSlashRight,
                  .attack_direction = Direction::RightSlash,
                  .damage = {.base_multiplier = 1.2F,
                             .posture_damage = 16.0F,
                             .guard_pressure = 18.0F},
                  .hit_shape = {.reach = 2.2F, .radius = 0.58F},
                  .duration_seconds = 0.68F,
                  .events = k_rpg_slash,
                  .max_targets = 4,
                  .locomotion = ActionLocomotionRequirement::Airborne,
                  .role = CommanderActionRole::Aerial,
                  .next_heavy = Action::CommanderSwordDive,
                  .step = 0.90F,
                  .target_assist = {.acquisition_range = 3.0F,
                                    .cone_degrees = 80.0F,
                                    .maximum_turn_degrees = 32.0F,
                                    .magnetism_distance = 0.65F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.3F},
              }),
    commander(WeaponFamily::Sword,
              {
                  .id = Action::CommanderSwordDive,
                  .sword_clip = Clip::RpgFinisher,
                  .attack_direction = Direction::HeavyOverhead,
                  .damage = {.base_multiplier = 2.0F,
                             .posture_damage = 42.0F,
                             .guard_pressure = 52.0F,
                             .unblockable = true},
                  .hit_shape = {.reach = 2.4F, .radius = 1.0F},
                  .duration_seconds = 0.95F,
                  .events = k_rpg_finisher,
                  .max_targets = 8,
                  .locomotion = ActionLocomotionRequirement::Airborne,
                  .role = CommanderActionRole::Dive,
                  .step = 2.20F,
                  .target_assist = {.acquisition_range = 4.4F,
                                    .cone_degrees = 60.0F,
                                    .maximum_turn_degrees = 36.0F,
                                    .magnetism_distance = 1.0F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::Knockdown,
                               .stagger_seconds = 0.9F,
                               .launch_impulse = 4.0F,
                               .radial_radius = 3.1F},
              }),
    commander(WeaponFamily::Spear,
              {
                  .id = Action::RpgSpearThrust,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.05F,
                             .posture_damage = 14.0F,
                             .guard_pressure = 18.0F},
                  .hit_shape = {.reach = 2.75F, .radius = 0.16F},
                  .duration_seconds = 0.64F,
                  .authored_clip_id = Animation::k_humanoid_rpg_spear_thrust_clip,
                  .events = k_rpg_spear_thrust,
                  .max_targets = 2,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .next_light = Action::CommanderSpearStepThrust,
                  .next_heavy = Action::RpgSpearSweep,
                  .next_jump = Action::CommanderSpearAirThrust,
                  .step = 0.85F,
                  .target_assist = {.acquisition_range = 3.5F,
                                    .cone_degrees = 32.0F,
                                    .maximum_turn_degrees = 38.0F,
                                    .magnetism_distance = 0.65F},
                  .reaction = {.stagger_seconds = 0.14F},
              }),
    commander(WeaponFamily::Spear,
              {
                  .id = Action::CommanderSpearStepThrust,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.15F,
                             .posture_damage = 16.0F,
                             .guard_pressure = 20.0F},
                  .hit_shape = {.reach = 3.0F, .radius = 0.18F},
                  .duration_seconds = 0.7F,
                  .authored_clip_id = Animation::k_humanoid_rpg_spear_step_clip,
                  .events = k_rpg_spear_thrust,
                  .max_targets = 2,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .next_light = Action::RpgSpearSweep,
                  .next_heavy = Action::CommanderSpearLauncher,
                  .next_jump = Action::CommanderSpearAirThrust,
                  .step = 1.30F,
                  .target_assist = {.acquisition_range = 3.8F,
                                    .cone_degrees = 30.0F,
                                    .maximum_turn_degrees = 40.0F,
                                    .magnetism_distance = 0.8F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.25F},
              }),
    commander(WeaponFamily::Spear,
              {
                  .id = Action::RpgSpearSweep,
                  .attack_direction = Direction::LeftSlash,
                  .damage = {.base_multiplier = 0.95F,
                             .posture_damage = 10.0F,
                             .guard_pressure = 14.0F},
                  .hit_shape = {.reach = 2.35F, .radius = 0.34F},
                  .duration_seconds = 0.82F,
                  .authored_clip_id = Animation::k_humanoid_rpg_spear_sweep_clip,
                  .events = k_rpg_spear_sweep,
                  .max_targets = 6,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .next_light = Action::RpgSpearFinisher,
                  .next_heavy = Action::RpgSpearFinisher,
                  .next_jump = Action::CommanderSpearAirThrust,
                  .step = 0.70F,
                  .target_assist = {.acquisition_range = 3.5F,
                                    .cone_degrees = 100.0F,
                                    .maximum_turn_degrees = 24.0F,
                                    .magnetism_distance = 0.4F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.38F,
                               .radial_radius = 2.9F},
              }),
    commander(WeaponFamily::Spear,
              {
                  .id = Action::RpgSpearFinisher,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.5F,
                             .posture_damage = 18.0F,
                             .guard_pressure = 28.0F},
                  .hit_shape = {.reach = 3.05F, .radius = 0.22F},
                  .duration_seconds = 1.05F,
                  .authored_clip_id = Animation::k_humanoid_rpg_spear_finisher_clip,
                  .events = k_rpg_spear_finisher,
                  .max_targets = 4,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .role = CommanderActionRole::Finisher,
                  .step = 1.75F,
                  .target_assist = {.acquisition_range = 4.4F,
                                    .cone_degrees = 28.0F,
                                    .maximum_turn_degrees = 36.0F,
                                    .magnetism_distance = 1.0F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::Knockback,
                               .stagger_seconds = 0.72F,
                               .launch_impulse = 2.4F},
              }),
    commander(WeaponFamily::Spear,
              {
                  .id = Action::CommanderSpearLauncher,
                  .attack_direction = Direction::Overhead,
                  .damage = {.base_multiplier = 1.3F,
                             .posture_damage = 28.0F,
                             .guard_pressure = 30.0F},
                  .hit_shape = {.reach = 2.8F, .radius = 0.32F},
                  .duration_seconds = 0.88F,
                  .authored_clip_id = Animation::k_humanoid_rpg_spear_launcher_clip,
                  .events = k_rpg_spear_sweep,
                  .max_targets = 3,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .role = CommanderActionRole::Launcher,
                  .next_jump = Action::CommanderSpearAirThrust,
                  .step = 0.70F,
                  .target_assist = {.acquisition_range = 3.6F,
                                    .cone_degrees = 38.0F,
                                    .maximum_turn_degrees = 38.0F,
                                    .magnetism_distance = 0.75F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::Knockback,
                               .stagger_seconds = 0.7F,
                               .launch_impulse = 7.0F},
              }),
    commander(WeaponFamily::Spear,
              {
                  .id = Action::CommanderSpearGapCloser,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.45F,
                             .posture_damage = 24.0F,
                             .guard_pressure = 32.0F},
                  .hit_shape = {.reach = 3.35F, .radius = 0.2F},
                  .duration_seconds = 0.82F,
                  .authored_clip_id = Animation::k_humanoid_rpg_spear_thrust_clip,
                  .events = k_rpg_spear_thrust,
                  .max_targets = 3,
                  .locomotion = ActionLocomotionRequirement::Grounded,
                  .role = CommanderActionRole::GapCloser,
                  .next_light = Action::RpgSpearThrust,
                  .next_heavy = Action::RpgSpearFinisher,
                  .step = 3.40F,
                  .target_assist = {.acquisition_range = 6.0F,
                                    .cone_degrees = 30.0F,
                                    .maximum_turn_degrees = 44.0F,
                                    .magnetism_distance = 1.35F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.5F},
              }),
    commander(WeaponFamily::Spear,
              {
                  .id = Action::CommanderSpearAirThrust,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.25F,
                             .posture_damage = 18.0F,
                             .guard_pressure = 22.0F},
                  .hit_shape = {.reach = 3.0F, .radius = 0.24F},
                  .duration_seconds = 0.68F,
                  .authored_clip_id = Animation::k_humanoid_rpg_spear_thrust_clip,
                  .events = k_rpg_spear_thrust,
                  .max_targets = 3,
                  .locomotion = ActionLocomotionRequirement::Airborne,
                  .role = CommanderActionRole::Aerial,
                  .next_heavy = Action::CommanderSpearDive,
                  .step = 1.00F,
                  .target_assist = {.acquisition_range = 4.0F,
                                    .cone_degrees = 36.0F,
                                    .maximum_turn_degrees = 42.0F,
                                    .magnetism_distance = 0.9F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.32F},
              }),
    commander(WeaponFamily::Spear,
              {
                  .id = Action::CommanderSpearDive,
                  .attack_direction = Direction::HeavyOverhead,
                  .damage = {.base_multiplier = 2.15F,
                             .posture_damage = 48.0F,
                             .guard_pressure = 58.0F,
                             .unblockable = true},
                  .hit_shape = {.reach = 3.2F, .radius = 0.7F},
                  .duration_seconds = 0.92F,
                  .authored_clip_id = Animation::k_humanoid_rpg_spear_finisher_clip,
                  .events = k_rpg_spear_finisher,
                  .max_targets = 8,
                  .locomotion = ActionLocomotionRequirement::Airborne,
                  .role = CommanderActionRole::Dive,
                  .step = 2.40F,
                  .target_assist = {.acquisition_range = 4.8F,
                                    .cone_degrees = 52.0F,
                                    .maximum_turn_degrees = 34.0F,
                                    .magnetism_distance = 1.1F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::Knockdown,
                               .stagger_seconds = 1.0F,
                               .launch_impulse = 4.5F,
                               .radial_radius = 3.3F},
              }),
    commander(WeaponFamily::Bow,
              {
                  .id = Action::RpgBowShot,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.0F,
                             .posture_damage = 4.0F,
                             .guard_pressure = 6.0F},
                  .hit_shape = {.reach = 12.0F, .radius = 0.10F},
                  .duration_seconds = 1.05F,
                  .events = k_bow,
                  .role = CommanderActionRole::Routine,
                  .next_heavy = Action::CommanderBowPowerShot,
                  .target_assist = {.acquisition_range = 16.0F,
                                    .cone_degrees = 24.0F,
                                    .maximum_turn_degrees = 16.0F},
              }),
    commander(WeaponFamily::Bow,
              {
                  .id = Action::CommanderBowPowerShot,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 2.0F,
                             .posture_damage = 26.0F,
                             .guard_pressure = 38.0F},
                  .hit_shape = {.reach = 18.0F, .radius = 0.12F},
                  .duration_seconds = 1.3F,
                  .authored_clip_id = Animation::k_humanoid_rpg_bow_power_clip,
                  .events = k_bow,
                  .max_targets = 2,
                  .role = CommanderActionRole::Finisher,
                  .target_assist = {.acquisition_range = 20.0F,
                                    .cone_degrees = 18.0F,
                                    .maximum_turn_degrees = 12.0F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::Knockback,
                               .stagger_seconds = 0.6F},
              },
              22.0F),
    commander(WeaponFamily::Bow,
              {
                  .id = Action::CommanderBowEvasiveShot,
                  .attack_direction = Direction::Thrust,
                  .damage = {.base_multiplier = 1.35F,
                             .posture_damage = 14.0F,
                             .guard_pressure = 18.0F},
                  .hit_shape = {.reach = 14.0F, .radius = 0.1F},
                  .duration_seconds = 0.78F,
                  .events = k_bow,
                  .max_targets = 2,
                  .role = CommanderActionRole::Special,
                  .step = -1.8F,
                  .target_assist = {.acquisition_range = 16.0F,
                                    .cone_degrees = 35.0F,
                                    .maximum_turn_degrees = 22.0F},
                  .reaction = {.stagger_tier = Engine::Core::StaggerTier::HeavyStagger,
                               .stagger_seconds = 0.3F},
              }),
    strike(WeaponFamily::Sword,
           {
               .id = Action::MountedSwordSlash,
               .sword_clip = Clip::RpgSlashRight,
               .attack_direction = Direction::RightSlash,
               .damage = {.base_multiplier = 1.15F,
                          .posture_damage = 14.0F,
                          .guard_pressure = 20.0F},
               .hit_shape = {.reach = 2.25F, .radius = 0.50F},
               .duration_seconds = 0.95F,
               .authored_clip_id = Animation::k_humanoid_riding_sword_strike_clip,
               .events = k_mounted_sword_slash,
               .max_targets = 2,
           }),
    strike(WeaponFamily::Spear,
           {
               .id = Action::MountedSpearThrust,
               .attack_direction = Direction::Thrust,
               .damage = {.base_multiplier = 1.10F,
                          .posture_damage = 18.0F,
                          .guard_pressure = 24.0F},
               .hit_shape = {.reach = 3.15F, .radius = 0.20F},
               .duration_seconds = 0.90F,
               .authored_clip_id = Animation::k_humanoid_riding_spear_thrust_clip,
               .events = k_mounted_spear_thrust,
               .max_targets = 2,
           }),
    strike(WeaponFamily::Mount,
           {
               .id = Action::MountedChargeImpact,
               .attack_direction = Direction::Thrust,
               .damage = {.base_multiplier = 1.25F,
                          .posture_damage = 22.0F,
                          .guard_pressure = 30.0F},
               .hit_shape = {.reach = 1.35F, .radius = 0.75F},
               .duration_seconds = 1.40F,
               .authored_clip_id = Animation::k_humanoid_riding_charge_clip,
               .events = k_mounted_charge_impact,
               .max_targets = 3,
           }),
    strike(WeaponFamily::Sword,
           {
               .id = Action::RtsSwordStrike,
               .sword_clip = Clip::InfantrySlashA,
               .attack_direction = Direction::LeftSlash,
               .damage = {},
               .hit_shape = {.reach = 1.8F, .radius = 0.35F},
               .duration_seconds = 1.0F,
               .events = k_rts_melee,
           }),
    strike(WeaponFamily::Sword,
           {
               .id = Action::RtsHeavyOverhead,
               .sword_clip = Clip::RpgOverhead,
               .attack_direction = Direction::HeavyOverhead,
               .damage = {.base_multiplier = 1.6F,
                          .posture_damage = 26.0F,
                          .guard_pressure = 34.0F,
                          .unblockable = true},
               .hit_shape = {.reach = 2.0F, .radius = 0.44F},
               .duration_seconds = 1.55F,
               .events = k_rts_heavy_overhead,
           }),
    strike(WeaponFamily::Spear,
           {
               .id = Action::RtsSpearThrust,
               .attack_direction = Direction::Thrust,
               .damage = {},
               .hit_shape = {.reach = 2.6F, .radius = 0.18F},
               .duration_seconds = 1.0F,
               .events = k_rts_melee,
           }),
    strike(WeaponFamily::Bow,
           {
               .id = Action::RtsBowShot,
               .attack_direction = Direction::Thrust,
               .damage = {},
               .hit_shape = {.reach = 12.0F, .radius = 0.10F},
               .duration_seconds = 1.0F,
               .events = k_bow,
           }),
    strike(WeaponFamily::Spear,
           {
               .id = Action::RtsCommanderThrust,
               .attack_direction = Direction::Thrust,
               .damage = {},
               .hit_shape = {.reach = 3.1F, .radius = 0.9F},
               .duration_seconds = 1.25F,
               .events = k_rts_melee,
               .max_targets = 4,
               .role = CommanderActionRole::Special,
           }),
    strike(WeaponFamily::Sword,
           {
               .id = Action::RtsCommanderCut,
               .sword_clip = Clip::RpgOverhead,
               .attack_direction = Direction::HeavyOverhead,
               .damage = {},
               .hit_shape = {.reach = 2.1F, .radius = 0.55F},
               .duration_seconds = 1.15F,
               .events = k_rts_melee,
               .max_targets = 2,
               .role = CommanderActionRole::Special,
           }),
    strike(WeaponFamily::Bow,
           {
               .id = Action::RtsCommanderShot,
               .attack_direction = Direction::Thrust,
               .damage = {},
               .hit_shape = {.reach = 6.0F, .radius = 0.10F},
               .duration_seconds = 0.85F,
               .events = k_bow,
           }),
    strike(WeaponFamily::Body,
           {
               .id = Action::RtsElephantStomp,
               .attack_direction = Direction::HeavyOverhead,
               .damage = {},
               .hit_shape = {.reach = 3.0F, .radius = 2.5F},
               .duration_seconds = 1.15F,
               .events = k_rts_elephant_stomp,
               .max_targets = 8,
           }),
};

// Keep a one-based slot per serialized byte. Zero means unmapped, so even
// unknown replay ids are safe to look up. Using offsets avoids a relocating
// table of pointers and keeps the checks constant under sanitizer builds.
constexpr auto build_index() {
  constexpr std::size_t count = std::numeric_limits<std::uint8_t>::max() + 1;
  static_assert(k_definitions.size() < count);
  std::array<std::uint8_t, count> index{};
  for (std::size_t i = 0; i < k_definitions.size(); ++i) {
    const auto id = static_cast<std::uint8_t>(k_definitions[i].id);
    index[id] = static_cast<std::uint8_t>(i + 1);
  }
  return index;
}

inline constexpr auto k_index = build_index();

constexpr auto slot(Action id) -> std::uint8_t {
  return k_index[static_cast<std::uint8_t>(id)];
}

constexpr auto find(Action id) -> const CombatActionDefinition* {
  const auto pos = slot(id);
  return pos == 0 ? nullptr : &k_definitions[pos - 1];
}

constexpr auto valid_catalog() -> bool {
  for (std::size_t i = 0; i < k_definitions.size(); ++i) {
    const auto& action = k_definitions[i];
    if (action.id == Action::None || slot(action.id) != i + 1 ||
        action.events.empty()) {
      return false;
    }
    for (const auto next : {action.next_light, action.next_heavy, action.next_jump}) {
      if (next != Action::None && slot(next) == 0) {
        return false;
      }
    }
    float previous = 0.0F;
    for (const auto& event : action.events) {
      if (event.normalized_time < previous || event.normalized_time > 1.0F) {
        return false;
      }
      previous = event.normalized_time;
    }
  }
  return true;
}

static_assert(valid_catalog());

} // namespace Game::Systems::CombatActions::Catalog
