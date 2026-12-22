#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "render/creature/animation_inputs.h"
#include "render/creature/movement_state.h"
#include "render/creature/pose_intent.h"

namespace Render::Profiling {

struct CombatPhaseWindow {
  float start{0.0F};
  float end{0.0F};
  float offset_weight{0.0F};
};

[[nodiscard]] auto
attack_phase_window(Render::GL::CombatAnimPhase phase,
                    bool amplified_attack,
                    bool finisher_attack) noexcept -> CombatPhaseWindow;

struct ScrubbedCombatPhase {
  Render::GL::CombatAnimPhase phase{Render::GL::CombatAnimPhase::Idle};
  float progress{0.0F};
};

[[nodiscard]] auto scrubbed_combat_phase_from_attack_phase(
    float attack_phase,
    bool amplified_attack,
    bool finisher_attack) noexcept -> ScrubbedCombatPhase;

[[nodiscard]] auto
combat_phase_name(Render::GL::CombatAnimPhase phase) noexcept -> const char*;
[[nodiscard]] auto
locomotion_state_name(Render::Creature::MovementAnimationState state) noexcept -> const
    char*;
[[nodiscard]] auto
animation_state_name(Render::Creature::AnimationStateId state) noexcept -> const char*;

enum class SoldierCullReason : std::uint8_t {
  None = 0,
  Frustum,
  Fog,
  Distance,
  LensGap,
};

[[nodiscard]] auto soldier_cull_reason_name(SoldierCullReason reason) noexcept -> const
    char*;

enum class SoldierVisualState : std::uint8_t {
  Idle = 0,
  Walk,
  Run,
  Attack,
  Hold,
  HitReaction,
  Dying,
  Dead,
};

[[nodiscard]] auto soldier_visual_state_name(SoldierVisualState state) noexcept -> const
    char*;

struct UnitAnimationDebugSample {
  std::uint32_t entity_id{0U};
  float sample_time{0.0F};
  Render::GL::CombatAnimPhase combat_phase{Render::GL::CombatAnimPhase::Idle};
  float combat_phase_progress{0.0F};
  float attack_phase{0.0F};
  std::uint8_t attack_variant{0U};
  bool is_attacking{false};
  bool is_in_melee_lock{false};
  Render::Creature::MovementAnimationState locomotion_state{
      Render::Creature::MovementAnimationState::Idle};
  std::uint64_t attack_target_id{0U};
  bool attack_from_combat_state{false};
  bool attack_from_melee_lock{false};
  bool elephant_attack_override{false};
};

struct SubmittedBodyPose {
  float body_up_y{1.0F};
  float max_arm_reach{0.0F};

  QVector3D pelvis_world{};
  QVector3D hand_l_world{};
  QVector3D hand_r_world{};
  QVector3D foot_l_world{};
  QVector3D foot_r_world{};
  float pelvis_yaw_degrees{0.0F};
  float torso_yaw_degrees{0.0F};
  bool joints_valid{false};
};

struct SoldierAnimationDebugSample {
  int soldier_index{0};
  float sample_time{0.0F};
  Render::GL::CombatAnimPhase combat_phase{Render::GL::CombatAnimPhase::Idle};
  float combat_phase_progress{0.0F};
  float attack_phase{0.0F};
  std::uint8_t attack_variant{0U};
  bool is_attacking{false};
  bool attack_is_melee{false};
  bool is_hit_reacting{false};
  Engine::Core::HitReactionKind hit_reaction_kind{
      Engine::Core::HitReactionKind::Flinch};

  bool is_swing_recoiling{false};
  bool is_in_melee_lock{false};
  bool transient_recovery_override{false};
  Render::Creature::MovementAnimationState locomotion_state{
      Render::Creature::MovementAnimationState::Idle};
  Render::Creature::AnimationStateId animation_state{
      Render::Creature::AnimationStateId::Idle};
  std::optional<std::uint16_t> animation_clip;
  std::optional<std::uint16_t> upper_body_clip;
  float upper_body_weight{0.0F};
  std::uint8_t lod{0U};
  SoldierCullReason cull_reason{SoldierCullReason::None};
  SoldierVisualState visual_state{SoldierVisualState::Idle};

  QVector3D root_position{};
  float root_yaw_degrees{0.0F};
  float root_up_y{1.0F};
  float root_scale_y{1.0F};
  float root_tilt_degrees{0.0F};
  float locomotion_blend{0.0F};
  float locomotion_presence{0.0F};
  float cycle_phase{0.0F};

  float travel_alignment{1.0F};
  float travel_lateral_share{0.0F};

  float action_link_weight{0.0F};
  bool persistent_valid{false};
  float persistent_last_sample_time{0.0F};
  float hit_reaction_tilt_degrees{0.0F};
  bool combat_ready_stance{false};

