#pragma once

#include <cstdint>
#include <span>

#include "../../../animation/clip_manifest.h"
#include "../../core/component_combat.h"
#include "combat_action_id.h"

namespace Game::Systems::CombatActions {

enum class WeaponFamily : std::uint8_t {
  None = 0,
  Sword,
  Spear,
  Bow,
  Shield,
  Mount,
  Body,
};

enum class CombatActionEventType : std::uint8_t {
  WindupStart,
  ActiveStart,
  WeaponTraceStart,
  WeaponTraceEnd,
  ProjectileRelease,
  RecoveryStart,
  CancelWindowStart,
  CancelWindowEnd,
  ExitSafe,
};

struct DamageProfile {
  float base_multiplier{1.0F};
  float posture_damage{0.0F};
  float guard_pressure{0.0F};

  bool unblockable{false};
};

struct HitShapeProfile {
  float reach{1.5F};
  float radius{0.35F};
};

enum class ActionLocomotionRequirement : std::uint8_t {
  Any = 0,
  Grounded,
  Airborne,
};

enum class CommanderActionRole : std::uint8_t {
  Routine = 0,
  Finisher,
  Launcher,
  GapCloser,
  Aerial,
  Dive,
  Special,
};

struct TargetAssistProfile {
  float acquisition_range{0.0F};
  float cone_degrees{0.0F};
  float maximum_turn_degrees{0.0F};
  float magnetism_distance{0.0F};
};

struct ReactionProfile {
  Engine::Core::StaggerTier stagger_tier{Engine::Core::StaggerTier::LightFlinch};
  float stagger_seconds{0.0F};
  float launch_impulse{0.0F};
  float radial_radius{0.0F};
};

struct CombatActionEvent {
  CombatActionEventType type{CombatActionEventType::WindupStart};
  float normalized_time{0.0F};
};

struct CombatActionDefinition {
  CombatActionId id{CombatActionId::None};
  WeaponFamily weapon_family{WeaponFamily::None};
  Animation::SwordAttackAnimation sword_clip{
      Animation::SwordAttackAnimation::InfantrySlashA};
  Engine::Core::CombatAttackFamily attack_family{
      Engine::Core::CombatAttackFamily::None};
  Engine::Core::AttackDirection attack_direction{
      Engine::Core::AttackDirection::LeftSlash};
  DamageProfile damage;
  HitShapeProfile hit_shape;
  float duration_seconds{1.8F};

  std::uint16_t authored_clip_id{Animation::k_unmapped_clip};
  std::span<const CombatActionEvent> events{};
  float light_stamina_cost{
      Engine::Core::CombatStateComponent::k_stamina_cost_light_attack};
  float heavy_stamina_cost{
      Engine::Core::CombatStateComponent::k_stamina_cost_heavy_attack};
  int max_targets{1};
  bool can_hit_same_target_once{true};
  bool requires_projectile_release{false};
  bool commander_only{false};
  ActionLocomotionRequirement locomotion{ActionLocomotionRequirement::Any};
  CommanderActionRole role{CommanderActionRole::Routine};
  CombatActionId next_light{CombatActionId::None};
  CombatActionId next_heavy{CombatActionId::None};
  CombatActionId next_jump{CombatActionId::None};
  // How far it carries its striker, forwards or, let go in a leap, backwards.
  float step{0.0F};
  TargetAssistProfile target_assist{};
  ReactionProfile reaction{};

