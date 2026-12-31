#include "clip_manifest.h"

#include <algorithm>
#include <cmath>

#include "attack_pose_manifest.h"
#include "selection_manifest.h"

namespace Animation {

namespace {

[[nodiscard]] constexpr auto attack_sword_markers(bool ready) noexcept -> ClipMarkers {
  return {
      .anticipation_start = ready ? 0.12F : 0.10F,
      .weapon_release = ready ? 0.46F : 0.42F,
      .contact = ready ? 0.58F : 0.54F,
      .recover_unlocked = ready ? 0.76F : 0.72F,
      .exit_safe = 0.92F,
  };
}

[[nodiscard]] constexpr auto attack_spear_markers() noexcept -> ClipMarkers {
  return {
      .anticipation_start = 0.12F,
      .weapon_release = 0.34F,
      .contact = 0.48F,
      .recover_unlocked = 0.72F,
      .exit_safe = 0.90F,
  };
}

[[nodiscard]] constexpr auto
rpg_spear_markers(std::uint16_t clip_id) noexcept -> ClipMarkers {
  switch (clip_id) {
  case k_humanoid_rpg_spear_sweep_clip:
    return {
        .anticipation_start = 0.12F,
        .weapon_release = 0.40F,
        .contact = 0.58F,
        .recover_unlocked = 0.80F,
        .exit_safe = 0.94F,
    };
  case k_humanoid_rpg_spear_launcher_clip:
    return {
        .anticipation_start = 0.12F,
        .weapon_release = 0.42F,
        .contact = 0.58F,
        .recover_unlocked = 0.80F,
        .exit_safe = 0.94F,
    };
  case k_humanoid_rpg_spear_finisher_clip:
    return {
        .anticipation_start = 0.08F,
        .weapon_release = 0.48F,
        .contact = 0.66F,
        .recover_unlocked = 0.86F,
        .exit_safe = 0.96F,
    };
  default:
    return {
        .anticipation_start = 0.10F,
        .weapon_release = 0.32F,
        .contact = 0.48F,
        .recover_unlocked = 0.72F,
        .exit_safe = 0.92F,
    };
  }
}

[[nodiscard]] constexpr auto riding_sword_markers() noexcept -> ClipMarkers {
  return {
      .anticipation_start = 0.10F,
      .weapon_release = 0.50F,
      .contact = 0.58F,
      .recover_unlocked = 0.76F,
      .exit_safe = 0.92F,
  };
}

[[nodiscard]] constexpr auto bow_markers() noexcept -> ClipMarkers {
  return {
      .anticipation_start = 0.20F,
      .weapon_release = k_bow_anchor_phase,
      .contact = k_bow_anchor_phase,
      .recover_unlocked = 0.64F,
      .exit_safe = 0.84F,
  };
}

[[nodiscard]] constexpr auto unarmed_markers() noexcept -> ClipMarkers {
  return {
      .anticipation_start = 0.10F,
      .weapon_release = 0.30F,
      .contact = 0.50F,
      .recover_unlocked = 0.70F,
      .exit_safe = 0.94F,
  };
}

[[nodiscard]] constexpr auto hold_markers() noexcept -> ClipMarkers {
  return {
      .anticipation_start = 0.0F,
      .exit_safe = 0.98F,
  };
}

[[nodiscard]] constexpr auto locomotion_markers() noexcept -> ClipMarkers {
  return {
      .exit_safe = 0.98F,
  };
}

[[nodiscard]] constexpr auto
is_sword_ready(HumanoidClipProfile profile) noexcept -> bool {
  return profile == HumanoidClipProfile::SwordReady ||
         profile == HumanoidClipProfile::Skeleton;
}

struct IdleClip {
  HumanoidAmbientIdle idle;
  std::string_view name;
};

// The index is the baked variant. Unbaked gestures fall back to idle.
constexpr auto k_idles = std::to_array<IdleClip>({
    {HumanoidAmbientIdle::None, "idle"},
    {HumanoidAmbientIdle::SitDown, "idle_squat"},
    {HumanoidAmbientIdle::Jump, "idle_jump"},
    {HumanoidAmbientIdle::RaiseWeapon, "idle_weapon"},
    {HumanoidAmbientIdle::ShiftWeight, "idle_weave"},
    {HumanoidAmbientIdle::PlantFlag, "idle_plant_flag"},
});
static_assert(k_idles.size() == k_humanoid_idle_variant_count);

struct WorkClip {
  HumanoidConstructionRole role;
  std::uint16_t clip;
  std::uint8_t tool;
  std::uint8_t swing;
};

// Tool variety exceeds the three base arm swings. Only the first four
// roles participate in the seeded assignment of generic building jobs.
using Role = HumanoidConstructionRole;
constexpr auto k_work = std::to_array<WorkClip>({
    {Role::Hammer, k_humanoid_construct_hammer_clip, 0U, 0U},
    {Role::Saw, k_humanoid_construct_saw_clip, 1U, 1U},
    {Role::Chisel, k_humanoid_construct_chisel_clip, 2U, 2U},
    {Role::KneelingChisel, k_humanoid_construct_kneel_chisel_clip, 3U, 2U},
    {Role::Reap, k_humanoid_construct_reap_clip, 4U, 2U},
    {Role::Push, k_humanoid_crew_push_clip, 0U, 0U},
    {Role::Climb, k_humanoid_climb_clip, 0U, 0U},
});
static_assert([] {
  for (std::size_t i = 0; i < k_work.size(); ++i) {
    if (static_cast<std::size_t>(k_work[i].role) != i + 1) {
      return false;
    }
  }
  return true;
}());

auto work_clip(Role role) noexcept -> const WorkClip& {
  auto const id = static_cast<std::size_t>(role);
  return id > 0 && id <= k_work.size() ? k_work[id - 1] : k_work.front();
}

auto construction_swing(const HumanoidClipVariantInputs& inputs) noexcept
    -> std::uint8_t {
  auto const& entry = work_clip(inputs.construction_role);
  if (entry.role == inputs.construction_role) {
    return entry.swing;
  }
  auto const bucket =
      static_cast<std::uint32_t>(std::floor(inputs.construction_jitter_seed * 64.0F));
  return static_cast<std::uint8_t>(bucket % 3U);
}

} // namespace

auto humanoid_attack_clip(AttackClipFamily family,
                          bool mounted,
                          std::uint8_t variant) noexcept -> std::uint16_t {
  switch (family) {
  case AttackClipFamily::Unarmed:
    return static_cast<std::uint16_t>(k_humanoid_unarmed_jab_clip +
                                      (variant % k_humanoid_unarmed_variant_count));
  case AttackClipFamily::Sword:
    if (mounted) {
      return k_humanoid_riding_sword_strike_clip;
    }
    return static_cast<std::uint16_t>(
        k_humanoid_attack_sword_a_clip +
        std::min<std::uint8_t>(variant, k_humanoid_attack_sword_variant_count - 1U));
  case AttackClipFamily::Spear:
    if (mounted) {
      return k_humanoid_riding_spear_thrust_clip;
    }
    return static_cast<std::uint16_t>(
        k_humanoid_attack_spear_a_clip +
        std::min<std::uint8_t>(variant, k_humanoid_attack_spear_variant_count - 1U));
  case AttackClipFamily::Bow:
    return mounted ? k_humanoid_riding_bow_shot_clip : k_humanoid_attack_bow_clip;
  }
  return k_humanoid_hold_clip;
}

auto humanoid_sword_attack_clip(SwordAttackAnimation animation) noexcept
    -> std::uint16_t {
  return ClipDetail::sword(animation).clip;
}

auto humanoid_sword_attack_name(SwordAttackAnimation animation) noexcept
    -> std::string_view {
  return ClipDetail::sword(animation).name;
}

auto humanoid_idle_breath_offset(std::uint32_t inst_seed) noexcept -> float {
  std::uint32_t x = inst_seed ^ 0x2F1B3C7DU;
  x ^= x >> 16U;
  x *= 0x7feb352dU;
  x ^= x >> 15U;
  x *= 0x846ca68bU;
  x ^= x >> 16U;
  return static_cast<float>(x & 0x7FFFFFU) / static_cast<float>(0x7FFFFFU);
}

auto humanoid_ambient_idle_clip_variant(HumanoidAmbientIdle idle) noexcept
    -> std::uint8_t {
  for (std::size_t i = 0; i < k_idles.size(); ++i) {
    if (k_idles[i].idle == idle) {
      return static_cast<std::uint8_t>(i);
    }
  }
  return 0U;
}

auto humanoid_ambient_clip(HumanoidAmbientIdle idle,
                           std::uint16_t rest_clip) noexcept -> std::uint16_t {
  using Idle = HumanoidAmbientIdle;
  if (rest_clip == k_humanoid_riding_idle_clip ||
      rest_clip == k_humanoid_riding_idle_bow_clip) {
    bool const bow = rest_clip == k_humanoid_riding_idle_bow_clip;
    if (idle == Idle::RidingHandstand) {
      return bow ? k_humanoid_riding_handstand_bow_clip
                 : k_humanoid_riding_handstand_clip;
    }
    if (idle == Idle::RidingBalance) {
      return bow ? k_humanoid_riding_balance_bow_clip : k_humanoid_riding_balance_clip;
    }
    return rest_clip;
  }
  bool const bow = rest_clip == k_humanoid_idle_bow_rest_clip;
  if (!bow && rest_clip != k_humanoid_idle_clip) {
    return rest_clip;
  }
  switch (idle) {
  case Idle::Stretch:
    return bow ? k_humanoid_idle_stretch_bow_clip : k_humanoid_idle_stretch_clip;
  case Idle::TapFoot:
    return bow ? k_humanoid_idle_tap_bow_clip : k_humanoid_idle_tap_clip;
  case Idle::InspectWeapon:
    return bow ? k_humanoid_idle_inspect_bow_clip : k_humanoid_idle_inspect_clip;
  case Idle::Sneeze:
    return bow ? rest_clip : k_humanoid_idle_sneeze_clip;
  default:
    return bow ? rest_clip : humanoid_ambient_idle_clip_variant(idle);
  }
}

auto humanoid_idle_variant_clip_name(std::uint8_t clip_variant) noexcept
    -> std::string_view {
  return k_idles[clip_variant < k_idles.size() ? clip_variant : 0U].name;
}

auto humanoid_construction_role_for_variant_index(std::uint8_t variant_index) noexcept
    -> HumanoidConstructionRole {
  return variant_index < 4U ? k_work[variant_index].role : Role::Hammer;
}

auto humanoid_construction_role_for_job(HumanoidWorkJob job) noexcept
    -> HumanoidConstructionRole {
  switch (job) {
  case HumanoidWorkJob::Chop:
  case HumanoidWorkJob::Butcher:
    return Role::Hammer;
  case HumanoidWorkJob::Quarry:
    return Role::KneelingChisel;
  case HumanoidWorkJob::Reap:
    return Role::Reap;
  case HumanoidWorkJob::Push:
    return Role::Push;
  case HumanoidWorkJob::Climb:
    return Role::Climb;
  case HumanoidWorkJob::Build:
    break;
  }
  return Role::None;
}

auto humanoid_construction_variant_for_role(HumanoidConstructionRole role) noexcept
    -> std::uint8_t {
  return work_clip(role).tool;
}

auto humanoid_construction_tool_variant_for_job(
    HumanoidWorkJob job, HumanoidConstructionRole role) noexcept -> std::uint8_t {
  if (job == HumanoidWorkJob::Chop && role == HumanoidConstructionRole::Hammer) {
    return k_humanoid_felling_axe_variant;
  }
  if (job == HumanoidWorkJob::Quarry &&
      role == HumanoidConstructionRole::KneelingChisel) {
    return k_humanoid_quarry_pick_variant;
  }
  return humanoid_construction_variant_for_role(role);
}

auto humanoid_construction_clip_for_role(HumanoidConstructionRole role) noexcept
    -> std::uint16_t {
  return work_clip(role).clip;
}

auto resolve_humanoid_construction_role(
    const HumanoidConstructionRoleInputs& inputs) noexcept -> HumanoidConstructionRole {
  if (auto const job_role = humanoid_construction_role_for_job(inputs.job);
      job_role != HumanoidConstructionRole::None) {
    return job_role;
  }
  if (inputs.force_single_soldier || !inputs.variant_table_can_select_roles ||
      inputs.variant_stride == 0U || !inputs.variant_is_seed_based) {
    return HumanoidConstructionRole::Hammer;
  }

  return humanoid_construction_role_for_variant_index(
      seeded_visual_variant_index(inputs.seed, inputs.variant_stride));
}

auto requested_humanoid_clip_variant(const HumanoidClipVariantInputs& inputs) noexcept
    -> std::uint8_t {
  switch (inputs.state) {
  case StateId::Die:
  case StateId::Dead:
    return inputs.death_variant;
  case StateId::AttackMelee:
    if (inputs.available_variant_count == 0U) {
      return 0U;
    }
    return static_cast<std::uint8_t>(inputs.attack_variant %
                                     inputs.available_variant_count);
  case StateId::AttackSword:
    return inputs.is_constructing ? construction_swing(inputs) : inputs.attack_variant;
  case StateId::AttackSpear:
  case StateId::AttackBow:
  case StateId::Cast:
    return inputs.attack_variant;
  case StateId::Idle:
    return humanoid_ambient_idle_clip_variant(inputs.ambient_idle);
  case StateId::Walk:
  case StateId::Run:
  case StateId::Hold:
  case StateId::AttackRanged:
  case StateId::RidingIdle:
  case StateId::RidingCharge:
  case StateId::RidingReining:
  case StateId::RidingBowShot:
  case StateId::RpgSwordSlashLeft:
  case StateId::RpgSwordSlashRight:
  case StateId::RpgSwordOverhead:
  case StateId::RpgSwordThrust:
  case StateId::RpgSwordFinisher:
  case StateId::WildlifeTense:
  case StateId::WildlifeStartle:
  case StateId::WildlifeTrot:
  case StateId::WildlifeRest:
  case StateId::WildlifeCall:
  case StateId::WalkStrafeLeft:
  case StateId::WalkStrafeRight:
  case StateId::RunStrafeLeft:
  case StateId::RunStrafeRight:
  case StateId::Count:
    break;
  }
  return 0U;
}

auto resolve_humanoid_clip_variant(const HumanoidClipVariantInputs& inputs) noexcept
    -> std::uint8_t {
  if (inputs.available_variant_count <= 1U) {
    return 0U;
  }
  auto const last = static_cast<std::uint8_t>(inputs.available_variant_count - 1U);
  return std::min(requested_humanoid_clip_variant(inputs), last);
}

auto planted_in_blow(const ClipMarkers& blow, float phase) noexcept -> float {
  auto const eased = [phase](float from, float to) {
    float const t =
        std::clamp((phase - from) / std::max(1.0e-4F, to - from), 0.0F, 1.0F);
    return t * t * (3.0F - (2.0F * t));
  };
  return eased(blow.weapon_release, blow.contact) *
         (1.0F - eased(blow.recover_unlocked, blow.exit_safe));
}

auto authored_humanoid_clip_markers(
    std::uint16_t clip_id, HumanoidClipProfile profile) noexcept -> ClipMarkers {
  if (humanoid_traversal_move(clip_id) != TraversalMove::None) {
    return locomotion_markers();
  }
  switch (clip_id) {
  case k_humanoid_unarmed_jab_clip:
  case k_humanoid_unarmed_cross_clip:
  case k_humanoid_unarmed_hook_clip:
    return unarmed_markers();
  case k_humanoid_construct_hammer_clip:
  case k_humanoid_construct_saw_clip:
  case k_humanoid_construct_chisel_clip:
  case k_humanoid_construct_kneel_chisel_clip:
  case k_humanoid_construct_reap_clip:
  case k_humanoid_crew_push_clip:
  case k_humanoid_crew_crank_clip:
  case k_humanoid_crew_heave_clip:
  case k_humanoid_climb_clip:
    return locomotion_markers();
  case k_humanoid_attack_sword_a_clip:
  case k_humanoid_attack_sword_b_clip:
  case k_humanoid_attack_sword_c_clip:
    return attack_sword_markers(is_sword_ready(profile));
  case k_humanoid_attack_spear_a_clip:
  case k_humanoid_attack_spear_b_clip:
  case k_humanoid_attack_spear_c_clip:
  case k_humanoid_riding_spear_thrust_clip:
    return attack_spear_markers();
  case k_humanoid_riding_sword_strike_clip:
    return riding_sword_markers();
  case k_humanoid_rpg_sword_slash_left_clip:
  case k_humanoid_rpg_sword_slash_right_clip:
    return {0.09F, 0.38F, 0.52F, 0.74F, 0.92F};
  case k_humanoid_rpg_sword_overhead_clip:
    return {0.10F, 0.44F, 0.58F, 0.80F, 0.94F};
  case k_humanoid_rpg_sword_thrust_clip:
    return {0.08F, 0.34F, 0.46F, 0.70F, 0.90F};
  case k_humanoid_rpg_sword_finisher_clip:
    return {0.06F, 0.50F, 0.66F, 0.84F, 0.96F};
  case k_humanoid_rpg_sword_spin_clip:
    return rpg_spear_markers(k_humanoid_rpg_spear_sweep_clip);
  case k_humanoid_rpg_spear_step_clip:
  case k_humanoid_rpg_spear_thrust_clip:
  case k_humanoid_rpg_spear_sweep_clip:
  case k_humanoid_rpg_spear_launcher_clip:
  case k_humanoid_rpg_spear_finisher_clip:
    return rpg_spear_markers(clip_id);
  case k_humanoid_sling_throw_clip:
  case k_humanoid_javelin_throw_clip:
    return {.anticipation_start = 0.08F,
            .weapon_release = 0.46F,
            .contact = 0.50F,
            .recover_unlocked = 0.70F,
            .exit_safe = 0.90F};
  case k_humanoid_archer_melee_clip:
  case k_humanoid_archer_melee_sweep_clip:
  case k_humanoid_archer_melee_chop_clip:
    return attack_sword_markers(false);
  case k_humanoid_hold_spear_attack_clip:
    return attack_spear_markers();
  case k_humanoid_rpg_bow_power_clip:
  case k_humanoid_hold_bow_attack_clip:
  case k_humanoid_attack_bow_clip:
  case k_humanoid_riding_bow_shot_clip:
    return bow_markers();
  case k_humanoid_hold_clip:
  case k_humanoid_hold_bow_clip:
    return hold_markers();
  case k_humanoid_idle_clip:
  case k_humanoid_idle_squat_clip:
  case k_humanoid_idle_jump_clip:
  case k_humanoid_idle_weapon_clip:
  case k_humanoid_idle_weave_clip:
  case k_humanoid_idle_plant_flag_clip:
  case k_humanoid_idle_stretch_clip:
  case k_humanoid_idle_tap_clip:
  case k_humanoid_idle_inspect_clip:
  case k_humanoid_idle_sneeze_clip:
  case k_humanoid_idle_stretch_bow_clip:
  case k_humanoid_idle_tap_bow_clip:
  case k_humanoid_idle_inspect_bow_clip:
  case k_humanoid_riding_handstand_clip:
  case k_humanoid_riding_balance_clip:
  case k_humanoid_riding_handstand_bow_clip:
  case k_humanoid_riding_balance_bow_clip:
  case k_humanoid_walk_clip:
  case k_humanoid_run_clip:
  case k_humanoid_walk_strafe_left_clip:
  case k_humanoid_walk_strafe_right_clip:
  case k_humanoid_run_strafe_left_clip:
  case k_humanoid_run_strafe_right_clip:
  case k_humanoid_walk_bow_clip:
  case k_humanoid_run_bow_clip:
  case k_humanoid_walk_strafe_left_bow_clip:
  case k_humanoid_walk_strafe_right_bow_clip:
  case k_humanoid_run_strafe_left_bow_clip:
  case k_humanoid_run_strafe_right_bow_clip:
  case k_humanoid_riding_idle_clip:
  case k_humanoid_riding_charge_clip:
  case k_humanoid_riding_reining_clip:
  case k_humanoid_riding_idle_bow_clip:
  case k_humanoid_riding_charge_bow_clip:
  case k_humanoid_riding_reining_bow_clip:
  case k_humanoid_astride_idle_clip:
  case k_humanoid_astride_gallop_clip:
  case k_humanoid_astride_idle_bow_clip:
  case k_humanoid_astride_gallop_bow_clip:
    return locomotion_markers();
  case k_humanoid_showcase_spear_throw_clip:
    return k_showcase_spear_throw_markers;
  case k_humanoid_showcase_sword_flourish_clip:
    return k_showcase_sword_flourish_markers;
  case k_humanoid_showcase_jump_clip:
  case k_humanoid_showcase_front_flip_clip:
  case k_humanoid_showcase_handstand_clip:
  case k_humanoid_showcase_side_aerial_clip:
  case k_humanoid_showcase_rest_sit_clip:
  case k_humanoid_showcase_rest_sit_knees_clip:
  case k_humanoid_showcase_rest_kneel_clip:
  case k_humanoid_showcase_rest_sit_down_clip:
  case k_humanoid_showcase_rest_sit_knees_down_clip:
  case k_humanoid_row_clip:
  case k_humanoid_row_rest_clip:
  case k_humanoid_spectate_watch_clip:
  case k_humanoid_spectate_talk_clip:
  case k_humanoid_spectate_clap_clip:
  case k_humanoid_spectate_jeer_clip:
  case k_humanoid_spectate_rise_clip:
  case k_humanoid_spectate_cheer_clip:
  case k_humanoid_spectate_fist_clip:
    return locomotion_markers();
  default:
    return {};
  }
}

auto humanoid_showcase_clip(std::uint8_t showcase_move) noexcept -> std::uint16_t {
  if (showcase_move == 0U) {
    return k_unmapped_clip;
  }
  if (showcase_move <= k_humanoid_showcase_clip_count) {
    return static_cast<std::uint16_t>(k_humanoid_showcase_first_clip + showcase_move -
                                      1U);
  }

  const std::uint8_t taunt_ordinal =
      static_cast<std::uint8_t>(showcase_move - k_humanoid_showcase_clip_count - 1U);
  if (taunt_ordinal < k_humanoid_taunt_clip_count) {
    return static_cast<std::uint16_t>(k_humanoid_taunt_first_clip + taunt_ordinal);
  }
  const std::uint8_t gesture_ordinal =
      static_cast<std::uint8_t>(taunt_ordinal - k_humanoid_taunt_clip_count);
  if (gesture_ordinal < k_humanoid_gesture_clip_count) {
    return static_cast<std::uint16_t>(k_humanoid_gesture_first_clip + gesture_ordinal);
  }
  const std::uint8_t row_ordinal =
      static_cast<std::uint8_t>(gesture_ordinal - k_humanoid_gesture_clip_count);
  if (row_ordinal < k_humanoid_row_clip_count) {
    return static_cast<std::uint16_t>(k_humanoid_row_first_clip + row_ordinal);
  }
  const std::uint8_t spectate_ordinal =
      static_cast<std::uint8_t>(row_ordinal - k_humanoid_row_clip_count);
  if (spectate_ordinal < k_humanoid_spectate_clip_count) {
    return static_cast<std::uint16_t>(k_humanoid_spectate_first_clip +
                                      spectate_ordinal);
  }
  return k_unmapped_clip;
}

auto authored_generic_clip_markers(std::string_view clip_name) noexcept -> ClipMarkers {
  if (clip_name == "hold" || clip_name == "hold_bow") {
    return hold_markers();
  }
  if (clip_name == "walk" || clip_name == "run" || clip_name == "idle" ||
      clip_name == "idle_bow_rest" || clip_name == "riding_idle" ||
      clip_name == "riding_charge") {
    return locomotion_markers();
  }
  return {};
}

} // namespace Animation
