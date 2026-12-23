#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../animation/combat_manifest.h"
#include "../systems/nation_id.h"
#include "../systems/projectile_kind.h"
#include "../systems/resource_types.h"
#include "../systems/unit_activity.h"
#include "../units/spawn_type.h"
#include "../units/troop_type.h"
#include "../wildlife/wildlife_species.h"
#include "entity.h"
#include "melee_intent.h"
#include "movement_facts.h"

namespace Game::Systems {
class MovementSystem;
class RouteFollowSystem;
} // namespace Game::Systems
#include "commander_progression.h"
#include "component_structures.h"

namespace Engine::Core {

// What he last called to the wagon drivers of his convoy.
enum class WagonPace : std::uint8_t {
  Walk,
  Halt,
  Hurry,
};

class CommanderComponent {
public:
  CommanderComponent() = default;

  void
  begin_flag_rally(float target_x, float target_z, bool already_at_position) noexcept {
    flag_rally_pending_x = target_x;
    flag_rally_pending_z = target_z;
    flag_rally_animation_timer = already_at_position ? flag_rally_cost : 0.0F;
    flag_rally_in_progress = true;
    flag_rally_at_position = already_at_position;
    flag_rally_flag_active = false;
    flag_rally_issue_commands = false;
  }

  void cancel_flag_rally() noexcept {
    flag_rally_animation_timer = 0.0F;
    flag_rally_in_progress = false;
    flag_rally_at_position = false;
    flag_rally_flag_active = false;
    flag_rally_issue_commands = false;
  }

  void complete_flag_rally() noexcept {
    flag_rally_flag_x = flag_rally_pending_x;
    flag_rally_flag_z = flag_rally_pending_z;
    flag_rally_flag_active = true;
    flag_rally_issue_commands = true;
    flag_rally_animation_timer = 0.0F;
    flag_rally_in_progress = false;
    flag_rally_at_position = false;
    rally_requested = true;
  }

  [[nodiscard]] auto is_flag_rally_planting() const noexcept -> bool {
    return flag_rally_in_progress && flag_rally_at_position;
  }

  [[nodiscard]] auto can_activate_aura_ability() const noexcept -> bool {
    return aura_active && !wounded && !aura_ability_active &&
           aura_ability_cooldown_remaining <= 0.0F;
  }

  auto request_aura_ability() noexcept -> bool {
    if (!can_activate_aura_ability()) {
      return false;
    }
    aura_ability_requested = true;
    return true;
  }

  Game::Commander::Progression progression;
  std::string commander_id;
  std::string display_name;
  std::string strategic_identity;
  std::string passive_aura;
  std::string bonus_type;
  std::string bonus_summary;
  std::string rally_ability;
  std::string death_consequence;
  int bodyguard_count{0};
  float aura_radius{12.0F};
  float aura_morale_bonus{5.0F};
  float aura_bonus_value{0.0F};
  float rally_range{10.0F};
  float rally_cooldown{45.0F};
  float rally_morale_restore{25.0F};
  float rally_cooldown_remaining{0.0F};
  float rally_feedback_time{0.0F};
  bool rally_requested{false};
  bool rally_requires_manual_trigger{true};
  float death_shock_radius{14.0F};
  float death_morale_shock{25.0F};
  bool aura_active{true};

  bool aura_ability_active{false};
  bool aura_ability_requested{false};
  float aura_ability_duration{15.0F};
  float aura_ability_remaining{0.0F};
  float aura_ability_cooldown{60.0F};
  float aura_ability_cooldown_remaining{0.0F};
  Game::Units::SpawnType aura_affinity_spawn_type{Game::Units::SpawnType::Swordsman};

  std::uint8_t signature_move{0U};
  std::string signature_name;
  float signature_cooldown{9.0F};
  float signature_cooldown_remaining{0.0F};
  float signature_damage_multiplier{1.0F};
  float signature_bonus_reach{0.0F};
  float signature_stagger_seconds{0.0F};
  int signature_max_targets{1};

