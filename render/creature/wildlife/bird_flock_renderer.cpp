#include "render/creature/wildlife/bird_flock_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "game/wildlife/bird_flock.h"
#include "render/creature/wildlife/bird_mesh.h"
#include "render/frame/submission_visibility.h"
#include "render/frame/submitter.h"
#include "scene/camera.h"

namespace Render::GL::Wildlife {

namespace {

constexpr float k_two_pi = 6.28318530718F;
constexpr float k_degrees_per_radian = 57.2957795F;
constexpr float k_cull_radius = 0.6F;

constexpr float k_far_distance_sq = 100.0F * 100.0F;
constexpr float k_near_cutoff_distance_sq = 3.0F * 3.0F;

constexpr float k_bird_scale = 1.65F;

constexpr QVector3D k_shoulder{0.017F, 0.010F, 0.012F};

constexpr float k_forearm_shade = 0.88F;
constexpr float k_hand_shade = 0.70F;

// How a bird holds its wings, in degrees; positive raises a wing or sweeps it back.
struct WingPose {
  float shoulder;
  float wrist;
  float sweep;
  float wrist_sweep;
  float span;
  float pitch;
  float heave;
};

auto smooth_step(float edge0, float edge1, float value) -> float {
  float const t = std::clamp((value - edge0) / (edge1 - edge0), 0.0F, 1.0F);
  return t * t * (3.0F - (2.0F * t));
}

auto plumage_for(std::uint16_t flock, std::uint8_t tint) -> QVector3D {
  QVector3D base;
  switch (flock % 3U) {
  case 0U:
    base = QVector3D(0.200F, 0.210F, 0.235F);
    break;
  case 1U:
    base = QVector3D(0.300F, 0.230F, 0.160F);
    break;
  default:
    base = QVector3D(0.430F, 0.415F, 0.395F);
    break;
  }
  float const jitter = 0.92F + (0.08F * static_cast<float>(tint % 3U));
  return base * jitter;
}

auto wing_pose_of(const Game::Wildlife::Bird& bird) -> WingPose {
  constexpr float k_beat_skew = 0.10F;
  float const cycle =
      (bird.phase + (k_beat_skew * std::sin(bird.phase * k_two_pi))) * k_two_pi;
  float const beat = std::sin(cycle);

  if (bird.behavior == Game::Wildlife::Behavior::Graze) {
    return {.shoulder = 1.0F + (beat * 3.0F),
            .wrist = 0.0F,
            .sweep = 72.0F,
            .wrist_sweep = 12.0F,
            .span = 0.62F,
            .pitch = -13.0F,
            .heave = 0.0F};
  }

  float const hold = smooth_step(0.52F, 0.66F, bird.glide) *
                     (1.0F - smooth_step(0.86F, 0.97F, bird.glide));
  float const effort = 1.0F - (0.92F * hold);
  // The wrist folds as the wing is lifted and snaps flat for the downstroke.
  float const lifting = std::cos(cycle);
  return {.shoulder = 8.0F + (6.0F * hold) + (beat * 42.0F * effort),
          .wrist = -6.0F - ((12.0F + (26.0F * lifting)) * effort),
          .sweep = 6.0F + (8.0F * lifting * effort),
          .wrist_sweep = 10.0F + (14.0F * lifting * effort),
          .span = 1.0F,
          .pitch = 0.0F,
          .heave = -0.010F * beat * effort};
}

void draw_wing(ISubmitter& out,
               const QMatrix4x4& model,
               const WingPose& pose,
               float side,
               const QVector3D& plumage) {
  QMatrix4x4 wing = model;
  wing.translate(side * k_shoulder.x(), k_shoulder.y(), k_shoulder.z());
  wing.rotate(side * pose.shoulder, 0.0F, 0.0F, 1.0F);
  wing.rotate(side * pose.sweep, 0.0F, 1.0F, 0.0F);
  if (side < 0.0F) {
    wing.rotate(180.0F, 0.0F, 0.0F, 1.0F);
  }
  wing.scale(pose.span, 1.0F, 1.0F);
  out.mesh(Render::Wildlife::bird_forearm_mesh(), wing, plumage * k_forearm_shade);

  wing.translate(Render::Wildlife::k_bird_forearm_span, 0.0F, 0.0F);
  wing.rotate(side * pose.wrist, 0.0F, 0.0F, 1.0F);
  // The half turn left this wing's own y axis pointing down.
  wing.rotate(pose.wrist_sweep, 0.0F, 1.0F, 0.0F);
  out.mesh(Render::Wildlife::bird_hand_mesh(), wing, plumage * k_hand_shade);
}

} // namespace

auto submit_bird_flocks(const Render::WorldView& world,
                        ISubmitter& out,
                        const SubmissionVisibilityPolicy* visibility,
                        const Camera* camera) -> BirdFlockSubmitStats {
  BirdFlockSubmitStats stats;

  const auto* flocks = world.birds();
  const auto frame = flocks != nullptr ? flocks->frame() : nullptr;
  if (frame == nullptr || frame->birds.empty()) {
    return stats;
  }

  QVector3D const camera_position =
      camera != nullptr ? camera->get_position() : QVector3D();

  for (const auto& bird : frame->birds) {
    stats.considered += 1U;

    QVector3D const position(bird.x, bird.y, bird.z);
    float distance_sq = 0.0F;
    if (camera != nullptr) {
      float const dx = position.x() - camera_position.x();
      float const dy = position.y() - camera_position.y();
      float const dz = position.z() - camera_position.z();
      distance_sq = (dx * dx) + (dy * dy) + (dz * dz);
      if (distance_sq > k_far_distance_sq) {
        continue;
      }
      if (distance_sq < k_near_cutoff_distance_sq) {
        continue;
      }
    }

    if (visibility != nullptr &&
        !visibility->accepts_sphere(
            position, k_cull_radius, SubmissionFogMode::VisibleOnly)) {
      continue;
    }

    WingPose const pose = wing_pose_of(bird);

    QMatrix4x4 model;
    model.translate(position);
    model.rotate(bird.yaw * k_degrees_per_radian, 0.0F, 1.0F, 0.0F);
    model.rotate(-bird.bank * k_degrees_per_radian, 0.0F, 0.0F, 1.0F);
    model.rotate(pose.pitch, 1.0F, 0.0F, 0.0F);
    model.scale(k_bird_scale);
    model.translate(0.0F, pose.heave, 0.0F);

    QVector3D const plumage = plumage_for(bird.flock, bird.tint);
    out.mesh(Render::Wildlife::bird_body_mesh(), model, plumage);
    draw_wing(out, model, pose, 1.0F, plumage);
    draw_wing(out, model, pose, -1.0F, plumage);

    stats.submitted += 1U;
  }

  return stats;
}

} // namespace Render::GL::Wildlife
