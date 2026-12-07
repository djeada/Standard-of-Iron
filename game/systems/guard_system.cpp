#include "guard_system.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "../core/ambient_session.h"
#include "../core/component_commander.h"
#include "../core/component_gameplay.h"
#include "../core/system_context.h"
#include "../core/world.h"
#include "../units/combat_role.h"
#include "../units/rigid_body.h"
#include "combat_system/combat_utils.h"
#include "combat_system/target_rules.h"
#include "movement/command_service.h"
#include "movement/order_service.h"
#include "run_stamina.h"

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
// A commander out-walks the rank and file. Left this far behind, a retinue
// runs; back at heel, it walks again.
constexpr float k_retinue_run_distance = 7.0F;
constexpr float k_retinue_walk_distance = 3.5F;
// Healers, builders and civilians following someone into a battle stop short of
// it. Close enough that a healer still reaches the line from behind.
constexpr float k_fighting_standoff = 4.0F;
constexpr float k_hang_back_tolerance = 0.6F;
constexpr float k_retreat_step = 1.5F;
constexpr int k_retreat_steps = 16;

auto nearest_enemy_fighter(Engine::Core::World& world,
                           int owner_id,
                           const QVector3D& spot) -> std::optional<QVector3D> {
  std::vector<Engine::Core::EntityID> nearby;
  Combat::collect_unit_ids_near(world, spot.x(), spot.z(), k_fighting_standoff, nearby);
  const auto& owners = *Game::Session::services_for(world).owners;
  std::optional<QVector3D> nearest;
  float nearest_distance = k_fighting_standoff;
  for (auto const id : nearby) {
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
    auto const* transform = world.try_get<Engine::Core::TransformComponent>(id);
    if (unit == nullptr || transform == nullptr || unit->health <= 0 ||
        !Game::Units::pursues_targets(unit->spawn_type) ||
        !Combat::owners_are_hostile(owners, owner_id, unit->owner_id)) {
      continue;
    }
    float const distance =
        std::hypot(transform->position.x - spot.x(), transform->position.z - spot.z());
    if (distance < nearest_distance) {
      nearest_distance = distance;
      nearest = QVector3D(transform->position.x, 0.0F, transform->position.z);
    }
  }
  return nearest;
}

// The first enemy a follower would come within reach of on a straight walk from
// where it is to `post`. The whole walk counts: a post on the far side of a
// fight may itself be quiet.
auto enemy_on_the_way(Engine::Core::World& world,
                      int owner_id,
                      const QVector3D& from,
                      const QVector3D& post) -> std::optional<QVector3D> {
  QVector3D const walk = post - from;
  int const samples = std::max(
      1, static_cast<int>(std::ceil(walk.length() / (k_fighting_standoff * 0.5F))));
  for (int sample = 0; sample <= samples; ++sample) {
    auto const enemy = nearest_enemy_fighter(
        world,
        owner_id,
        from + (walk * (static_cast<float>(sample) / static_cast<float>(samples))));
    if (enemy.has_value()) {
      return enemy;
    }
  }
  return std::nullopt;
}

// Where a follower that does not fight should stand instead of walking to
// `post` when that would take it into the thick of it: straight back from the
// enemy toward the side the follower is on, or where it already is if there is
// no clear ground that way. Empty when the walk is safe.
auto spot_clear_of_fighting(Engine::Core::World& world,
                            int owner_id,
                            const QVector3D& post,
                            const QVector3D& follower) -> std::optional<QVector3D> {
  auto const threat = enemy_on_the_way(world, owner_id, follower, post);
  if (!threat.has_value()) {
    return std::nullopt;
  }
  QVector3D back = follower - *threat;
  if (back.lengthSquared() < 0.01F) {
    back = post - *threat;
  }
  if (back.lengthSquared() < 0.01F) {
    back = QVector3D(1.0F, 0.0F, 0.0F);
  }
  back.normalize();
  for (int step = 1; step <= k_retreat_steps; ++step) {
    QVector3D const spot =
        *threat + (back * (k_fighting_standoff +
                           (k_retreat_step * static_cast<float>(step - 1))));
    if (!nearest_enemy_fighter(world, owner_id, spot).has_value()) {
      return spot;
    }
  }
  return follower;
}

void hang_back(Engine::Core::World& world,
               Engine::Core::Entity& entity,
               Engine::Core::GuardModeComponent& guard,
               const Engine::Core::MovementComponent& movement,
               const Engine::Core::TransformComponent& transform,
               const QVector3D& spot) {
  if (std::hypot(spot.x() - transform.position.x, spot.z() - transform.position.z) <=
      k_hang_back_tolerance) {
    if (movement.get_has_target()) {
      OrderService::reset_movement(&entity);
    }
    guard.returning_to_guard_position = false;
    return;
  }
  if (movement.get_has_target() && guard.returning_to_guard_position) {
    float const goal_x = movement.get_has_requested_goal()
                             ? movement.get_requested_goal_x()
                             : movement.get_goal_x();
    float const goal_z = movement.get_has_requested_goal()
                             ? movement.get_requested_goal_z()
                             : movement.get_goal_y();
    if (std::hypot(goal_x - spot.x(), goal_z - spot.z()) <= k_hang_back_tolerance) {
      return;
    }
  }
  guard.returning_to_guard_position = true;
  CommandService::MoveOptions options;
  options.kind = MoveOrderKind::GuardReturn;
  CommandService::move_unit(world, entity.get_id(), spot, options);
}

void keep_pace_with_commander(Engine::Core::Entity& follower,
                              const Engine::Core::TransformComponent& transform,
                              const QVector3D& post) {
  auto* stamina = ensure_run_stamina(follower);
  if (stamina == nullptr) {
    return;
  }
  float const gap =
      std::hypot(post.x() - transform.position.x, post.z() - transform.position.z);
  if (gap > k_retinue_run_distance) {
    stamina->run_requested = true;
  } else if (gap < k_retinue_walk_distance) {
    stamina->run_requested = false;
  }
}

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
      if (context.try_get<Engine::Core::CommanderComponent>(
              guard_mode->guarded_entity_id) != nullptr) {
        keep_pace_with_commander(*entity, transform_ref, *post);
      }
      if (!Game::Units::pursues_targets(unit_ref.spawn_type)) {
        auto const spot = spot_clear_of_fighting(
            context.world(),
            unit_ref.owner_id,
            *post,
            QVector3D(transform_ref.position.x, 0.0F, transform_ref.position.z));
        if (spot.has_value()) {
          hang_back(
              context.world(), *entity, *guard_mode, *movement, transform_ref, *spot);
          continue;
        }
      }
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
