#include "game/commander/commander_targeting.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <optional>
#include <vector>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_heading.h"
#include "game/commander/commander_primary_scan.h"
#include "game/core/commander_flight.h"
#include "game/core/component.h"
#include "game/core/duellist.h"
#include "game/core/fighter_cue.h"
#include "game/core/simulation_timing.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/combat_system/target_rules.h"
#include "game/systems/duel/duel_tactics.h"
#include "game/systems/rpg_combat_system/commander_sight.h"
#include "game/systems/rpg_combat_system/rpg_bow_aim.h"
#include "game/systems/rpg_combat_system/rpg_bow_draw.h"
#include "game/systems/rpg_combat_system/rpg_commander_damage.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/util/planar_math.h"

namespace Game::Commander {

namespace {

constexpr float k_lock_range = 20.0F;
constexpr float k_lock_max_angle_degrees = 70.0F;
constexpr float k_lock_lost_seconds = 0.35F;
// At a sword's reach a sidestep changes the bearing by almost 180° a second.
constexpr float k_lock_full_authority_distance = 0.88F;
constexpr float k_lock_max_turn_degrees_per_second = 240.0F;
constexpr float k_manual_override_seconds = 0.35F;
constexpr float k_look_away_release_degrees = 75.0F;

struct LockCandidate {
  Engine::Core::EntityID id = 0;
  std::uint16_t soldier_slot{CommanderTargeting::k_no_slot};
  float angle_diff = 0.0F;
  float distance_sq = 0.0F;
  bool visible = false;
};

auto better_soldier(const LockCandidate& resolved, const LockCandidate& best) -> bool {
  return std::abs(resolved.angle_diff) < std::abs(best.angle_diff) ||
         (std::abs(resolved.angle_diff) == std::abs(best.angle_diff) &&
          resolved.distance_sq < best.distance_sq);
}

// From how far off he can be locked on to, and beyond what he is let go again.
struct LockReach {
  float range;
  float drop;
};

// A champion in the arena has come for one man, who can face him from wherever he is.
auto lock_reach(const Engine::Core::World& world,
                Engine::Core::EntityID foe) -> LockReach {
  return world.has<Engine::Core::DuellistComponent>(foe)
             ? LockReach{.range = 48.0F, .drop = 54.0F}
             : LockReach{.range = k_lock_range, .drop = 26.0F};
}

auto best_soldier_in_reach(Engine::Core::World& world,
                           Engine::Core::Entity& candidate,
                           const QVector3D& origin,
                           float view_yaw) -> std::optional<LockCandidate> {
  std::optional<LockCandidate> best_soldier;
  float const range = lock_reach(world, candidate.get_id()).range;
  for (auto const& soldier :
       Game::Systems::RpgCombat::live_soldier_targets(candidate)) {
    const float dx = soldier.position.x() - origin.x();
    const float dz = soldier.position.z() - origin.z();
    const float distance_sq = dx * dx + dz * dz;
    if (distance_sq > range * range) {
      continue;
    }
    const float angle_diff = Game::Systems::signed_yaw_delta(
        view_yaw, std::atan2(dx, dz) * k_radians_to_degrees);
    if (std::abs(angle_diff) > k_lock_max_angle_degrees ||
        !has_clear_sight(world, origin, soldier.position, candidate.get_id())) {
      continue;
    }
    LockCandidate const resolved{
        candidate.get_id(), soldier.soldier_slot, angle_diff, distance_sq, true};
    if (!best_soldier.has_value() || better_soldier(resolved, *best_soldier)) {
      best_soldier = resolved;
    }
  }
  return best_soldier;
}

// Every unit the commander may lock on to whose men can stand within lock
// range of `origin`: a troop's centre may be a formation's depth further out.
// Taking, cycling and switching a lock all choose from this one set.
template <typename Visit>
void for_each_lockable_unit(Engine::Core::World& world,
                            Engine::Core::EntityID commander_id,
                            int local_owner_id,
                            const QVector3D& origin,
                            Visit&& visit) {
  auto& owners = Game::Session::session_for(world).owners();
  std::vector<Engine::Core::EntityID> nearby;
  world.spatial_index().refresh(world);
  world.spatial_index().for_each_in_radius(
      origin.x(),
      origin.z(),
      k_lock_range + k_formation_reach,
      [&nearby, commander_id](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (entry.id != commander_id) {
          nearby.push_back(entry.id);
        }
      });
  for (auto [champion, duellist] : world.view<Engine::Core::DuellistComponent>()) {
    if (std::find(nearby.begin(), nearby.end(), champion) == nearby.end()) {
      nearby.push_back(champion);
    }
  }
  for (Engine::Core::EntityID const candidate_id : nearby) {
    auto* candidate = world.get_entity(candidate_id);
    if (candidate == nullptr ||
        Game::Systems::Combat::evaluate_target(
            owners,
            local_owner_id,
            candidate,
            {.intent = Game::Systems::Combat::EngagementIntent::AutoAcquired,
             .allow_buildings = false}) != Game::Systems::Combat::TargetRefusal::None) {
      continue;
    }
    visit(*candidate);
  }
}

auto collect_lock_candidates(Engine::Core::World& world,
                             Engine::Core::EntityID commander_id,
                             int local_owner_id,
                             const QVector3D& origin,
                             float view_yaw) -> std::vector<LockCandidate> {
  std::vector<LockCandidate> candidates;
  for_each_lockable_unit(
      world,
      commander_id,
      local_owner_id,
      origin,
      [&](Engine::Core::Entity& candidate) {
        if (auto best = best_soldier_in_reach(world, candidate, origin, view_yaw);
            best.has_value()) {
          candidates.push_back(*best);
        }
      });
  return candidates;
}

auto nearest_to_centre(const std::vector<LockCandidate>& candidates)
    -> const LockCandidate& {
  return *std::min_element(candidates.begin(),
                           candidates.end(),
                           [](const LockCandidate& a, const LockCandidate& b) {
                             if (a.visible != b.visible) {
                               return a.visible && !b.visible;
                             }
                             if (std::abs(a.angle_diff) != std::abs(b.angle_diff)) {
                               return std::abs(a.angle_diff) < std::abs(b.angle_diff);
                             }
                             return a.distance_sq < b.distance_sq;
                           });
}

auto next_in_sweep(std::vector<LockCandidate>& candidates,
                   Engine::Core::EntityID current) -> const LockCandidate& {
  std::stable_sort(candidates.begin(),
                   candidates.end(),
                   [](const LockCandidate& a, const LockCandidate& b) {
                     if (a.angle_diff != b.angle_diff) {
                       return a.angle_diff < b.angle_diff;
                     }
                     return a.distance_sq < b.distance_sq;
                   });
  auto it = std::find_if(candidates.begin(),
                         candidates.end(),
                         [current](const LockCandidate& c) { return c.id == current; });
  if (it == candidates.end() || std::next(it) == candidates.end()) {
    return candidates.front();
  }
  return *std::next(it);
}

void clear_published_lock(Engine::Core::Entity& commander) {
  if (auto* targets =
          commander.get_component<Engine::Core::RpgCommanderTargetComponent>()) {
    targets->explicit_lock_target_id = 0;
    targets->explicit_lock_soldier_slot = CommanderTargeting::k_no_slot;
    targets->aim_candidate_id = 0;
    targets->aim_candidate_soldier_slot = CommanderTargeting::k_no_slot;
    targets->aim_candidate_in_range = false;
  }
}

} // namespace

void CommanderTargeting::reset() {
  release_lock();
  m_primary_target_slot = k_no_slot;
}

auto CommanderTargeting::locked_position(Engine::Core::World& world) const
    -> std::optional<QVector3D> {
  if (m_locked_target_id == 0) {
    return std::nullopt;
  }
  auto* target = world.get_entity(m_locked_target_id);
  auto* target_unit = (target != nullptr)
                          ? target->get_component<Engine::Core::UnitComponent>()
                          : nullptr;
  auto const target_sample = target != nullptr
                                 ? Game::Systems::RpgCombat::resolve_soldier_target(
                                       *target, m_locked_target_slot)
                                 : std::nullopt;
  if (target_sample && target_sample->soldier_slot == m_locked_target_slot &&
      target_unit != nullptr && target_unit->health > 0) {
    return target_sample->position;
  }
  return std::nullopt;
}

auto CommanderTargeting::cycle_lock(Engine::Core::World& world,
                                    Engine::Core::EntityID commander_id,
                                    int local_owner_id,
                                    float view_yaw) -> bool {
  Engine::Core::Timing::ScopedAccumulator const lock_scope(
      Engine::Core::Timing::commander_targeting());
  auto* commander = controlled_commander(world, commander_id, local_owner_id);
  if (commander == nullptr) {
    return false;
  }
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr) {
    return false;
  }

