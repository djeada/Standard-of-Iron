#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string_view>

#include "combat_contact.h"

namespace Animation {

struct ClipMarkers {
  float anticipation_start{-1.0F};
  float weapon_release{-1.0F};
  float contact{-1.0F};
  float recover_unlocked{-1.0F};
  float exit_safe{-1.0F};
};

// How firmly a blow holds the feet of the man who strikes it, from 0 to 1. He strides
// into it, stands in his lunge while the weapon goes through, and is free to step off
// again as he recovers.
[[nodiscard]] auto planted_in_blow(const ClipMarkers& blow,
                                   float phase) noexcept -> float;

enum class HumanoidClipProfile : std::uint8_t {
  Default,
  SwordReady,
  SpearReady,
  Skeleton,
  Caster,
  StaveCaster
};

[[nodiscard]] constexpr auto
is_sword_ready(HumanoidClipProfile profile) noexcept -> bool {
  return profile == HumanoidClipProfile::SwordReady ||
         profile == HumanoidClipProfile::Skeleton;
}

enum class AttackClipFamily : std::uint8_t {
  Unarmed,
  Sword,
  Spear,
  Bow
};

enum class SwordAttackAnimation : std::uint8_t {
  InfantrySlashA = 0,
  InfantrySlashB,
  InfantrySlashC,
  RpgSlashLeft,
  RpgSlashRight,
  RpgOverhead,
  RpgThrust,
  RpgFinisher,
  MountedSlash,
};

enum class HumanoidAmbientIdle : std::uint8_t {
  None = 0,
  SitDown,
  ShuffleFeet,
  TapFoot,
  ShiftWeight,
  StepInPlace,
  BendKnee,
  RaiseWeapon,
  Jump,
  PlantFlag,
  Stretch,
  InspectWeapon,
  Sneeze,
  RidingHandstand,
  RidingBalance,
};

enum class HumanoidConstructionRole : std::uint8_t {
  None = 0,
  Hammer,
  Saw,
  Chisel,
  KneelingChisel,
  Reap,
  Push,
  Climb,
};

// How a man gets over, up and down things on his own hands and feet.
enum class TraversalMove : std::uint8_t {
  None,
  Hop,
  Leap,
  Fall,
  Land,
  Tumble,
  Vault,
  WallRun,
  Climb,
  Mantle,
  // Up on a horse from its left flank, and from its right.
  MountLeft,
  MountRight,
  Count
};

enum class HumanoidWorkJob : std::uint8_t {
  Build = 0,
  Chop,
  Quarry,
  Reap,
  Butcher,
  Push,
  Climb,
};

[[nodiscard]] auto humanoid_construction_clip_for_role(
    HumanoidConstructionRole role) noexcept -> std::uint16_t;

[[nodiscard]] auto humanoid_construction_role_for_job(HumanoidWorkJob job) noexcept
    -> HumanoidConstructionRole;

[[nodiscard]] auto humanoid_construction_variant_for_role(
    HumanoidConstructionRole role) noexcept -> std::uint8_t;

inline constexpr std::uint8_t k_humanoid_seeded_construction_roles =
    static_cast<std::uint8_t>(HumanoidConstructionRole::KneelingChisel);
inline constexpr std::uint8_t k_humanoid_felling_axe_variant = 5U;
inline constexpr std::uint8_t k_humanoid_quarry_pick_variant = 6U;

[[nodiscard]] auto humanoid_construction_tool_variant_for_job(
    HumanoidWorkJob job, HumanoidConstructionRole role) noexcept -> std::uint8_t;

struct HumanoidConstructionRoleInputs {
  std::uint32_t seed{0U};
  bool force_single_soldier{false};
  bool variant_table_can_select_roles{false};
  std::uint8_t variant_stride{0U};
  bool variant_is_seed_based{false};
  HumanoidWorkJob job{HumanoidWorkJob::Build};
};

enum class StateId : std::uint8_t {
  Idle = 0,
  Walk = 1,
  Run = 2,
  Hold = 3,
  AttackMelee = 4,
  AttackRanged = 5,
  Die = 6,
  Dead = 7,
  AttackSword = 8,
  AttackSpear = 9,
  AttackBow = 10,
  Cast = 11,

  RidingIdle = 12,
  RidingCharge = 13,
  RidingReining = 14,
  RidingBowShot = 15,

  RpgSwordSlashLeft = 16,
  RpgSwordSlashRight = 17,
  RpgSwordOverhead = 18,
  RpgSwordThrust = 19,
  RpgSwordFinisher = 20,

  WildlifeTense = 21,
  WildlifeStartle = 22,

  WalkStrafeLeft = 23,
  WalkStrafeRight = 24,
  RunStrafeLeft = 25,
  RunStrafeRight = 26,

  WildlifeTrot = 27,
  WildlifeRest = 28,
  WildlifeCall = 29,

