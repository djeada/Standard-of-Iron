#include "assault_behavior.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <utility>
#include <vector>

#include "../../../core/ownership_constants.h"
#include "../../../units/spawn_type.h"
#include "../../../units/troop_type.h"
#include "../ai_stall_recovery.h"
#include "../ai_utils.h"
#include "systems/ai_system/ai_types.h"

namespace Game::Systems::AI {

namespace {

constexpr float k_assault_update_interval = 1.0F;
constexpr float k_engage_radius = 18.0F;
constexpr float k_engage_keep_radius = 28.0F;
constexpr float k_march_arrival_radius = 6.0F;
constexpr float k_formation_spread = 2.4F;

constexpr float k_wall_half_extent = 2.5F;
constexpr float k_gate_half_extent = 5.0F;
constexpr float k_barrier_search_radius = 120.0F;

constexpr float k_breach_stand_off = 2.0F;
constexpr float k_breach_spread = 1.6F;
constexpr float k_breach_engage_radius = 4.0F;

constexpr std::size_t k_max_assailants_on_a_commander = 3;

auto is_assault_unit(const EntitySnapshot& unit) -> bool {
  return unit.is_assault && unit.health > 0 && is_combat_role_unit(unit);
}

auto is_barrier(const ContactSnapshot& contact) -> bool {
  return contact.spawn_type == Game::Units::SpawnType::Barricade ||
         contact.spawn_type == Game::Units::SpawnType::WallSegment ||
         contact.spawn_type == Game::Units::SpawnType::WallGate;
}

auto barrier_half_extent(const ContactSnapshot& contact) -> float {
  return contact.spawn_type == Game::Units::SpawnType::WallGate ? k_gate_half_extent
                                                                : k_wall_half_extent;
}

auto distance_to_segment(float point_x,
                         float point_z,
                         float from_x,
                         float from_z,
                         float to_x,
                         float to_z) -> float {
  const float span_x = to_x - from_x;
  const float span_z = to_z - from_z;
  const float span_length_sq = (span_x * span_x) + (span_z * span_z);
  float travel = 0.0F;
  if (span_length_sq > 1.0e-4F) {
    travel = (((point_x - from_x) * span_x) + ((point_z - from_z) * span_z)) /
             span_length_sq;
    travel = std::clamp(travel, 0.0F, 1.0F);
  }
  const float nearest_x = from_x + (span_x * travel);
  const float nearest_z = from_z + (span_z * travel);
  return std::sqrt(
      distance_squared(point_x, 0.0F, point_z, nearest_x, 0.0F, nearest_z));
}

auto select_breach_target(const AISnapshot& snapshot,
                          float reference_x,
                          float reference_z,
                          float objective_x,
                          float objective_z) -> const ContactSnapshot* {
  const ContactSnapshot* nearest_barricade = nullptr;
  float barricade_distance_sq = std::numeric_limits<float>::infinity();
  const ContactSnapshot* best = nullptr;
  float best_distance_sq = std::numeric_limits<float>::infinity();

  auto consider = [&](const ContactSnapshot& candidate) {
    if (!is_barrier(candidate) || candidate.health <= 0) {
      return;
    }
    const float distance_sq = distance_squared(
        candidate.pos_x, 0.0F, candidate.pos_z, reference_x, 0.0F, reference_z);
    if (distance_sq > k_barrier_search_radius * k_barrier_search_radius) {
      return;
    }
    if (distance_to_segment(candidate.pos_x,
                            candidate.pos_z,
                            reference_x,
                            reference_z,
                            objective_x,
                            objective_z) > barrier_half_extent(candidate)) {
      return;
    }

    // Find timber separately so contact order cannot change which gate wins.
    if (candidate.spawn_type == Game::Units::SpawnType::Barricade) {
      if (distance_sq < barricade_distance_sq) {
        nearest_barricade = &candidate;
        barricade_distance_sq = distance_sq;
      }
      return;
    }
    const bool candidate_is_gate =
        candidate.spawn_type == Game::Units::SpawnType::WallGate;
    const bool best_is_gate =
        best != nullptr && best->spawn_type == Game::Units::SpawnType::WallGate;
    if (best == nullptr || (candidate_is_gate && !best_is_gate) ||
        (candidate_is_gate == best_is_gate && distance_sq < best_distance_sq)) {
      best = &candidate;
      best_distance_sq = distance_sq;
    }
  };

  for (const auto& candidate : snapshot.visible_enemies) {
    consider(candidate);
  }
  for (const auto& candidate : snapshot.strategic_objectives) {
    consider(candidate);
  }

  return barricade_distance_sq < best_distance_sq ? nearest_barricade : best;
}

auto needs_breach(const EntitySnapshot& unit, const ContactSnapshot& barrier) -> bool {
  if (unit.attack_target_id == barrier.id ||
      (unit.has_march_target && !unit.march_target_reachable)) {
    return true;
  }
  if (unit.fighting_troops) {
    return false;
  }
  // Following the river to a bridge can increase the distance to the camp.
  // Leave that route alone unless the mover reports trouble or the column
  // has stopped at the foot of the wall.
  return is_going_nowhere(unit) ||
         (!unit.movement.has_target &&
          distance_squared(
              unit.pos_x, 0.0F, unit.pos_z, barrier.pos_x, 0.0F, barrier.pos_z) <=
              k_breach_engage_radius * k_breach_engage_radius);
}

auto is_wave_quarry(const ContactSnapshot& contact) -> bool {
  return !Game::Core::is_neutral_owner(contact.owner_id) && contact.health > 0 &&
         !Game::Units::is_ground_trap(contact.spawn_type);
}

auto is_commander_contact(const ContactSnapshot& contact) -> bool {
  const auto troop = Game::Units::spawn_typeToTroopType(contact.spawn_type);
  return troop.has_value() && Game::Units::is_commander_troop(*troop);
}

auto breach_shot(const EntitySnapshot& archer,
                 const AISnapshot& snapshot) -> const ContactSnapshot* {
  if (archer.ranged_reach <= 0.0F) {
    return nullptr;
  }
  const ContactSnapshot* best = nullptr;
  const float reach_sq = archer.ranged_reach * archer.ranged_reach;
  float nearest = std::numeric_limits<float>::infinity();
  for (const auto& enemy : snapshot.visible_enemies) {
    if (enemy.is_building || !is_wave_quarry(enemy) ||
        !Game::Units::is_combatant_spawn(enemy.spawn_type)) {
      continue;
    }
    const float distance = distance_squared(
        archer.pos_x, 0.0F, archer.pos_z, enemy.pos_x, 0.0F, enemy.pos_z);
    if (distance > reach_sq) {
      continue;
    }
    if (enemy.id == archer.attack_target_id) {
      return &enemy;
    }
    if (distance < nearest) {
      nearest = distance;
      best = &enemy;
    }
  }
  return best;
}

auto raid_target_score(const ContactSnapshot& contact,
                       float from_x,
                       float from_z) -> float {
  const float distance =
      distance_squared(contact.pos_x, 0.0F, contact.pos_z, from_x, 0.0F, from_z);
  // Raiders favor reachable cargo, but will fight an escort that intercepts them.
  return contact.spawn_type == Game::Units::SpawnType::SupplyWagon ? distance * 0.45F
                                                                   : distance;
}

struct Engagement {
  Engine::Core::EntityID target_id = 0;
  std::vector<Engine::Core::EntityID> units;
  bool should_chase = true;
};

auto all_on(Engine::Core::EntityID target_id,
            const std::vector<const EntitySnapshot*>& engaging) -> Engagement {
  Engagement engagement{.target_id = target_id};
  engagement.units.reserve(engaging.size());
  for (const auto* unit : engaging) {
    engagement.units.push_back(unit->id);
  }
  return engagement;
}

auto spread_engagements(const std::vector<const EntitySnapshot*>& engaging,
                        const AISnapshot& snapshot,
                        const ContactSnapshot& objective,
                        float engage_radius) -> std::vector<Engagement> {
  std::vector<const ContactSnapshot*> quarries;
  const float reach_sq = engage_radius * engage_radius;
  for (const auto& contact : snapshot.visible_enemies) {
    if (contact.is_building || !is_wave_quarry(contact)) {
      continue;
    }
    if (distance_squared(contact.pos_x,
                         0.0F,
                         contact.pos_z,
                         objective.pos_x,
                         0.0F,
                         objective.pos_z) <= reach_sq) {
      quarries.push_back(&contact);
    }
  }
  if (quarries.size() < 2) {
    return {all_on(objective.id, engaging)};
  }

  const std::size_t fair_share = std::max<std::size_t>(
      2, (engaging.size() + quarries.size() - 1) / quarries.size() + 1);
  const auto cap_for = [&](const ContactSnapshot& quarry) {
    return is_commander_contact(quarry) ? k_max_assailants_on_a_commander : fair_share;
  };

  std::vector<Engagement> engagements(quarries.size());
  for (std::size_t index = 0; index < quarries.size(); ++index) {
    engagements[index].target_id = quarries[index]->id;
  }
  std::vector<const EntitySnapshot*> unassigned;
  for (const auto* unit : engaging) {
    const auto kept = std::find_if(
        quarries.begin(), quarries.end(), [unit](const ContactSnapshot* q) {
          return q->id == unit->attack_target_id;
        });
    if (kept != quarries.end()) {
      const auto slot = static_cast<std::size_t>(kept - quarries.begin());
      if (engagements[slot].units.size() < cap_for(**kept)) {
        engagements[slot].units.push_back(unit->id);
        continue;
      }
    }
    unassigned.push_back(unit);
  }
  for (const auto* unit : unassigned) {
    std::size_t best = quarries.size();
    float best_distance = std::numeric_limits<float>::infinity();
    for (std::size_t index = 0; index < quarries.size(); ++index) {
      if (engagements[index].units.size() >= cap_for(*quarries[index])) {
        continue;
      }
      const float distance =
          raid_target_score(*quarries[index], unit->pos_x, unit->pos_z);
      if (distance < best_distance) {
        best_distance = distance;
        best = index;
      }
    }
    // Once every share is full, send spare skeletons to the least crowded
    // defender so the commander stays capped while a line still stands.
    if (best == quarries.size() &&
        unit->spawn_type == Game::Units::SpawnType::SkeletonSwordsman) {
      for (std::size_t index = 0; index < quarries.size(); ++index) {
        if (!is_commander_contact(*quarries[index]) &&
            (best == quarries.size() ||
             engagements[index].units.size() < engagements[best].units.size())) {
          best = index;
        }
      }
    }
    if (best == quarries.size()) {
      const auto objective_slot = std::find_if(
          quarries.begin(), quarries.end(), [&objective](const ContactSnapshot* q) {
            return q->id == objective.id;
          });
      best = objective_slot != quarries.end()
                 ? static_cast<std::size_t>(objective_slot - quarries.begin())
                 : 0;
    }
    engagements[best].units.push_back(unit->id);
  }
  std::erase_if(engagements, [](const Engagement& e) { return e.units.empty(); });
  return engagements;
}

auto select_assault_target(const AISnapshot& snapshot,
                           float reference_x,
                           float reference_z,
                           bool skip_barriers) -> const ContactSnapshot* {
  const ContactSnapshot* best = nullptr;
  float best_score = std::numeric_limits<float>::infinity();

  const bool troops_in_sight =
      std::any_of(snapshot.visible_enemies.begin(),
                  snapshot.visible_enemies.end(),
                  [](const ContactSnapshot& contact) {
                    return !contact.is_building && is_wave_quarry(contact);
                  });

  for (const auto& candidate : snapshot.visible_enemies) {
    if (!is_wave_quarry(candidate)) {
      continue;
    }
    if (troops_in_sight && candidate.is_building) {
      continue;
    }
    if (skip_barriers && is_barrier(candidate)) {
      continue;
    }
    const float score = raid_target_score(candidate, reference_x, reference_z);
    if (score < best_score) {
      best_score = score;
      best = &candidate;
    }
  }

  if (best != nullptr) {
    return best;
  }

  for (const auto& objective : snapshot.strategic_objectives) {
    if (!is_wave_quarry(objective)) {
      continue;
    }
    if (skip_barriers && is_barrier(objective)) {
      continue;
    }
    const float score = raid_target_score(objective, reference_x, reference_z);
    if (score < best_score) {
      best_score = score;
      best = &objective;
    }
  }

  return best;
}

// Breaching orders belong to the ground column. Send a flyer over the gate
// and let it choose a group to burn as it comes into range. Reissuing an
// attack order here would also break its wind-up and recovery on every scan.
void fly_over_defences(const AISnapshot& snapshot,
                       const EntitySnapshot& unit,
                       BehaviorPriority priority,
                       AIContext& context,
                       std::vector<AICommand>& commands) {
  if (unit.attack_target_id != 0 || unit.movement.has_target) {
    return;
  }
  auto const* prey = select_assault_target(snapshot, unit.pos_x, unit.pos_z, true);
  if (!prey && !unit.has_march_target) {
    return;
  }
  AICommand order;
  order.units = claim_units({unit.id},
                            priority,
                            "assaulting",
                            context,
                            snapshot.game_time,
                            k_assault_update_interval);
  if (order.units.empty()) {
    return;
  }
  order.owner = priority;
  if (prey && prey->is_building) {
    order.type = AICommandType::AttackTarget;
    order.target_id = prey->id;
    order.should_chase = true;
  } else {
    order.type = AICommandType::MoveUnits;
    order.move_target_x = {prey ? prey->pos_x : unit.march_target_x};
    order.move_target_y = {0.F};
    order.move_target_z = {prey ? prey->pos_z : unit.march_target_z};
  }
  commands.push_back(std::move(order));
}

} // namespace

void AssaultBehavior::execute(const AISnapshot& snapshot,
                              AIContext& context,
                              float delta_time,
                              std::vector<AICommand>& out_commands) {
  m_assault_timer += delta_time;
  if (m_assault_timer < k_assault_update_interval) {
    return;
  }
  m_assault_timer = 0.0F;

  std::vector<const EntitySnapshot*> assault_units;
  assault_units.reserve(snapshot.friendly_units.size());
  float center_x = 0.0F;
  float center_z = 0.0F;

  for (const auto& entity : snapshot.friendly_units) {
    if (!is_assault_unit(entity)) {
      continue;
    }
    if (Game::Units::is_flying(entity.spawn_type)) {
      fly_over_defences(snapshot, entity, get_priority(), context, out_commands);
      continue;
    }
    assault_units.push_back(&entity);
    center_x += entity.pos_x;
    center_z += entity.pos_z;
  }

  if (assault_units.empty()) {
    return;
  }

  const float scale = 1.0F / static_cast<float>(assault_units.size());
  center_x *= scale;
  center_z *= scale;

  const auto* objective = select_assault_target(snapshot, center_x, center_z, true);
  const auto marching =
      std::find_if(assault_units.begin(),
                   assault_units.end(),
                   [](const EntitySnapshot* unit) { return unit->has_march_target; });

  float objective_x = 0.0F;
  float objective_z = 0.0F;
  if (objective != nullptr) {
    objective_x = objective->pos_x;
    objective_z = objective->pos_z;
  } else {
    if (marching != assault_units.end()) {
      objective_x = (*marching)->march_target_x;
      objective_z = (*marching)->march_target_z;
    } else {
      objective = select_assault_target(snapshot, center_x, center_z, false);
      if (objective == nullptr) {
        return;
      }
      objective_x = objective->pos_x;
      objective_z = objective->pos_z;
    }
  }

  const float advance_goal_x =
      marching != assault_units.end() ? (*marching)->march_target_x : objective_x;
  const float advance_goal_z =
      marching != assault_units.end() ? (*marching)->march_target_z : objective_z;

  const ContactSnapshot* target = objective;
  const auto* lane_barrier = select_breach_target(
      snapshot, center_x, center_z, advance_goal_x, advance_goal_z);
  const bool breach_on_sight =
      lane_barrier != nullptr &&
      (lane_barrier->spawn_type == Game::Units::SpawnType::WallGate ||
       lane_barrier->spawn_type == Game::Units::SpawnType::Barricade);
  const bool breaching =
      breach_on_sight ||
      (lane_barrier != nullptr &&
       std::any_of(
           assault_units.begin(), assault_units.end(), [&](const EntitySnapshot* unit) {
             return needs_breach(*unit, *lane_barrier);
           }));
  if (breaching) {
    target = lane_barrier;
  }

  std::vector<const EntitySnapshot*> engaging;
  std::vector<Engagement> engagements;
  std::vector<Engine::Core::EntityID> advance_ids;
  std::vector<float> advance_x;
  std::vector<float> advance_y;
  std::vector<float> advance_z;

  const float attack_point_x = target != nullptr ? target->pos_x : objective_x;
  const float attack_point_z = target != nullptr ? target->pos_z : objective_z;

  float approach_x = target != nullptr ? attack_point_x : advance_goal_x;
  float approach_z = target != nullptr ? attack_point_z : advance_goal_z;
  float lateral_x = 0.0F;
  float lateral_z = 0.0F;
  if (breaching) {
    // At a gate or barricade only covering archers need move orders. Face
    // the barrier itself so an off-axis camp cannot swing a flank through it.
    const bool face_barrier =
        breach_on_sight &&
        std::hypot(center_x - attack_point_x, center_z - attack_point_z) > 1.0e-3F;
    float outward_x = center_x - (face_barrier ? attack_point_x : advance_goal_x);
    float outward_z = center_z - (face_barrier ? attack_point_z : advance_goal_z);
    const float span = std::sqrt((outward_x * outward_x) + (outward_z * outward_z));
    if (span > 1.0e-3F) {
      outward_x /= span;
      outward_z /= span;
    } else {
      outward_x = 1.0F;
      outward_z = 0.0F;
    }
    approach_x = attack_point_x + (outward_x * k_breach_stand_off);
    approach_z = attack_point_z + (outward_z * k_breach_stand_off);
    lateral_x = -outward_z;
    lateral_z = outward_x;
  }

  const float engage_radius = breaching ? k_breach_engage_radius : k_engage_radius;
  const float engage_radius_sq = engage_radius * engage_radius;
  const float engage_keep_sq = k_engage_keep_radius * k_engage_keep_radius;
  const float march_arrival_sq = k_march_arrival_radius * k_march_arrival_radius;

  for (std::size_t index = 0; index < assault_units.size(); ++index) {
    const auto* unit = assault_units[index];
    const float distance_to_target_sq = distance_squared(
        unit->pos_x, 0.0F, unit->pos_z, attack_point_x, 0.0F, attack_point_z);
    bool const already_fighting_quarry =
        unit->attack_target_id != 0 &&
        std::any_of(snapshot.visible_enemies.begin(),
                    snapshot.visible_enemies.end(),
                    [unit, engage_keep_sq](const ContactSnapshot& enemy) {
                      return enemy.id == unit->attack_target_id && !enemy.is_building &&
                             is_wave_quarry(enemy) &&
                             distance_squared(unit->pos_x,
                                              0.0F,
                                              unit->pos_z,
                                              enemy.pos_x,
                                              0.0F,
                                              enemy.pos_z) <= engage_keep_sq;
                    });

    // Skeleton arrows cannot damage timber. Cover the breach from the sides
    // and take a shot at a visible defender without chasing through the gate.
    const bool covering =
        breaching && unit->spawn_type == Game::Units::SpawnType::SkeletonArcher;
    if (covering) {
      if (const auto* shot = breach_shot(*unit, snapshot)) {
        engagements.push_back(
            {.target_id = shot->id, .units = {unit->id}, .should_chase = false});
        continue;
      }
    } else if (target != nullptr && (distance_to_target_sq <= engage_radius_sq ||
                                     already_fighting_quarry || breach_on_sight)) {
      engaging.push_back(unit);
      continue;
    }

    bool const still_on_authored_march =
        unit->has_march_target && unit->movement.has_target &&
        !is_going_nowhere(*unit) &&
        distance_squared(unit->pos_x,
                         0.0F,
                         unit->pos_z,
                         unit->march_target_x,
                         0.0F,
                         unit->march_target_z) > march_arrival_sq;
    if (!breaching && (still_on_authored_march ||
                       is_under_recovery(unit->id, context, snapshot.game_time))) {
      continue;
    }

    advance_ids.push_back(unit->id);
    if (breaching) {
      float offset = (static_cast<float>(index % 4) - 1.5F) * k_breach_spread;
      if (covering) {
        // Keep the side each archer approached from as the front ranks die.
        const float side = (unit->pos_x - attack_point_x) * lateral_x +
                           (unit->pos_z - attack_point_z) * lateral_z;
        offset = std::copysign(barrier_half_extent(*lane_barrier), side);
      }
      advance_x.push_back(approach_x + (lateral_x * offset));
      advance_y.push_back(0.0F);
      advance_z.push_back(approach_z + (lateral_z * offset));
      continue;
    }

    const float angle = static_cast<float>(index) * 0.9F;
    const float ring = k_formation_spread * static_cast<float>(1 + (index % 3));
    advance_x.push_back(approach_x + std::cos(angle) * ring);
    advance_y.push_back(0.0F);
    advance_z.push_back(approach_z + std::sin(angle) * ring);
  }

  if (!engaging.empty()) {
    if (breaching || target->is_building) {
      engagements.push_back(all_on(target->id, engaging));
    } else {
      engagements = spread_engagements(engaging, snapshot, *target, engage_radius);
    }
  }
  for (const auto& engagement : engagements) {
    auto claimed = claim_units(engagement.units,
                               get_priority(),
                               "assaulting",
                               context,
                               snapshot.game_time,
                               1.0F);
    if (claimed.empty()) {
      continue;
    }
    AICommand attack;
    attack.type = AICommandType::AttackTarget;
    attack.units = std::move(claimed);
    attack.target_id = engagement.target_id;
    attack.should_chase = engagement.should_chase;
    out_commands.push_back(std::move(attack));
  }

  if (advance_ids.empty()) {
    return;
  }

  auto claimed_advance = claim_units(
      advance_ids, get_priority(), "assaulting", context, snapshot.game_time, 1.0F);
  if (claimed_advance.empty()) {
    return;
  }

  const std::unordered_set<Engine::Core::EntityID> claimed_set(claimed_advance.begin(),
                                                               claimed_advance.end());
  std::vector<float> filtered_x;
  std::vector<float> filtered_y;
  std::vector<float> filtered_z;
  for (std::size_t i = 0; i < advance_ids.size(); ++i) {
    if (claimed_set.contains(advance_ids[i])) {
      filtered_x.push_back(advance_x[i]);
      filtered_y.push_back(advance_y[i]);
      filtered_z.push_back(advance_z[i]);
    }
  }

  AICommand move;
  move.type = AICommandType::MoveUnits;
  move.units = std::move(claimed_advance);
  move.move_target_x = std::move(filtered_x);
  move.move_target_y = std::move(filtered_y);
  move.move_target_z = std::move(filtered_z);
  out_commands.push_back(std::move(move));
}

auto AssaultBehavior::should_execute(const AISnapshot& snapshot,
                                     const AIContext&) const -> bool {
  const bool has_enemy =
      !snapshot.visible_enemies.empty() || !snapshot.strategic_objectives.empty();
  return std::any_of(snapshot.friendly_units.begin(),
                     snapshot.friendly_units.end(),
                     [has_enemy](const EntitySnapshot& unit) {
                       return is_assault_unit(unit) &&
                              (has_enemy || unit.has_march_target);
                     });
}

} // namespace Game::Systems::AI
