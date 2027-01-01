#include "app/commander/commander_camera_clearance.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "app/commander/commander_camera_rig.h"
#include "game/commander/commander_heading.h"
#include "game/core/commander_flight.h"
#include "game/map/terrain_service.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/navigation/led_ground.h"

namespace App::Core {
namespace {

using Obstruction = Game::Systems::CameraObstructionField;
using Course = CommanderCameraClearance::Course;

constexpr float k_ceiling_omega = 10.0F;
// Within the clearance kept over the ground, so the eye may take its time.
constexpr float k_eye_lift_slack = 0.35F;
constexpr float k_foreseen_turn_max = 45.0F * Game::Commander::k_degrees_to_radians;
// Drawn in to his back, the lens rises to look over his shoulder.
constexpr float k_retracted_rise = 0.50F;

constexpr float k_camera_body_radius = CommanderCameraClearance::k_body_radius;

constexpr float k_camera_min_boom = 0.55F;
constexpr float k_camera_boom_backoff = 0.06F;

constexpr float k_camera_terrain_clearance = 0.55F;

constexpr int k_camera_terrain_samples = 8;
constexpr float k_camera_terrain_max_lift = 2.5F;

// Visits the ground under the boom from `pivot` to `eye`. `rise` is how much
// higher the eye would have to be for its line to clear the ground there.
template <typename Visit>
void for_each_ground_rise(const CommanderCameraInputs& inputs,
                          const QVector3D& pivot,
                          const QVector3D& eye,
                          Visit&& visit) {
  if (inputs.terrain == nullptr || !inputs.terrain->is_initialized()) {
    return;
  }
  QVector3D const boom = eye - pivot;
  for (int sample = 1; sample <= k_camera_terrain_samples; ++sample) {
    float const along =
        static_cast<float>(sample) / static_cast<float>(k_camera_terrain_samples);
    QVector3D const point = pivot + (boom * along);
    float const ground =
        inputs.terrain->resolve_surface_world_y(point.x(), point.z(), 0.0F, point.y());
    visit(along, ((ground + k_camera_terrain_clearance) - point.y()) / along);
  }
}

// How much of the boom can stay when the ground behind him rises further than
// the eye may be lifted. It shrinks from the whole boom as the ground rises and
// never jumps to where the ground first gets in the way.
auto terrain_clear_share(const CommanderCameraInputs& inputs,
                         const QVector3D& pivot,
                         const QVector3D& eye) -> float {
  constexpr float k_sample_share = 1.0F / static_cast<float>(k_camera_terrain_samples);
  float share = 1.0F;
  for_each_ground_rise(inputs, pivot, eye, [&share](float along, float rise) {
    if (rise > k_camera_terrain_max_lift) {
      share = std::min(
          share, std::max(k_camera_terrain_max_lift / rise, along - k_sample_share));
    }
  });
  return share;
}

// How far the eye must rise for the boom from `pivot` to clear the ground under it.
auto ground_rise(const CommanderCameraInputs& inputs,
                 const QVector3D& pivot,
                 const QVector3D& eye) -> float {
  float highest = 0.0F;
  for_each_ground_rise(inputs, pivot, eye, [&highest](float, float rise) {
    highest = std::max(highest, rise);
  });
  return highest;
}

// How much higher he is in that time. The ground `below` him ends the fall.
auto flown(float speed, float below, float seconds) -> float {
  float const drop = 0.5F * Game::Commander::flight_gravity(speed) * seconds * seconds;
  return std::max((speed * seconds) - drop, -below);
}

// The highest the lens may stand under the roof he is under, or under the one he
// has just stepped out from.
auto lid_over(const Obstruction& obstruction,
              const QVector3D& pivot,
              const QVector3D& eye) -> std::optional<float> {
  constexpr float k_clearance = 0.06F;
  auto ceiling = Game::Systems::camera_ceiling_over(obstruction, pivot);
  if (auto const behind = Game::Systems::camera_ceiling_over(
          obstruction, QVector3D(eye.x(), pivot.y(), eye.z()))) {
    ceiling = std::min(ceiling.value_or(*behind), *behind);
  }
  if (!ceiling) {
    return std::nullopt;
  }
  return *ceiling - k_camera_body_radius - k_clearance;
}

// The line from his shoulders back to the lens. Drawn in close behind him, the
// lens rises to look over his shoulder, under any roof.
struct Boom {
  QVector3D pivot;
  QVector3D eye;
  std::optional<float> lid;

  [[nodiscard]] auto rise(float share) const -> float {
    float const wanted = k_retracted_rise * (1.0F - share);
    return lid ? std::min(wanted,
                          std::max(0.0F, *lid - std::lerp(pivot.y(), eye.y(), share)))
               : wanted;
  }