  float submitted_body_up_y{1.0F};
  float submitted_body_tilt_degrees{0.0F};
  float submitted_max_arm_reach{0.0F};
  bool submitted_body_pose_valid{false};

  QVector3D pelvis_world{};
  QVector3D hand_l_world{};
  QVector3D hand_r_world{};
  QVector3D foot_l_world{};
  QVector3D foot_r_world{};
  float pelvis_yaw_degrees{0.0F};
  float torso_yaw_degrees{0.0F};
  bool joint_sample_valid{false};
  bool visual_state_changed{false};
  bool movement_state_changed{false};
  bool variant_changed{false};
  bool lod_changed{false};
  bool attack_phase_reset{false};
  bool churn_flagged{false};
  std::uint32_t transitions_last_second{0U};
};

struct CombatAnimationDebugUnit {
  UnitAnimationDebugSample unit{};
  std::vector<SoldierAnimationDebugSample> soldiers;
  std::uint32_t flagged_soldiers{0U};
};

class CombatAnimationDiagnostics {
public:
  [[nodiscard]] static auto instance() -> CombatAnimationDiagnostics&;

  void set_enabled(bool enabled);
  [[nodiscard]] auto enabled() const noexcept -> bool { return m_enabled; }

  void set_logging_enabled(bool enabled);
  [[nodiscard]] auto logging_enabled() const noexcept -> bool {
    return m_logging_enabled;
  }

  void begin_frame(std::uint64_t frame_index);

  void record_unit_sample(const UnitAnimationDebugSample& sample);
  void record_soldier_sample(std::uint32_t entity_id,
                             const SoldierAnimationDebugSample& sample);
  void record_submitted_body_pose(std::uint32_t entity_id,
                                  std::uint16_t soldier_index,
                                  float body_up_y,
                                  float max_arm_reach);
  void record_submitted_body_pose(std::uint32_t entity_id,
                                  std::uint16_t soldier_index,
                                  const SubmittedBodyPose& pose);

  void record_unit_cull(std::uint32_t entity_id, SoldierCullReason reason);
  [[nodiscard]] auto
  unit_cull_reason(std::uint32_t entity_id) const noexcept -> SoldierCullReason;

  void record_mode_indicator(std::uint32_t entity_id);
  [[nodiscard]] auto
  mode_indicator_submitted(std::uint32_t entity_id) const noexcept -> bool;

  [[nodiscard]] auto
  find_unit(std::uint32_t entity_id) const -> const CombatAnimationDebugUnit*;
  [[nodiscard]] auto units() const noexcept
      -> const std::unordered_map<std::uint32_t, CombatAnimationDebugUnit>& {
    return m_units;
  }
  [[nodiscard]] auto flagged_unit_count() const noexcept -> std::size_t;

private:
  struct SoldierTracker {
    float last_time{0.0F};
    float last_attack_phase{0.0F};
    bool last_attack_is_melee{false};
    std::uint8_t last_attack_variant{0U};
    std::uint8_t last_lod{0U};
    Render::Creature::MovementAnimationState last_locomotion{
        Render::Creature::MovementAnimationState::Idle};
    SoldierVisualState last_visual_state{SoldierVisualState::Idle};
    bool has_previous{false};
    std::vector<float> transition_times{};
    std::vector<SoldierVisualState> transition_states{};
    std::uint64_t last_logged_frame{0U};
  };

  struct SoldierKey {
    std::uint32_t entity_id{0U};
    std::uint16_t soldier_index{0U};

    auto operator==(const SoldierKey& other) const noexcept -> bool {
      return entity_id == other.entity_id && soldier_index == other.soldier_index;
    }
  };

  struct SoldierKeyHash {
    auto operator()(const SoldierKey& key) const noexcept -> std::size_t {
      return (static_cast<std::size_t>(key.entity_id) << 16U) ^
             static_cast<std::size_t>(key.soldier_index);
    }
  };

  CombatAnimationDiagnostics() = default;

  [[nodiscard]] auto active() const noexcept -> bool {
    return m_enabled || m_logging_enabled;
  }

  bool m_enabled{false};
  bool m_logging_enabled{false};
  std::uint64_t m_frame_index{0U};
  std::unordered_map<std::uint32_t, CombatAnimationDebugUnit> m_units{};
  std::unordered_set<std::uint32_t> m_mode_indicator_entities{};
  std::unordered_map<std::uint32_t, SoldierCullReason> m_unit_cull_reasons{};
  std::unordered_map<SoldierKey, SoldierTracker, SoldierKeyHash> m_trackers{};
};

} // namespace Render::Profiling
