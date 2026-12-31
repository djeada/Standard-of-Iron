#include "world_motion_presentation.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "../util/planar_math.h"
#include "commander_ride.h"
#include "component.h"
#include "core/entity.h"
#include "movement_trace.h"
#include "world.h"

namespace Engine::Core {

namespace {

constexpr float k_gait_floor_speed = 0.15F;

void normalize_xz(float& x, float& z) noexcept {
  float const len_sq = x * x + z * z;
  if (len_sq <= 1.0e-8F) {
    x = 0.0F;
    z = 1.0F;
    return;
  }
  float const inv_len = 1.0F / std::sqrt(len_sq);
  x *= inv_len;
  z *= inv_len;
}

[[nodiscard]] auto
attack_target_is_in_range(World& world,
                          const Entity* attacker_entity,
                          const AttackComponent* attack,
                          const AttackTargetComponent* attack_target,
                          const TransformComponent* transform) -> bool {
  if (attack == nullptr || attack_target == nullptr || attack_target->target_id == 0 ||
      transform == nullptr) {
    return false;
  }

  auto* target = world.get_entity(attack_target->target_id);
  if (target == nullptr) {
    return false;
  }
  if (attack->current_mode == AttackComponent::CombatMode::Melee &&
      attacker_entity != nullptr) {

    auto const* contact = attacker_entity->get_component<FormationContactComponent>();
    if (contact != nullptr) {
      return contact->target_id == attack_target->target_id && contact->in_contact;
    }
  }
  auto* target_transform = target->get_component<TransformComponent>();
  if (target_transform == nullptr) {
    return false;
  }

  float const dx = target_transform->position.x - transform->position.x;
  float const dz = target_transform->position.z - transform->position.z;
  float const dist_sq = dx * dx + dz * dz;
  float target_radius =
      std::max(target_transform->scale.x, target_transform->scale.z) * 0.5F;
  if (auto* elephant = target->get_component<ElephantComponent>()) {
    target_radius = std::max(target_radius, elephant->trample_radius);
  }
  float const effective_range = attack->range + target_radius + 0.25F;
  return dist_sq <= effective_range * effective_range;
}

[[nodiscard]] auto
stationary_state(MovementOrderState order) noexcept -> MotionPresentationState {
  switch (order) {
  case MovementOrderState::Turning:
    return MotionPresentationState::Turning;
  case MovementOrderState::LocallyBlocked:
    return MotionPresentationState::Yielding;
  case MovementOrderState::Repathing:
  case MovementOrderState::Recovering:
    return MotionPresentationState::Recovering;
  default:
    return MotionPresentationState::Idle;
  }
}

struct MotionParts {
  Entity* entity{nullptr};
  TransformComponent* transform{nullptr};
  MotionPresentationComponent* motion{nullptr};
  MovementComponent* movement{nullptr};
  AttackComponent* attack{nullptr};
  AttackTargetComponent* attack_target{nullptr};
  // Whoever leads this body: the commander himself, or the one on its back.
  const CommanderComponent* direct_control{nullptr};
  // The animal it is under him, or he on it.
  std::optional<Mount> ridden;
  // Up in a howdah he only stands, whatever the elephant does.
  bool carried{false};
  BuilderProductionComponent* bypass{nullptr};
  StaminaComponent* stamina{nullptr};
  MovementFactsComponent* facts{nullptr};
};

[[nodiscard]] auto
gather_motion_parts(Entity& entity,
                    TransformComponent& transform,
                    MotionPresentationComponent& motion) -> MotionParts {
  MotionParts parts;
  parts.entity = &entity;
  parts.transform = &transform;
  parts.motion = &motion;
  parts.movement = entity.get_component<MovementComponent>();
  parts.attack = entity.get_component<AttackComponent>();
  parts.attack_target = entity.get_component<AttackTargetComponent>();
  auto const& registry = std::as_const(*entity.registry());
  auto const id = entity.get_id();
  auto const under_him = mount_under(registry, id);
  parts.direct_control = leader_of(registry, id);
  parts.carried = under_him && !under_him->build().astride;
  parts.ridden = rider_of(registry, id) != 0 ? mount_at(registry, id) : under_him;
  if (auto* builder = entity.get_component<BuilderProductionComponent>();
      builder != nullptr && builder->bypass_movement_active) {
    parts.bypass = builder;
  }
  parts.stamina = entity.get_component<StaminaComponent>();
  parts.facts = entity.get_component<MovementFactsComponent>();
  return parts;
}

void update_chase_intent(World& world, const MotionParts& parts) {
  auto* motion = parts.motion;
  motion->attack_target_in_range = attack_target_is_in_range(
      world, parts.entity, parts.attack, parts.attack_target, parts.transform);
  motion->has_chase_intent =
      parts.attack_target != nullptr && parts.attack_target->target_id > 0 &&
      parts.attack_target->should_chase && !motion->attack_target_in_range;
}

[[nodiscard]] auto accepted_displacement(const MotionParts& parts,
                                         float dt) -> std::pair<float, float> {
  if (parts.carried) {
    return {};
  }
  // The commander motor can run before the world takes its initial snapshot.
  // It publishes the velocity of the accepted step, even when RTS is idle.
  if (auto const* direct = parts.direct_control) {
    return {direct->fpv_motion_vx * dt, direct->fpv_motion_vz * dt};
  }

  auto const& motion = *parts.motion;
  float const dx = parts.transform->position.x - motion.previous_x;
  float const dz = parts.transform->position.z - motion.previous_z;
  // A later position correction can undo the entire motor step.
  float const min_step = k_gait_floor_speed * dt;
  if (dx * dx + dz * dz < min_step * min_step) {
    return {};
  }
  if (parts.facts != nullptr && parts.facts->motor.valid) {
    return {parts.facts->motor.accepted_dx, parts.facts->motor.accepted_dz};
  }
  if (parts.attack != nullptr && parts.attack->in_melee_lock &&
      !motion.has_navigation_intent) {
    return {};
  }
  return {dx, dz};
}

void observe_motion(const MotionParts& parts, float dt) {
  auto& motion = *parts.motion;
  auto const [dx, dz] = accepted_displacement(parts, dt);
  float const floor = parts.direct_control != nullptr
                          ? CommanderComponent::k_direct_control_gait_floor_speed
                          : k_gait_floor_speed;
  float const distance_sq = dx * dx + dz * dz;
  float const min_step = floor * dt;
  motion.displacement_x = dx;
  motion.displacement_z = dz;
  motion.has_velocity = distance_sq >= min_step * min_step;
  motion.velocity_x = motion.has_velocity ? dx / dt : 0.0F;
  motion.velocity_z = motion.has_velocity ? dz / dt : 0.0F;
  motion.speed = motion.has_velocity ? std::sqrt(distance_sq) / dt : 0.0F;
}

[[nodiscard]] auto motion_source(const MotionParts& parts) -> MotionPresentationSource {
  auto const& motion = *parts.motion;
  if (parts.direct_control != nullptr) {
    return MotionPresentationSource::DirectControl;
  }
  if (parts.bypass != nullptr) {
    return MotionPresentationSource::BuilderBypass;
  }
  if (motion.has_velocity && (parts.facts == nullptr || !parts.facts->motor.valid)) {
    return MotionPresentationSource::ForcedDisplacement;
  }
  if (motion.has_chase_intent) {
    return MotionPresentationSource::Chase;
  }
  return motion.has_navigation_intent || motion.has_velocity
             ? MotionPresentationSource::Navigation
             : MotionPresentationSource::None;
}

// A man runs when he says so, an animal under him as fast as it goes.
[[nodiscard]] auto is_running(const MotionParts& parts) -> bool {
  return parts.ridden ? parts.ridden->build().runs_at(parts.motion->speed)
                      : parts.stamina != nullptr && parts.stamina->is_running;
}

[[nodiscard]] auto classify_motion_state(const MotionParts& parts, bool moved_last_tick)
    -> MotionPresentationState {
  auto const& motion = *parts.motion;
  if (!motion.has_velocity) {
    auto const halted =
        stationary_state(parts.facts != nullptr ? parts.facts->progress.state
                                                : MovementOrderState::Idle);
    // Turning back on himself or taking a new order on the march, his speed passes
    // through nothing for one tick. Unless something holds him, he has not stopped.
    bool const walking = motion.state == MotionPresentationState::Walk ||
                         motion.state == MotionPresentationState::Run;
    bool const passing = halted == MotionPresentationState::Idle && walking &&
                         moved_last_tick && motion.has_navigation_intent &&
                         parts.direct_control == nullptr;
    return passing ? motion.state : halted;
  }
  if (motion.source == MotionPresentationSource::ForcedDisplacement) {
    return MotionPresentationState::ForcedDisplacement;
  }
  return is_running(parts) ? MotionPresentationState::Run
                           : MotionPresentationState::Walk;
}

void apply_motion_target(World& world, const MotionParts& parts) {
  auto& motion = *parts.motion;
  auto const* movement = parts.movement;
  if (auto const* direct = parts.direct_control) {
    motion.has_movement_target = false;
    motion.has_navigation_intent = direct->fpv_motion_requested && !parts.carried;
    return;
  }
  motion.has_movement_target = true;
  motion.has_navigation_intent = true;
  if (parts.bypass != nullptr) {
    motion.movement_target_x = parts.bypass->bypass_target_x;
    motion.movement_target_z = parts.bypass->bypass_target_z;
    return;
  }
  if (movement != nullptr && movement->get_has_target()) {
    motion.movement_target_x = movement->get_target_x();
    motion.movement_target_z = movement->get_target_y();
    return;
  }
  motion.has_navigation_intent = false;
  auto const* target =
      motion.has_chase_intent
          ? world.try_get<TransformComponent>(parts.attack_target->target_id)
          : nullptr;
  motion.has_movement_target = target != nullptr;
  if (target != nullptr) {
    motion.movement_target_x = target->position.x;
    motion.movement_target_z = target->position.z;
  }
}

void apply_motion_direction(const MotionParts& parts) {
  auto& motion = *parts.motion;
  auto* facts = parts.facts;
  MovementDirectionSource source = MovementDirectionSource::BodyForward;
  if (motion.has_velocity) {
    motion.direction_x = motion.velocity_x;
    motion.direction_z = motion.velocity_z;
    source = MovementDirectionSource::AcceptedVelocity;
  } else if (motion.state == MotionPresentationState::Turning && facts != nullptr &&
             facts->desired.valid) {
    motion.direction_x = facts->desired.tangent_x;
    motion.direction_z = facts->desired.tangent_z;
    source = MovementDirectionSource::RouteTangent;
  } else {
    auto const facing =
        Game::Systems::direction_from_yaw_degrees(parts.transform->rotation.y);
    motion.direction_x = facing.x;
    motion.direction_z = facing.z;
  }
  normalize_xz(motion.direction_x, motion.direction_z);
  if (facts != nullptr) {
    facts->direction_source = source;
  }
}

void finalize_motion_entity(World& world,
                            Entity& entity,
                            TransformComponent& transform,
                            MotionPresentationComponent& motion,
                            float delta_time,
                            float safe_dt) {
  if (delta_time <= 0.0F && motion.classified) {
    motion.state_changed = false;
    motion.snapshot_valid = true;
    return;
  }
  MotionParts const parts = gather_motion_parts(entity, transform, motion);
  update_chase_intent(world, parts);
  apply_motion_target(world, parts);
  bool const moved_last_tick = motion.has_velocity;
  observe_motion(parts, safe_dt);
  motion.source = motion_source(parts);
  motion.set_state(classify_motion_state(parts, moved_last_tick));
  apply_motion_direction(parts);
  motion.classified = motion.classified || delta_time > 0.0F;
  motion.snapshot_valid = true;
}

void publish_movement_trace_sample(World& world,
                                   MovementTrace& trace,
                                   EntityID id,
                                   MovementFactsComponent& facts,
                                   TransformComponent& transform,
                                   UnitComponent& unit) {
  Entity* entity = world.get_entity(id);
  if (entity == nullptr) {
    return;
  }
  auto const* movement = entity->get_component<MovementComponent>();
  auto const* motion = entity->get_component<MotionPresentationComponent>();

  MovementTroopSample sample;
  sample.session_id = world.instance_id();
  sample.tick = world.tick_id();
  sample.entity_id = id;
  sample.owner_id = unit.owner_id;
  sample.troop_type = static_cast<std::uint8_t>(unit.spawn_type);
  sample.state = facts.progress.state;
  sample.root_x = transform.position.x;
  sample.root_z = transform.position.z;
  sample.root_yaw = transform.rotation.y;
  if (facts.previous_root.valid) {
    sample.previous_root_x = facts.previous_root.x;
    sample.previous_root_z = facts.previous_root.z;
    sample.previous_root_yaw = facts.previous_root.yaw;
  } else if (motion != nullptr) {
    sample.previous_root_x = motion->previous_x;
    sample.previous_root_z = motion->previous_z;
    sample.previous_root_yaw = motion->previous_rotation_y;
  }
  if (motion != nullptr) {
    sample.presentation_valid = world.presentation_enabled();
    sample.presentation_state = static_cast<std::uint8_t>(motion->state);
    sample.presentation_speed = motion->speed;
    sample.presentation_dir_x = motion->direction_x;
    sample.presentation_dir_z = motion->direction_z;
  }
  if (movement != nullptr) {
    auto const& route = movement->get_route();
    auto const corners = route.corners().size();
    auto const destination = movement->get_destination();
    sample.command_sequence = movement->get_order_sequence();
    sample.cohesion_pace = movement->get_declared_group_pace();
    sample.requested_goal_x = destination.x;
    sample.requested_goal_z = destination.z;
    sample.resolved_goal_x = route.end().x;
    sample.resolved_goal_z = route.end().z;
    // A formation can replace the road after the route follower ran.
    // Read both distances from the road that owns these waypoints.
    sample.road_length = route.length();
    sample.remaining_arclength = route.remaining();
    sample.waypoint_index =
        static_cast<std::uint32_t>(corners - route.corners_ahead().size());
    sample.waypoint_count = static_cast<std::uint32_t>(corners);
    sample.waypoint_x = route.next_corner().x;
    sample.waypoint_z = route.next_corner().z;
    sample.envelope_radius = movement->get_navigation_clearance();
  }
  sample.lookahead_x = facts.desired.lookahead_x;
  sample.lookahead_z = facts.desired.lookahead_z;
  sample.tangent_x = facts.desired.tangent_x;
  sample.tangent_z = facts.desired.tangent_z;
  sample.desired_vx = facts.desired.velocity_x;
  sample.desired_vz = facts.desired.velocity_z;
  sample.avoidance_dx = facts.steering.correction_x;
  sample.avoidance_dz = facts.steering.correction_z;
  sample.steered_vx = facts.steering.velocity_x;
  sample.steered_vz = facts.steering.velocity_z;
  sample.neighbor_count = facts.steering.neighbor_count;
  sample.body_overlap = facts.steering.body_overlap;
  sample.solver_result = static_cast<std::uint8_t>(facts.steering.result);
  sample.has_contact = facts.motor.has_contact;
  sample.contact_nx = facts.motor.contact_nx;
  sample.contact_nz = facts.motor.contact_nz;
  sample.accepted_dx = facts.motor.accepted_dx;
  sample.accepted_dz = facts.motor.accepted_dz;
  sample.accepted_vx = facts.motor.accepted_vx;
  sample.accepted_vz = facts.motor.accepted_vz;
  sample.rejected_dx = facts.motor.rejected_dx;
  sample.rejected_dz = facts.motor.rejected_dz;
  sample.penetration_depth = facts.motor.penetration_depth;
  sample.route_advance = facts.progress.route_advance;
  sample.lateral_route_error = facts.progress.lateral_route_error;
  sample.order_seconds = facts.progress.order_seconds;
  sample.blocked_steps = facts.progress.blocked_steps;
  sample.repath_count = facts.progress.repath_count;
  sample.repath_reason = facts.progress.repath_reason;
  sample.stalled_seconds = facts.progress.stalled_seconds;
  sample.recovery_rung = facts.progress.stall.rung;
  sample.recovery_attempts = facts.progress.stall.recovery_attempts;
  sample.abandon_count = facts.progress.stall.abandon_count;
  sample.traversal_mode = facts.traversal.mode;
  sample.portal_id = facts.traversal.portal_id;
  sample.current_files = facts.traversal.current_files;
  sample.target_files = facts.traversal.target_files;
  sample.transition_progress = facts.traversal.transition_progress;
  sample.mode_dwell_seconds = facts.traversal.mode_dwell_seconds;
  sample.soldier_body_radius = facts.traversal.soldier_body_radius;
  sample.corridor_half_width = facts.traversal.corridor_half_width;
  sample.formation_half_width = facts.traversal.desired_half_width;
  sample.file_spacing = facts.traversal.file_spacing;
  sample.lateral_scale = facts.traversal.lateral_scale;
  sample.about_faced = facts.traversal.about_faced;
  sample.normal_files = facts.traversal.normal_files;
  sample.direction_source = facts.direction_source;
  trace.record(sample);
}

} // namespace

void begin_motion_presentation_frame(World& world) {
  auto const unit_ids = world.entities_with<UnitComponent>();
  for (EntityID const id : unit_ids) {
    Entity* entity = world.get_entity(id);
    if (entity == nullptr) {
      continue;
    }
    auto* transform = entity->get_component<TransformComponent>();
    if (transform == nullptr) {
      continue;
    }
    auto* motion = get_or_add_component<MotionPresentationComponent>(*entity);
    if (motion == nullptr) {
      continue;
    }
    motion->previous_x = transform->position.x;
    motion->previous_y = transform->position.y;
    motion->previous_z = transform->position.z;
    motion->previous_rotation_y = transform->rotation.y;
    motion->snapshot_valid = false;
    motion->initialized = true;
  }
}

void publish_movement_trace_frame(World& world, float delta_time) {
  auto& trace = MovementTrace::instance();
  trace.configure_from_environment();
  if (!trace.enabled()) {
    return;
  }
  trace.set_fixed_step_seconds(delta_time);

  world.each<MovementFactsComponent, TransformComponent, UnitComponent>(
      [&world, &trace](EntityID id,
                       MovementFactsComponent& facts,
                       TransformComponent& transform,
                       UnitComponent& unit) {
        publish_movement_trace_sample(world, trace, id, facts, transform, unit);
      });
}

void finalize_motion_presentation_frame(World& world, float delta_time) {
  const float safe_dt = std::max(delta_time, 1.0e-5F);
  world.each<MotionPresentationComponent, TransformComponent, UnitComponent>(
      [&world, delta_time, safe_dt](EntityID id,
                                    MotionPresentationComponent& motion,
                                    TransformComponent& transform,
                                    UnitComponent&) {
        Entity* entity = world.get_entity(id);
        if (entity == nullptr) {
          return;
        }
        finalize_motion_entity(world, *entity, transform, motion, delta_time, safe_dt);
      });
}

} // namespace Engine::Core