  const QVector3D origin =
      feet_of(commander->get_component<Engine::Core::CommanderComponent>(), *transform);
  auto candidates =
      collect_lock_candidates(world, commander_id, local_owner_id, origin, view_yaw);

  if (candidates.empty()) {
    release_lock();
    clear_published_lock(*commander);
    return false;
  }

  LockCandidate const chosen = m_locked_target_id == 0
                                   ? nearest_to_centre(candidates)
                                   : next_in_sweep(candidates, m_locked_target_id);
  adopt_lock(*commander, chosen.id, chosen.soldier_slot);
  return true;
}

void CommanderTargeting::adopt_lock(Engine::Core::Entity& commander,
                                    Engine::Core::EntityID target_id,
                                    std::uint16_t soldier_slot) {
  m_locked_target_id = target_id;
  m_locked_target_slot = soldier_slot;
  m_soft_target_id = m_locked_target_id;
  m_soft_target_slot = m_locked_target_slot;
  m_lock_lost_timer = 0.0F;
  m_lock_spring_yaw_valid = false;
  m_lock_bearing.reset();
  m_lock_manual_override_timer = 0.0F;
  publish_cue(commander, Game::Audio::Cue::k_combat_lock_on);

  if (auto* rpg_targets =
          Engine::Core::get_or_add_component<Engine::Core::RpgCommanderTargetComponent>(
              &commander)) {
    rpg_targets->explicit_lock_target_id = m_locked_target_id;
    rpg_targets->explicit_lock_soldier_slot = m_locked_target_slot;
    rpg_targets->aim_candidate_id = m_soft_target_id;
    rpg_targets->aim_candidate_soldier_slot = m_soft_target_slot;
  }
}