  Count
};

[[nodiscard]] constexpr auto state_count() noexcept -> std::size_t {
  return static_cast<std::size_t>(StateId::Count);
}

inline constexpr std::uint16_t k_unmapped_clip = 0xFFFFU;

inline constexpr std::uint16_t k_humanoid_idle_clip = 0U;
inline constexpr std::uint16_t k_humanoid_idle_squat_clip = 1U;
inline constexpr std::uint16_t k_humanoid_idle_jump_clip = 2U;
inline constexpr std::uint16_t k_humanoid_idle_weapon_clip = 3U;
inline constexpr std::uint16_t k_humanoid_idle_weave_clip = 4U;
inline constexpr std::uint16_t k_humanoid_idle_plant_flag_clip = 5U;

inline constexpr std::uint16_t k_humanoid_walk_clip = 6U;
inline constexpr std::uint16_t k_humanoid_run_clip = 7U;
inline constexpr std::uint16_t k_humanoid_hold_clip = 8U;
inline constexpr std::uint16_t k_humanoid_hold_bow_clip = 9U;
inline constexpr std::uint16_t k_humanoid_attack_sword_a_clip = 10U;
inline constexpr std::uint16_t k_humanoid_attack_sword_b_clip = 11U;
inline constexpr std::uint16_t k_humanoid_attack_sword_c_clip = 12U;
inline constexpr std::uint16_t k_humanoid_attack_spear_a_clip = 13U;
inline constexpr std::uint16_t k_humanoid_attack_spear_b_clip = 14U;
inline constexpr std::uint16_t k_humanoid_attack_spear_c_clip = 15U;
inline constexpr std::uint16_t k_humanoid_attack_bow_clip = 16U;
inline constexpr std::uint16_t k_humanoid_riding_idle_clip = 17U;
inline constexpr std::uint16_t k_humanoid_riding_charge_clip = 18U;
inline constexpr std::uint16_t k_humanoid_riding_reining_clip = 19U;
inline constexpr std::uint16_t k_humanoid_riding_bow_shot_clip = 20U;
inline constexpr std::uint16_t k_humanoid_riding_sword_strike_clip = 21U;
inline constexpr std::uint16_t k_humanoid_riding_spear_thrust_clip = 22U;

inline constexpr std::uint16_t k_humanoid_die_infantry_clip = 23U;
inline constexpr std::uint16_t k_humanoid_die_infantry_face_clip = 24U;
inline constexpr std::uint16_t k_humanoid_die_infantry_side_clip = 25U;
inline constexpr std::uint16_t k_humanoid_dead_infantry_clip = 26U;
inline constexpr std::uint16_t k_humanoid_dead_infantry_face_clip = 27U;
inline constexpr std::uint16_t k_humanoid_dead_infantry_side_clip = 28U;
inline constexpr std::uint16_t k_humanoid_die_mounted_clip = 29U;
inline constexpr std::uint16_t k_humanoid_dead_mounted_clip = 30U;
inline constexpr std::uint16_t k_humanoid_rpg_sword_slash_left_clip = 31U;
inline constexpr std::uint16_t k_humanoid_rpg_sword_slash_right_clip = 32U;
inline constexpr std::uint16_t k_humanoid_rpg_sword_overhead_clip = 33U;
inline constexpr std::uint16_t k_humanoid_rpg_sword_thrust_clip = 34U;
inline constexpr std::uint16_t k_humanoid_rpg_sword_finisher_clip = 35U;
inline constexpr std::uint16_t k_humanoid_archer_melee_clip = 36U;
inline constexpr std::uint16_t k_humanoid_hold_spear_attack_clip = 37U;
inline constexpr std::uint16_t k_humanoid_hold_bow_attack_clip = 38U;

// Attacks delivered from the kneel, which keep a holding soldier in his stance.
[[nodiscard]] constexpr auto
is_humanoid_hold_attack_clip(std::uint16_t clip) noexcept -> bool {
  return clip == k_humanoid_hold_spear_attack_clip ||
         clip == k_humanoid_hold_bow_attack_clip;
}

// A showcase routine triggers at contact. Only the spear also has its
// weapon release marker at this exact time.
inline constexpr ClipMarkers k_showcase_spear_throw_markers{
    0.16F, 0.58F, 0.58F, 0.72F, 0.92F};
inline constexpr ClipMarkers k_showcase_sword_flourish_markers{
    0.08F, 0.36F, 0.44F, 0.80F, 0.95F};

inline constexpr std::uint16_t k_humanoid_showcase_first_clip = 39U;
inline constexpr std::uint16_t k_humanoid_showcase_jump_clip = 39U;
inline constexpr std::uint16_t k_humanoid_showcase_front_flip_clip = 40U;
inline constexpr std::uint16_t k_humanoid_showcase_handstand_clip = 41U;
inline constexpr std::uint16_t k_humanoid_showcase_side_aerial_clip = 42U;
inline constexpr std::uint16_t k_humanoid_showcase_sword_flourish_clip = 43U;
inline constexpr std::uint16_t k_humanoid_showcase_spear_throw_clip = 44U;
inline constexpr std::uint16_t k_humanoid_showcase_rest_sit_clip = 45U;
inline constexpr std::uint16_t k_humanoid_showcase_rest_sit_knees_clip = 46U;
inline constexpr std::uint16_t k_humanoid_showcase_rest_kneel_clip = 47U;
inline constexpr std::uint16_t k_humanoid_showcase_rest_sit_down_clip = 48U;
inline constexpr std::uint16_t k_humanoid_showcase_rest_sit_knees_down_clip = 49U;
inline constexpr std::uint16_t k_humanoid_showcase_clip_count = 11U;
inline constexpr std::uint16_t k_humanoid_unarmed_jab_clip = 50U;
inline constexpr std::uint16_t k_humanoid_unarmed_cross_clip = 51U;
inline constexpr std::uint16_t k_humanoid_unarmed_hook_clip = 52U;
inline constexpr std::uint8_t k_humanoid_unarmed_variant_count = 3U;

inline constexpr std::uint16_t k_humanoid_testudo_first_clip = 53U;
inline constexpr std::uint16_t k_humanoid_testudo_front_clip = 53U;
inline constexpr std::uint16_t k_humanoid_testudo_top_clip = 54U;
inline constexpr std::uint16_t k_humanoid_testudo_left_clip = 55U;
inline constexpr std::uint16_t k_humanoid_testudo_right_clip = 56U;
inline constexpr std::uint16_t k_humanoid_testudo_rear_clip = 57U;
inline constexpr std::uint8_t k_humanoid_testudo_clip_count = 5U;

inline constexpr std::uint16_t k_humanoid_carthage_shield_wall_first_clip = 58U;
inline constexpr std::uint16_t k_humanoid_carthage_shield_wall_front_clip = 58U;
inline constexpr std::uint16_t k_humanoid_carthage_shield_wall_left_clip = 59U;
inline constexpr std::uint16_t k_humanoid_carthage_shield_wall_right_clip = 60U;

inline constexpr std::uint8_t k_humanoid_carthage_shield_wall_clip_count = 3U;

inline constexpr std::uint16_t k_humanoid_taunt_first_clip = 61U;
inline constexpr std::uint16_t k_humanoid_taunt_dismissive_clip = 61U;
inline constexpr std::uint16_t k_humanoid_taunt_cynical_clip = 62U;
inline constexpr std::uint8_t k_humanoid_taunt_clip_count = 2U;

inline constexpr std::uint16_t k_humanoid_construct_first_clip = 63U;
inline constexpr std::uint16_t k_humanoid_construct_hammer_clip = 63U;
inline constexpr std::uint16_t k_humanoid_construct_saw_clip = 64U;
inline constexpr std::uint16_t k_humanoid_construct_chisel_clip = 65U;
inline constexpr std::uint16_t k_humanoid_construct_kneel_chisel_clip = 66U;
inline constexpr std::uint16_t k_humanoid_construct_reap_clip = 67U;
inline constexpr std::uint8_t k_humanoid_construct_clip_count = 5U;

inline constexpr std::uint16_t k_humanoid_combat_ready_clip = 68U;
inline constexpr std::uint16_t k_humanoid_react_first_clip = 69U;
inline constexpr std::uint16_t k_humanoid_react_flinch_clip = 69U;
inline constexpr std::uint16_t k_humanoid_react_block_clip = 70U;
inline constexpr std::uint16_t k_humanoid_react_evade_clip = 71U;
inline constexpr std::uint16_t k_humanoid_react_stagger_clip = 72U;
inline constexpr std::uint8_t k_humanoid_react_clip_count = 4U;

inline constexpr std::uint16_t k_humanoid_resource_carry_clip = 73U;

inline constexpr std::uint16_t k_humanoid_rpg_spear_thrust_clip = 74U;
inline constexpr std::uint16_t k_humanoid_rpg_spear_sweep_clip = 75U;
inline constexpr std::uint16_t k_humanoid_rpg_spear_launcher_clip = 76U;
inline constexpr std::uint16_t k_humanoid_rpg_spear_finisher_clip = 77U;

inline constexpr std::uint16_t k_humanoid_walk_strafe_left_clip = 78U;
inline constexpr std::uint16_t k_humanoid_walk_strafe_right_clip = 79U;
inline constexpr std::uint16_t k_humanoid_run_strafe_left_clip = 80U;
inline constexpr std::uint16_t k_humanoid_run_strafe_right_clip = 81U;

inline constexpr std::uint16_t k_humanoid_idle_bow_rest_clip = 82U;

inline constexpr std::uint16_t k_humanoid_crew_push_clip = 83U;
inline constexpr std::uint16_t k_humanoid_crew_crank_clip = 84U;
inline constexpr std::uint16_t k_humanoid_crew_heave_clip = 85U;
inline constexpr float k_humanoid_crew_push_bake_speed = 1.1F;
inline constexpr float k_humanoid_crew_push_cycle_time = 1.1F;
inline constexpr float k_humanoid_crew_crank_cycle_time = 1.4F;
inline constexpr float k_humanoid_crew_heave_cycle_time = 2.0F;

inline constexpr std::uint16_t k_humanoid_climb_clip = 86U;
inline constexpr float k_humanoid_climb_cycle_time = 1.0F;
inline constexpr float k_humanoid_climb_rise_per_cycle = 0.52F;

inline constexpr std::uint16_t k_humanoid_sling_throw_clip = 87U;
inline constexpr std::uint16_t k_humanoid_javelin_throw_clip = 88U;

inline constexpr std::uint16_t k_humanoid_wade_clip = 89U;
inline constexpr float k_humanoid_wade_cycle_time = 1.8F;
inline constexpr std::uint16_t k_humanoid_gesture_first_clip = 90U;
inline constexpr std::uint8_t k_humanoid_gesture_clip_count = 11U;
inline constexpr std::uint16_t k_humanoid_archer_melee_sweep_clip = 101U;
inline constexpr std::uint16_t k_humanoid_archer_melee_chop_clip = 102U;
inline constexpr std::uint8_t k_humanoid_archer_melee_variant_count = 3U;

inline constexpr std::uint16_t k_humanoid_walk_bow_clip = 103U;
inline constexpr std::uint16_t k_humanoid_run_bow_clip = 104U;
inline constexpr std::uint16_t k_humanoid_walk_strafe_left_bow_clip = 105U;
inline constexpr std::uint16_t k_humanoid_walk_strafe_right_bow_clip = 106U;
inline constexpr std::uint16_t k_humanoid_run_strafe_left_bow_clip = 107U;
inline constexpr std::uint16_t k_humanoid_run_strafe_right_bow_clip = 108U;
inline constexpr std::uint16_t k_humanoid_riding_idle_bow_clip = 109U;
inline constexpr std::uint16_t k_humanoid_riding_charge_bow_clip = 110U;
inline constexpr std::uint16_t k_humanoid_riding_reining_bow_clip = 111U;

inline constexpr std::uint16_t k_humanoid_rpg_sword_spin_clip = 112U;
inline constexpr std::uint16_t k_humanoid_rpg_spear_step_clip = 113U;
inline constexpr std::uint16_t k_humanoid_rpg_bow_power_clip = 114U;

// How a man sits on a horse when his arms have nothing to do, and at a gallop, with
// his hips as high as if he stood.
inline constexpr std::uint16_t k_humanoid_astride_idle_clip = 115U;
inline constexpr std::uint16_t k_humanoid_astride_gallop_clip = 116U;
inline constexpr std::uint16_t k_humanoid_astride_idle_bow_clip = 117U;
inline constexpr std::uint16_t k_humanoid_astride_gallop_bow_clip = 118U;

inline constexpr std::uint16_t k_humanoid_traversal_first_clip = 119U;
inline constexpr std::uint16_t k_humanoid_traversal_end_clip = 130U;
static_assert(k_humanoid_traversal_end_clip - k_humanoid_traversal_first_clip ==
              static_cast<std::uint16_t>(TraversalMove::Count) - 1U);

// These are explicit clips. Keeping them after traversal preserves the existing
// clip IDs, including the contiguous variants of the original idle.
inline constexpr std::uint16_t k_humanoid_riding_handstand_clip = 130U;
inline constexpr std::uint16_t k_humanoid_riding_balance_clip = 131U;
inline constexpr std::uint16_t k_humanoid_riding_handstand_bow_clip = 132U;
inline constexpr std::uint16_t k_humanoid_riding_balance_bow_clip = 133U;
inline constexpr std::uint16_t k_humanoid_idle_stretch_clip = 134U;
inline constexpr std::uint16_t k_humanoid_idle_tap_clip = 135U;
inline constexpr std::uint16_t k_humanoid_idle_inspect_clip = 136U;
inline constexpr std::uint16_t k_humanoid_idle_sneeze_clip = 137U;
inline constexpr std::uint16_t k_humanoid_idle_stretch_bow_clip = 138U;
inline constexpr std::uint16_t k_humanoid_idle_tap_bow_clip = 139U;
inline constexpr std::uint16_t k_humanoid_idle_inspect_bow_clip = 140U;

// On the bench of a boat, hands at the oars: one whole stroke from catch to catch, and
// how he waits for the next order.
inline constexpr std::uint16_t k_humanoid_row_first_clip = 141U;
inline constexpr std::uint16_t k_humanoid_row_clip = 141U;
inline constexpr std::uint16_t k_humanoid_row_rest_clip = 142U;
inline constexpr std::uint8_t k_humanoid_row_clip_count = 2U;
// From here on the blades are out of the water.
inline constexpr float k_humanoid_row_finish = 0.45F;

// In the stands of the Colosseum, on a bench or on his feet before it.
inline constexpr std::uint16_t k_humanoid_spectate_first_clip = 143U;
inline constexpr std::uint16_t k_humanoid_spectate_watch_clip = 143U;
inline constexpr std::uint16_t k_humanoid_spectate_talk_clip = 144U;
inline constexpr std::uint16_t k_humanoid_spectate_clap_clip = 145U;
inline constexpr std::uint16_t k_humanoid_spectate_jeer_clip = 146U;
inline constexpr std::uint16_t k_humanoid_spectate_rise_clip = 147U;
inline constexpr std::uint16_t k_humanoid_spectate_cheer_clip = 148U;
inline constexpr std::uint16_t k_humanoid_spectate_fist_clip = 149U;
inline constexpr std::uint8_t k_humanoid_spectate_clip_count = 7U;

// A commander behind his shield, his barred spear or his blade, and under a blow he
// stops with it.
inline constexpr std::uint16_t k_humanoid_guard_clip = 150U;
inline constexpr std::uint16_t k_humanoid_guard_struck_clip = 151U;

inline constexpr std::uint16_t k_humanoid_clip_count = 152U;

[[nodiscard]] auto
humanoid_ambient_clip(HumanoidAmbientIdle idle,
                      std::uint16_t rest_clip) noexcept -> std::uint16_t;

[[nodiscard]] constexpr auto
is_humanoid_bow_shot_clip(std::uint16_t clip) noexcept -> bool {
  return clip == k_humanoid_attack_bow_clip ||
         clip == k_humanoid_hold_bow_attack_clip ||
         clip == k_humanoid_riding_bow_shot_clip ||
         clip == k_humanoid_rpg_bow_power_clip;
}

[[nodiscard]] constexpr auto
humanoid_traversal_clip(TraversalMove move) noexcept -> std::uint16_t {
  return move == TraversalMove::None
             ? k_unmapped_clip
             : static_cast<std::uint16_t>(k_humanoid_traversal_first_clip - 1U +
                                          static_cast<std::uint16_t>(move));
}

[[nodiscard]] constexpr auto
humanoid_traversal_move(std::uint16_t clip) noexcept -> TraversalMove {
  return clip >= k_humanoid_traversal_first_clip && clip < k_humanoid_traversal_end_clip
             ? static_cast<TraversalMove>(clip - k_humanoid_traversal_first_clip + 1U)
             : TraversalMove::None;
}

[[nodiscard]] constexpr auto
humanoid_archer_melee_clip(std::uint8_t variant) noexcept -> std::uint16_t {
  switch (variant % k_humanoid_archer_melee_variant_count) {
  case 1U:
    return k_humanoid_archer_melee_sweep_clip;
  case 2U:
    return k_humanoid_archer_melee_chop_clip;
  default:
    return k_humanoid_archer_melee_clip;
  }
}

[[nodiscard]] constexpr auto
humanoid_unarmed_melee_clip(std::uint8_t variant) noexcept -> std::uint16_t {
  return static_cast<std::uint16_t>(k_humanoid_unarmed_jab_clip +
                                    (variant % k_humanoid_unarmed_variant_count));
}

inline constexpr float k_humanoid_combat_ready_cycle_time = 2.2F;
inline constexpr std::uint32_t k_humanoid_combat_ready_frames = 48U;

[[nodiscard]] constexpr auto
humanoid_reaction_clip(HitReactionKind kind) noexcept -> std::uint16_t {
  switch (kind) {
  case HitReactionKind::Flinch:
    return k_humanoid_react_flinch_clip;
  case HitReactionKind::Block:
    return k_humanoid_react_block_clip;
  case HitReactionKind::Evade:
    return k_humanoid_react_evade_clip;
  case HitReactionKind::Stagger:
    return k_humanoid_react_stagger_clip;
  case HitReactionKind::Recoil:
    return k_unmapped_clip;
  }
  return k_unmapped_clip;
}

inline constexpr float k_humanoid_idle_breath_cycle_time = 8.0F;
inline constexpr std::uint32_t k_humanoid_idle_breath_frames = 90U;
inline constexpr float k_humanoid_idle_breath_fps =
    static_cast<float>(k_humanoid_idle_breath_frames) /
    k_humanoid_idle_breath_cycle_time;

[[nodiscard]] auto
humanoid_idle_breath_offset(std::uint32_t inst_seed) noexcept -> float;

inline constexpr std::uint8_t k_humanoid_idle_variant_count = 6U;
inline constexpr std::uint8_t k_humanoid_attack_sword_variant_count = 3U;
inline constexpr std::uint8_t k_humanoid_attack_spear_variant_count = 3U;
inline constexpr std::uint8_t k_humanoid_riding_sword_variant_count = 1U;
inline constexpr std::uint8_t k_humanoid_infantry_death_variant_count = 3U;

inline constexpr std::uint16_t k_horse_idle_clip = 0U;
inline constexpr std::uint16_t k_horse_walk_clip = 1U;
inline constexpr std::uint16_t k_horse_run_clip = 4U;
inline constexpr std::uint16_t k_horse_attack_clip = 5U;
inline constexpr std::uint16_t k_horse_die_clip = 6U;
inline constexpr std::uint16_t k_horse_dead_clip = 7U;

inline constexpr std::uint16_t k_elephant_idle_clip = 0U;
inline constexpr std::uint16_t k_elephant_walk_clip = 1U;
inline constexpr std::uint16_t k_elephant_run_clip = 2U;
inline constexpr std::uint16_t k_elephant_attack_clip = 3U;
inline constexpr std::uint16_t k_elephant_die_clip = 4U;
inline constexpr std::uint16_t k_elephant_dead_clip = 5U;

// The clips each animal has, in the order they are baked.
inline constexpr std::array k_sheep_clip_states{StateId::Idle,
                                                StateId::Hold,
                                                StateId::Walk,
                                                StateId::Run,
                                                StateId::Die,
                                                StateId::Dead,
                                                StateId::WildlifeStartle,
                                                StateId::WildlifeTense,
                                                StateId::WildlifeTrot,
                                                StateId::WildlifeRest,
                                                StateId::AttackMelee};

inline constexpr std::array k_wolf_clip_states{StateId::Idle,
                                               StateId::Hold,
                                               StateId::Walk,
                                               StateId::Run,
                                               StateId::AttackMelee,
                                               StateId::Die,
                                               StateId::Dead,
                                               StateId::WildlifeTense,
                                               StateId::WildlifeStartle,
                                               StateId::WildlifeTrot,
                                               StateId::WildlifeRest,
                                               StateId::WildlifeCall};

inline constexpr std::array k_monkey_clip_states{StateId::Idle,
                                                 StateId::Hold,
                                                 StateId::Walk,
                                                 StateId::Run,
                                                 StateId::Die,
                                                 StateId::Dead,
                                                 StateId::WildlifeStartle,
                                                 StateId::WildlifeTense,
                                                 StateId::WildlifeRest,
                                                 StateId::WildlifeCall};

[[nodiscard]] constexpr auto wildlife_clip(std::span<const StateId> clips,
                                           StateId state) noexcept -> std::uint16_t {
  for (std::size_t i = 0; i < clips.size(); ++i) {
    if (clips[i] == state) {
      return static_cast<std::uint16_t>(i);
    }
  }
  return k_unmapped_clip;
}

struct ClipManifest {
  std::array<std::uint16_t, state_count()> clips{};
  std::array<std::uint8_t, state_count()> variant_counts{};
};

struct HumanoidClipVariantInputs {
  StateId state{StateId::Idle};
  bool is_constructing{false};
  HumanoidConstructionRole construction_role{HumanoidConstructionRole::None};
  float construction_jitter_seed{0.0F};
  std::uint8_t death_variant{0U};
  std::uint8_t attack_variant{0U};
  HumanoidAmbientIdle ambient_idle{HumanoidAmbientIdle::None};
  std::uint8_t available_variant_count{1U};
};

[[nodiscard]] constexpr auto state_index(StateId state) noexcept -> std::size_t {
  return static_cast<std::size_t>(state);
}

[[nodiscard]] constexpr auto
make_unmapped_clip_table() noexcept -> std::array<std::uint16_t, state_count()> {
  std::array<std::uint16_t, state_count()> t{};
  for (std::size_t i = 0; i < state_count(); ++i) {
    t[i] = k_unmapped_clip;
  }
  return t;
}

[[nodiscard]] constexpr auto make_variant_count_table_for_clips(
    const std::array<std::uint16_t, state_count()>& clips) noexcept
    -> std::array<std::uint8_t, state_count()> {
  std::array<std::uint8_t, state_count()> t{};
  for (std::size_t i = 0; i < state_count(); ++i) {
    t[i] = (clips[i] != k_unmapped_clip) ? 1U : 0U;
  }
  return t;
}

namespace ClipDetail {

struct SwordClip {
  SwordAttackAnimation animation;
  StateId state;
  std::uint16_t clip;
  std::string_view name;
};

inline constexpr auto k_swords = std::to_array<SwordClip>({
    {SwordAttackAnimation::InfantrySlashA,
     StateId::AttackSword,
     k_humanoid_attack_sword_a_clip,
     "attack_sword_a"},
    {SwordAttackAnimation::InfantrySlashB,
     StateId::AttackSword,
     k_humanoid_attack_sword_b_clip,
     "attack_sword_b"},
    {SwordAttackAnimation::InfantrySlashC,
     StateId::AttackSword,
     k_humanoid_attack_sword_c_clip,
     "attack_sword_c"},
    {SwordAttackAnimation::RpgSlashLeft,
     StateId::RpgSwordSlashLeft,
     k_humanoid_rpg_sword_slash_left_clip,
     "rpg_sword_slash_left"},
    {SwordAttackAnimation::RpgSlashRight,
     StateId::RpgSwordSlashRight,
     k_humanoid_rpg_sword_slash_right_clip,
     "rpg_sword_slash_right"},
    {SwordAttackAnimation::RpgOverhead,
     StateId::RpgSwordOverhead,
     k_humanoid_rpg_sword_overhead_clip,
     "rpg_sword_overhead"},
    {SwordAttackAnimation::RpgThrust,
     StateId::RpgSwordThrust,
     k_humanoid_rpg_sword_thrust_clip,
     "rpg_sword_thrust"},
    {SwordAttackAnimation::RpgFinisher,
     StateId::RpgSwordFinisher,
     k_humanoid_rpg_sword_finisher_clip,
     "rpg_sword_finisher"},
    {SwordAttackAnimation::MountedSlash,
     StateId::AttackSword,
     k_humanoid_riding_sword_strike_clip,
     "riding_sword_strike"},
});

static_assert([] {
  for (std::size_t i = 0; i < k_swords.size(); ++i) {
    if (static_cast<std::size_t>(k_swords[i].animation) != i) {
      return false;
    }
  }
  return true;
}());

constexpr auto sword(SwordAttackAnimation animation) noexcept -> const SwordClip& {
  auto const i = static_cast<std::size_t>(animation);
  return i < k_swords.size() ? k_swords[i] : k_swords.front();
}

} // namespace ClipDetail

[[nodiscard]] constexpr auto
humanoid_clip_table() noexcept -> std::array<std::uint16_t, state_count()> {
  auto t = make_unmapped_clip_table();
  t[state_index(StateId::Idle)] = k_humanoid_idle_clip;
  t[state_index(StateId::Walk)] = k_humanoid_walk_clip;
  t[state_index(StateId::Run)] = k_humanoid_run_clip;
  t[state_index(StateId::Hold)] = k_humanoid_hold_clip;
  t[state_index(StateId::AttackMelee)] = k_humanoid_unarmed_jab_clip;
  t[state_index(StateId::AttackRanged)] = k_humanoid_hold_clip;
  t[state_index(StateId::Die)] = k_humanoid_die_infantry_clip;
  t[state_index(StateId::Dead)] = k_humanoid_dead_infantry_clip;
  t[state_index(StateId::AttackSword)] =
      ClipDetail::sword(SwordAttackAnimation::InfantrySlashA).clip;
  t[state_index(StateId::AttackSpear)] = k_humanoid_attack_spear_a_clip;
  t[state_index(StateId::AttackBow)] = k_humanoid_attack_bow_clip;
  t[state_index(StateId::Cast)] = k_humanoid_attack_bow_clip;
  // Infantry variants share AttackSword. Each RPG action has its own state.
  for (auto const& sword : ClipDetail::k_swords) {
    if (sword.state != StateId::AttackSword) {
      t[state_index(sword.state)] = sword.clip;
    }
  }
  t[state_index(StateId::WalkStrafeLeft)] = k_humanoid_walk_strafe_left_clip;
  t[state_index(StateId::WalkStrafeRight)] = k_humanoid_walk_strafe_right_clip;
  t[state_index(StateId::RunStrafeLeft)] = k_humanoid_run_strafe_left_clip;
  t[state_index(StateId::RunStrafeRight)] = k_humanoid_run_strafe_right_clip;
  return t;
}

[[nodiscard]] constexpr auto
humanoid_variant_count_table() noexcept -> std::array<std::uint8_t, state_count()> {
  auto t = make_variant_count_table_for_clips(humanoid_clip_table());
  t[state_index(StateId::Idle)] = k_humanoid_idle_variant_count;
  t[state_index(StateId::AttackSword)] = k_humanoid_attack_sword_variant_count;
  t[state_index(StateId::AttackSpear)] = k_humanoid_attack_spear_variant_count;
  t[state_index(StateId::AttackMelee)] = k_humanoid_unarmed_variant_count;
  t[state_index(StateId::Die)] = k_humanoid_infantry_death_variant_count;
  t[state_index(StateId::Dead)] = k_humanoid_infantry_death_variant_count;
  return t;
}

[[nodiscard]] constexpr auto humanoid_clip_manifest() noexcept -> ClipManifest {
  return {humanoid_clip_table(), humanoid_variant_count_table()};
}

[[nodiscard]] constexpr auto
rider_clip_table() noexcept -> std::array<std::uint16_t, state_count()> {
  auto t = make_unmapped_clip_table();
  t[state_index(StateId::Idle)] = k_humanoid_riding_idle_clip;
  t[state_index(StateId::Walk)] = k_humanoid_riding_idle_clip;
  t[state_index(StateId::Run)] = k_humanoid_riding_charge_clip;
  t[state_index(StateId::Hold)] = k_humanoid_riding_idle_clip;
  t[state_index(StateId::AttackMelee)] = k_humanoid_riding_charge_clip;
  t[state_index(StateId::AttackRanged)] = k_humanoid_riding_bow_shot_clip;
  t[state_index(StateId::Die)] = k_humanoid_die_mounted_clip;
  t[state_index(StateId::Dead)] = k_humanoid_dead_mounted_clip;
  t[state_index(StateId::AttackSword)] =
      ClipDetail::sword(SwordAttackAnimation::MountedSlash).clip;
  t[state_index(StateId::AttackSpear)] = k_humanoid_riding_spear_thrust_clip;
  t[state_index(StateId::AttackBow)] = k_humanoid_riding_bow_shot_clip;
  t[state_index(StateId::Cast)] = k_humanoid_riding_bow_shot_clip;
  t[state_index(StateId::RidingIdle)] = k_humanoid_riding_idle_clip;
  t[state_index(StateId::RidingCharge)] = k_humanoid_riding_charge_clip;
  t[state_index(StateId::RidingReining)] = k_humanoid_riding_reining_clip;
  t[state_index(StateId::RidingBowShot)] = k_humanoid_riding_bow_shot_clip;
  return t;
}

[[nodiscard]] constexpr auto
rider_variant_count_table() noexcept -> std::array<std::uint8_t, state_count()> {
  auto t = make_variant_count_table_for_clips(rider_clip_table());
  t[state_index(StateId::AttackSword)] = k_humanoid_riding_sword_variant_count;
  return t;
}

[[nodiscard]] constexpr auto rider_clip_manifest() noexcept -> ClipManifest {
  return {rider_clip_table(), rider_variant_count_table()};
}

namespace ClipDetail {

struct MountClips {
  std::uint16_t idle;
  std::uint16_t walk;
  std::uint16_t run;
  std::uint16_t attack;
  std::uint16_t die;
  std::uint16_t dead;
};

constexpr auto mount_clip_table(MountClips clips) noexcept
    -> std::array<std::uint16_t, state_count()> {
  auto t = make_unmapped_clip_table();
  t[state_index(StateId::Idle)] = clips.idle;
  t[state_index(StateId::Walk)] = clips.walk;
  t[state_index(StateId::Run)] = clips.run;
  t[state_index(StateId::Hold)] = clips.idle;
  t[state_index(StateId::Die)] = clips.die;
  t[state_index(StateId::Dead)] = clips.dead;
  for (auto state : {StateId::AttackMelee,
                     StateId::AttackRanged,
                     StateId::AttackSword,
                     StateId::AttackSpear,
                     StateId::AttackBow,
                     StateId::Cast}) {
    t[state_index(state)] = clips.attack;
  }
  return t;
}

} // namespace ClipDetail

[[nodiscard]] constexpr auto
horse_clip_table() noexcept -> std::array<std::uint16_t, state_count()> {
  return ClipDetail::mount_clip_table({k_horse_idle_clip,
                                       k_horse_walk_clip,
                                       k_horse_run_clip,
                                       k_horse_attack_clip,
                                       k_horse_die_clip,
                                       k_horse_dead_clip});
}

[[nodiscard]] constexpr auto horse_clip_manifest() noexcept -> ClipManifest {
  auto const clips = horse_clip_table();
  return {clips, make_variant_count_table_for_clips(clips)};
}

[[nodiscard]] constexpr auto
elephant_clip_table() noexcept -> std::array<std::uint16_t, state_count()> {
  return ClipDetail::mount_clip_table({k_elephant_idle_clip,
                                       k_elephant_walk_clip,
                                       k_elephant_run_clip,
                                       k_elephant_attack_clip,
                                       k_elephant_die_clip,
                                       k_elephant_dead_clip});
}

[[nodiscard]] constexpr auto elephant_clip_manifest() noexcept -> ClipManifest {
  auto const clips = elephant_clip_table();
  return {clips, make_variant_count_table_for_clips(clips)};
}

[[nodiscard]] constexpr auto
wildlife_clip_manifest(std::span<const StateId> states) noexcept -> ClipManifest {
  auto clips = make_unmapped_clip_table();
  for (std::size_t i = 0; i < states.size(); ++i) {
    clips[state_index(states[i])] = static_cast<std::uint16_t>(i);
  }
  return {clips, make_variant_count_table_for_clips(clips)};
}

[[nodiscard]] auto humanoid_attack_clip(AttackClipFamily family,
                                        bool mounted,
                                        std::uint8_t variant) noexcept -> std::uint16_t;

[[nodiscard]] constexpr auto
state_for_sword_attack_animation(SwordAttackAnimation animation) noexcept -> StateId {
  return ClipDetail::sword(animation).state;
}

[[nodiscard]] auto
humanoid_sword_attack_clip(SwordAttackAnimation animation) noexcept -> std::uint16_t;

[[nodiscard]] auto
humanoid_sword_attack_name(SwordAttackAnimation animation) noexcept -> std::string_view;

[[nodiscard]] auto
humanoid_ambient_idle_clip_variant(HumanoidAmbientIdle idle) noexcept -> std::uint8_t;

[[nodiscard]] auto
humanoid_idle_variant_clip_name(std::uint8_t clip_variant) noexcept -> std::string_view;

[[nodiscard]] auto humanoid_construction_role_for_variant_index(
    std::uint8_t variant_index) noexcept -> HumanoidConstructionRole;

[[nodiscard]] auto resolve_humanoid_construction_role(
    const HumanoidConstructionRoleInputs& inputs) noexcept -> HumanoidConstructionRole;

[[nodiscard]] auto requested_humanoid_clip_variant(
    const HumanoidClipVariantInputs& inputs) noexcept -> std::uint8_t;

[[nodiscard]] auto resolve_humanoid_clip_variant(
    const HumanoidClipVariantInputs& inputs) noexcept -> std::uint8_t;

[[nodiscard]] auto authored_humanoid_clip_markers(
    std::uint16_t clip_id,
    HumanoidClipProfile profile = HumanoidClipProfile::Default) noexcept -> ClipMarkers;

[[nodiscard]] auto
authored_generic_clip_markers(std::string_view clip_name) noexcept -> ClipMarkers;

[[nodiscard]] auto
humanoid_showcase_clip(std::uint8_t showcase_move) noexcept -> std::uint16_t;

} // namespace Animation
