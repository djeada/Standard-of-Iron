#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "pose_manifest.h"
#include "rig/humanoid_rig_metrics.h"

namespace Animation {

enum class HumanoidShowcaseMove : std::uint8_t {
  None = 0,
  Jump,
  FrontFlip,
  Handstand,
  SideAerial,
  SwordFlourish,
  SpearThrow,
  RestSit,
  RestSitKnees,
  RestKneel,
  RestSitDown,
  RestSitKneesDown,
  TauntDismissive,
  TauntCynical,
  GestureTalk,
  GesturePoint,
  GestureShrug,
  GestureNod,
  GestureCrossed,
  GestureSalute,
  GestureChin,
  GestureOpen,
  GestureRead,
  GesturePresent,
  GestureRecoil,
  Row,
  RowRest,
  SpectateWatch,
  SpectateTalk,
  SpectateClap,
  SpectateJeer,
  SpectateRise,
  SpectateCheer,
  SpectateFist,
  Count
};

[[nodiscard]] constexpr auto
humanoid_showcase_move_is_taunt(HumanoidShowcaseMove move) noexcept -> bool {
  return move == HumanoidShowcaseMove::TauntDismissive ||
         move == HumanoidShowcaseMove::TauntCynical;
}

[[nodiscard]] constexpr auto
humanoid_showcase_move_is_gesture(HumanoidShowcaseMove move) noexcept -> bool {
  return move >= HumanoidShowcaseMove::GestureTalk &&
         move <= HumanoidShowcaseMove::GestureRecoil;
}

[[nodiscard]] constexpr auto
humanoid_showcase_move_is_rowing(HumanoidShowcaseMove move) noexcept -> bool {
  return move == HumanoidShowcaseMove::Row || move == HumanoidShowcaseMove::RowRest;
}

// Everything a spectator goes on doing, which leaves out getting up from his seat.
[[nodiscard]] constexpr auto
humanoid_showcase_move_is_spectating(HumanoidShowcaseMove move) noexcept -> bool {
  return move >= HumanoidShowcaseMove::SpectateWatch &&
         move <= HumanoidShowcaseMove::SpectateFist &&
         move != HumanoidShowcaseMove::SpectateRise;
}

[[nodiscard]] constexpr auto
humanoid_showcase_move_is_resting(HumanoidShowcaseMove move) noexcept -> bool {
  return move == HumanoidShowcaseMove::RestSit ||
         move == HumanoidShowcaseMove::RestSitKnees ||
         move == HumanoidShowcaseMove::RestKneel ||
         move == HumanoidShowcaseMove::RestSitDown ||
         move == HumanoidShowcaseMove::RestSitKneesDown;
}

inline constexpr std::size_t k_humanoid_showcase_move_count =
    static_cast<std::size_t>(HumanoidShowcaseMove::Count);

using HumanoidShowcaseRig = PoseFk::HumanoidRigMetrics;

struct HumanoidShowcasePoseInputs {
  HumanoidShowcaseMove move{HumanoidShowcaseMove::None};
  float phase{0.0F};
  float height_scale{1.0F};
  HumanoidShowcaseRig rig{};
};

struct HumanoidShowcasePoseSample : HumanoidJoints {
  bool active{false};
  PoseVec3 grip_axis_r{};
  bool has_grip_axis{false};
};

[[nodiscard]] auto
humanoid_showcase_move_name(HumanoidShowcaseMove move) noexcept -> std::string_view;

[[nodiscard]] auto humanoid_showcase_move_from_name(std::string_view name) noexcept
    -> HumanoidShowcaseMove;

[[nodiscard]] auto
humanoid_showcase_move_duration(HumanoidShowcaseMove move) noexcept -> float;

[[nodiscard]] auto
humanoid_showcase_move_frames(HumanoidShowcaseMove move) noexcept -> std::uint32_t;

[[nodiscard]] auto humanoid_showcase_root_travel(HumanoidShowcaseMove move,
                                                 float phase) noexcept -> PoseVec3;

[[nodiscard]] auto
humanoid_showcase_release_phase(HumanoidShowcaseMove move) noexcept -> float;

[[nodiscard]] auto resolve_humanoid_showcase_pose(
    const HumanoidShowcasePoseInputs& inputs) noexcept -> HumanoidShowcasePoseSample;

} // namespace Animation