  bool wounded{false};
  bool fpv_controlled{false};
  bool advanced_combat_enabled{true};
  // Links earned before this swing. A clean contact can earn one more,
  // regardless of the number of bodies this swing crosses.
  static constexpr float k_combo_window_seconds = 0.60F;
  static constexpr int k_max_combo_step = 3;
  int combo_step{0};
  // A positive window IS the clean contact. It starts at the hit and only
  // counts down once recovery is over, including on slow weapons.
  float combo_window_remaining{0.0F};

  [[nodiscard]] auto has_combo_contact() const noexcept -> bool {
    return combo_window_remaining > 0.0F;
  }

  void break_combo() noexcept {
    combo_step = 0;
    combo_window_remaining = 0.0F;
    power_strike_active = false;
  }

  bool power_strike_active{false};
  float shield_bash_cooldown_remaining{0.0F};
  float vanguard_rush_cooldown_remaining{0.0F};
  float second_wind_cooldown_remaining{0.0F};
  bool jump_active{false};
  float jump_height_offset{0.0F};
  float airborne_velocity{0.0F};
  // In the air, how far his feet are above whatever will catch them.
  float air_clearance{0.0F};
  // How long he still takes up the weight of his last landing.
  float landing_left{0.0F};
  // Whether there is a wall, an obstacle or a gap before him that a jump takes him
  // up or over, or one at his back to jump to. Worked out each tick.
  bool jump_offered{false};

  WagonPace wagon_pace{WagonPace::Walk};
  bool dodge_active{false};
  // The roll he comes out of a long drop with. It runs on the dodge's phase and
  // direction but saves him from nothing.
  bool tumbling{false};
  float dodge_phase{0.0F};
  float dodge_dir_x{0.0F};
  float dodge_dir_z{1.0F};
  bool dive_attack_active{false};
  float fpv_motion_vx{0.0F};
  float fpv_motion_vz{0.0F};
  bool fpv_motion_requested{false};
  static constexpr float k_direct_control_gait_floor_speed = 0.60F;
  float posture{0.0F};
  float posture_max{100.0F};

  float punish_window_remaining{0.0F};

  float riposte_window_remaining{0.0F};
  EntityID riposte_target_id{0};
  bool close_camera_mode{false};

  float flag_rally_cost{3.0F};
  float flag_rally_pending_x{0.0F};
  float flag_rally_pending_z{0.0F};
  float flag_rally_animation_timer{0.0F};
  bool flag_rally_in_progress{false};
  bool flag_rally_at_position{false};
  float flag_rally_flag_x{0.0F};
  float flag_rally_flag_z{0.0F};
  bool flag_rally_flag_active{false};
  bool flag_rally_issue_commands{false};
};

// Magic laid on a weapon. Fire sets the struck unit alight, ice slows it, and
// poison keeps wounding it after the blow.
enum class WeaponMagic : std::uint8_t {
  None = 0,
  Fire,
  Ice,
  Poison,
};

// What a weapon changes about the commander holding it. Everything is a
// multiplier around 1 except reach and range, which are metres added to the
// body's own. The numbers are copied out of the weapon catalogue whenever the
// loadout changes, so the strike, stamina and bow code read them here without a
// catalogue lookup.
struct EquippedWeaponEffect {
  float damage{1.0F};
  float reach{0.0F};
  float range{0.0F};
  // Swing speed in melee, draw speed for a bow.
  float speed{1.0F};
  float stamina{1.0F};
  // Extra share of damage on finishing and heavy blows.
  float finisher{0.0F};
  // Scales guard pressure and posture damage.
  float posture{1.0F};
  // Scales bow spread; lower groups tighter.
  float steadiness{1.0F};

  // How the weapon is fought with. None on a bare slot, and on the catalogue's
  // own numbers before a weapon is in anybody's hand.
  CombatAttackFamily family{CombatAttackFamily::None};

