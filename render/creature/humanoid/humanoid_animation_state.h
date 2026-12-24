#pragma once

#include <cstdint>
#include <optional>

#include "animation/ambient_pose_manifest.h"
#include "animation/playback_manifest.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/combat_visual_state.h"
#include "render/creature/humanoid/runtime/combat_root_smoothing.h"
#include "render/creature/pipeline/humanoid_transition_continuity.h"

namespace Render::Creature {

struct HumanoidAnimationStateComponent {
  float idle_duration{0.0F};
  float last_sample_time{0.0F};
  bool initialized{false};

  Animation::HumanoidLocomotionPersistentState locomotion{};

  float guard_pose_progress{0.0F};
  float hold_pose_progress{0.0F};
  float shell_pose_progress{0.0F};
  Animation::HumanoidAmbientRuntimeState ambient_idle{};
  Animation::HumanoidConstructionTransitionState construction_transition{};
  CombatVisualPersistentState combat_visual{};
  std::optional<Render::Humanoid::CombatRootMemory> combat_root{};

  Pipeline::HumanoidTransitionMemory transition{};
  // How far he leaned with a dive or a hillside when he was drawn last.
  float lean_degrees{0.0F};
  float lean_time{0.0F};

  Pipeline::HumanoidOverlayMemory overlay{};
  Pipeline::HumanoidFullBodyMemory full_body{};
};

} // namespace Render::Creature