  [[nodiscard]] auto eye_at(float share) const -> QVector3D {
    return pivot + ((eye - pivot) * share) + QVector3D(0.0F, rise(share), 0.0F);
  }

  // The boom after he has gone `travel` further and the view has turned by `turn`.
  [[nodiscard]] auto moved(const QVector3D& travel, float turn) const -> Boom {
    QVector3D const line = eye - pivot;
    float const cosine = std::cos(turn);
    float const sine = std::sin(turn);
    QVector3D const to = pivot + travel;
    return {.pivot = to,
            .eye = to + QVector3D((line.x() * cosine) + (line.z() * sine),
                                  line.y(),
                                  (line.z() * cosine) - (line.x() * sine)),
            .lid = lid};
  }
};

auto stepped_out(const Obstruction& obstruction,
                 const QVector3D& pivot,
                 const QVector3D& eye) -> QVector3D;

// How much of the boom to keep: just short of what stands in its way, and less
// until the lens has room for its own body.
auto open_share(const Obstruction& obstruction,
                const Boom& boom,
                float clear,
                float shortest) -> float {
  constexpr int k_steps = 12;
  float const longest =
      clear < 1.0F ? std::clamp(clear - k_camera_boom_backoff, shortest, 1.0F) : 1.0F;
  auto const has_room = [&](float share) {
    return Game::Systems::camera_body_clearance(obstruction, boom.eye_at(share)) >=
           k_camera_body_radius;
  };
  if (has_room(longest)) {
    return longest;
  }
  float const stride = (longest - shortest) / static_cast<float>(k_steps);
  for (int step = 1; step <= k_steps; ++step) {
    float const share = longest - (stride * static_cast<float>(step));
    if (has_room(share)) {
      return last_that_holds(share, share + stride, has_room);
    }
  }
  // He stands closer to a wall than the lens may. Drawn in to him it would touch that
  // wall just the same, so it stays out if a step off the wall is enough.
  QVector3D const beside = stepped_out(obstruction, boom.pivot, boom.eye_at(longest));
  bool const free_there = Game::Systems::camera_body_clearance(obstruction, beside) >=
                              k_camera_body_radius - 0.01F &&
                          Game::Systems::camera_boom_clear_fraction(
                              obstruction, boom.pivot, beside) >= 1.0F;
  return free_there ? longest : shortest;
}

// Moves a lens that still touches something out of it, without leaving him any
// further behind if there is room that close.
auto stepped_out(const Obstruction& obstruction,
                 const QVector3D& pivot,
                 const QVector3D& eye) -> QVector3D {
  if (Game::Systems::camera_body_clearance(obstruction, eye) >= k_camera_body_radius) {
    return eye;
  }
  QVector3D const pushed = Game::Systems::camera_depenetrated_point(obstruction, eye);
  float const before = std::hypot(eye.x() - pivot.x(), eye.z() - pivot.z());
  float const push_x = pushed.x() - pivot.x();
  float const push_z = pushed.z() - pivot.z();
  float const after = std::hypot(push_x, push_z);
  if (after <= before || after <= 1.0e-4F) {
    return pushed;
  }
  float const shrink = before / after;
  QVector3D const capped(
      pivot.x() + (push_x * shrink), pushed.y(), pivot.z() + (push_z * shrink));
  bool const room = Game::Systems::camera_body_clearance(obstruction, capped) >=
                        k_camera_body_radius ||
                    Game::Systems::camera_body_clearance(obstruction, pivot) < 0.0F;
  return room ? capped : pushed;
}

// Predict the same path for retraction and lifting. Only the time changes
// between samples, so resolve the ground and the first wall once per frame.
class BoomPath {
public:
  BoomPath(const Boom& boom,
           const Obstruction& obstruction,
           const CommanderCameraInputs& inputs,
           const Course& course)
      : m_boom(boom)
      , m_course(course)
      , m_airborne(inputs.airborne)
      , m_onward(course.velocity * k_foresight_seconds) {
    if (m_airborne) {
      m_onward.setY(0.0F);
    }
    m_way = Game::Systems::building_clear_fraction(
        obstruction, boom.pivot, boom.pivot + m_onward);
    if (m_airborne) {
      const auto& feet = inputs.commander_position;
      m_below = feet.y() - Game::Systems::LedGround::contact(
                               feet.x() + (m_onward.x() * m_way),
                               feet.z() + (m_onward.z() * m_way),
                               Game::Systems::LedGround::k_body_radius,
                               feet.y())
                               .support;
    }
  }