auto CommanderTargeting::toggle_lock(Engine::Core::World& world,
                                     Engine::Core::EntityID commander_id,
                                     int local_owner_id,
                                     float view_yaw) -> LockToggle {
  Engine::Core::Timing::ScopedAccumulator const lock_scope(
      Engine::Core::Timing::commander_targeting());
  auto* commander = controlled_commander(world, commander_id, local_owner_id);
  if (commander == nullptr) {
    return LockToggle::NoTarget;
  }
  if (m_locked_target_id != 0) {
    release_lock();
    clear_published_lock(*commander);
    publish_cue(*commander, Game::Audio::Cue::k_ui_deselect);
    return LockToggle::Released;
  }
  return cycle_lock(world, commander_id, local_owner_id, view_yaw)
             ? LockToggle::Locked
             : LockToggle::NoTarget;
}

auto CommanderTargeting::switch_lock(Engine::Core::World& world,
                                     Engine::Core::EntityID commander_id,
                                     int local_owner_id,
                                     int direction) -> bool {
  Engine::Core::Timing::ScopedAccumulator const lock_scope(
      Engine::Core::Timing::commander_targeting());
  auto* commander = controlled_commander(world, commander_id, local_owner_id);
  auto const* transform = world.try_get<Engine::Core::TransformComponent>(commander_id);
  if (commander == nullptr || transform == nullptr || m_locked_target_id == 0 ||
      direction == 0) {
    return false;
  }
  auto const locked = locked_position(world);
  if (!locked.has_value()) {
    return false;
  }
  const QVector3D origin =
      feet_of(commander->get_component<Engine::Core::CommanderComponent>(), *transform);

  float const locked_bearing =
      std::atan2(locked->x() - origin.x(), locked->z() - origin.z()) *
      k_radians_to_degrees;
  constexpr float k_same_bearing_degrees = 1.0F;
  constexpr float k_switch_arc_degrees = 110.0F;
  constexpr float k_switch_degrees_per_metre = 8.0F;

  float const locked_distance =
      std::hypot(locked->x() - origin.x(), locked->z() - origin.z());

  Engine::Core::EntityID best_id = 0;
  std::uint16_t best_slot = k_no_slot;
  float best_score = std::numeric_limits<float>::max();
  for_each_lockable_unit(
      world, commander_id, local_owner_id, origin, [&](Engine::Core::Entity& unit) {
        auto* candidate = &unit;
        float const range = lock_reach(world, unit.get_id()).range;
        for (auto const& soldier :
             Game::Systems::RpgCombat::live_soldier_targets(*candidate)) {
          if (candidate->get_id() == m_locked_target_id &&
              soldier.soldier_slot == m_locked_target_slot) {
            continue;
          }
          float const dx = soldier.position.x() - origin.x();
          float const dz = soldier.position.z() - origin.z();
          float const distance_sq = (dx * dx) + (dz * dz);
          if (distance_sq > range * range) {
            continue;
          }
          float const offset = Game::Systems::signed_yaw_delta(
              locked_bearing, std::atan2(dx, dz) * k_radians_to_degrees);

          bool const on_side = direction > 0 ? offset < -k_same_bearing_degrees
                                             : offset > k_same_bearing_degrees;
          if (!on_side) {
            continue;
          }
          float const magnitude = std::abs(offset);
          if (magnitude > k_switch_arc_degrees) {
            continue;
          }

          float const deeper = std::max(0.0F, std::sqrt(distance_sq) - locked_distance);
          float const score = magnitude + (deeper * k_switch_degrees_per_metre);
          if (score >= best_score) {
            continue;
          }
          if (!has_clear_sight(world, origin, soldier.position, candidate->get_id())) {
            continue;
          }
          best_id = candidate->get_id();
          best_slot = soldier.soldier_slot;
          best_score = score;
        }
      });
  if (best_id == 0) {
    return false;
  }
  adopt_lock(*commander, best_id, best_slot);
  return true;
}

