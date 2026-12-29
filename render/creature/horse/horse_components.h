#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "animation/rig/horse_attachment_frames.h"
#include "animation/rig/horse_gait.h"
#include "animation/transition_manifest.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/quadruped/turn_watch.h"

namespace Render::Creature {

struct HorseAnimationStateComponent {
  Render::GL::GaitType current_gait{Render::GL::GaitType::IDLE};
  Render::GL::GaitType target_gait{Render::GL::GaitType::IDLE};
  float gait_transition_progress{1.0F};
  float transition_start_time{0.0F};
  float idle_bob_intensity{1.0F};
  Render::GL::HorseGait transition_source{};
  bool transition_source_valid{false};
  bool transition_has_motion{false};
  float locomotion_phase{0.0F};
  float locomotion_phase_time{0.0F};
  bool locomotion_phase_valid{false};
  Render::GL::HorseClipMoment shown_clip{};
  Render::GL::HorseClipMoment outgoing_clip{};
  float clip_shown_at{-1.0F};
  float clip_changed_at{-1.0F};
  Animation::ClipFade clip_fade{};
  Quadruped::TurnWatch turn;
};

// A company of riders is one entity with a horse under every soldier, and each
// horse keeps a gait of its own. With one state between them, a single rider
// still on the move set every horse of the company trotting where it stood.
struct HorseCompanyAnimationStateComponent {
  std::vector<HorseAnimationStateComponent> horses;

  [[nodiscard]] auto horse(std::size_t soldier) -> HorseAnimationStateComponent& {
    if (soldier >= horses.size()) {
      horses.resize(soldier + 1U);
    }
    return horses[soldier];
  }
};

struct HorseAnatomyComponent {
  Render::GL::HorseProfile profile{};
  Render::GL::MountedAttachmentFrame mount_frame{};
  std::uint32_t seed{0};
  QVector3D leather_base{};
  QVector3D cloth_base{};
  bool baked{false};
};

} // namespace Render::Creature
