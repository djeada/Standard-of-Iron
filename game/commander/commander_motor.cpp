#include "game/commander/commander_motor.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "game/commander/commander_wall_deck.h"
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

namespace Game::Commander {

namespace {

auto walkable_point(const Game::Systems::BodyProfile& profile,
                    float x,
                    float z) -> bool {
  return Game::Systems::Walkability::can_stand(QVector3D(x, 0.0F, z), profile);
}

// How far above the wall walk a falling body is taken onto its boards.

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
      face.depth - 1.0e-4F) {
    return GroundMove{.x = to.x(), .z = to.z(), .moved = true};
  }
  if (face.grade <= 0.0F) {
    return std::nullopt;
  }
  float const budget =
      std::max(std::hypot(to.x() - from.x(), to.z() - from.z()), 0.02F);
  float const travel = std::min(budget, face.depth + k_face_skin);
  return GroundMove{.x = from.x() + (face.out_x * travel),
                    .z = from.z() + (face.out_z * travel),
                    .moved = true};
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

auto step_is_free(const Game::Systems::BodyProfile& profile,
                  const Engine::Core::World* world,
                  const QVector3D& from,
                  const QVector3D& to) -> bool {
  return Game::Systems::Walkability::can_traverse(
             {from.x(), 0.0F, from.z()}, {to.x(), 0.0F, to.z()}, profile) &&
         Game::Systems::first_rigid_body_intersection_fraction(
             world, from, to, CommanderMotor::body_radius()) >= 1.0F;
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
  const auto body_step = Game::Systems::slide_along_rigid_bodies(
      world, from, to, CommanderMotor::body_radius());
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
      here, profile, k_escape_search_radius);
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

auto CommanderMotor::body_radius() -> float {
  return Game::Systems::k_person_body_radius;
}

auto CommanderMotor::is_walkable_at(const Engine::Core::Entity& commander,
                                    float x,
                                    float z) -> bool {
  return walkable_point(Game::Systems::motor_profile_for(commander), x, z);
}

auto CommanderMotor::is_on_wall(const Engine::Core::Entity& commander) -> bool {
  auto const* registry = commander.registry();
  auto const* walker =
      registry == nullptr
          ? nullptr
          : registry->try_get<Engine::Core::WallWalkerComponent>(commander.get_id());
  return walker != nullptr && walker->player_driven;
}

auto CommanderMotor::wall_step(const Engine::Core::Entity& commander,
                               Engine::Core::TransformComponent& transform,
                               const CommanderMotorRequest& request)
    -> std::optional<CommanderMotorResult> {
  constexpr float k_wall_reach = 14.0F;
  auto const commander_id = commander.get_id();
  auto const* unit = m_world->try_get<Engine::Core::UnitComponent>(commander_id);
  if (m_world->get_entity(commander_id) == nullptr || unit == nullptr) {
    return std::nullopt;
  }
  auto* walker = m_world->try_get<Engine::Core::WallWalkerComponent>(commander_id);
  if (walker != nullptr && !walker->player_driven) {
    if (!walker->aloft()) {
      m_world->remove<Engine::Core::WallWalkerComponent>(commander_id);
      walker = nullptr;
    } else {
      WallDeck::board(*m_world,
                      commander_id,
                      {.elevation = walker->elevation, .node_id = walker->wall_id});
    }
  }
  bool const aloft = walker != nullptr;
  auto const nodes = WallDeck::gather(
      *m_world, unit->owner_id, request.from.x(), request.from.z(), k_wall_reach);
  if (nodes.empty()) {
    if (aloft) {
      m_world->remove<Engine::Core::WallWalkerComponent>(commander_id);
    }
    return std::nullopt;
  }

  auto settle = [&](float x, float z, const WallDeck::Surface& surface) {
    CommanderMotorResult result;
    result.source = request.source;
    result.moved = true;
    result.slid = std::abs(x - request.to.x()) > 1.0e-5F ||
                  std::abs(z - request.to.z()) > 1.0e-5F;
    float const inverse_dt = request.dt > 0.0F ? 1.0F / request.dt : 0.0F;
    result.velocity = QVector3D(
        (x - request.from.x()) * inverse_dt, 0.0F, (z - request.from.z()) * inverse_dt);
    transform.position.x = x;
    transform.position.z = z;
    WallDeck::board(*m_world, commander_id, surface);
    result.position = QVector3D(x, transform.position.y, z);
    return result;
  };

  // A tower or a house built against the wall stands in the walk. He goes
  // round it on the boards or over it with his hands.
  auto const open = [&](float x, float z, const WallDeck::Surface& surface) {
    namespace Ground = Game::Systems::LedGround;
    float const feet = Ground::surface_height(x, z) + surface.elevation;
    return Ground::contact(x, z, Ground::k_body_radius, feet, Ground::k_every_wall)
               .depth <= 0.0F;
  };
  auto target = WallDeck::surface_at(nodes, request.to.x(), request.to.z());
  if (!aloft) {
    auto const here = WallDeck::surface_at(nodes, request.from.x(), request.from.z());
    bool const boarding = target.has_value() && target->on_access &&
                          target->elevation <= WallDeck::k_board_elevation &&
                          (!here.has_value() || target->elevation >= here->elevation);
    if (!boarding || request.airborne) {
      return std::nullopt;
    }
    return settle(request.to.x(), request.to.z(), *target);
  }
  if (target.has_value() && !open(request.to.x(), request.to.z(), *target)) {
    target.reset();
  }

  // Walking stays on the deck. A deliberate leap can leave its edge
  // where the first airborne step clears the parapet and the gate.
  auto const* data = m_world->try_get<Engine::Core::CommanderComponent>(commander_id);
  if (!target && request.airborne && data && data->fpv_controlled &&
      !Game::Systems::GateService::blocks_line(request.from, request.to)) {
    auto profile = Game::Systems::motor_profile_for(commander);
    profile.feet =
        Game::Systems::LedGround::surface_height(request.from.x(), request.from.z()) +
        walker->elevation + data->jump_height_offset;
    if (Game::Systems::Walkability::can_stand(request.to, profile)) {
      m_world->remove<Engine::Core::WallWalkerComponent>(commander_id);
      return std::nullopt;
    }
  }

  if (target.has_value()) {
    return settle(request.to.x(), request.to.z(), *target);
  }

  auto const here = WallDeck::surface_at(nodes, request.from.x(), request.from.z());
  if (here.has_value() && here->on_access &&
      here->elevation <= WallDeck::k_board_elevation) {
    m_world->remove<Engine::Core::WallWalkerComponent>(commander_id);
    return std::nullopt;
  }

  bool const x_first = std::abs(request.to.x() - request.from.x()) >=
                       std::abs(request.to.z() - request.from.z());
  for (int pass = 0; pass < 2; ++pass) {
    bool const along_x = (pass == 0) == x_first;
    float const x = along_x ? request.to.x() : request.from.x();
    float const z = along_x ? request.from.z() : request.to.z();
    if (auto const slide = WallDeck::surface_at(nodes, x, z);
        slide.has_value() && open(x, z, *slide)) {
      return settle(x, z, *slide);
    }
  }

  if (!here.has_value()) {
    if (auto const deck =
            WallDeck::nearest_deck_point(nodes, request.from.x(), request.from.z());
        deck.has_value()) {
      // Come down on the lip of the walk, he is drawn in at his own pace.
      QVector3D const inward(
          deck->x - request.from.x(), 0.0F, deck->z - request.from.z());
      float const pace = std::hypot(request.to.x() - request.from.x(),
                                    request.to.z() - request.from.z());
      float const share = std::min(1.0F, pace / std::max(inward.length(), 1.0e-4F));
      return settle(request.from.x() + (inward.x() * share),
                    request.from.z() + (inward.z() * share),
                    deck->surface);
    }
  }

  CommanderMotorResult blocked;
  blocked.source = request.source;
  blocked.blocked = true;
  blocked.position = request.from;
  return blocked;
}

auto CommanderMotor::advance(const Engine::Core::Entity& commander,
                             Engine::Core::TransformComponent& transform,
                             const CommanderMotorRequest& request)
    -> CommanderMotorResult {
  Engine::Core::Timing::ScopedAccumulator const scope(
      Engine::Core::Timing::commander_motor());
  const bool moving =
      request.from.x() != request.to.x() || request.from.z() != request.to.z();
  if (moving && m_world != nullptr) {
    if (auto const on_wall = wall_step(commander, transform, request);
        on_wall.has_value()) {
      m_last = *on_wall;
      return *on_wall;
    }
  }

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
        Game::Systems::depenetrate_rigid_bodies(m_world, from, body_radius());
    if (separated != from && walkable_point(profile, separated.x(), separated.z())) {
      step = {.x = separated.x(), .z = separated.z(), .moved = true};
    }
  }

  CommanderMotorResult result;
  result.source = request.source;
  result.moved = step.moved;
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