  WeaponMagic magic{WeaponMagic::None};
  // How long the burn, chill or venom lasts on the struck unit.
  float magic_duration{0.0F};
  // Seconds between ticks of burn or venom damage.
  float magic_tick{0.0F};
  // The share of the blow's damage dealt again on each tick, or for ice the
  // fraction of its speed the struck unit loses.
  float magic_power{0.0F};

  [[nodiscard]] auto operator==(const EquippedWeaponEffect&) const -> bool = default;
};

// The weapons a commander holds. `item` is the catalogue id, which fixes the
// stats and the look; `key` names this particular weapon, so the one a fallen
// commander drops is the one he carried and a campaign never banks it twice.
class CommanderEquipmentComponent {
public:
  struct Slot {
    std::string item;
    std::string key;
    // The render equipment id drawn in the hand.
    std::string visual;
    EquippedWeaponEffect effect{};

    [[nodiscard]] auto filled() const noexcept -> bool { return !item.empty(); }
  };

  Slot melee;
  Slot ranged;

  // Set once his weapons have been left on the field, so a second look at the
  // same body cannot drop them again.
  bool dropped{false};
};

// A commander fights as the weapon he holds, not as the body he was drawn
// with; everybody else fights as their body.
[[nodiscard]] inline auto equipped_attack_family(
    const CommanderEquipmentComponent* equipment,
    Game::Units::SpawnType spawn_type,
    AttackComponent::CombatMode mode) noexcept -> CombatAttackFamily {
  if (equipment != nullptr) {
    const auto& slot = mode == AttackComponent::CombatMode::Ranged ? equipment->ranged
                                                                   : equipment->melee;
    if (slot.effect.family != CombatAttackFamily::None) {
      return slot.effect.family;
    }
  }
  return resolve_combat_attack_family(spawn_type, mode);
}

[[nodiscard]] inline auto
attack_family_of(const Entity& entity,
                 Game::Units::SpawnType spawn_type,
                 AttackComponent::CombatMode mode) noexcept -> CombatAttackFamily {
  const auto* registry = entity.registry();
  return equipped_attack_family(
      registry != nullptr
          ? registry->try_get<const CommanderEquipmentComponent>(entity.get_id())
          : nullptr,
      spawn_type,
      mode);
}

[[nodiscard]] inline auto
melee_weapon_effect(const Entity* entity) noexcept -> const EquippedWeaponEffect* {
  const auto* equipment = entity != nullptr
                              ? entity->get_component<CommanderEquipmentComponent>()
                              : nullptr;
  return equipment != nullptr && equipment->melee.filled() ? &equipment->melee.effect
                                                           : nullptr;
}

[[nodiscard]] inline auto
ranged_weapon_effect(const Entity* entity) noexcept -> const EquippedWeaponEffect* {
  const auto* equipment = entity != nullptr
                              ? entity->get_component<CommanderEquipmentComponent>()
                              : nullptr;
  return equipment != nullptr && equipment->ranged.filled() ? &equipment->ranged.effect
                                                            : nullptr;
}

class CommanderBodyControlComponent {
public:
  CommanderBodyControlComponent() = default;

  static constexpr float k_max_steer_rate = 7.5F;

  static constexpr float k_sweep_degrees = 45.0F;

  MeleeIntent steered_intent{};

  float steer_x{0.0F};
  float steer_y{0.0F};
  float steer_rate{0.0F};

  bool swing_in_flight{false};

  float rest_dir_x{0.0F};
  float rest_dir_y{0.0F};
  [[nodiscard]] auto has_rest() const noexcept -> bool {
    constexpr float k_settled = 0.05F;
    return rest_dir_x * rest_dir_x + rest_dir_y * rest_dir_y > k_settled * k_settled;
  }
};

class CommanderGuardComponent {
public:
  CommanderGuardComponent() = default;

  float guard_dir_x{0.0F};
  float guard_dir_y{1.0F};

