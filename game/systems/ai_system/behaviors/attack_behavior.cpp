#include "attack_behavior.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "../../../core/ownership_constants.h"
#include "../../nation_registry.h"
#include "../ai_attack_wave.h"
#include "../ai_formation.h"
#include "../ai_tactical.h"
#include "../ai_utils.h"
#include "systems/ai_system/ai_types.h"

namespace Game::Systems::AI {

namespace {
constexpr float k_gathering_advance_aggression_threshold = 0.70F;

auto marches_only_in_waves(const AIContext& context) -> bool {
  return context.strategy_config.doctrine != nullptr && !context.wave.committed;
}

auto can_advance_from_gathering(const AIContext& context, int ready_units) -> bool {
  if (marches_only_in_waves(context)) {
    return false;
  }

  if (context.wave.committed) {
    return true;
  }
  return context.state == AIState::Attacking ||
         (context.state == AIState::Gathering &&
          ready_units >= context.strategy_config.reactive_attack_size &&
          context.strategy_config.aggression_modifier >=
              k_gathering_advance_aggression_threshold);
}

constexpr float k_siege_superiority_ratio = 1.5F;

constexpr float k_attack_claim_lock_seconds = 2.5F;

auto claim_marching_units(const std::vector<const EntitySnapshot*>& ready_units,
                          BehaviorPriority priority,
                          AIContext& context,
                          float game_time) -> std::vector<const EntitySnapshot*> {
  std::vector<Engine::Core::EntityID> unit_ids;
  unit_ids.reserve(ready_units.size());
  for (const auto* unit : ready_units) {
    unit_ids.push_back(unit->id);
  }
  const auto claimed_ids = claim_units(
      unit_ids, priority, "attacking", context, game_time, k_attack_claim_lock_seconds);
  std::vector<const EntitySnapshot*> claimed;
  claimed.reserve(claimed_ids.size());
  for (const auto* unit : ready_units) {
    if (std::find(claimed_ids.begin(), claimed_ids.end(), unit->id) !=
        claimed_ids.end()) {
      claimed.push_back(unit);
    }
  }
  return claimed;
}

auto has_siege_in_force(const std::vector<const EntitySnapshot*>& units) -> bool {
  return std::any_of(units.begin(), units.end(), [](const EntitySnapshot* unit) {
    return unit != nullptr && Game::Units::is_siege_engine_spawn(unit->spawn_type);
  });
}

// While a column fights underneath a tower, do not send the whole escort
// to hit masonry. Keep the line on the closest threat, concentrate missiles
// on exposed enemy troops and let the engines continue their siege.
auto coordinate_escort(const AISnapshot& snapshot,
                       const std::vector<const EntitySnapshot*>& units,
                       const std::vector<const ContactSnapshot*>& enemies,
                       const std::vector<Engine::Core::EntityID>& claimed,
                       float centre_x,
                       float centre_z,
                       std::vector<AICommand>& commands) -> bool {
  using Game::Units::SpawnType;
  const ContactSnapshot* siege_target = nullptr;
  const ContactSnapshot* screen_target = nullptr;
  const ContactSnapshot* missile_target = nullptr;
  float closest = 16.0F * 16.0F;
  float structure_score = std::numeric_limits<float>::max();
  float exposed = std::numeric_limits<float>::max();
  for (const auto* enemy : enemies) {
    const float gap =
        distance_squared(centre_x, 0.0F, centre_z, enemy->pos_x, 0.0F, enemy->pos_z);
    if (enemy->is_building) {
      if (gap > 20.0F * 20.0F ||
          std::any_of(snapshot.checkpoints.begin(),
                      snapshot.checkpoints.end(),
                      [&](const auto& site) { return site.id == enemy->id; })) {
        continue;
      }
      const float score =
          enemy->spawn_type == SpawnType::DefenseTower ? gap * 0.2F : gap;
      if (score < structure_score) {
        siege_target = enemy;
        structure_score = score;
      }
    } else if (Game::Units::is_combatant_spawn(enemy->spawn_type)) {
      if (gap <= closest) {
        screen_target = enemy;
        closest = gap;
      }
      const float score = gap + 45.0F * static_cast<float>(enemy->health) /
                                    static_cast<float>(std::max(1, enemy->max_health));
      if (gap <= 12.0F * 12.0F && score < exposed) {
        missile_target = enemy;
        exposed = score;
      }
    }
  }
  if (screen_target == nullptr || siege_target == nullptr) {
    return false;
  }
  AICommand siege;
  AICommand line;
  AICommand missiles;
  siege.type = line.type = missiles.type = AICommandType::AttackTarget;
  siege.target_id = siege_target->id;
  line.target_id = screen_target->id;
  missiles.target_id = missile_target != nullptr ? missile_target->id : line.target_id;
  line.should_chase = true;
  missiles.should_chase = false;
  for (const auto* unit : units) {
    if (std::find(claimed.begin(), claimed.end(), unit->id) == claimed.end()) {
      continue;
    }
    const auto type = unit->spawn_type;
    const bool ranged = type == SpawnType::Archer || type == SpawnType::Slinger ||
                        type == SpawnType::Velites || type == SpawnType::HorseArcher;
    auto& order = Game::Units::is_siege_engine_spawn(type) ? siege
                  : ranged                                 ? missiles
                                                           : line;
    if (unit->attack_target_id != order.target_id) {
      order.units.push_back(unit->id);
    }
  }
  for (auto* order : {&siege, &line, &missiles}) {
    if (!order->units.empty()) {
      commands.push_back(std::move(*order));
    }
  }
  return true;
}

auto has_war_contact_in_view(const AISnapshot& snapshot) -> bool {
  return std::any_of(snapshot.visible_enemies.begin(),
                     snapshot.visible_enemies.end(),
                     [&snapshot](const ContactSnapshot& enemy) {
                       return enemy.health > 0 && is_war_contact(enemy) &&
                              !is_gold_vein_anchor(snapshot, enemy.id);
                     });
}

constexpr float k_advance_arrival_metres = 15.0F;

auto wave_objective_in_reach(const AIContext& context,
                             const std::vector<const ContactSnapshot*>& nearby)
    -> const ContactSnapshot* {

  if (!context.wave.committed || context.wave.target_id == 0) {
    return nullptr;
  }
  for (const auto* contact : nearby) {
    if (contact->id == context.wave.target_id && contact->is_building &&
        contact->health > 0) {
      return contact;
    }
  }
  return nullptr;
}

} // namespace

auto AttackBehavior::yields_to_exclusive(const AIContext& context) const -> bool {
  return !(context.wave.committed && !context.wave.members.empty());
}

void AttackBehavior::execute(const AISnapshot& snapshot,
                             AIContext& context,
                             float delta_time,
                             std::vector<AICommand>& out_commands) {
  m_attack_timer += delta_time;
  m_target_lock_duration += delta_time;

  if (m_attack_timer < 1.5F) {
    return;
  }
  m_attack_timer = 0.0F;

  auto ready_units = wave_force_units(snapshot, context);
  if (ready_units.empty() && !marches_only_in_waves(context)) {
    ready_units = collect_attack_force_units(snapshot, context);
    if (!context.garrison_unit_ids.empty()) {
      ready_units.erase(std::remove_if(ready_units.begin(),
                                       ready_units.end(),
                                       [&](const EntitySnapshot* entity) {
                                         return std::find(
                                                    context.garrison_unit_ids.begin(),
                                                    context.garrison_unit_ids.end(),
                                                    entity->id) !=
                                                context.garrison_unit_ids.end();
                                       }),
                        ready_units.end());
    }
  }

  float group_center_x = 0.0F;
  float group_center_y = 0.0F;
  float group_center_z = 0.0F;

  for (const auto* entity : ready_units) {
    group_center_x += entity->pos_x;
    group_center_y += entity->pos_y;
    group_center_z += entity->pos_z;
  }

  if (ready_units.empty()) {
    return;
  }

  float const inv_count = 1.0F / static_cast<float>(ready_units.size());
  group_center_x *= inv_count;
  group_center_y *= inv_count;
  group_center_z *= inv_count;

  const bool escorting_siege = has_siege_in_force(ready_units);

  if (!has_war_contact_in_view(snapshot)) {

    constexpr float k_wave_march_reorder_seconds = 4.0F;
    if (context.wave.committed && snapshot.game_time - context.wave.last_order_time >=
                                      k_wave_march_reorder_seconds) {
      std::vector<Engine::Core::EntityID> unit_ids;
      unit_ids.reserve(ready_units.size());
      for (const auto* unit : ready_units) {
        unit_ids.push_back(unit->id);
      }
      AIFormationRequest formation_request;
      formation_request.player_id = context.player_id;
      formation_request.nation = context.nation;
      formation_request.anchor =
          QVector3D(context.wave.target_x, 0.0F, context.wave.target_z);
      formation_request.spacing = context.strategy_config.attack_formation_spacing;
      formation_request.intent =
          select_ai_intent(snapshot, context, false, escorting_siege);
      auto cmd =
          move_to_slots(unit_ids, plan_ai_formation(formation_request, ready_units));
      if (!cmd.units.empty()) {
        context.wave.last_order_time = snapshot.game_time;
        out_commands.push_back(std::move(cmd));
      }
    }
    return;
  }

  std::vector<const ContactSnapshot*> nearby_enemies;
  nearby_enemies.reserve(snapshot.visible_enemies.size());

  const float harassment_r = context.strategy_config.harassment_range;
  const float engagement_range =
      (harassment_r > 0.0F) ? harassment_r
                            : ((context.damaged_units_count > 0) ? 35.0F : 20.0F);
  const float engage_range_sq = engagement_range * engagement_range;

  for (const auto& enemy : snapshot.visible_enemies) {
    if (enemy.health <= 0 || !is_war_contact(enemy) ||
        is_gold_vein_anchor(snapshot, enemy.id)) {
      continue;
    }
    float const dist_sq = distance_squared(enemy.pos_x,
                                           enemy.pos_y,
                                           enemy.pos_z,
                                           group_center_x,
                                           group_center_y,
                                           group_center_z);
    if (dist_sq <= engage_range_sq) {
      nearby_enemies.push_back(&enemy);
    }
  }

  if (nearby_enemies.empty()) {

    bool const should_advance =
        can_advance_from_gathering(context, static_cast<int>(ready_units.size()));

    if (should_advance && !snapshot.visible_enemies.empty()) {

      const ContactSnapshot* closest_enemy = nullptr;
      float closest_dist_sq = std::numeric_limits<float>::max();

      for (const auto& enemy : snapshot.visible_enemies) {
        if (enemy.is_building || enemy.health <= 0 || !is_war_contact(enemy)) {
          continue;
        }
        float const dist_sq = distance_squared(enemy.pos_x,
                                               enemy.pos_y,
                                               enemy.pos_z,
                                               group_center_x,
                                               group_center_y,
                                               group_center_z);
        if (dist_sq < closest_dist_sq) {
          closest_dist_sq = dist_sq;
          closest_enemy = &enemy;
        }
      }

      const ContactSnapshot* target = closest_enemy;
      if (context.wave.committed && context.wave.target_id != 0) {
        for (const auto& contact : snapshot.visible_enemies) {
          if (contact.id == context.wave.target_id && contact.health > 0) {
            target = &contact;
            break;
          }
        }
      }

      if (target == nullptr) {
        target = wave_objective(snapshot, context);
      }
      if (target == nullptr) {
        for (const auto& enemy : snapshot.visible_enemies) {
          if (!enemy.is_building || enemy.health <= 0 || !is_war_contact(enemy) ||
              is_gold_vein_anchor(snapshot, enemy.id)) {
            continue;
          }
          float const dist_sq = distance_squared(enemy.pos_x,
                                                 enemy.pos_y,
                                                 enemy.pos_z,
                                                 group_center_x,
                                                 group_center_y,
                                                 group_center_z);
          if (dist_sq < closest_dist_sq) {
            closest_dist_sq = dist_sq;
            target = &enemy;
          }
        }
      }

      const auto marching =
          target != nullptr
              ? claim_marching_units(
                    ready_units, get_priority(), context, snapshot.game_time)
              : std::vector<const EntitySnapshot*>{};
      if (!marching.empty()) {

        float attack_pos_x = target->pos_x;
        float attack_pos_z = target->pos_z;

        bool needs_new_command = m_advance_target != target->id;
        for (const auto* unit : marching) {
          float const dx = unit->pos_x - attack_pos_x;
          float const dz = unit->pos_z - attack_pos_z;
          needs_new_command =
              needs_new_command ||
              (!unit->movement.has_objective &&
               dx * dx + dz * dz > k_advance_arrival_metres * k_advance_arrival_metres);
        }

        if (needs_new_command) {
          m_advance_target = target->id;
          std::vector<Engine::Core::EntityID> unit_ids;
          unit_ids.reserve(marching.size());
          for (const auto* unit : marching) {
            unit_ids.push_back(unit->id);
          }

          QVector3D const attack_center(attack_pos_x, 0.0F, attack_pos_z);
          AIFormationRequest formation_request;
          formation_request.player_id = context.player_id;
          formation_request.nation = context.nation;
          formation_request.anchor = attack_center;
          formation_request.spacing = context.strategy_config.attack_formation_spacing;
          formation_request.intent =
              select_ai_intent(snapshot, context, false, has_siege_in_force(marching));
          auto cmd =
              move_to_slots(unit_ids, plan_ai_formation(formation_request, marching));
          if (!cmd.units.empty()) {
            out_commands.push_back(std::move(cmd));
          }
        }
      }
    }

    m_last_target = 0;
    m_target_lock_duration = 0.0F;
    return;
  }

  const float base_engage_ratio = context.state == AIState::Attacking ? 0.70F : 0.90F;
  const float personality_engage_ratio = std::clamp(
      base_engage_ratio * (1.0F + (context.strategy_config.personality.defense -
                                   context.strategy_config.personality.aggression) *
                                      0.20F),
      0.55F,
      1.15F);
  auto assessment = TacticalUtils::assess_engagement(
      ready_units, nearby_enemies, personality_engage_ratio);

  bool const being_attacked = context.damaged_units_count > 0;
  bool const only_buildings_in_reach =
      std::none_of(nearby_enemies.begin(),
                   nearby_enemies.end(),
                   [](const ContactSnapshot* enemy) { return !enemy->is_building; });
  bool const wave_at_the_walls = context.wave.committed && only_buildings_in_reach;

  if (!assessment.should_engage && !context.barracks_under_threat && !being_attacked &&
      !wave_at_the_walls) {

    m_last_target = 0;
    m_target_lock_duration = 0.0F;
    return;
  }

  bool last_target_still_valid = false;
  if (m_last_target != 0) {
    for (const auto* enemy : nearby_enemies) {
      if (enemy->id == m_last_target) {
        last_target_still_valid = true;
        break;
      }
    }
  }

  if (!last_target_still_valid || m_target_lock_duration > 8.0F) {
    m_last_target = 0;
    m_target_lock_duration = 0.0F;
  }

  auto target_info = TacticalUtils::select_focus_fire_target(ready_units,
                                                             nearby_enemies,
                                                             group_center_x,
                                                             group_center_y,
                                                             group_center_z,
                                                             context,
                                                             m_last_target);

  if (const auto* objective = wave_objective_in_reach(context, nearby_enemies);
      objective != nullptr && assessment.force_ratio >= k_siege_superiority_ratio) {

    target_info.target_id = objective->id;
  }

  if (target_info.target_id == 0 &&
      (context.wave.committed || context.state == AIState::Attacking)) {
    const ContactSnapshot* building = nullptr;
    float best_score = std::numeric_limits<float>::max();
    for (const auto* enemy : nearby_enemies) {
      if (!enemy->is_building || enemy->health <= 0) {
        continue;
      }
      float score = distance_squared(enemy->pos_x,
                                     enemy->pos_y,
                                     enemy->pos_z,
                                     group_center_x,
                                     group_center_y,
                                     group_center_z);
      if (enemy->spawn_type == Game::Units::SpawnType::DefenseTower) {
        score *= 0.25F;
      }
      if (score < best_score) {
        best_score = score;
        building = enemy;
      }
    }
    if (building != nullptr) {
      target_info.target_id = building->id;
    }
  }

  if (target_info.target_id == 0) {
    return;
  }

  if (target_info.target_id != m_last_target) {
    m_last_target = target_info.target_id;
    m_target_lock_duration = 0.0F;
  }

  const ContactSnapshot* target_snapshot = nullptr;
  for (const auto* enemy : nearby_enemies) {
    if (enemy->id == target_info.target_id) {
      target_snapshot = enemy;
      break;
    }
  }

  if (target_snapshot == nullptr) {
    return;
  }

  std::vector<Engine::Core::EntityID> unit_ids;
  unit_ids.reserve(ready_units.size());
  for (const auto* unit : ready_units) {
    unit_ids.push_back(unit->id);
  }

  auto claimed_units = claim_units(
      unit_ids, get_priority(), "attacking", context, snapshot.game_time, 2.5F);

  if (snapshot.skirmish && escorting_siege && !claimed_units.empty() &&
      coordinate_escort(snapshot,
                        ready_units,
                        nearby_enemies,
                        claimed_units,
                        group_center_x,
                        group_center_z,
                        out_commands)) {
    return;
  }

  if (target_snapshot->is_building) {
    std::erase_if(claimed_units, [&](Engine::Core::EntityID id) {
      return std::any_of(ready_units.begin(), ready_units.end(), [&](const auto* unit) {
        return unit->id == id && unit->attack_target_id == target_info.target_id;
      });
    });
  }
  if (claimed_units.empty()) {
    return;
  }

  // Avoid emitting conflicting MoveUnits + AttackTarget for the same units in
  // the same tick: only reposition into siege formation while still far from
  // the building, otherwise commit directly to AttackTarget.
  if (target_snapshot->is_building) {
    constexpr float k_siege_attack_range_sq = 14.0F * 14.0F;
    const float dist_to_building_sq = distance_squared(group_center_x,
                                                       0.0F,
                                                       group_center_z,
                                                       target_snapshot->pos_x,
                                                       0.0F,
                                                       target_snapshot->pos_z);
    if (dist_to_building_sq > k_siege_attack_range_sq) {
      QVector3D const attack_center(
          target_snapshot->pos_x, 0.0F, target_snapshot->pos_z);
      AIFormationRequest formation_request;
      formation_request.player_id = context.player_id;
      formation_request.nation = context.nation;
      formation_request.anchor = attack_center;
      formation_request.spacing = context.strategy_config.attack_formation_spacing;
      formation_request.intent = select_ai_intent(snapshot, context, false, true);
      auto move_command = move_to_slots(
          claimed_units, plan_ai_formation(formation_request, claimed_units, snapshot));
      if (!move_command.units.empty()) {
        out_commands.push_back(std::move(move_command));
        return;
      }
    }
  }

  AICommand attack_command;
  attack_command.type = AICommandType::AttackTarget;
  attack_command.units = std::move(claimed_units);
  attack_command.target_id = target_info.target_id;
  attack_command.should_chase = !target_snapshot->is_building;

  out_commands.push_back(std::move(attack_command));
}
auto AttackBehavior::should_execute(const AISnapshot& snapshot,
                                    const AIContext& context) const -> bool {

  if (context.state == AIState::Retreating) {
    return false;
  }

  if (context.strategy_config.posture == AIPosture::Garrison &&
      !(context.wave.committed && context.strategy_config.doctrine != nullptr)) {
    return false;
  }

  if (context.wave.committed && !context.wave.members.empty()) {
    return true;
  }

  int ready_units = 0;
  ready_units = static_cast<int>(collect_attack_force_units(snapshot, context).size());

  if (ready_units == 0) {
    return false;
  }

  if (context.state == AIState::Attacking) {
    return true;
  }

  if (snapshot.visible_enemies.empty()) {
    return false;
  }

  if (context.state == AIState::Defending) {
    if (context.primary_barracks == 0) {
      return !snapshot.visible_enemies.empty() && ready_units >= 1;
    }
    return context.barracks_under_threat && ready_units >= 2;
  }

  return ready_units >= 1;
}

} // namespace Game::Systems::AI