  [[nodiscard]] constexpr auto melee_weapon() const noexcept -> bool {
    return weapon_family == WeaponFamily::Sword || weapon_family == WeaponFamily::Spear;
  }
  // Struck by nobody but a commander, and drawn with the clip it is traced along.
  [[nodiscard]] constexpr auto is_commander_blow() const noexcept -> bool {
    return melee_weapon() && (commander_only || is_commander_signature(id));
  }
  [[nodiscard]] constexpr auto sweeps_around_wielder() const noexcept -> bool {
    return id == CombatActionId::CommanderSwordSpin ||
           id == CombatActionId::RpgSpearSweep;
  }
  [[nodiscard]] constexpr auto has_followup() const noexcept -> bool {
    return next_light != CombatActionId::None || next_heavy != CombatActionId::None ||
           next_jump != CombatActionId::None;
  }
};

[[nodiscard]] auto
resolve_commander_action(CombatActionId current_action,
                         Engine::Core::CommanderCombatIntentType intent,
                         WeaponFamily weapon,
                         bool airborne,
                         bool target_outside_normal_reach) noexcept -> CombatActionId;

// The blow a fighter opens with: a commander's light attack, a soldier's
// routine strike.
[[nodiscard]] auto opening_blow(WeaponFamily weapon,
                                bool commander) noexcept -> CombatActionId;

[[nodiscard]] auto
all_combat_action_definitions() -> std::span<const CombatActionDefinition>;

[[nodiscard]] auto
find_combat_action_definition(CombatActionId id) -> const CombatActionDefinition*;

// The blow a fighter threw last, over or not. None if he has thrown none.
[[nodiscard]] auto blow_of(const Engine::Core::RpgCommanderActionComponent* action)
    -> const CombatActionDefinition*;

// The blow he is throwing now.
[[nodiscard]] auto running_blow(const Engine::Core::RpgCommanderActionComponent* action)
    -> const CombatActionDefinition*;
[[nodiscard]] auto
running_signature(const Engine::Core::RpgCommanderActionComponent* action) -> bool;

// The clip a body is drawn with while it throws this action, when the blow is
// seen from the ground. The picture plays it and the blow is traced from it:
// there is no second table of which clip goes with which action.
[[nodiscard]] auto
drawn_clip(const CombatActionDefinition& definition) -> std::uint16_t;

[[nodiscard]] auto
action_event_normalized_time(const CombatActionDefinition& definition,
                             CombatActionEventType type,
                             float fallback) -> float;

struct ActionPhaseWindow {
  Engine::Core::CombatAnimationState state;
  float start;
  float end;

  [[nodiscard]] auto progress(float normalized_time) const noexcept -> float;
};

// Derived from the authored events. Combat, interruption rules and pose
// sampling must agree on which side of a contact boundary a frame lies.
struct CombatActionTiming {
  float windup;
  float active;
  float strike;
  float strike_end;
  float recovery;
  float exit_safe;

  [[nodiscard]] auto has_trace() const noexcept -> bool { return strike_end > strike; }
  [[nodiscard]] auto
  phase_at(float normalized_time) const noexcept -> ActionPhaseWindow;
  [[nodiscard]] auto
  window(Engine::Core::CombatAnimationState state) const noexcept -> ActionPhaseWindow;
};

[[nodiscard]] auto
action_timing(const CombatActionDefinition& definition) noexcept -> CombatActionTiming;

[[nodiscard]] auto
authored_phase_duration(const CombatActionDefinition& definition,
                        Engine::Core::CombatAnimationState state) -> float;

// How heavy a blow is, 1 for an ordinary one. How long it is held at the
// contact, how far it nudges the camera, how bright its trail is and whether
// it is heard as a heavy one all follow from this.
[[nodiscard]] auto
blow_weight(const CombatActionDefinition& definition) noexcept -> float;
[[nodiscard]] auto
is_heavy_blow(const CombatActionDefinition& definition) noexcept -> bool;

// How long the weapon and the body it meets are held at the contact.
[[nodiscard]] auto
hit_stop_seconds(const CombatActionDefinition& definition) noexcept -> float;

enum class MeleePhase : std::uint8_t {
  Ready = 0,
  Windup,
  EarlyStrike,
  CommittedStrike,
  FollowThrough
};

struct MeleeInterruption {
  MeleePhase phase{MeleePhase::Ready};

  bool accepts_attack{true};

  bool accepts_guard{true};
  bool accepts_dodge{true};
  float dodge_wait_fraction{0.0F};

  float redirect_authority{1.0F};
};

inline constexpr float k_melee_recall_share = 0.35F;

[[nodiscard]] auto
melee_interruption_at(const CombatActionDefinition& definition,
                      float normalized_time) noexcept -> MeleeInterruption;

// His weapon is on its way: he has committed to where it goes.
[[nodiscard]] auto
weapon_on_its_way(const Engine::Core::RpgCommanderActionComponent* action) -> bool;

// His stroke has gone where it went, and he has not got the weapon in hand again.
[[nodiscard]] auto
is_blow_spent(const Engine::Core::RpgCommanderActionComponent* action) -> bool;

// What the blow he is throwing leaves him free to do. Everything, without one.
[[nodiscard]] auto interruption_now(
    const Engine::Core::RpgCommanderActionComponent* action) -> MeleeInterruption;

} // namespace Game::Systems::CombatActions
