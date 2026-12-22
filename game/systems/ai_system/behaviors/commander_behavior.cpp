#include "commander_behavior.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "../ai_attack_wave.h"
#include "../ai_base_manager.h"
#include "../ai_utils.h"
#include "systems/ai_system/ai_types.h"

namespace Game::Systems::AI {

namespace {

struct ArmyCentre {
  float x = 0.0F;
  float z = 0.0F;
  int count = 0;
};

auto leads_from_the_front(const AIStrategyConfig& config) -> bool;

auto compute_army_centre(const AISnapshot& snapshot,
                         const AIContext& context) -> ArmyCentre {
  const bool wave_marches_alone =
      context.wave.committed && !leads_from_the_front(context.strategy_config);
  ArmyCentre centre;
  for (const auto& entity : snapshot.friendly_units) {

    if (!stands_in_the_muster(entity)) {
      continue;
    }
    if (wave_marches_alone && std::find(context.wave.members.begin(),
                                        context.wave.members.end(),
                                        entity.id) != context.wave.members.end()) {
      continue;
    }
    centre.x += entity.pos_x;
    centre.z += entity.pos_z;
    centre.count++;
  }
  if (centre.count > 0) {
    const float inv = 1.0F / static_cast<float>(centre.count);
    centre.x *= inv;
    centre.z *= inv;
  }
  return centre;
}

void nearest_enemy_direction(const AISnapshot& snapshot,
                             float army_x,
                             float army_z,
                             float& out_dx,
                             float& out_dz) {
  out_dx = 0.0F;
  out_dz = 1.0F;

  float nearest_sq = std::numeric_limits<float>::infinity();
  for (const auto& enemy : snapshot.visible_enemies) {
    if (enemy.is_building || enemy.health <= 0 || !is_war_contact(enemy)) {
      continue;
    }
    const float dx = enemy.pos_x - army_x;
    const float dz = enemy.pos_z - army_z;
    const float dist_sq = dx * dx + dz * dz;
    if (dist_sq < nearest_sq) {
      nearest_sq = dist_sq;
      out_dx = dx;
      out_dz = dz;
    }
  }

  const float len = std::sqrt(out_dx * out_dx + out_dz * out_dz);
  if (len > 0.1F) {
    out_dx /= len;
    out_dz /= len;
  }
}

constexpr float k_rally_interval = 5.0F;
constexpr float k_aura_interval = 20.0F;

constexpr float k_shielded_offset = -8.0F;
constexpr float k_protected_offset = -5.0F;
constexpr float k_leading_offset = -3.0F;

constexpr float k_flanking_lateral_offset = 7.0F;

struct CommanderStation {
  float along_axis{0.0F};
  float lateral{0.0F};
};

auto station_for(const AIStrategyConfig& config) -> CommanderStation {
  switch (config.strategy) {
  case AIStrategy::Aggressive:
  case AIStrategy::Rusher:
    return {k_leading_offset, 0.0F};
  case AIStrategy::Harasser:
    return {0.0F, k_flanking_lateral_offset};
  case AIStrategy::Defensive:
  case AIStrategy::Economic:
  case AIStrategy::SepulcherDefense:
    return {k_shielded_offset, 0.0F};
  case AIStrategy::Balanced:
  case AIStrategy::Expansionist:
    break;
  }
  return {k_protected_offset, 0.0F};
}

auto rally_interval_for(const AIStrategyConfig& config) -> float {
  float const scale = std::clamp(config.defense_modifier, 0.5F, 2.0F);
  return k_rally_interval / scale;
}

auto aura_interval_for(const AIStrategyConfig& config) -> float {
  float const scale = std::clamp(config.aggression_modifier, 0.5F, 2.0F);
  return k_aura_interval / scale;
}

constexpr float k_aura_engagement_radius = 16.0F;

constexpr float k_commander_march_health = 0.6F;
constexpr float k_home_ground_radius = AIBaseManager::k_base_defend_radius;
constexpr float k_home_ground_radius_sq = k_home_ground_radius * k_home_ground_radius;

constexpr float k_commander_campaign_radius = 65.0F;
constexpr float k_commander_campaign_radius_sq =
    k_commander_campaign_radius * k_commander_campaign_radius;

auto leads_from_the_front(const AIStrategyConfig& config) -> bool {
  if (config.posture == AIPosture::Garrison) {
    return false;
  }
  switch (config.strategy) {
  case AIStrategy::Aggressive:
  case AIStrategy::Rusher:
  case AIStrategy::Harasser:
    return true;
  default:
    return config.personality.aggression >= 0.70F &&
           config.personality.defense <= 0.45F;
  }
}

constexpr int k_minimum_escort = 2;

auto commander_marches_with_army(const AIContext& context,
                                 const EntitySnapshot& commander,
                                 const ArmyCentre& army) -> bool {
  if (army.count < k_minimum_escort) {
    return false;
  }

  const float health_fraction = commander.max_health > 0
                                    ? static_cast<float>(commander.health) /
                                          static_cast<float>(commander.max_health)
                                    : 1.0F;
  if (health_fraction < k_commander_march_health) {
    return false;
  }

  if (!context.has_base_anchor) {
    return true;
  }

  const float dx = army.x - context.base_pos_x;
  const float dz = army.z - context.base_pos_z;
  const float from_home_sq = (dx * dx) + (dz * dz);
  if (from_home_sq <= k_home_ground_radius_sq) {
    return true;
  }

  if (!leads_from_the_front(context.strategy_config) || !context.wave.committed) {
    return false;
  }

  if (from_home_sq > k_commander_campaign_radius_sq) {

    return false;
  }
  const int escort = static_cast<int>(context.wave.members.size());

  if (escort < std::max(k_minimum_escort, wave_size_for(context))) {
    return false;
  }
  return context.combat_units >= escort + k_minimum_escort;
}

auto enemies_are_within(const AISnapshot& snapshot,
                        float centre_x,
                        float centre_z,
                        float radius) -> bool {
  float const radius_sq = radius * radius;
  return std::any_of(snapshot.visible_enemies.begin(),
                     snapshot.visible_enemies.end(),
                     [&](const ContactSnapshot& enemy) {
                       if (enemy.health <= 0 || !is_war_contact(enemy)) {
                         return false;
                       }
                       float const dx = enemy.pos_x - centre_x;
                       float const dz = enemy.pos_z - centre_z;
                       return (dx * dx + dz * dz) <= radius_sq;
                     });
}

constexpr float k_commander_danger_radius = 15.0F;
constexpr float k_commander_danger_radius_sq =
    k_commander_danger_radius * k_commander_danger_radius;
constexpr float k_commander_retreat_step = 12.0F;

auto nearest_threat_to(const AISnapshot& snapshot,
                       float pos_x,
                       float pos_z) -> const ContactSnapshot* {
  const ContactSnapshot* nearest = nullptr;
  float nearest_sq = k_commander_danger_radius_sq;
  for (const auto& enemy : snapshot.visible_enemies) {
    if (enemy.health <= 0 || enemy.is_building || !is_war_contact(enemy)) {
      continue;
    }
    const float dx = enemy.pos_x - pos_x;
    const float dz = enemy.pos_z - pos_z;
    const float dist_sq = dx * dx + dz * dz;
    if (dist_sq < nearest_sq) {
      nearest_sq = dist_sq;
      nearest = &enemy;
    }
  }
  return nearest;
}

constexpr float k_challenge_accept_health = 0.5F;
constexpr float k_challenge_radius = 25.0F;
constexpr float k_challenge_radius_sq = k_challenge_radius * k_challenge_radius;

auto nearest_challenger_to(const AISnapshot& snapshot,
                           float pos_x,
                           float pos_z) -> const ContactSnapshot* {
  const ContactSnapshot* nearest = nullptr;
  float nearest_sq = k_challenge_radius_sq;
  for (const auto& enemy : snapshot.visible_enemies) {
    if (!enemy.player_driven || enemy.health <= 0) {
      continue;
    }
    const float dx = enemy.pos_x - pos_x;
    const float dz = enemy.pos_z - pos_z;
    const float dist_sq = dx * dx + dz * dz;
    if (dist_sq < nearest_sq) {
      nearest_sq = dist_sq;
      nearest = &enemy;
    }
  }
  return nearest;
}

auto accepts_challenge(const AISnapshot& snapshot,
                       const AIStrategyConfig& config,
                       const EntitySnapshot& commander,
                       const ContactSnapshot& challenger) -> bool {
  const float min_health = std::clamp(
      k_challenge_accept_health +
          (config.personality.defense - config.personality.aggression) * 0.25F,
      0.40F,
      0.80F);
  if (!challenger.player_driven || commander.max_health <= 0 ||
      static_cast<float>(commander.health) <
          static_cast<float>(commander.max_health) * min_health) {
    return false;
  }
  return std::none_of(snapshot.visible_enemies.begin(),
                      snapshot.visible_enemies.end(),
                      [&](const ContactSnapshot& enemy) {
                        if (enemy.id == challenger.id || enemy.health <= 0 ||
                            enemy.is_building || !is_war_contact(enemy)) {
                          return false;
                        }
                        float const dx = enemy.pos_x - commander.pos_x;
                        float const dz = enemy.pos_z - commander.pos_z;
                        return (dx * dx) + (dz * dz) <= k_commander_danger_radius_sq;
                      });
}

struct HomePost {
  float x = 0.0F;
  float z = 0.0F;
};

auto on_home_ground(const AIContext& context, float x, float z) -> bool {
  const float dx = x - context.base_pos_x;
  const float dz = z - context.base_pos_z;
  return (dx * dx) + (dz * dz) <= k_home_ground_radius_sq;
}

auto home_post(const AIContext& context) -> HomePost {
  if (on_home_ground(context, context.station.x, context.station.z)) {
    return {context.station.x, context.station.z};
  }

  if (context.has_settlement_stations &&
      on_home_ground(context, context.muster_inside_x, context.muster_inside_z)) {
    return {context.muster_inside_x, context.muster_inside_z};
  }
  return {context.base_pos_x, context.base_pos_z};
}

} // namespace

void CommanderBehavior::execute(const AISnapshot& snapshot,
                                AIContext& context,
                                float delta_time,
                                std::vector<AICommand>& out_commands) {
  m_update_timer += delta_time;
  m_rally_timer += delta_time;
  m_aura_timer += delta_time;

  const ArmyCentre army = compute_army_centre(snapshot, context);
  const auto& config = context.strategy_config;

  const bool fighting_is_close =
      army.count > 0 &&
      enemies_are_within(snapshot, army.x, army.z, k_aura_engagement_radius);

  const bool rally_is_useful = fighting_is_close || context.damaged_units_count > 0 ||
                               context.barracks_under_threat ||
                               context.state == AIState::Defending ||
                               context.wave.committed;
  if (m_rally_timer >= rally_interval_for(config) && rally_is_useful) {
    m_rally_timer = 0.0F;
    for (auto commander_id : context.commander_ids) {
      AICommand rally_cmd;
      rally_cmd.type = AICommandType::TriggerCommanderRally;
      rally_cmd.units = {commander_id};
      out_commands.push_back(std::move(rally_cmd));
    }
  }

  if (m_aura_timer >= aura_interval_for(config) && fighting_is_close) {
    m_aura_timer = 0.0F;
    for (auto commander_id : context.commander_ids) {
      AICommand aura_cmd;
      aura_cmd.type = AICommandType::TriggerCommanderAura;
      aura_cmd.units = {commander_id};
      out_commands.push_back(std::move(aura_cmd));
    }
  }

  if (m_update_timer < k_update_interval) {
    return;
  }
  m_update_timer = 0.0F;

  float enemy_dir_x = 0.0F;
  float enemy_dir_z = 1.0F;
  if (!snapshot.visible_enemies.empty() && army.count > 0) {
    nearest_enemy_direction(snapshot, army.x, army.z, enemy_dir_x, enemy_dir_z);
  }

  for (auto commander_id : context.commander_ids) {
    const EntitySnapshot* snap = nullptr;
    for (const auto& entity : snapshot.friendly_units) {
      if (entity.id == commander_id) {
        snap = &entity;
        break;
      }
    }
    if (snap == nullptr) {
      continue;
    }

    float target_x;
    float target_z;

    const ContactSnapshot* const challenger =
        nearest_challenger_to(snapshot, snap->pos_x, snap->pos_z);
    const ContactSnapshot* const threat =
        nearest_threat_to(snapshot, snap->pos_x, snap->pos_z);
    const ContactSnapshot* const duel_target =
        challenger != nullptr && accepts_challenge(snapshot, config, *snap, *challenger)
            ? challenger
            : nullptr;

    if (duel_target != nullptr && !commander_marches_with_army(context, *snap, army)) {
      if (auto const held = context.assigned_units.find(commander_id);
          held != context.assigned_units.end() &&
          held->second.owner_priority < get_priority()) {
        release_units({commander_id}, context);
      }
      auto duellist = claim_units({commander_id},
                                  get_priority(),
                                  "commander_duel",
                                  context,
                                  snapshot.game_time,
                                  1.5F);
      if (!duellist.empty()) {
        AICommand attack;
        attack.type = AICommandType::AttackTarget;
        attack.units = std::move(duellist);
        attack.target_id = duel_target->id;
        attack.should_chase = true;
        out_commands.push_back(std::move(attack));
      }
      continue;
    }

    if (commander_marches_with_army(context, *snap, army)) {
      const CommanderStation station = station_for(config);
      target_x =
          army.x + enemy_dir_x * station.along_axis - enemy_dir_z * station.lateral;
      target_z =
          army.z + enemy_dir_z * station.along_axis + enemy_dir_x * station.lateral;
    } else if (threat != nullptr) {
      float away_x = snap->pos_x - threat->pos_x;
      float away_z = snap->pos_z - threat->pos_z;
      const float away_len = std::sqrt(away_x * away_x + away_z * away_z);
      if (away_len > 0.1F) {
        away_x /= away_len;
        away_z /= away_len;
      } else {
        away_x = 0.0F;
        away_z = 1.0F;
      }
      target_x = snap->pos_x + away_x * k_commander_retreat_step;
      target_z = snap->pos_z + away_z * k_commander_retreat_step;
      if (army.count >= k_minimum_escort &&
          (!context.has_base_anchor || on_home_ground(context, army.x, army.z))) {
        target_x = (target_x + army.x) * 0.5F;
        target_z = (target_z + army.z) * 0.5F;
      } else if (context.has_base_anchor) {
        const HomePost post = home_post(context);
        target_x = (target_x + post.x) * 0.5F;
        target_z = (target_z + post.z) * 0.5F;
      }
    } else if (context.has_base_anchor) {
      const HomePost post = home_post(context);
      target_x = post.x;
      target_z = post.z;
    } else {
      continue;
    }

    const float dx = snap->pos_x - target_x;
    const float dz = snap->pos_z - target_z;
    if (dx * dx + dz * dz < k_snap_threshold_sq) {
      continue;
    }

    auto claimed = claim_units({commander_id},
                               get_priority(),
                               "commander_positioning",
                               context,
                               snapshot.game_time,
                               1.5F);
    if (claimed.empty()) {
      continue;
    }

    AICommand move_cmd;
    move_cmd.type = AICommandType::MoveUnits;
    move_cmd.units = std::move(claimed);
    move_cmd.move_target_x = {target_x};
    move_cmd.move_target_y = {0.0F};
    move_cmd.move_target_z = {target_z};
    out_commands.push_back(std::move(move_cmd));
  }
}

auto CommanderBehavior::should_execute(const AISnapshot& snapshot,
                                       const AIContext& context) const -> bool {
  (void)snapshot;
  return !context.commander_ids.empty();
}

} // namespace Game::Systems::AI
