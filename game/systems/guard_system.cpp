#include "guard_system.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "../core/component_gameplay.h"
#include "../core/system_context.h"
#include "../core/world.h"
#include "../units/rigid_body.h"
#include "combat_system/combat_utils.h"
#include "movement/command_service.h"
#include "movement/order_service.h"

namespace Game::Systems {

namespace {

constexpr float k_follow_goal_tolerance = 0.5F;
constexpr float k_escort_goal_tolerance = 1.35F;

// A guarded unit or wagon that moves faster than this is followed on the move:
// the escort aims a little ahead of its post and walks at the post's pace, so it
// travels beside the wagon instead of hurrying to the post, stopping, and
// hurrying again every time the post slides away.
constexpr float k_moving_post_speed = 0.5F;
constexpr float k_post_jump_distance = 1.0F;
constexpr float k_follow_lead_seconds = 2.5F;
constexpr float k_follow_pace_margin = 1.15F;
constexpr float k_follow_pace_floor_fraction = 0.6F;
constexpr float k_follow_lead_near = 4.0F;
constexpr float k_follow_lead_far = 10.0F;
constexpr float k_follow_pace_engage_distance = 4.0F;
constexpr float k_follow_pace_release_distance = 7.0F;
constexpr float k_follow_lead_tolerance = 1.85F;
constexpr float k_follow_lead_tolerance_per_metre = 0.25F;
constexpr float k_guarded_velocity_smoothing = 0.4F;

void follow_moving_post(Engine::Core::World& world,
                        Engine::Core::Entity& entity,
                        Engine::Core::GuardModeComponent& guard,
                        const Engine::Core::MovementComponent& movement,
                        const Engine::Core::TransformComponent& transform,
                        const QVector3D& post,
                        const QVector3D& velocity,
                        float unit_speed) {
  float const speed = velocity.length();
  float const gap =
      std::hypot(post.x() - transform.position.x, post.z() - transform.position.z);
  // Close by, aim a little ahead so the escort walks beside the wagon; far
  // behind, head for the post itself. The lead fades in between, so the goal
  // never jumps as the escort closes the gap.
  float const lead_weight = std::clamp(
      (k_follow_lead_far - gap) / (k_follow_lead_far - k_follow_lead_near), 0.0F, 1.0F);
  QVector3D const lead = post + (velocity * (k_follow_lead_seconds * lead_weight));
  float const tolerance =
      std::max(k_follow_lead_tolerance, gap * k_follow_lead_tolerance_per_metre);
  // Walk at the wagon's pace once beside it, with some hysteresis so an escort
  // hovering near the boundary does not keep switching between pacing and not.
  bool const pacing_now = movement.get_has_target() &&
                          guard.returning_to_guard_position &&
                          movement.get_declared_group_pace() > 0.0F;
  bool const wants_pace = gap < (pacing_now ? k_follow_pace_release_distance
                                            : k_follow_pace_engage_distance);
  float const own_speed = unit_speed > 0.0F ? unit_speed : speed;
  float const pace = wants_pace
                         ? std::min(own_speed,
                                    std::max(speed * k_follow_pace_margin,
                                             own_speed * k_follow_pace_floor_fraction))
                         : 0.0F;

  if (movement.get_has_target() && guard.returning_to_guard_position) {
    float const goal_x = movement.get_has_requested_goal()
                             ? movement.get_requested_goal_x()
                             : movement.get_goal_x();
    float const goal_z = movement.get_has_requested_goal()
                             ? movement.get_requested_goal_z()
                             : movement.get_goal_y();
    bool const goal_still_leads =
        std::hypot(goal_x - lead.x(), goal_z - lead.z()) <= tolerance;
    bool const pace_still_fits =
        (pace > 0.0F) == (movement.get_declared_group_pace() > 0.0F);
    if (goal_still_leads && pace_still_fits) {
      return;
    }
  }

  guard.returning_to_guard_position = true;
  CommandService::MoveOptions options;
  options.kind = MoveOrderKind::GuardReturn;
  options.pace = pace;
  CommandService::move_unit(world, entity.get_id(), lead, options);
}

} // namespace

auto GuardSystem::guarded_velocity(Engine::Core::SystemContext& context,
                                   Engine::Core::EntityID guarded) -> QVector3D {
  auto const* transform = context.try_get<Engine::Core::TransformComponent>(guarded);
  if (transform == nullptr) {
    m_guarded.erase(guarded);
    return {};
  }
  QVector3D const here(transform->position.x, 0.0F, transform->position.z);
  auto [it, inserted] = m_guarded.try_emplace(guarded);
  GuardedMotion& motion = it->second;
  if (!inserted && motion.tick == m_tick) {
    return motion.velocity;
  }
  float const delta_time = context.delta_time();
  bool const continuous = !inserted && motion.tick + 1U == m_tick;
  QVector3D const step = here - motion.position;
  if (continuous && delta_time > 0.0F && step.length() < k_post_jump_distance) {
    float const blend =
        std::clamp(delta_time / k_guarded_velocity_smoothing, 0.0F, 1.0F);
    motion.velocity += ((step / delta_time) - motion.velocity) * blend;
  } else {
    motion.velocity = {};
  }
  motion.position = here;
  motion.tick = m_tick;
  return motion.velocity;
}

void GuardSystem::run(Engine::Core::SystemContext& context) {
  ++m_tick;
  if (m_guarded.size() > 512U) {
    std::erase_if(m_guarded,
                  [this](const auto& item) { return item.second.tick + 1U < m_tick; });
  }

  for (auto [entity_id, guard_mode_ref, movement_ref, transform_ref, unit_ref] :
       context.view<Engine::Core::GuardModeComponent,
                    Engine::Core::MovementComponent,
                    const Engine::Core::TransformComponent,
                    const Engine::Core::UnitComponent>()) {
    auto* guard_mode = &guard_mode_ref;
    auto* movement = &movement_ref;

    if (!guard_mode->active || !guard_mode->has_guard_target || unit_ref.health <= 0) {
      continue;
    }

    auto* entity = context.world().get_entity(entity_id);
    auto const post = Combat::guard_post_of(entity);
    if (!post.has_value()) {
      continue;
    }

    QVector3D const post_velocity =
        guard_mode->guarded_entity_id != 0
            ? guarded_velocity(context, guard_mode->guarded_entity_id)
            : QVector3D();

    const auto* attack_target =
        context.try_get<Engine::Core::AttackTargetComponent>(entity_id);
    if ((attack_target != nullptr) && attack_target->target_id != 0) {
      continue;
    }
    if (guard_mode->guarded_entity_id != 0) {
      guard_mode->guard_position_x = post->x();
      guard_mode->guard_position_z = post->z();
    }

    float threshold = -1.0F;
    if (guard_mode->guarded_entity_id != 0) {
      threshold = Combat::k_guard_follow_threshold;
      if (post_velocity.length() > k_moving_post_speed) {
        follow_moving_post(context.world(),
                           *entity,
                           *guard_mode,
                           *movement,
                           transform_ref,
                           *post,
                           post_velocity,
                           unit_ref.speed);
        continue;
      }
      auto const* target =
          context.try_get<Engine::Core::UnitComponent>(guard_mode->guarded_entity_id);
      // Escorting a rigid body (a wagon): the post walks beside it, so the
      // escort keeps its requested goal and settles where it halts.
      bool const escorting_a_body =
          target != nullptr && Game::Units::rigid_body_shape(target->spawn_type);
      bool const use_requested_goal =
          escorting_a_body && movement->get_has_requested_goal();
      float const goal_x = use_requested_goal ? movement->get_requested_goal_x()
                                              : movement->get_goal_x();
      float const goal_z = use_requested_goal ? movement->get_requested_goal_z()
                                              : movement->get_goal_y();
      float const tolerance =
          escorting_a_body ? k_escort_goal_tolerance : k_follow_goal_tolerance;
      bool const heading_to_a_stale_post =
          movement->get_has_target() && (std::abs(goal_x - post->x()) >= tolerance ||
                                         std::abs(goal_z - post->z()) >= tolerance);
      if (heading_to_a_stale_post && guard_mode->returning_to_guard_position) {
        // The post stopped (the wagon halted) while we were walking to a point
        // ahead of it. Already beside it: stand here rather than walk on past
        // and then turn back.
        float const gap = std::hypot(post->x() - transform_ref.position.x,
                                     post->z() - transform_ref.position.z);
        float const halt_settle_radius =
            escorting_a_body ? std::max(threshold, k_follow_lead_seconds * 1.5F + 1.0F)
                             : threshold;
        if (gap <= halt_settle_radius) {
          OrderService::reset_movement(entity);
          guard_mode->returning_to_guard_position = false;
          continue;
        }
      }
      if (heading_to_a_stale_post) {
        guard_mode->returning_to_guard_position = false;
      }
    }
    Combat::send_guard_home(context.world(), entity, threshold);
  }
}

auto GuardSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(
      Reads<UnitComponent,
            TransformComponent,
            AttackTargetComponent,
            BuildingComponent,
            PendingRemovalComponent>{},
      Writes<GuardModeComponent, MovementComponent, AttackComponent>{});
}

} // namespace Game::Systems
