#include "movement_system_motor.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/ambient_session.h"
#include "core/component_commander.h"
#include "core/event_manager.h"
#include "movement_system_heading.h"
#include "route_follow_system_gate.h"
#include "systems/navigation/gate_service.h"
#include "systems/navigation/led_ground.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/navigation/walkability.h"
#include "systems/owner_registry.h"
#include "units/spawn_type.h"
#include "util/planar_math.h"

namespace Game::Systems {

using MovementCollision::MotorCollision;
using MovementCollision::SweepResult;

namespace {

constexpr float k_motor_ramp_seconds = 0.12F;
constexpr float k_heading_locked_idle_speed = 0.05F;

constexpr float k_first_try_seconds = 1.0F;
constexpr float k_max_ejection_metres = 8.0F;
constexpr float k_combat_radius = 4.0F;

auto ground_exit(const Mover& mover,
                 const QVector3D& here) -> std::optional<QVector3D> {
  auto const* grid = NavGrid::get_pathfinder();
  if (grid == nullptr) {
    return std::nullopt;
  }
  auto const origin = grid->world_to_grid(here.x(), here.z());
  bool const on_land = grid->is_terrain_walkable(origin.x, origin.y);
  float const extent =
      static_cast<float>(std::max(grid->grid_width(), grid->grid_height())) *
      grid->grid_cell_size();
  auto const profile = body_profile_for(mover.entity);
  auto const reachable = [&](const QVector3D& point) {
    return !GateService::blocks_move(here, point) &&
           !GateService::blocks_line(here, point) &&
           (!on_land || grid->is_terrain_segment_walkable(here, point));
  };
  auto const nearest =
      Walkability::nearest_standable(here, profile, extent, std::nullopt, reachable);
  if (!nearest) {
    return std::nullopt;
  }

  // The closest valid cell may be behind a shop wall. On handoff the
  // destination needs an RTS route, but the way out starts on the actual
  // floor, possibly under an arcade or above the street.
  auto crossing = profile;
  if (auto const* commander =
          mover.entity.get_component<Engine::Core::CommanderComponent>()) {
    crossing.radius = LedGround::k_body_radius;
    crossing.feet =
        LedGround::surface_height(here.x(), here.z()) + commander->jump_height_offset;
  }
  auto const clear = [&](const QVector3D& point) {
    return crossing.feet ? Walkability::can_traverse(here, point, crossing)
                         : Walkability::clears_buildings(here, point, crossing);
  };
  if (clear(*nearest)) {
    return nearest;
  }
  float const reach = (*nearest - here).length() + k_max_ejection_metres;
  auto const exit = Walkability::nearest_standable(
      here, profile, reach, std::nullopt, [&](const QVector3D& point) {
        return reachable(point) && clear(point);
      });
  // Keep the last-resort ejection for a unit sealed into solid geometry.
  return exit ? exit : nearest;
}

auto safe_to_eject(Mover& mover, const QVector3D& here, const QVector3D& exit) -> bool {
  using namespace Engine::Core;
  if (auto const* hit = mover.entity.get_component<HitFeedbackComponent>();
      hit != nullptr && hit->recent_damage_remaining > 0.0F) {
    return false;
  }
  auto& index = mover.world.spatial_index();
  index.refresh(mover.world);
  auto const& owners = *Game::Session::services_for(mover.world).owners;
  auto const middle = (here + exit) * 0.5F;
  bool threatened = false;
  index.for_each_in_radius(
      middle.x(),
      middle.z(),
      k_combat_radius + (exit - here).length() * 0.5F,
      [&](const WorldSpatialIndex::Entry& entry) {
        if (entry.is(WorldSpatialIndex::k_alive) &&
            !entry.is(WorldSpatialIndex::k_pending_removal) &&
            owners.are_enemies(mover.unit.owner_id, entry.owner_id)) {
          threatened = true;
        }
      });
  return !threatened;
}

} // namespace

auto MovementSystem::Motor::motor_limits(const Engine::Core::Entity& entity,
                                         const Engine::Core::UnitComponent& unit,
                                         const Engine::Core::StaminaComponent* stamina)
    -> MotorLimits {
  MotorLimits limits;
  limits.max_speed = formation_navigation_speed(entity, unit, stamina);
  limits.acceleration = limits.max_speed * 4.0F;
  limits.slew = limits.max_speed / k_motor_ramp_seconds;
  return limits;
}

void MovementSystem::Motor::drive_along_heading(
    Engine::Core::TransformComponent& transform,
    Engine::Core::MovementComponent& movement,
    const Engine::Core::UnitComponent& unit,
    float target_vx,
    float target_vz,
    float delta_time) {
  float const dt = std::max(0.0F, delta_time);
  float yaw = transform.rotation.y;
  float const forward_x0 = std::sin(yaw * std::numbers::pi_v<float> / 180.0F);
  float const forward_z0 = std::cos(yaw * std::numbers::pi_v<float> / 180.0F);
  float speed = std::max(
      0.0F, (movement.get_vx() * forward_x0) + (movement.get_vz() * forward_z0));

  float const wanted_speed = Game::Systems::planar_length(target_vx, target_vz);
  float target_speed = 0.0F;
  if (wanted_speed > k_heading_locked_idle_speed) {
    float const desired_yaw =
        Game::Systems::yaw_degrees_from_direction(target_vx, target_vz);
    float const radius = Game::Units::min_turn_radius(unit.spawn_type);
    float const arc_rate = radius > 0.0F
                               ? (speed / radius) * 180.0F / std::numbers::pi_v<float>
                               : Game::Units::body_turn_speed_degrees(unit.spawn_type);
    float const yaw_rate = std::min(
        Game::Units::body_turn_speed_degrees(unit.spawn_type),
        std::max(Game::Units::turn_in_place_speed_degrees(unit.spawn_type), arc_rate));
    yaw = Game::Systems::turn_yaw_toward(yaw, desired_yaw, yaw_rate * dt);
    transform.rotation.y = yaw;
    float const error = std::abs(Game::Systems::signed_yaw_delta(yaw, desired_yaw));
    if (error < Game::Units::heading_pivot_degrees(unit.spawn_type)) {
      target_speed = wanted_speed * Game::Units::heading_speed_scale(unit.spawn_type) *
                     std::max(Game::Units::heading_turn_carry(unit.spawn_type),
                              std::cos(error * std::numbers::pi_v<float> / 180.0F));
    }
  }

  float const accelerate =
      std::max(0.1F, Game::Units::body_acceleration(unit.spawn_type));
  if (speed < target_speed) {
    speed = std::min(target_speed, speed + accelerate * dt);
  } else {
    speed = std::max(target_speed,
                     speed - Game::Units::body_deceleration(unit.spawn_type) * dt);
  }
  float const yaw_radians = yaw * std::numbers::pi_v<float> / 180.0F;
  movement.set_manual_velocity(std::sin(yaw_radians) * speed,
                               std::cos(yaw_radians) * speed);
}

auto MovementSystem::Motor::wanted_velocity(const Mover& mover,
                                            const MotorCollision& collision,
                                            float old_x,
                                            float old_z) -> WantedVelocity {
  const auto& facts = mover.facts;
  WantedVelocity wanted;
  if (facts.desired.valid && facts.steering.valid) {
    wanted = {facts.steering.velocity_x, facts.steering.velocity_z, true};
  } else if (facts.desired.valid) {
    wanted = {facts.desired.velocity_x, facts.desired.velocity_z, true};
  }

  if (wanted.present && facts.motor.has_contact) {
    float const nx = facts.motor.contact_nx;
    float const nz = facts.motor.contact_nz;
    float const into = (wanted.vx * nx) + (wanted.vz * nz);
    if (into < 0.0F) {
      float const speed = Game::Systems::planar_length(wanted.vx, wanted.vz);
      float const along = Game::Systems::planar_length(wanted.vx - (nx * into),
                                                       wanted.vz - (nz * into));
      if (along > 1.0e-4F && speed > 1.0e-4F) {
        float const slide_x = (wanted.vx - (nx * into)) * (speed / along);
        float const slide_z = (wanted.vz - (nz * into)) * (speed / along);
        if (collision.step_allowed(old_x,
                                   old_z,
                                   old_x + (slide_x * mover.delta_time),
                                   old_z + (slide_z * mover.delta_time))) {
          wanted.vx = slide_x;
          wanted.vz = slide_z;
        }
      }
    }
  }
  return wanted;
}

void MovementSystem::Motor::accelerate_toward(Mover& mover,
                                              const MotorLimits& limits,
                                              const WantedVelocity& wanted,
                                              bool heading_locked) {
  auto& movement = mover.movement;
  float const delta_time = mover.delta_time;
  if (heading_locked) {
    drive_along_heading(mover.transform,
                        movement,
                        mover.unit,
                        wanted.present ? wanted.vx : 0.0F,
                        wanted.present ? wanted.vz : 0.0F,
                        delta_time);
  } else if (!wanted.present) {
    movement.vx *= std::max(0.0F, 1.0F - limits.damping * delta_time);
    movement.vz *= std::max(0.0F, 1.0F - limits.damping * delta_time);
  } else if (movement.get_issuer_retargets() &&
             !movement.get_following_formation_slot()) {
    movement.vx += (wanted.vx - movement.vx) * limits.acceleration * delta_time;
    movement.vz += (wanted.vz - movement.vz) * limits.acceleration * delta_time;
    movement.vx *= std::max(0.0F, 1.0F - 0.5F * limits.damping * delta_time);
    movement.vz *= std::max(0.0F, 1.0F - 0.5F * limits.damping * delta_time);
  } else {
    float delta_vx = wanted.vx - movement.vx;
    float delta_vz = wanted.vz - movement.vz;
    float const delta_speed = Game::Systems::planar_length(delta_vx, delta_vz);
    float const max_delta = limits.slew * delta_time;
    if (delta_speed > max_delta && delta_speed > 1.0e-6F) {
      delta_vx *= max_delta / delta_speed;
      delta_vz *= max_delta / delta_speed;
    }
    movement.vx += delta_vx;
    movement.vz += delta_vz;
  }
}
auto MovementSystem::Motor::sweep_step(Mover& mover,
                                       const MotorCollision& collision,
                                       float old_x,
                                       float old_z,
                                       bool heading_locked) -> SweepResult {
  auto& movement = mover.movement;
  auto& transform = mover.transform;
  float const delta_time = mover.delta_time;

  float translated_vx = movement.vx;
  float translated_vz = movement.vz;

  float const body_acceleration = Game::Units::body_acceleration(mover.unit.spawn_type);
  if (body_acceleration > 0.0F) {
    float const speed_ceiling =
        mover.facts.last_accepted_speed + body_acceleration * delta_time;
    float const translated_speed =
        Game::Systems::planar_length(translated_vx, translated_vz);
    if (translated_speed > speed_ceiling && translated_speed > 1.0e-5F) {
      float const scale = speed_ceiling / translated_speed;
      translated_vx *= scale;
      translated_vz *= scale;
    }
  }

  auto const sweep = MovementCollision::sweep_through(
      collision, old_x, old_z, translated_vx * delta_time, translated_vz * delta_time);

  transform.position.x = old_x + sweep.accepted_dx;
  transform.position.z = old_z + sweep.accepted_dz;

  if (sweep.blocked) {
    movement.vx = 0.0F;
    movement.vz = 0.0F;
  } else if (sweep.contact) {
    float const into = movement.vx * sweep.normal_x + movement.vz * sweep.normal_z;
    if (into < 0.0F) {
      movement.vx -= sweep.normal_x * into;
      movement.vz -= sweep.normal_z * into;
    }
    if (heading_locked) {
      float const yaw = transform.rotation.y * std::numbers::pi_v<float> / 180.0F;
      float const forward_x = std::sin(yaw);
      float const forward_z = std::cos(yaw);
      float const along =
          std::max(0.0F, (movement.vx * forward_x) + (movement.vz * forward_z));
      movement.vx = forward_x * along;
      movement.vz = forward_z * along;
    }
  }
  return sweep;
}

void MovementSystem::Motor::record_motion(Mover& mover,
                                          float old_x,
                                          float old_z,
                                          const SweepResult& sweep) {
  auto& movement = mover.movement;
  auto& transform = mover.transform;
  auto& facts = mover.facts;

  publish_displacement(facts, transform, old_x, old_z, mover.delta_time);
  auto const& step = facts.motor;
  // A marching slot can stay the same distance ahead as its route changes.
  // Count only the part of the accepted step that followed the route.
  if (movement.get_following_formation_slot() && facts.desired.valid) {
    facts.progress.route_advance = step.accepted_dx * facts.desired.tangent_x +
                                   step.accepted_dz * facts.desired.tangent_z;
  }
  // Whoever is nudged aside walks that way too, or it would glide on frozen legs.
  movement.travelled +=
      planar_length(step.accepted_dx, step.accepted_dz) +
      planar_length(facts.steering.contact_push_x, facts.steering.contact_push_z);

  constexpr float k_travelled_wrap = 4096.0F;
  if (movement.travelled >= k_travelled_wrap) {
    movement.travelled -= k_travelled_wrap;
  }

  facts.last_accepted_speed = planar_length(step.accepted_vx, step.accepted_vz);
  facts.motor.rejected_dx = sweep.rejected_dx;
  facts.motor.rejected_dz = sweep.rejected_dz;
  facts.motor.accepted_fraction = sweep.accepted_fraction;
  facts.motor.blocked = sweep.blocked;
  facts.motor.has_contact = sweep.contact;
  facts.motor.contact_nx = sweep.normal_x;
  facts.motor.contact_nz = sweep.normal_z;

  QVector3D const settled_pos(transform.position.x, 0.0F, transform.position.z);
  facts.motor.penetration_depth =
      is_movement_point_allowed(settled_pos, mover.entity)
          ? 0.0F
          : Walkability::penetration(settled_pos,
                                     MotorCollision::body_profile(mover.entity));

  auto& blocked = facts.progress.blocked_steps;
  bool const attempted = movement.get_has_target() && facts.desired.valid;
  blocked = attempted && sweep.blocked ? blocked + 1U : 0U;
}

void MovementSystem::Motor::recover_ground(Mover& mover) {
  using namespace Engine::Core;
  auto& facts = mover.facts;
  auto& progress = facts.progress;
  auto& position = mover.transform.position;
  QVector3D const here(position.x, 0.0F, position.z);
  mover.movement.set_manual_velocity(0.0F, 0.0F);
  facts.motor = {.valid = true};
  facts.last_accepted_speed = 0.0F;
  progress.enter(MovementOrderState::Recovering);
  progress.blocked_steps = 0;
  if (mover.delta_time <= 0.0F) {
    return;
  }

  auto& off = progress.off_ground;
  bool const first_look = off.seconds == 0.0F || off.sealed_in;
  bool const first_try = off.seconds < k_first_try_seconds;
  bool const second_passed = passes_a_second(off.seconds, mover.delta_time);
  if (off.sealed_in && !second_passed) {
    return;
  }
  auto const exit = ground_exit(mover, here);
  off.sealed_in = !exit.has_value();
  if (off.sealed_in) {
    return;
  }

  // Judged by where it stands: a push that undoes every accepted step counts as well.
  float const distance = (*exit - here).length();
  bool const no_nearer =
      second_passed && !first_look &&
      planar_length(exit->x() - off.seen_x, exit->z() - off.seen_z) < distance + 0.01F;
  if (second_passed || first_look) {
    off.seen_x = here.x();
    off.seen_z = here.z();
  }
  if (no_nearer && distance <= k_max_ejection_metres &&
      safe_to_eject(mover, here, *exit)) {
    position.x = exit->x();
    position.z = exit->z();
    progress.repath_reason = MovementRepathReason::InvalidCellEjection;
    EventManager::instance().publish(
        InvalidCellEjectedEvent(mover.entity.get_id(), here, *exit));
  } else {
    // Even an immobile unit can be eased out of a large obstacle or fight.
    float const speed = std::max(first_try ? 0.0F : 0.5F, mover.unit.speed);
    auto const step =
        (*exit - here).normalized() * std::min(distance, speed * mover.delta_time);
    position.x += step.x();
    position.z += step.z();
    record_motion(mover, here.x(), here.z(), {});
  }
}

void MovementSystem::Motor::publish_displacement(
    Engine::Core::MovementFactsComponent& facts,
    const Engine::Core::TransformComponent& transform,
    float previous_x,
    float previous_z,
    float delta_time) {
  float const seconds = std::max(1.0e-5F, delta_time);
  facts.motor.valid = true;
  if (delta_time <= 0.0F) {

    return;
  }
  facts.motor.accepted_dx = transform.position.x - previous_x;
  facts.motor.accepted_dz = transform.position.z - previous_z;
  facts.motor.accepted_vx = facts.motor.accepted_dx / seconds;
  facts.motor.accepted_vz = facts.motor.accepted_dz / seconds;
}

void MovementSystem::Motor::drive(Mover& mover) {
  auto& movement = mover.movement;
  auto& transform = mover.transform;
  float const old_x = transform.position.x;
  float const old_z = transform.position.z;
  MotorCollision const collision(
      mover.entity, old_x, old_z, false, movement.get_route().is_breaking_out());

  auto* stamina =
      mover.world.try_get<Engine::Core::StaminaComponent>(mover.entity.get_id());
  MotorLimits const limits = motor_limits(mover.entity, mover.unit, stamina);

  WantedVelocity const wanted = wanted_velocity(mover, collision, old_x, old_z);
  bool const heading_locked =
      Game::Units::heading_locked_locomotion(mover.unit.spawn_type);
  accelerate_toward(mover, limits, wanted, heading_locked);

  auto const sweep = sweep_step(mover, collision, old_x, old_z, heading_locked);
  record_motion(mover, old_x, old_z, sweep);

  if (MovementHeading::finalize_orientation(mover.world,
                                            &mover.entity,
                                            &mover.transform,
                                            &mover.movement,
                                            &mover.facts,
                                            mover.delta_time)) {
    movement.vx = -movement.vx;
    movement.vz = -movement.vz;
  }
}

} // namespace Game::Systems
