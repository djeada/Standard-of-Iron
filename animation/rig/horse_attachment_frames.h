#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include "animation/rig/horse_gait.h"
#include "animation/rig/instance_transform.h"
#include "animation/rig/side.h"

namespace Render::GL {

struct HorseAttachmentFrame {
  QVector3D origin{0.0F, 0.0F, 0.0F};
  QVector3D right{1.0F, 0.0F, 0.0F};
  QVector3D up{0.0F, 1.0F, 0.0F};
  QVector3D forward{0.0F, 0.0F, 1.0F};

  auto make_local_transform(const QMatrix4x4& parent,
                            const QVector3D& local_offset,
                            float uniform_scale) const -> QMatrix4x4 {
    return make_basis_attachment_transform(
        parent, origin, right, up, forward, local_offset, uniform_scale);
  }
};

struct HorseBodyFrames {
  HorseAttachmentFrame head{};
  HorseAttachmentFrame neck_base{};
  HorseAttachmentFrame withers{};
  HorseAttachmentFrame back_center{};
  HorseAttachmentFrame croup{};
  HorseAttachmentFrame chest{};
  HorseAttachmentFrame barrel{};
  HorseAttachmentFrame rump{};
  HorseAttachmentFrame tail_base{};
  HorseAttachmentFrame muzzle{};
};

struct MountedAttachmentFrame {
  QVector3D saddle_center;
  QVector3D seat_position;
  QVector3D seat_forward;
  QVector3D seat_right;
  QVector3D seat_up;

  QVector3D stirrup_attach_left;
  QVector3D stirrup_attach_right;
  QVector3D stirrup_bottom_left;
  QVector3D stirrup_bottom_right;

  QVector3D rein_bit_left;
  QVector3D rein_bit_right;
  QVector3D bridle_base;
  QVector3D ground_offset;
  auto stirrup_attach(Side side) const -> const QVector3D&;
  auto stirrup_bottom(Side side) const -> const QVector3D&;
};

struct ReinState {
  float slack = 0.0F;
  float tension = 0.0F;
};

// What a horse's body does, and how far through it is.
struct HorseClipMoment {
  GaitType gait{GaitType::IDLE};
  bool fighting{false};
  // The gallop stretched over a leap: its legs follow the flight and not the ground.
  bool leaping{false};
  float phase{0.0F};
};

struct HorseMotionSample {
  HorseGait gait{};
  GaitType gait_type{GaitType::IDLE};
  GaitType playback_gait_type{GaitType::IDLE};
  float phase = 0.0F;
  float bob = 0.0F;
  bool is_moving = false;
  bool is_fighting = false;
  bool is_leaping = false;
  float rider_intensity = 0.0F;
  float turn_amount = 0.0F;
  float stop_intent = 0.0F;
  float body_sway = 0.0F;
  float body_pitch = 0.0F;
  float head_nod = 0.0F;
  float head_lateral = 0.0F;
  float spine_flex = 0.0F;
  // The clip the body is on its way out of, and how much of it still shows.
  HorseClipMoment outgoing{};
  float outgoing_weight = 0.0F;

  [[nodiscard]] auto clip() const -> HorseClipMoment {
    return {.gait = playback_gait_type,
            .fighting = is_fighting,
            .leaping = is_leaping,
            .phase = phase};
  }
};

} // namespace Render::GL
