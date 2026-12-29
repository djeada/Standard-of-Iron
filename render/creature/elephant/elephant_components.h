#pragma once

#include <cstdint>

#include "animation/transition_manifest.h"
#include "render/creature/elephant/dimensions.h"
#include "render/creature/elephant/runtime/gait_state.h"
#include "render/creature/quadruped/turn_watch.h"
#include "render/creature/render_request.h"

namespace Render::Creature {

struct ElephantAnimationStateComponent {
  Render::GL::ElephantGaitState gait_state{};
  float locomotion_phase{0.0F};
  float locomotion_phase_time{0.0F};
  bool locomotion_phase_valid{false};
  Quadruped::TurnWatch turn;
  bool pivoting{false};
  AnimationStateId clip_state{AnimationStateId::Idle};
  float clip_phase{0.0F};
  AnimationStateId outgoing_state{AnimationStateId::Idle};
  float outgoing_phase{0.0F};
  Animation::ClipFade clip_fade{};
  float clip_time{-1.0F};
  bool clip_valid{false};
};

struct ElephantAnatomyComponent {
  Render::GL::ElephantProfile profile{};
  Render::GL::HowdahAttachmentFrame howdah_frame{};
  std::uint32_t seed{0};
  bool baked{false};
};

} // namespace Render::Creature