auto CommanderTargeting::measure_lock(Engine::Core::World& world,
                                      const QVector3D& feet,
                                      int owner,
                                      float view_yaw) -> std::optional<LockGeometry> {
  auto* target = world.get_entity(m_locked_target_id);
  if (target == nullptr ||
      !Game::Systems::Combat::may_attack(Game::Session::session_for(world).owners(),
                                         owner,
                                         target,
                                         {.allow_buildings = false})) {
    release_lock();
    return std::nullopt;
  }
  auto const target_sample =
      Game::Systems::RpgCombat::resolve_soldier_target(*target, m_locked_target_slot);
  if (!target_sample.has_value() ||
      target_sample->soldier_slot != m_locked_target_slot) {
    release_lock();
    return std::nullopt;
  }

  LockGeometry geometry;
  geometry.dx = target_sample->position.x() - feet.x();
  geometry.dz = target_sample->position.z() - feet.z();
  geometry.let_go_at = lock_reach(world, m_locked_target_id).drop;
  geometry.visible =
      has_clear_sight(world, feet, target_sample->position, m_locked_target_id);
  geometry.yaw_error = Game::Systems::signed_yaw_delta(
      view_yaw, std::atan2(geometry.dx, geometry.dz) * k_radians_to_degrees);
  return geometry;
}

void CommanderTargeting::drop_lock() {
  m_locked_target_id = 0;
  m_locked_target_slot = k_no_slot;
  m_lock_lost_timer = 0.0F;
  m_lock_spring_yaw_valid = false;
  m_lock_bearing.reset();
  m_lock_manual_override_timer = 0.0F;
}

void CommanderTargeting::release_lock() {
  drop_lock();
  m_soft_target_id = 0;
  m_soft_target_slot = k_no_slot;
}

auto CommanderTargeting::lock_expired(const LockGeometry& geometry, float dt) -> bool {
  if (std::hypot(geometry.dx, geometry.dz) > geometry.let_go_at) {
    m_lock_lost_timer += dt * 2.0F;
  } else if (!geometry.visible) {
    m_lock_lost_timer += dt;
  } else {
    m_lock_lost_timer = 0.0F;
  }
  if (m_lock_lost_timer <= k_lock_lost_seconds) {
    return false;
  }
  drop_lock();
  return true;
}

