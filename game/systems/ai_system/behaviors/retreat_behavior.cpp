#include "retreat_behavior.h"

#include <QVector3D>
#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <unordered_set>
#include <utility>
#include <vector>

#include "../../../formation/army_formation_service.h"
#include "../ai_utils.h"
#include "systems/ai_system/ai_types.h"

namespace Game::Systems::AI {

namespace {

auto retreat_anchor_for(const AISnapshot& snapshot,
                        const AIContext& context) -> QVector3D {
  float away_x = -1.0F;
  float away_z = 0.0F;
  float sum_x = 0.0F;
  float sum_z = 0.0F;
  int threats = 0;
  for (const auto& enemy : snapshot.visible_enemies) {
    if (enemy.health > 0 && !enemy.is_building && is_war_contact(enemy)) {
      sum_x += enemy.pos_x - context.base_pos_x;
      sum_z += enemy.pos_z - context.base_pos_z;
      ++threats;
    }
  }
  if (threats > 0) {
    const float len = std::hypot(sum_x, sum_z);
    if (len > 0.1F) {
      away_x = -sum_x / len;
      away_z = -sum_z / len;
    }
  } else if (context.has_settlement_stations) {
    return {context.muster_inside_x, context.base_pos_y, context.muster_inside_z};
  }
  constexpr float k_retreat_standoff = 8.0F;
  return {context.base_pos_x + away_x * k_retreat_standoff,
          context.base_pos_y,
          context.base_pos_z + away_z * k_retreat_standoff};
}

} // namespace

void RetreatBehavior::execute(const AISnapshot& snapshot,
                              AIContext& context,
                              float delta_time,
                              std::vector<AICommand>& out_commands) {
  m_retreat_timer += delta_time;
  if (m_retreat_timer < 1.0F) {
    return;
  }
  m_retreat_timer = 0.0F;

  if (!context.has_base_anchor) {
    return;
  }

  std::vector<const EntitySnapshot*> retreating_units;
  retreating_units.reserve(snapshot.friendly_units.size());

  const float critical_health = context.strategy_config.retreat_threshold;
  const float low_health =
      std::min(0.70F, context.strategy_config.retreat_threshold + 0.15F);
  const std::unordered_set<Engine::Core::EntityID> withdrawing(
      context.wave.withdrawing.begin(), context.wave.withdrawing.end());

  for (const auto& entity : snapshot.friendly_units) {
    if (entity.is_building) {
      continue;
    }

    if (withdrawing.contains(entity.id)) {
      constexpr float k_home_metres = 14.0F;
      if (distance_squared(entity.pos_x,
                           0.0F,
                           entity.pos_z,
                           context.base_pos_x,
                           0.0F,
                           context.base_pos_z) > k_home_metres * k_home_metres) {
        retreating_units.push_back(&entity);
      }
      continue;
    }

    if (!is_combat_role_unit(entity)) {
      continue;
    }

    if (entity.is_assault) {
      continue;
    }

    if (entity.max_health <= 0) {
      continue;
    }

    float const health_ratio =
        static_cast<float>(entity.health) / static_cast<float>(entity.max_health);

    if (health_ratio < critical_health) {
      retreating_units.push_back(&entity);
    }

    else if (health_ratio < low_health &&
             is_entity_engaged(entity, snapshot.visible_enemies)) {
      retreating_units.push_back(&entity);
    }
  }

  if (retreating_units.empty()) {
    return;
  }

  const QVector3D retreat_pos = retreat_anchor_for(snapshot, context);

  auto retreat_targets = Game::Formation::ArmyFormationService::spread(
      static_cast<int>(retreating_units.size()), retreat_pos, 2.0F);

  std::vector<Engine::Core::EntityID> unit_ids;
  std::vector<float> target_x;
  std::vector<float> target_y;
  std::vector<float> target_z;
  unit_ids.reserve(retreating_units.size());
  target_x.reserve(retreating_units.size());
  target_y.reserve(retreating_units.size());
  target_z.reserve(retreating_units.size());

  for (size_t i = 0; i < retreating_units.size(); ++i) {
    unit_ids.push_back(retreating_units[i]->id);
    target_x.push_back(retreat_targets[i].x());
    target_y.push_back(retreat_targets[i].y());
    target_z.push_back(retreat_targets[i].z());
  }

  auto claimed_units = claim_units(
      unit_ids, get_priority(), "retreating", context, snapshot.game_time, 1.0F);

  if (claimed_units.empty()) {
    return;
  }

  std::vector<float> filtered_x;
  std::vector<float> filtered_y;
  std::vector<float> filtered_z;
  {
    const std::unordered_set<Engine::Core::EntityID> claimed_set(claimed_units.begin(),
                                                                 claimed_units.end());
    for (size_t i = 0; i < unit_ids.size(); ++i) {
      if (claimed_set.count(unit_ids[i])) {
        filtered_x.push_back(target_x[i]);
        filtered_y.push_back(target_y[i]);
        filtered_z.push_back(target_z[i]);
      }
    }
  }

  AICommand command;
  command.type = AICommandType::MoveUnits;
  command.units = std::move(claimed_units);
  command.move_target_x = std::move(filtered_x);
  command.move_target_y = std::move(filtered_y);
  command.move_target_z = std::move(filtered_z);
  command.disengage = true;
  out_commands.push_back(std::move(command));
}

auto RetreatBehavior::should_execute(const AISnapshot& snapshot,
                                     const AIContext& context) const -> bool {
  if (!context.has_base_anchor) {
    return false;
  }

  if (context.state == AIState::Retreating ||
      (!context.wave.withdrawing.empty() &&
       snapshot.game_time <= context.wave.withdraw_until)) {
    return true;
  }

  const float critical_health = context.strategy_config.retreat_threshold;
  const float low_health =
      std::min(0.70F, context.strategy_config.retreat_threshold + 0.15F);

  for (const auto& entity : snapshot.friendly_units) {
    if (entity.is_building || entity.is_assault || !is_combat_role_unit(entity) ||
        entity.max_health <= 0) {
      continue;
    }
    float const health_ratio =
        static_cast<float>(entity.health) / static_cast<float>(entity.max_health);
    if (health_ratio < critical_health ||
        (health_ratio < low_health &&
         is_entity_engaged(entity, snapshot.visible_enemies))) {
      return true;
    }
  }

  return false;
}

} // namespace Game::Systems::AI
