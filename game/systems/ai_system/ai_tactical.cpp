#include "ai_tactical.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "../../units/commander_catalog.h"
#include "../../units/troop_type.h"
#include "../nation_registry.h"
#include "ai_doctrine_catalog.h"
#include "ai_utils.h"
#include "systems/ai_system/ai_types.h"
#include "units/spawn_type.h"

namespace Game::Systems::AI {

namespace {

auto threat_weight_of(const ContactSnapshot& contact) -> float {
  if (!contact.is_building) {
    return 1.0F;
  }

  if (contact.spawn_type == Game::Units::SpawnType::DefenseTower) {
    return 1.5F;
  }

  return 0.1F;
}

} // namespace

auto TacticalUtils::assess_engagement(
    const std::vector<const EntitySnapshot*>& friendlies,
    const std::vector<const ContactSnapshot*>& enemies,
    float min_force_ratio) -> TacticalUtils::EngagementAssessment {

  EngagementAssessment result;

  if (friendlies.empty() || enemies.empty()) {
    result.should_engage = false;
    return result;
  }

  result.friendly_count = static_cast<int>(friendlies.size());
  result.enemy_count = static_cast<int>(enemies.size());

  float total_friendly_health = 0.0F;
  float total_enemy_health = 0.0F;
  float weighted_enemy_health = 0.0F;
  int valid_friendlies = 0;
  int valid_enemies = 0;

  for (const auto* unit : friendlies) {
    if (unit->max_health > 0) {
      total_friendly_health +=
          static_cast<float>(unit->health) / static_cast<float>(unit->max_health);
      ++valid_friendlies;
    }
  }

  for (const auto* enemy : enemies) {
    if (enemy->max_health > 0) {
      const float health_ratio =
          static_cast<float>(enemy->health) / static_cast<float>(enemy->max_health);
      total_enemy_health += health_ratio;
      weighted_enemy_health += threat_weight_of(*enemy) * health_ratio;
      ++valid_enemies;
    }
  }

  result.avg_friendly_health =
      valid_friendlies > 0 ? (total_friendly_health / valid_friendlies) : 1.0F;
  result.avg_enemy_health =
      valid_enemies > 0 ? (total_enemy_health / valid_enemies) : 1.0F;

  float const friendly_strength =
      static_cast<float>(result.friendly_count) * result.avg_friendly_health;
  float const enemy_strength = weighted_enemy_health;

  if (enemy_strength < 0.01F) {
    result.force_ratio = 10.0F;
  } else {
    result.force_ratio = friendly_strength / enemy_strength;
  }

  result.confidence_level = std::clamp((result.force_ratio - 0.5F) / 1.5F, 0.0F, 1.0F);

  result.should_engage = (result.force_ratio >= min_force_ratio);

  return result;
}

auto TacticalUtils::select_focus_fire_target(
    const std::vector<const EntitySnapshot*>&,
    const std::vector<const ContactSnapshot*>& enemies,
    float group_center_x,
    float group_center_y,
    float group_center_z,
    const AIContext& context,
    Engine::Core::EntityID current_target) -> TacticalUtils::TargetScore {

  TargetScore best_target;
  best_target.score = -std::numeric_limits<float>::infinity();

  if (enemies.empty()) {
    return best_target;
  }

  const bool troops_in_sight = has_troop_contact(enemies);

  for (const auto* enemy : enemies) {

    if (troops_in_sight && enemy->is_building) {
      continue;
    }

    float score = 0.0F;

    float const dist = distance(enemy->pos_x,
                                enemy->pos_y,
                                enemy->pos_z,
                                group_center_x,
                                group_center_y,
                                group_center_z);
    score -= dist * 0.5F;

    if (enemy->max_health > 0) {
      float const health_ratio =
          static_cast<float>(enemy->health) / static_cast<float>(enemy->max_health);

      if (health_ratio < 0.5F) {
        score += 8.0F * (1.0F - health_ratio);
      }

      if (health_ratio < 0.25F) {
        score += 12.0F;
      }
    }

    float const type_priority = get_unit_type_priority(
        Game::Units::spawn_typeToString(enemy->spawn_type), context.nation);
    score += type_priority * 3.0F;

    if (const auto* doctrine = context.strategy_config.doctrine;
        doctrine != nullptr && !doctrine->wave.target_priority.empty()) {
      const auto top = doctrine->wave.target_priority.front();
      const auto troop = Game::Units::spawn_typeToTroopType(enemy->spawn_type);
      const bool is_cmd = troop.has_value() && Game::Units::is_commander_troop(*troop);
      const bool is_econ = enemy->spawn_type == Game::Units::SpawnType::Builder ||
                           enemy->spawn_type == Game::Units::SpawnType::Home ||
                           enemy->spawn_type == Game::Units::SpawnType::Marketplace;
      if ((top == DoctrineTarget::Commander && is_cmd) ||
          (top == DoctrineTarget::Economy && is_econ) ||
          (top == DoctrineTarget::Barracks &&
           enemy->spawn_type == Game::Units::SpawnType::Barracks)) {
        score += 5.0F;
      }
    }

    if (current_target != 0 && enemy->id == current_target) {
      score += 10.0F;
    }

    bool const isolated = is_target_isolated(*enemy, enemies, 8.0F);
    if (isolated) {
      score += 6.0F;
    }

    if (context.has_base_anchor) {
      float const dist_to_base = distance(enemy->pos_x,
                                          enemy->pos_y,
                                          enemy->pos_z,
                                          context.base_pos_x,
                                          context.base_pos_y,
                                          context.base_pos_z);

      if (dist_to_base < 16.0F) {
        score += (16.0F - dist_to_base) * 0.8F;
      }
    }

    if (score > best_target.score) {
      best_target.target_id = enemy->id;
      best_target.score = score;
      best_target.distance_to_group = dist;
      best_target.is_low_health =
          (enemy->max_health > 0 && enemy->health < enemy->max_health / 2);
      best_target.is_isolated = isolated;
    }
  }

  return best_target;
}

auto TacticalUtils::is_target_isolated(
    const ContactSnapshot& target,
    const std::vector<const ContactSnapshot*>& all_enemies,
    float isolation_radius) -> bool {

  const float isolation_radius_sq = isolation_radius * isolation_radius;
  int nearby_allies = 0;

  for (const auto* enemy : all_enemies) {

    if (enemy->id == target.id) {
      continue;
    }

    float const dist_sq = distance_squared(target.pos_x,
                                           target.pos_y,
                                           target.pos_z,
                                           enemy->pos_x,
                                           enemy->pos_y,
                                           enemy->pos_z);

    if (dist_sq <= isolation_radius_sq) {
      ++nearby_allies;
    }
  }

  return (nearby_allies <= 1);
}

auto TacticalUtils::get_unit_type_priority(
    const std::string& unit_type, const Game::Systems::Nation* nation) -> float {
  auto spawn_type = Game::Units::spawn_typeFromString(unit_type);
  if (spawn_type.has_value()) {
    if (Game::Units::is_siege_engine_spawn(*spawn_type)) {
      return 3.5F;
    }
    if (*spawn_type == Game::Units::SpawnType::Builder ||
        *spawn_type == Game::Units::SpawnType::Civilian) {
      return 1.2F;
    }
    if (Game::Units::is_building_spawn(*spawn_type)) {
      return *spawn_type == Game::Units::SpawnType::DefenseTower ? 2.0F : 0.5F;
    }
  }

  if (nation != nullptr) {
    auto troop_type = Game::Units::troop_typeFromString(unit_type);
    if (Game::Units::is_commander_troop(troop_type)) {
      return 3.2F;
    }
    if (nation->is_ranged_unit(troop_type)) {
      return 3.0F;
    }
    if (nation->is_melee_unit(troop_type)) {
      return 2.0F;
    }
  }

  return 1.5F;
}

} // namespace Game::Systems::AI