  float guard_turn_rate{0.0F};

  bool active{false};
  float frontal_arc_dot{0.15F};
  float damage_multiplier{0.0F};
  float perfect_guard_remaining{0.0F};
  float guard_break_remaining{0.0F};
  bool rearm_requires_release{false};
};

enum class SpearBraceSource : std::uint8_t {
  Explicit = 0,
  HoldMode = 1,
  GuardMode = 2,
  CommanderGuard = 3
};

class SpearBraceComponent {
public:
  SpearBraceComponent() = default;

  bool requested{false};
  bool active{false};
  float pose_progress{0.0F};
  float enter_duration{0.28F};
  float exit_duration{0.18F};
  float min_interrupt_speed{3.5F};
  SpearBraceSource source{SpearBraceSource::Explicit};
};

enum class MountedChargeState : std::uint8_t {
  Ready = 0,
  Charging = 1,
  ImpactActive = 2,
  Cooldown = 3
};

enum class MountedChargeIntentSource : std::uint8_t {
  None = 0,
  Player = 1,
  AI = 2,
  ContactAuto = 3
};

enum class MountedChargeCancelReason : std::uint8_t {
  None = 0,
  SpeedLost = 1,
  Interrupted = 2,
  InvalidUnit = 3,
  Explicit = 4
};

class MountedChargeComponent {
public:
  MountedChargeComponent() = default;

  MountedChargeState state{MountedChargeState::Ready};
  MountedChargeIntentSource intent_source{MountedChargeIntentSource::None};
  MountedChargeCancelReason last_cancel_reason{MountedChargeCancelReason::None};
  bool intent_requested{false};
  bool auto_contact_enabled{true};
  float min_start_speed{4.0F};
  float cancel_speed{2.2F};
  float speed_loss_grace{0.15F};
  float below_cancel_speed_time{0.0F};
  float last_observed_speed{0.0F};
  float cooldown_duration{0.65F};
  float cooldown_remaining{0.0F};
  float impact_speed{0.0F};
  EntityID active_target_id{0};
  EntityID last_impact_target_id{0};
};

// The last blow that reached a fighter under RPG rules, however it ended.
// Camera, HUD and sound all read this one record; `sequence` counts every
// resolved contact, so a reader that remembers it knows when a new one landed.
struct BlowTaken {
  std::uint32_t sequence{0};
  RpgContactOutcome outcome{RpgContactOutcome::Damage};
  BodyRegion region{BodyRegion::Torso};
  // Where it came from relative to the way the body faced: 0 ahead, +90 from
  // the right hand, 180 behind.
  float bearing_degrees{0.0F};
  // Share of full health it took.
  float severity{0.0F};
};

class RpgHealthComponent {
public:
  RpgHealthComponent() = default;

  float incoming_damage_scale{1.0F};

  float armor{0.0F};
  bool active{false};

  float dodge_grace_remaining{0.0F};
  float dodge_dir_x{0.0F};
  float dodge_dir_z{0.0F};

  std::array<std::uint32_t, k_rpg_contact_outcome_count> contacts{};
  BlowTaken last_blow;

  // Damage each region has soaked up. Only the proportions matter: the wounds
  // a body carries are these shares of whatever health is missing right now,
  // so healing closes them without anything having to be kept in step.
  std::array<float, k_body_region_count> region_damage{};

  [[nodiscard]] auto taken(RpgContactOutcome outcome) const noexcept -> std::uint32_t {
    return contacts[static_cast<std::size_t>(outcome)];
  }

  void record(const BlowTaken& blow) noexcept {
    ++contacts[static_cast<std::size_t>(blow.outcome)];
    std::uint32_t const sequence = last_blow.sequence + 1U;
    last_blow = blow;
    last_blow.sequence = sequence;
  }

