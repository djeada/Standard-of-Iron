#include "game/commander/commander_motor.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "game/core/commander_ride.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/entity.h"
#include "game/core/simulation_timing.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/rigid_bodies.h"
#include "game/util/planar_math.h"

namespace Game::Commander {

namespace {

auto walkable_point(const Game::Systems::BodyProfile& profile,
                    float x,
                    float z) -> bool {
  return Game::Systems::Walkability::can_stand(QVector3D(x, 0.0F, z), profile);
}

struct GroundMove {
  float x{0.0F};
  float z{0.0F};
  bool moved{false};
};

// What stops a body at a point: how deep it stands in it, how fast that grows,
// and the way out.
struct Face {
  float depth{0.0F};
  float grade{0.0F};
  float out_x{0.0F};
  float out_z{0.0F};
};

constexpr float k_face_skin = 0.004F;

auto face_at(const Game::Systems::BodyProfile& profile, float x, float z) -> Face {
  constexpr float k_probe = 0.04F;
  const auto depth_at = [&profile](float at_x, float at_z) {
    return Game::Systems::Walkability::penetration({at_x, 0.0F, at_z}, profile);
  };
  Face face{.depth = depth_at(x, z)};
  if (face.depth <= 0.0F) {
    return face;
  }
  float const rise_x = depth_at(x + k_probe, z) - depth_at(x - k_probe, z);
  float const rise_z = depth_at(x, z + k_probe) - depth_at(x, z - k_probe);
  float const rise = std::hypot(rise_x, rise_z);
  if (rise > 1.0e-5F) {
    face.grade = rise / (2.0F * k_probe);
    face.out_x = -rise_x / rise;
    face.out_z = -rise_z / rise;
  }
  return face;
}

// The point beside the face he would walk into, pushed straight out of it.
auto pushed_out(const Game::Systems::BodyProfile& profile,
                float x,
                float z) -> std::optional<GroundMove> {
  constexpr int k_passes = 3;
  for (int pass = 0; pass < k_passes; ++pass) {
    Face const face = face_at(profile, x, z);
    if (face.depth <= 0.0F) {
      break;
    }
    if (face.grade <= 0.0F) {
      return std::nullopt;
    }
    // Depth need not grow a metre a metre: a lake's does not near its ends.
    float const travel = (face.depth / std::max(face.grade, 0.5F)) + k_face_skin;
    x += face.out_x * travel;
    z += face.out_z * travel;
  }
  return GroundMove{.x = x, .z = z, .moved = true};
}

// Already standing in something, he may always walk out of it. Left to himself
// he is moved out along the face he stands in, at the pace of his own step.
auto step_out(const Game::Systems::BodyProfile& profile,
              const QVector3D& from,
              const QVector3D& to) -> std::optional<GroundMove> {
  Face const face = face_at(profile, from.x(), from.z());
  if (face.depth <= 0.0F) {
    return std::nullopt;
  }
  if (Game::Systems::Walkability::penetration({to.x(), 0.0F, to.z()}, profile) <
          face.depth - 1.0e-4F &&
      Game::Systems::Walkability::clears_buildings(from, to, profile)) {
    return GroundMove{.x = to.x(), .z = to.z(), .moved = true};
  }
  if (face.grade <= 0.0F) {
    return std::nullopt;
  }
  float const budget =
      std::max(std::hypot(to.x() - from.x(), to.z() - from.z()), 0.02F);
  float const travel = std::min(budget, face.depth + k_face_skin);
  QVector3D const next(from.x() + (face.out_x * travel),
                       from.y(),
                       from.z() + (face.out_z * travel));
  if (!Game::Systems::Walkability::clears_buildings(from, next, profile)) {
    return std::nullopt;
  }
  return GroundMove{.x = next.x(), .z = next.z(), .moved = true};
}

// Nobody walks into the middle of a boulder and stays there. Met nearly head
// on, anything he could pass a pace to one side he goes around, on the side he
// is already leaning to.
auto step_past(const Game::Systems::BodyProfile& profile,
               const QVector3D& from,
               const QVector3D& to) -> std::optional<GroundMove> {
  constexpr std::array<float, 4> k_paces_aside{0.3F, 0.6F, 0.9F, 1.2F};
  constexpr float k_look_ahead = 1.2F;
  constexpr float k_decided_lean = 0.15F;
  constexpr float k_pace_share = 0.85F;
  QVector3D const step(to.x() - from.x(), 0.0F, to.z() - from.z());
  float const length = step.length();
  if (length < 1.0e-4F) {
    return std::nullopt;
  }
  QVector3D const ahead = step / length;
  QVector3D const aside(-ahead.z(), 0.0F, ahead.x());
  Face const face = face_at(profile, to.x(), to.z());
  float const lean = (face.out_x * aside.x()) + (face.out_z * aside.z());
  float const first = lean < 0.0F ? -1.0F : 1.0F;
  QVector3D const start(from.x(), 0.0F, from.z());
  for (float const pace : k_paces_aside) {
    for (float const side : {first, -first}) {
      if (side != first && std::abs(lean) > k_decided_lean) {
        continue;
      }
      QVector3D const lane = start + (aside * (pace * side));
      if (!Game::Systems::Walkability::can_traverse(
              lane, lane + (ahead * k_look_ahead), profile)) {
        continue;
      }
      QVector3D const around = start + (((aside * side) + (ahead * 0.5F)).normalized() *
                                        (length * k_pace_share));
      return pushed_out(profile, around.x(), around.z());
    }
  }
  return std::nullopt;
}

// Among carts and engines a man keeps the berth of his shoulders, and what he rides
// that of its flanks.
auto berth_of(const Game::Systems::BodyProfile& profile) -> float {
  return std::max(CommanderMotor::body_radius(), profile.radius);
}

auto step_is_free(const Game::Systems::BodyProfile& profile,
                  const Engine::Core::World* world,
                  const QVector3D& from,
                  const QVector3D& to) -> bool {
  return Game::Systems::Walkability::can_traverse(
             {from.x(), 0.0F, from.z()}, {to.x(), 0.0F, to.z()}, profile) &&
         Game::Systems::first_rigid_body_intersection_fraction(
             world, from, to, berth_of(profile)) >= 1.0F;
}

// The shortest way out of everything one end of a long body stands in, or nothing if
// there is none.
auto way_out(const Game::Systems::BodyProfile& profile,
             const Engine::Core::World* world,
             const QVector3D& end) -> std::optional<QVector3D> {
  auto const beside = pushed_out(profile, end.x(), end.z());
  if (!beside) {
    return std::nullopt;
  }
  return Game::Systems::depenetrate_rigid_bodies(
             world, {beside->x, end.y(), beside->z}, profile.radius) -
         end;
}

// Where a long body stands once it has given way at its nose and its croup, or nothing
// if there is no room for all of it.
auto with_room(const Game::Systems::BodyProfile& profile,
               const Engine::Core::World* world,
               QVector3D at,
               const LongBody& body) -> std::optional<QVector3D> {
  constexpr int k_passes = 4;
  constexpr float k_clear = 0.002F;
  for (int pass = 0; pass < k_passes; ++pass) {
    auto const before = way_out(profile, world, at + body.nose);
    auto const behind = way_out(profile, world, at + body.croup);
    if (!before || !behind) {
      return std::nullopt;
    }
    if (before->length() + behind->length() <= k_clear) {
      return walkable_point(profile, at.x(), at.z()) ? std::optional(at) : std::nullopt;
    }
    at += *before + *behind;
  }
  return std::nullopt;
}

// How far its ends stand in things: what it is caught in it may still work its way
// out of.
auto crowding(const Game::Systems::BodyProfile& profile,
              const Engine::Core::World* world,
              const QVector3D& at,
              const LongBody& body) -> float {
  constexpr float k_wedged = 100.0F;
  float depth = 0.0F;
  for (auto const& end : {body.nose, body.croup}) {
    auto const out = way_out(profile, world, at + end);
    depth += out ? out->length() : k_wedged;
  }
  return depth;
}

auto resolve_ground_step(const Game::Systems::BodyProfile& profile,
                         const Engine::Core::World* world,
                         const QVector3D& from,
                         const QVector3D& to,
                         bool airborne) -> GroundMove {
  const float from_x = from.x();
  const float from_z = from.z();
  const float to_x = to.x();
  const float to_z = to.z();
  const auto traversable = [&](float x, float z) {
    return step_is_free(profile, world, from, {x, to.y(), z});
  };
  const auto body_step =
      Game::Systems::slide_along_rigid_bodies(world, from, to, berth_of(profile));
  if (Game::Systems::Walkability::can_traverse(
          {from_x, 0.0F, from_z}, {body_step.x(), 0.0F, body_step.z()}, profile)) {
    return {.x = body_step.x(),
            .z = body_step.z(),
            .moved = body_step.x() != from_x || body_step.z() != from_z};
  }

  float const delta_x = to_x - from_x;
  float const delta_z = to_z - from_z;

  // The walker can sidestep a rock. A jump has already committed to a
  // trajectory, so keep its clear portion without steering around a corner.
  if (airborne && walkable_point(profile, from_x, from_z)) {
    float clear = 0.0F;
    float blocked = 1.0F;
    for (int i = 0; i < 10; ++i) {
      float const t = (clear + blocked) * 0.5F;
      if (traversable(from_x + delta_x * t, from_z + delta_z * t)) {
        clear = t;
      } else {
        blocked = t;
      }
    }
    return {.x = from_x + delta_x * clear,
            .z = from_z + delta_z * clear,
            .moved = clear > 0.0F};
  }

  // Stopped by something drawn. Step to where he was going and let whatever
  // he ran into push him back out along its own face: a wall at any angle is
  // then walked along. The axis slides below only know walls that run north
  // or east, and a town built on a curve has almost none of those.
  //
  // A slide is the step with its blocked part taken away, so it is never
  // longer than the step. Ground that answers in whole cells can push much
  // further than that, and following it would throw the body sideways.
  float const length = std::hypot(delta_x, delta_z);
  const auto accepted = [&](const std::optional<GroundMove>& move) {
    return move.has_value() &&
           std::hypot(move->x - from_x, move->z - from_z) <=
               length + (2.0F * k_face_skin) &&
           traversable(move->x, move->z);
  };
  auto const slide = pushed_out(profile, to_x, to_z);
  float const progress = slide.has_value() ? ((slide->x - from_x) * delta_x) +
                                                 ((slide->z - from_z) * delta_z)
                                           : 0.0F;
  constexpr float k_head_on = 0.5F;
  if (progress < k_head_on * length * length) {
    if (auto const past = step_past(profile, from, to); accepted(past)) {
      return *past;
    }
  }
  if (progress > 1.0e-6F && accepted(slide)) {
    return *slide;
  }

  bool const slide_x_free = std::abs(delta_x) > 1.0e-5F && traversable(to_x, from_z);
  bool const slide_z_free = std::abs(delta_z) > 1.0e-5F && traversable(from_x, to_z);

  if (slide_x_free && (!slide_z_free || std::abs(delta_x) >= std::abs(delta_z))) {
    return {.x = to_x, .z = from_z, .moved = true};
  }
  if (slide_z_free) {
    return {.x = from_x, .z = to_z, .moved = true};
  }

  QVector3D const here(from_x, 0.0F, from_z);
  if (Game::Systems::Walkability::penetration(here, profile) <= 0.0F) {
    return {.x = from_x, .z = from_z, .moved = false};
  }
  if (auto const out = step_out(profile, from, to); out.has_value()) {
    return *out;
  }
  constexpr float k_escape_search_radius = 6.0F;
  auto const escape = Game::Systems::Walkability::nearest_standable(
      here, profile, k_escape_search_radius, std::nullopt, [&](const QVector3D& spot) {
        return Game::Systems::Walkability::clears_buildings(from, spot, profile);
      });
  if (!escape.has_value()) {
    return {.x = from_x, .z = from_z, .moved = false};
  }
  float const escape_dx = escape->x() - from_x;
  float const escape_dz = escape->z() - from_z;
  float const escape_distance = std::hypot(escape_dx, escape_dz);
  if (escape_distance <= 1.0e-5F) {
    return {.x = from_x, .z = from_z, .moved = false};
  }

  float const budget = std::max(std::hypot(delta_x, delta_z), 0.02F);
  float const travel = std::min(budget, escape_distance);
  return {.x = from_x + (escape_dx / escape_distance * travel),
          .z = from_z + (escape_dz / escape_distance * travel),
          .moved = true};
}

} // namespace

auto LongBody::facing(const Engine::Core::Mount& mount, float yaw) -> LongBody {
  auto const way = Game::Systems::direction_from_yaw_degrees(yaw);
  QVector3D const ahead(way.x, 0.0F, way.z);
  float const reach = mount.half_length() - mount.half_width();
  float const behind = mount.build().saddle_behind * mount.scale;
  return {.nose = ahead * (reach + behind), .croup = ahead * (behind - reach)};
}

auto LongBody::clears_from(const LongBody& previous,
                           const QVector3D& from,
                           const QVector3D& to,
                           const Game::Systems::BodyProfile& profile) const -> bool {
  using Game::Systems::Walkability::clears_buildings;
  if (!clears_buildings(from, to, profile)) {
    return false;
  }
  // With a long frame or an abrupt change of heading the nose follows an
  // arc. A single chord cuts inside that arc and can miss the corner of a post.
  auto const& old = previous.nose;
  float const angle = std::atan2(old.z() * nose.x() - old.x() * nose.z(),
                                 old.x() * nose.x() + old.z() * nose.z());
  constexpr float k_max_turn_radians = 0.1F;
  int const steps = std::max(
      1, static_cast<int>(std::ceil(std::abs(angle) / k_max_turn_radians)));
  auto front = from + previous.nose;
  auto back = from + previous.croup;
  for (int i = 1; i <= steps; ++i) {
    auto next_front = to + nose;
    auto next_back = to + croup;
    if (i < steps) {
      float const t = static_cast<float>(i) / steps;
      float const c = std::cos(angle * t);
      float const s = std::sin(angle * t);
      auto const turn = [&](const QVector3D& end) {
        return from + (to - from) * t +
               QVector3D(c * end.x() + s * end.z(), 0.0F, c * end.z() - s * end.x());
      };
      next_front = turn(previous.nose);
      next_back = turn(previous.croup);
    }
    if (!clears_buildings(front, next_front, profile) ||
        !clears_buildings(back, next_back, profile) ||
        !clears_buildings(next_back, next_front, profile)) {
      return false;
    }
    front = next_front;
    back = next_back;
  }
  return true;
}

auto CommanderMotor::body_radius() -> float {
  return Game::Systems::k_person_body_radius;
}

auto CommanderMotor::is_walkable_at(const Engine::Core::Entity& commander,
                                    float x,
                                    float z) -> bool {
  return walkable_point(Game::Systems::motor_profile_for(commander), x, z);
}

auto CommanderMotor::way_is_clear(const Engine::Core::Entity& commander,
                                  const QVector3D& from,
                                  const QVector3D& to) const -> bool {
  // The horse looks several metres ahead. Read each tread from the last
  // foothold, or a clear stair looks like a wall and it turns aside.
  constexpr float k_stride = 0.6F;
  auto profile = Game::Systems::motor_profile_for(commander);
  QVector3D const way(to.x() - from.x(), 0.0F, to.z() - from.z());
  int const steps = std::max(1, static_cast<int>(std::ceil(way.length() / k_stride)));
  QVector3D at(from.x(), profile.feet.value_or(from.y()), from.z());
  for (int step = 1; step <= steps; ++step) {
    auto next = from + way * (static_cast<float>(step) / steps);
    next.setY(at.y());
    if (!step_is_free(profile, m_world, at, next)) {
      return false;
    }
    if (profile.feet && step < steps) {
      auto const hit = Game::Systems::LedGround::contact(
          next.x(), next.z(), profile.radius, at.y(), profile.rider_lift);
      profile.feet = hit.support;
      next.setY(hit.support);
    }
    at = next;
  }
  return true;
}

auto CommanderMotor::finds_room(const Engine::Core::Entity& commander,
                                const QVector3D& at,
                                const LongBody& body) const -> bool {
  auto const profile = Game::Systems::motor_profile_for(commander);
  QVector3D const start(at.x(), profile.feet.value_or(at.y()), at.z());
  auto const room = with_room(profile, m_world, start, body);
  auto const mount = Engine::Core::mount_under(commander);
  return room && (!mount || body.clears_from(LongBody::facing(*mount, mount->yaw),
                                             start,
                                             *room,
                                             profile));
}

auto CommanderMotor::advance(const Engine::Core::Entity& commander,
                             Engine::Core::TransformComponent& transform,
                             const CommanderMotorRequest& request)
    -> CommanderMotorResult {
  Engine::Core::Timing::ScopedAccumulator const scope(
      Engine::Core::Timing::commander_motor());
  const bool moving =
      request.from.x() != request.to.x() || request.from.z() != request.to.z();
  auto const profile = Game::Systems::motor_profile_for(commander);
  // Rigid bodies are finite in height. Sweep at the feet, including
  // the lift of a roof or jump, without changing the terrain transform.
  auto from = request.from;
  from.setY(profile.feet.value_or(from.y()));
  GroundMove step;
  if (moving) {
    auto const on_this_ground = [&](QVector3D to) {
      if (!profile.feet) {
        return to;
      }
      to.setY(from.y());
      return Game::Systems::LedGround::along_the_slope(from, to, from.y());
    };
    QVector3D const to = on_this_ground(request.to);
    bool const held_up =
        request.wish.lengthSquared() > (request.to - request.from).lengthSquared() &&
        !step_is_free(profile, m_world, from, to);
    step = resolve_ground_step(profile,
                               m_world,
                               from,
                               held_up ? on_this_ground(from + request.wish) : to,
                               request.airborne);
  } else {
    auto const separated =
        Game::Systems::depenetrate_rigid_bodies(m_world, from, berth_of(profile));
    if (separated != from && walkable_point(profile, separated.x(), separated.z()) &&
        Game::Systems::Walkability::clears_buildings(from, separated, profile)) {
      step = {.x = separated.x(), .z = separated.z(), .moved = true};
    } else if (profile.feet && !request.airborne && !request.body.is_ridden() &&
               !walkable_point(profile, from.x(), from.z())) {
      // A new wall or a delivery can cover an idle commander. Use the same
      // bounded escape step as a walker without waiting for keyboard input.
      step = resolve_ground_step(profile, m_world, from, from, false);
    }
  }
  bool turn_blocked = false;
  if (request.body.is_ridden()) {
    auto const mount = Engine::Core::mount_under(commander);
    auto const original = mount ? LongBody::facing(*mount, mount->yaw) : request.body;
    QVector3D const at =
        step.moved ? QVector3D(step.x, from.y(), step.z) : QVector3D(from);
    if (auto const room = with_room(profile, m_world, at, request.body)) {
      if (request.body.clears_from(original, from, *room, profile)) {
        step = {.x = room->x(), .z = room->z(), .moved = *room != from};
      } else {
        step = {};
        turn_blocked = true;
      }
    } else if (crowding(profile, m_world, at, request.body) >=
                   crowding(profile, m_world, from, original) ||
               !request.body.clears_from(original, from, at, profile)) {
      step = {};
      turn_blocked = true;
    }
  }

  CommanderMotorResult result;
  result.source = request.source;
  result.moved = step.moved;
  result.turn_blocked = turn_blocked;
  result.blocked = moving && !step.moved;
  result.slid = step.moved && (std::abs(step.x - request.to.x()) > 1.0e-5F ||
                               std::abs(step.z - request.to.z()) > 1.0e-5F);

  if (step.moved) {
    float const inverse_dt = request.dt > 0.0F ? 1.0F / request.dt : 0.0F;
    result.velocity = QVector3D((step.x - request.from.x()) * inverse_dt,
                                0.0F,
                                (step.z - request.from.z()) * inverse_dt);
    transform.position.x = step.x;
    transform.position.z = step.z;
    result.position = QVector3D(step.x, transform.position.y, step.z);
  } else {
    result.position = request.from;
  }

  m_last = result;
  return result;
}

} // namespace Game::Commander
