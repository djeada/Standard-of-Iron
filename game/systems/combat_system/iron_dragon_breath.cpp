#include "iron_dragon_breath.h"

#include <algorithm>
#include <cmath>

#include "../../core/component_gameplay.h"
#include "../../core/world.h"
#include "../../units/iron_dragon_geometry.h"
#include "combat_utils.h"
#include "target_rules.h"

namespace Game::Systems::Combat {
namespace {

using namespace Engine::Core;

// Ordinary dragons retain their shorter attack and bank.
constexpr float k_breath_seconds = 2.40F;
constexpr float k_bank_phase = .74F;

struct BreathProfile {
  float duration;
  float cooldown;
  float blast_radius;
  float fire_radius;
  float fire_duration;
};

// Release occurs at 46% of each pass. Even the shortest warning leaves
// infantry 1.84 seconds to move out of a three-metre circle.
constexpr BreathProfile k_high_pass{4.8F, 5.3F, 3.0F, 2.3F, 4.0F};
constexpr BreathProfile k_lingering_fire{5.2F, 5.7F, 3.8F, 3.4F, 8.0F};
constexpr BreathProfile k_frenzy{4.0F, 4.3F, 3.0F, 2.8F, 5.0F};

auto prepare_warden_pass(World& world,
                         EntityID id,
                         SpecialAttackComponent& fire) -> float {
  auto* undead = world.try_get<UndeadComponent>(id);
  auto const* unit = world.try_get<UnitComponent>(id);
  auto* attack = world.try_get<AttackComponent>(id);
  if (!undead || !undead->warden_phase || !unit || !attack || unit->max_health <= 0) {
    return k_breath_seconds;
  }
  // Latch the new phase only on an inhale. A priest cannot undo a phase
  // and a hit during the warning cannot widen the already marked circle.
  int const phase = unit->health <= unit->max_health / 3       ? 3
                    : unit->health <= unit->max_health * 2 / 3 ? 2
                                                               : 1;
  undead->warden_phase = std::max(undead->warden_phase, phase);
  auto const& pass = undead->warden_phase == 3   ? k_frenzy
                     : undead->warden_phase == 2 ? k_lingering_fire
                                                 : k_high_pass;
  attack->cooldown = pass.cooldown;
  fire.splash_radius = pass.blast_radius;
  fire.fire_patch_radius = pass.fire_radius;
  fire.fire_patch_duration = pass.fire_duration;
  return pass.duration;
}

struct Mark {
  Entity* enemy;
  QVector3D centre;
  float distance_sq;
};

auto ground_distance_sq(const QVector3D& a, const QVector3D& b) -> float {
  float const dx = a.x() - b.x();
  float const dz = a.z() - b.z();
  return dx * dx + dz * dz;
}

auto mark_on_ground(const TransformComponent& at) -> QVector3D {
  return {at.position.x, at.position.y, at.position.z};
}

auto free_to_wheel(const World& world, Entity& dragon) -> bool {
  auto const id = dragon.get_id();
  // The Warden holds position while laying down its wider pools of fire.
  auto const* undead = world.try_get<UndeadComponent>(id);
  if (undead && undead->warden_phase == 2) {
    return false;
  }
  auto const* ai = world.try_get<AIControlledComponent>(id);
  auto const* formation = world.try_get<FormationModeComponent>(id);
  auto const* patrol = world.try_get<PatrolComponent>(id);
  auto const* order = world.try_get<PlayerOrderIntentComponent>(id);
  return ai != nullptr && !ai->leashed() && !is_unit_in_hold_mode(&dragon) &&
         !is_unit_in_guard_mode(&dragon) && !(formation && formation->active) &&
         !(patrol && patrol->patrolling) &&
         !(order && order->kind != PlayerOrderIntentKind::None);
}

// Fly a chord of the circle around the scorched ground. A close pass puts
// distance back between the dragon and the infantry underneath it.
auto next_firing_position(const TransformComponent& at,
                          const QVector3D& mark,
                          float range,
                          EntityID id) -> QVector3D {
  float const x = at.position.x - mark.x();
  float const z = at.position.z - mark.z();
  float const distance = std::hypot(x, z);
  float const ux = distance > .001F ? x / distance : 0.0F;
  float const uz = distance > .001F ? z / distance : -1.0F;
  float const radius = std::clamp(distance, range * .55F, range * .80F);
  float const side = id % 2U == 0 ? .6F : -.6F;
  return {mark.x() + radius * (.8F * ux - side * uz),
          0.0F,
          mark.z() + radius * (.8F * uz + side * ux)};
}

} // namespace

auto dragon_warning_seconds(const RpgCommanderActionComponent& action) -> float {
  if (!action.action_running) {
    return 0.0F;
  }
  constexpr float release = Game::Units::IronDragonGeometry::k_breath_release;
  const float remaining = release - action.normalized_action_time;
  return std::max(0.0F, remaining * action.action_duration);
}

auto dragon_breath_target(const CombatQueryContext& query,
                          Entity& dragon,
                          Entity& current,
                          float range) -> Entity* {
  if (query.world == nullptr) {
    return &current;
  }
  auto& world = *query.world;
  auto const id = dragon.get_id();
  auto const* order = world.try_get<AttackTargetComponent>(id);
  auto const* fire = world.try_get<SpecialAttackComponent>(id);
  auto const* at = world.try_get<TransformComponent>(id);
  auto const* unit = world.try_get<UnitComponent>(id);
  if (!fire || !at || !unit || fire->splash_radius <= 0.0F ||
      (order && order->is_player_command) || is_building(&current) ||
      is_airborne(&current)) {
    return &current;
  }

  // Only rank visible, legal targets. A hidden regiment cannot give its
  // neighbours away by increasing the expected number of hits.
  QVector3D const origin(at->position.x, at->position.y, at->position.z);
  std::vector<Mark> marks;
  auto& nearby = query.nearby_unit_ids;
  collect_unit_ids_near(
      world, origin.x(), origin.z(), range + k_combat_query_stale_margin, nearby);
  for (auto candidate : nearby) {
    auto* enemy = query.find_entity(candidate);
    auto const* position = world.try_get<TransformComponent>(candidate);
    if (!enemy || !position || enemy == &dragon || is_airborne(enemy) ||
        !may_attack(
            unit,
            enemy,
            {.intent = EngagementIntent::AutoAcquired, .allow_buildings = false}) ||
        !within_guard_reach(&dragon, enemy) || !is_in_range(&dragon, enemy, range)) {
      continue;
    }
    auto const centre = mark_on_ground(*position);
    marks.push_back({enemy, centre, ground_distance_sq(origin, centre)});
  }

  // A single squad is never worth changing targets for. Ties among groups
  // go to the nearer group, then the lower id (the spatial query is sorted).
  Entity* best = &current;
  int best_count = 1;
  float best_distance = 0.0F;
  float const radius_sq = fire->splash_radius * fire->splash_radius;
  for (auto const& mark : marks) {
    int const count = static_cast<int>(
        std::count_if(marks.begin(), marks.end(), [&](const Mark& other) {
          return ground_distance_sq(mark.centre, other.centre) <= radius_sq;
        }));
    if (count > best_count ||
        (count == best_count && mark.distance_sq < best_distance)) {
      best = mark.enemy;
      best_count = count;
      best_distance = mark.distance_sq;
    }
  }
  return best;
}

void commit_dragon_breath(World& world, Entity& dragon, Entity& target) {
  auto const id = dragon.get_id();
  auto* fire = world.try_get<SpecialAttackComponent>(id);
  auto* action = world.try_get<RpgCommanderActionComponent>(id);
  auto const* at = world.try_get<TransformComponent>(target.get_id());
  if (!fire || !action || !action->action_running || !at) {
    return;
  }
  action->action_duration = prepare_warden_pass(world, id, *fire);
  fire->breath_target.reset();
  fire->banking = false;
  if (!is_building(&target) && !is_airborne(&target)) {
    fire->breath_target = mark_on_ground(*at);
  }
}

auto continue_dragon_pass(World& world,
                          Entity& dragon,
                          bool attack_ready,
                          std::vector<CommandService::MoveIntent>& intents) -> bool {
  auto const id = dragon.get_id();
  auto* fire = world.try_get<SpecialAttackComponent>(id);
  auto const* action = world.try_get<RpgCommanderActionComponent>(id);
  auto const* order = world.try_get<AttackTargetComponent>(id);
  if (!fire || !fire->breath_target) {
    return false;
  }
  if (!action || !order || order->target_id != action->active_target_id ||
      suppresses_opportunistic_combat(&dragon)) {
    fire->breath_target.reset();
    fire->banking = false;
    return false;
  }
  // Tracking a retreating unit would erase the opportunity to dodge.
  if (action->action_running && action->normalized_action_time < k_bank_phase) {
    return true;
  }
  auto const* attack = world.try_get<AttackComponent>(id);
  auto const* at = world.try_get<TransformComponent>(id);
  auto* enemy = world.get_entity(order->target_id);
  if (attack_ready || (!action->action_running && !action->action_completed) ||
      order->is_player_command || action->last_hit_target_id != order->target_id ||
      !free_to_wheel(world, dragon) || !attack || !at ||
      !may_attack(world.try_get<UnitComponent>(id), enemy, {}) ||
      !is_in_range(&dragon, enemy, attack->range)) {
    if (!action->action_running) {
      fire->breath_target.reset();
      fire->banking = false;
    }
    return action->action_running;
  }
  if (!fire->banking) {
    auto const goal =
        next_firing_position(*at, *fire->breath_target, attack->range, id);
    intents.push_back({id, goal});
    fire->banking = true;
  }
  return true;
}

} // namespace Game::Systems::Combat