  [[nodiscard]] auto at(float seconds) const -> Boom {
    QVector3D travel = m_onward * std::min(m_way, seconds / k_foresight_seconds);
    if (m_airborne) {
      travel.setY(flown(m_course.velocity.y(), m_below, seconds));
    }
    const float turn = m_course.turn * seconds;
    return m_boom.moved(travel,
                        std::clamp(turn, -k_foreseen_turn_max, k_foreseen_turn_max));
  }

private:
  const Boom& m_boom;
  const Course& m_course;
  bool m_airborne;
  QVector3D m_onward;
  float m_way{};
  float m_below{};
};

} // namespace

auto CommanderCameraClearance::swing_room(const Obstruction& obstruction,
                                          const QVector3D& pivot,
                                          const QVector3D& eye) -> float {
  const float clear =
      Game::Systems::camera_boom_clear_fraction(obstruction, pivot, eye);
  return open_share(obstruction, {.pivot = pivot, .eye = eye}, clear, 0.0F);
}

auto CommanderCameraClearance::resolve(const Obstruction& obstruction,
                                       const CommanderCameraInputs& inputs,
                                       const Course& course,
                                       bool first_frame,
                                       CommanderCameraTrace& frame) -> float {
  // Under an arcade the lens comes down to his shoulder and looks along the
  // walk with him. Above the ceiling it would see only the roof he is under.
  Boom boom{.pivot = frame.pivot,
            .eye = frame.eye_unconstrained,
            .lid = lid_over(obstruction, frame.pivot, frame.eye_unconstrained)};
  m_ceiling_drop.pull(boom.lid ? std::max(0.0F, boom.eye.y() - *boom.lid) : 0.0F,
                      k_ceiling_omega,
                      inputs.dt);
  m_ceiling_drop.value = std::max(m_ceiling_drop.value, 0.0F);
  boom.eye.setY(boom.eye.y() - m_ceiling_drop.value);
  frame.eye_unconstrained = boom.eye;

  float const length = (boom.eye - boom.pivot).length();
  float const shortest = length > k_camera_min_boom ? k_camera_min_boom / length : 1.0F;
  frame.boom_unconstrained = length;
  frame.terrain_clear_fraction = terrain_clear_share(inputs, boom.pivot, boom.eye);
  frame.boom_clear_fraction = std::min(
      Game::Systems::camera_boom_clear_fraction(obstruction, boom.pivot, boom.eye),
      frame.terrain_clear_fraction);
  const BoomPath path(boom, obstruction, inputs, course);
  float const open = open_share(obstruction, boom, frame.boom_clear_fraction, shortest);
  if (first_frame) {
    m_boom_share.value = open;
  }
  // In before a corner gets between them, and never beyond the room there is.
  // Climbing over an edge he is foreseen inside the stone, where no boom has room. He
  // never gets there, so it says nothing.
  constexpr float k_in_the_stone = 0.06F;
  auto const room = foresee(open, [&](float seconds) {
    Boom const later = path.at(seconds);
    float const clear =
        Game::Systems::camera_boom_clear_fraction(obstruction, later.pivot, later.eye);
    return clear < k_in_the_stone ? open
                                  : open_share(obstruction, later, clear, shortest);
  });

  keep_ahead(m_boom_share, Gives::Down, 0.0F, room, inputs.dt);
  frame.eye_resolved = stepped_out(
      obstruction,
      boom.pivot,
      Game::Systems::camera_round_trunks(obstruction, boom.eye_at(m_boom_share.value)));

  // Up in time to see over what is low. There is no looking over what stands between
  // him and the street when he is under a roof.
  auto const rise_over = [&](const QVector3D& pivot, const QVector3D& eye) {
    return boom.lid ? 0.0F
                    : Game::Systems::camera_look_over_rise(obstruction, pivot, eye);
  };
  float const ground =
      boom.lid ? 0.0F : ground_rise(inputs, boom.pivot, frame.eye_resolved);
  auto const lift =
      foresee(std::max(std::min(ground, k_camera_terrain_max_lift),
                       rise_over(boom.pivot, frame.eye_resolved)),
              [&](float seconds) {
                Boom const later = path.at(seconds);
                return rise_over(later.pivot, later.eye_at(m_boom_share.value));
              });
  keep_ahead(m_eye_lift, Gives::Up, k_eye_lift_slack, lift, inputs.dt);
  frame.eye_resolved.setY(frame.eye_resolved.y() + m_eye_lift.value);
  frame.occlusion_fraction = m_boom_share.value;
  frame.eye_lift = m_eye_lift.value;
  frame.boom_resolved = (frame.eye_resolved - frame.pivot).length();
  frame.eye_clearance =
      Game::Systems::camera_body_clearance(obstruction, frame.eye_resolved);
  frame.sight_line_clear = ground <= k_camera_terrain_max_lift &&
                           Game::Systems::camera_boom_clear_fraction(
                               obstruction, frame.pivot, frame.eye_resolved) >= 1.0F;
  return boom.rise(m_boom_share.value);
}

} // namespace App::Core