  // Share of full health missing through one region, 0..1.
  [[nodiscard]] auto wound(BodyRegion region,
                           float missing_health_share) const noexcept -> float {
    float total = 0.0F;
    for (float const soaked : region_damage) {
      total += soaked;
    }
    return total > 0.0F ? std::clamp(missing_health_share, 0.0F, 1.0F) *
                              region_damage[static_cast<std::size_t>(region)] / total
                        : 0.0F;
  }
};

class StaggerComponent {
public:
  explicit StaggerComponent(float duration = 0.5F)
      : remaining(duration) {}
  float remaining;
  StaggerTier tier{StaggerTier::LightFlinch};

  // Struck out of his stance, not just made to blink.
  [[nodiscard]] auto off_balance() const noexcept -> bool {
    return remaining > 0.0F && tier != StaggerTier::LightFlinch;
  }
};

class PoiseComponent {
public:
  explicit PoiseComponent(float capacity = 100.0F)
      : current(std::max(1.0F, capacity))
      , maximum(std::max(1.0F, capacity)) {}

  float current{100.0F};
  float maximum{100.0F};
  float regeneration_per_second{28.0F};
  float regeneration_delay{0.0F};

  static constexpr float k_regeneration_delay_seconds = 1.25F;
};

class CombatLaunchComponent {
public:
  CombatLaunchComponent() = default;
  CombatLaunchComponent(float vertical_velocity,
                        float horizontal_velocity_x,
                        float horizontal_velocity_z,
                        float landing_height)
      : velocity_y(vertical_velocity)
      , velocity_x(horizontal_velocity_x)
      , velocity_z(horizontal_velocity_z)
      , ground_y(landing_height) {}

  float velocity_y{0.0F};
  float velocity_x{0.0F};
  float velocity_z{0.0F};
  float ground_y{0.0F};

  static constexpr float k_gravity = 18.0F;
  static constexpr float k_horizontal_drag = 5.0F;
};

enum class FightContext : std::uint8_t {
  None,
  Duel,
  Skirmish
};

class RpgEngagementComponent {
public:
  struct Slot {
    EntityID entity_id{0};
    float distance{0.0F};
    float signed_angle_degrees{0.0F};

    bool obstructed{false};

    bool pressing{false};
    // Reading of `pressure_clock` at which he was let through.
    float pressing_since{0.0F};
  };

  std::vector<Slot> engagement_slots;

  float pressure_clock{0.0F};
  FightContext fight_context{FightContext::None};

  // Reading of `pressure_clock` from which the next swing at the commander
  // may begin.
  float swing_ready_at{0.0F};

  [[nodiscard]] auto pressing_count() const noexcept -> int {
    int pressing = 0;
    for (auto const& slot : engagement_slots) {
      pressing += slot.pressing ? 1 : 0;
    }
    return pressing;
  }

  // His place in the ring, if he is in it.
  [[nodiscard]] auto slot_of(EntityID entity_id) const noexcept -> const Slot* {
    for (auto const& slot : engagement_slots) {
      if (slot.entity_id == entity_id) {
        return &slot;
      }
    }
    return nullptr;
  }

  [[nodiscard]] auto is_pressing(EntityID entity_id) const noexcept -> bool {
    auto const* slot = slot_of(entity_id);
    return slot != nullptr && slot->pressing;
  }

  // True for a fighter in the ring who is not let through to press.
  [[nodiscard]] auto holds_back(EntityID entity_id) const noexcept -> bool {
    auto const* slot = slot_of(entity_id);
    return slot != nullptr && !slot->pressing;
  }

  // Asks leave to begin a swing at the commander. Only a fighter the ring lets
  // press gets it, and only once the swing before has had `beat_seconds` to
  // itself.
  [[nodiscard]] auto claim_swing(EntityID entity_id,
                                 float beat_seconds) noexcept -> bool {
    if (!is_pressing(entity_id) || pressure_clock < swing_ready_at) {
      return false;
    }
    swing_ready_at = pressure_clock + beat_seconds;
    return true;
  }
};

} // namespace Engine::Core