auto CommanderTargeting::spring_view(const LockGeometry& geometry,
                                     float view_yaw,
                                     float dt) -> float {
  float const target_distance =
      std::sqrt((geometry.dx * geometry.dx) + (geometry.dz * geometry.dz));
  float const close_range_authority =
      std::clamp((target_distance - k_lock_minimum_distance) /
                     (k_lock_full_authority_distance - k_lock_minimum_distance),
                 0.0F,
                 1.0F);

  float const manual_look =
      std::abs(Game::Systems::signed_yaw_delta(m_lock_spring_yaw, view_yaw));
  float const bearing = wrap_angle_degrees(view_yaw + geometry.yaw_error);
  float const motion =
      Game::Systems::signed_yaw_delta(m_lock_bearing.value_or(bearing), bearing);
  if (geometry.visible && close_range_authority > 0.0F) {
    m_lock_bearing = bearing;
  } else {
    m_lock_bearing.reset();
  }
  if (m_lock_spring_yaw_valid && manual_look > 0.05F) {
    m_lock_manual_override_timer = k_manual_override_seconds;
    if (target_distance > k_lock_minimum_distance &&
        std::abs(geometry.yaw_error) > k_look_away_release_degrees) {
      release_lock();
      return view_yaw;
    }
  }
  if (m_lock_manual_override_timer > 0.0F) {
    m_lock_manual_override_timer = std::max(0.0F, m_lock_manual_override_timer - dt);
    m_lock_spring_yaw = view_yaw;
    m_lock_spring_yaw_valid = true;
    return view_yaw;
  }

  float const near_weight = std::clamp((4.0F - target_distance) / 3.0F, 0.0F, 1.0F);
  float const response = geometry.visible ? std::lerp(8.5F, 19.0F, near_weight) : 3.5F;
  // Follow most of the change in bearing directly. The spring closes the
  // remaining gap without constantly lagging a sidestep or a running target.
  // Never carry the view past the target, or chase motion behind cover.
  float const follow = geometry.visible ? std::clamp(motion * 0.85F,
                                                     std::min(0.0F, geometry.yaw_error),
                                                     std::max(0.0F, geometry.yaw_error))
                                        : 0.0F;
  float step = std::lerp(follow, geometry.yaw_error, 1.0F - std::exp(-response * dt));
  float const step_limit =
      k_lock_max_turn_degrees_per_second * dt * close_range_authority;
  step = std::clamp(step, -step_limit, step_limit);
  view_yaw = wrap_angle_degrees(view_yaw + step);
  m_lock_spring_yaw = view_yaw;
  m_lock_spring_yaw_valid = true;
  return view_yaw;
}

// The two men face each other as the challenger raises his weapon to him. Only then: a
// player who looks away afterwards is left alone.
void CommanderTargeting::face_a_saluting_champion(Engine::Core::World& world,
                                                  Engine::Core::Entity& commander) {
  for (auto [champion, duellist] :
       world.entity_view<const Engine::Core::DuellistComponent>()) {
    if (duellist.stance != Engine::Core::DuelStance::Salute ||
        duellist.stance_left < Game::Systems::Duel::k_salute_seconds - 0.1F) {
      continue;
    }
    if (auto const he =
            Game::Systems::RpgCombat::resolve_soldier_target(champion, k_no_slot)) {
      adopt_lock(commander, champion.get_id(), he->soldier_slot);
      return;
    }
  }
}

auto CommanderTargeting::steer_view_toward_lock(Engine::Core::World& world,
                                                Engine::Core::Entity& commander,
                                                const LockSteerInput& input) -> float {
  if (m_locked_target_id == 0) {
    face_a_saluting_champion(world, commander);
  }
  if (m_locked_target_id == 0) {
    return input.view_yaw;
  }

  auto* body = commander.get_component<Engine::Core::TransformComponent>();
  auto const* unit = commander.get_component<Engine::Core::UnitComponent>();
  if (body == nullptr || unit == nullptr) {
    return input.view_yaw;
  }
  auto const feet =
      feet_of(commander.get_component<Engine::Core::CommanderComponent>(), *body);
  auto const geometry = measure_lock(world, feet, unit->owner_id, input.view_yaw);
  if (!geometry.has_value()) {
    return input.view_yaw;
  }

  // Backsteps and side rolls make space within a duel. Sprinting away leaves it.
  if (input.run && (input.backward || std::abs(geometry->yaw_error) > 95.0F)) {
    release_lock();
    return input.view_yaw;
  }
  if (lock_expired(*geometry, input.dt)) {
    return input.view_yaw;
  }
  return spring_view(*geometry, input.view_yaw, input.dt);
}

