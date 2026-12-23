#include "harass_behavior.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "../../nation_registry.h"
#include "../ai_formation.h"
#include "../ai_tactical.h"
#include "../ai_utils.h"
#include "systems/ai_system/ai_types.h"

namespace Game::Systems::AI {

namespace {

auto select_visible_harass_target(const AISnapshot& snapshot,
                                  float reference_x,
                                  float reference_y,
                                  float reference_z,
                                  float harassment_range) -> const ContactSnapshot* {
  const ContactSnapshot* best_target = nullptr;
  float best_score = std::numeric_limits<float>::infinity();

  const float harassment_range_sq = harassment_range * harassment_range;
  const auto in_harassment_range = [&](const ContactSnapshot& contact) {
    if (harassment_range <= 0.0F) {
      return true;
    }
    return distance_squared(contact.pos_x,
                            contact.pos_y,
                            contact.pos_z,
                            reference_x,
                            reference_y,
                            reference_z) <= harassment_range_sq;
  };

  const bool troops_in_sight = std::any_of(snapshot.visible_enemies.begin(),
                                           snapshot.visible_enemies.end(),
                                           [&](const ContactSnapshot& contact) {
                                             return !contact.is_building &&
                                                    is_war_contact(contact) &&
                                                    in_harassment_range(contact);
                                           });

  for (const auto& candidate : snapshot.visible_enemies) {
    if (candidate.health <= 0 || !is_war_contact(candidate) ||
        is_gold_vein_anchor(snapshot, candidate.id)) {
      continue;
    }
    const float dist_sq = distance_squared(candidate.pos_x,
                                           candidate.pos_y,
                                           candidate.pos_z,
                                           reference_x,
                                           reference_y,
                                           reference_z);
    if (harassment_range > 0.0F && dist_sq > harassment_range_sq) {
      continue;
    }

    if (troops_in_sight && candidate.is_building) {
      continue;
    }

    float score = dist_sq;
    if (candidate.spawn_type == Game::Units::SpawnType::Builder ||
        candidate.spawn_type == Game::Units::SpawnType::Home ||
        candidate.spawn_type == Game::Units::SpawnType::Marketplace) {
      score -= 180.0F;
    }
    if (candidate.spawn_type == Game::Units::SpawnType::DefenseTower) {
      score += 800.0F;
    }
    if (candidate.spawn_type == Game::Units::SpawnType::Barracks) {
      score += 250.0F;
    }

    int nearby_support = 0;
    for (const auto& other : snapshot.visible_enemies) {
      if (other.id == candidate.id) {
        continue;
      }
      const float support_dist_sq = distance_squared(other.pos_x,
                                                     other.pos_y,
                                                     other.pos_z,
                                                     candidate.pos_x,
                                                     candidate.pos_y,
                                                     candidate.pos_z);
      if (support_dist_sq <= 12.0F * 12.0F) {
        nearby_support++;
      }
    }
    score += static_cast<float>(nearby_support) * 180.0F;

    if (score < best_score) {
      best_score = score;
      best_target = &candidate;
    }
  }

  return best_target;
}

auto select_harass_objective(const AISnapshot& snapshot,
                             float reference_x,
                             float reference_z) -> const ContactSnapshot* {
  const ContactSnapshot* best_objective = nullptr;
  float best_score = std::numeric_limits<float>::infinity();

  for (const auto& objective : snapshot.strategic_objectives) {
    if (objective.health <= 0 || !is_war_contact(objective) ||
        is_gold_vein_anchor(snapshot, objective.id)) {
      continue;
    }
    const float dx = objective.pos_x - reference_x;
    const float dz = objective.pos_z - reference_z;
    float score = dx * dx + dz * dz;
    if (objective.spawn_type == Game::Units::SpawnType::Home ||
        objective.spawn_type == Game::Units::SpawnType::Marketplace ||
        objective.spawn_type == Game::Units::SpawnType::Farm) {
      score -= 220.0F;
    } else if (!objective.is_building) {
      score += 600.0F;
    }

    if (score < best_score) {
      best_score = score;
      best_objective = &objective;
    }
  }

  return best_objective;
}

} // namespace

void HarassBehavior::execute(const AISnapshot& snapshot,
                             AIContext& context,
                             float delta_time,
                             std::vector<AICommand>& out_commands) {
  m_harass_timer += delta_time;
  if (m_harass_timer < 2.0F) {
    return;
  }
  m_harass_timer = 0.0F;

  auto harass_units = collect_harass_force_units(snapshot, context);
  if (harass_units.empty()) {
    return;
  }

  float group_center_x = 0.0F;
  float group_center_y = 0.0F;
  float group_center_z = 0.0F;
  for (const auto* entity : harass_units) {
    group_center_x += entity->pos_x;
    group_center_y += entity->pos_y;
    group_center_z += entity->pos_z;
  }
  const float inv_count = 1.0F / static_cast<float>(harass_units.size());
  group_center_x *= inv_count;
  group_center_y *= inv_count;
  group_center_z *= inv_count;

  std::vector<Engine::Core::EntityID> harass_unit_ids;
  harass_unit_ids.reserve(harass_units.size());
  for (const auto* unit : harass_units) {
    harass_unit_ids.push_back(unit->id);
  }

  auto claimed_units = claim_units(
      harass_unit_ids, get_priority(), "harassing", context, snapshot.game_time, 1.5F);
  if (claimed_units.empty()) {
    return;
  }

  const float harassment_range =
      std::max(context.strategy_config.harassment_range,
               context.strategy_config.scouting_distance * 0.75F);
  const ContactSnapshot* visible_target = select_visible_harass_target(
      snapshot, group_center_x, group_center_y, group_center_z, harassment_range);

  if (visible_target != nullptr) {
    // Raiders evade instead of suiciding into an overwhelming enemy group.
    std::vector<const ContactSnapshot*> nearby_defenders;
    constexpr float k_evade_check_sq = 18.0F * 18.0F;
    for (const auto& enemy : snapshot.visible_enemies) {
      if (enemy.health > 0 && is_war_contact(enemy) &&
          distance_squared(enemy.pos_x,
                           0.0F,
                           enemy.pos_z,
                           visible_target->pos_x,
                           0.0F,
                           visible_target->pos_z) <= k_evade_check_sq) {
        nearby_defenders.push_back(&enemy);
      }
    }
    const auto odds =
        TacticalUtils::assess_engagement(harass_units, nearby_defenders, 0.55F);
    if (!odds.should_engage && context.has_base_anchor) {
      const float retreat_x = (group_center_x + context.base_pos_x) * 0.5F;
      const float retreat_z = (group_center_z + context.base_pos_z) * 0.5F;
      AIFormationRequest evade_request;
      evade_request.player_id = context.player_id;
      evade_request.nation = context.nation;
      evade_request.anchor = QVector3D(retreat_x, 0.0F, retreat_z);
      evade_request.spacing = std::max(1.5F, context.strategy_config.gather_spacing);
      evade_request.intent = Game::Formation::ArmyFormationIntent::Line;
      auto evade_cmd = move_to_slots(
          claimed_units, plan_ai_formation(evade_request, claimed_units, snapshot));
      if (!evade_cmd.units.empty()) {
        evade_cmd.disengage = true;
        out_commands.push_back(std::move(evade_cmd));
      }
      return;
    }

    AICommand attack_command;
    attack_command.type = AICommandType::AttackTarget;
    attack_command.units = std::move(claimed_units);
    attack_command.target_id = visible_target->id;
    attack_command.should_chase = !visible_target->is_building;
    out_commands.push_back(std::move(attack_command));
    m_last_target = visible_target->id;
    return;
  }

  const ContactSnapshot* objective =
      select_harass_objective(snapshot, group_center_x, group_center_z);
  if (objective == nullptr) {
    release_units(claimed_units, context);
    m_last_target = 0;
    return;
  }

  const float dx = objective->pos_x - group_center_x;
  const float dz = objective->pos_z - group_center_z;
  const float dist = std::sqrt(std::max(0.0F, dx * dx + dz * dz));
  const float standoff = 8.0F;
  float target_center_x = objective->pos_x;
  float target_center_z = objective->pos_z;
  if (dist > standoff) {
    target_center_x -= (dx / dist) * standoff;
    target_center_z -= (dz / dist) * standoff;
  }

  QVector3D const move_center(target_center_x, 0.0F, target_center_z);
  AIFormationRequest formation_request;
  formation_request.player_id = context.player_id;
  formation_request.nation = context.nation;
  formation_request.anchor = move_center;
  formation_request.spacing = std::max(1.4F, context.strategy_config.gather_spacing);
  formation_request.intent = Game::Formation::ArmyFormationIntent::Line;
  AICommand move_command = move_to_slots(
      claimed_units, plan_ai_formation(formation_request, claimed_units, snapshot));
  if (move_command.units.empty()) {
    return;
  }
  out_commands.push_back(std::move(move_command));
  m_last_target = objective->id;
}

auto HarassBehavior::should_execute(const AISnapshot& snapshot,
                                    const AIContext& context) const -> bool {
  if (context.state == AIState::Retreating || context.state == AIState::Defending) {
    return false;
  }
  if (context.strategy_config.doctrine != nullptr && context.home_count < 3) {
    return false;
  }
  if (context.barracks_under_threat || !context.buildings_under_attack.empty()) {
    return false;
  }
  if (context.average_health < context.strategy_config.retreat_threshold) {
    return false;
  }
  if (context.effective_harass_units <= 0) {
    return false;
  }
  if (snapshot.visible_enemies.empty() && snapshot.strategic_objectives.empty()) {
    return false;
  }

  return !collect_harass_force_units(snapshot, context).empty();
}

} // namespace Game::Systems::AI