auto CommanderTargeting::find_primary_target(Engine::Core::World& world,
                                             Engine::Core::EntityID commander_id,
                                             int local_owner_id,
                                             float view_yaw,
                                             float extra_reach)
    -> Engine::Core::EntityID {
  Engine::Core::Timing::ScopedAccumulator const scope(
      Engine::Core::Timing::commander_targeting());
  m_primary_target_slot = k_no_slot;

  auto* commander = controlled_commander(world, commander_id, local_owner_id);
  if (commander == nullptr) {
    return 0;
  }

  auto* commander_transform =
      commander->get_component<Engine::Core::TransformComponent>();
  auto* commander_attack = commander->get_component<Engine::Core::AttackComponent>();
  if (commander_transform == nullptr) {
    return 0;
  }

  const float max_range =
      commander_reach(*commander, commander_attack) + std::max(0.0F, extra_reach);
  const float yaw_rad = view_yaw * k_degrees_to_radians;
  const PrimaryScan scan{
      world,
      commander,
      local_owner_id,
      feet_of(commander->get_component<Engine::Core::CommanderComponent>(),
              *commander_transform),
      QVector3D(std::sin(yaw_rad), 0.0F, std::cos(yaw_rad)),
      max_range};

  auto const found = pick_primary(scan,
                                  *commander,
                                  m_locked_target_id,
                                  m_locked_target_slot,
                                  m_soft_target_id,
                                  m_soft_target_slot);
  if (!found.has_value()) {
    m_soft_target_id = 0;
    m_soft_target_slot = k_no_slot;
    return 0;
  }
  m_primary_target_slot = found->soldier_slot;
  m_soft_target_id = found->entity_id;
  m_soft_target_slot = found->soldier_slot;
  return found->entity_id;
}

auto CommanderTargeting::resolve_aim_candidate(
    Engine::Core::World& world,
    Engine::Core::Entity& commander,
    Engine::Core::EntityID commander_id,
    int local_owner_id,
    Engine::Core::RpgCommanderAimComponent* aim,
    float view_yaw) -> Engine::Core::EntityID {
  if (aim == nullptr || aim->stance != Engine::Core::FpvWeaponStance::Bow) {
    return find_primary_target(world, commander_id, local_owner_id, view_yaw, 0.0F);
  }

  if (!aim->is_drawing()) {
    auto const* stamina = commander.get_component<Engine::Core::StaminaComponent>();
    aim->spread_degrees = Game::Systems::RpgCombat::aim_spread_degrees(
        *aim, stamina != nullptr ? stamina->get_stamina_ratio() : 1.0F);
    if (auto const* bow = Engine::Core::ranged_weapon_effect(&commander)) {
      aim->spread_degrees *= bow->steadiness;
    }
  }

  // Preview the unscattered shot, including cover between hand and reticle.
  namespace Bow = Game::Systems::RpgCombat;
  if (auto const* attack = commander.get_component<Engine::Core::AttackComponent>()) {
    float const range = std::max(1.0F, attack->range) + Bow::k_bow_overshoot_range;
    auto const shot = Bow::resolve_bow_shot(
        world, commander, *aim, Bow::commander_aim_ray(commander, *aim), range);
    if (shot.hit_body) {
      m_primary_target_slot = shot.hit.soldier_slot;
      return shot.hit.entity_id;
    }
  }
  m_primary_target_slot = k_no_slot;
  return 0;
}

void CommanderTargeting::publish_targets(Engine::Core::Entity& commander,
                                         Engine::Core::EntityID aim_candidate_id,
                                         float dt) {
  auto* rpg_targets =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderTargetComponent>(
          &commander);
  if (rpg_targets == nullptr) {
    return;
  }
  rpg_targets->explicit_lock_target_id = m_locked_target_id;
  rpg_targets->explicit_lock_soldier_slot = m_locked_target_slot;
  rpg_targets->aim_candidate_id = aim_candidate_id;
  rpg_targets->aim_candidate_soldier_slot =
      aim_candidate_id != 0 ? m_primary_target_slot : k_no_slot;
  rpg_targets->aim_candidate_in_range = aim_candidate_id != 0;

  rpg_targets->recent_hit_timer = std::max(0.0F, rpg_targets->recent_hit_timer - dt);
  if (rpg_targets->recent_hit_timer <= 0.0F) {
    rpg_targets->recent_hit_target_id = 0;
    rpg_targets->recent_hit_soldier_slot = k_no_slot;
  }
}

} // namespace Game::Commander
