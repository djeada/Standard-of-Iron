#include "sepulcher_expedition_behavior.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "../../../units/spawn_type.h"
#include "../../nation_registry.h"
#include "../ai_utils.h"
#include "systems/ai_system/ai_types.h"

namespace Game::Systems::AI {

namespace {

constexpr float k_decision_interval = 1.4F;
constexpr float k_expedition_timeout_seconds = 240.0F;
constexpr float k_target_cooldown_seconds = 90.0F;
constexpr float k_defender_engage_radius = 18.0F;
constexpr float k_member_engage_radius = 14.0F;
constexpr float k_capture_ring_radius = 4.0F;
constexpr float k_capture_hold_radius = 5.6F;
constexpr std::size_t k_neutral_expedition_min_squads = 3;
constexpr std::size_t k_enemy_expedition_min_squads = 4;
constexpr std::size_t k_max_expedition_squads = 8;

[[nodiscard]] auto find_capturable_target(const AISnapshot& snapshot,
                                          Engine::Core::EntityID target_id)
    -> const CapturableBarracksSnapshot* {
  for (const auto& target : snapshot.capturable_barracks) {
    if (target.id == target_id) {
      return &target;
    }
  }
  return nullptr;
}

[[nodiscard]] auto is_defender_or_tower(const ContactSnapshot& enemy) -> bool {
  if (enemy.health <= 0 || !is_war_contact(enemy)) {
    return false;
  }
  if (enemy.is_building) {
    return enemy.spawn_type == Game::Units::SpawnType::DefenseTower;
  }
  return Game::Units::is_combatant_spawn(enemy.spawn_type);
}

[[nodiscard]] auto
required_squads_for(const CapturableBarracksSnapshot& target) -> std::size_t {
  if (target.is_neutral && target.nearby_hostile_defenders == 0) {
    return k_neutral_expedition_min_squads;
  }
  const int extra = std::clamp(target.nearby_hostile_defenders / 2, 0, 4);
  return k_enemy_expedition_min_squads + static_cast<std::size_t>(extra);
}

} // namespace

void SepulcherExpeditionBehavior::execute(const AISnapshot& snapshot,
                                          AIContext& context,
                                          float delta_time,
                                          std::vector<AICommand>& out_commands) {
  m_timer += delta_time;
  if (m_timer < k_decision_interval) {
    return;
  }
  m_timer = 0.0F;

  std::erase_if(context.sepulcher_target_cooldowns,
                [&](const auto& pair) { return pair.second <= snapshot.game_time; });

  std::unordered_map<Engine::Core::EntityID, const EntitySnapshot*> friendly_by_id;
  std::vector<const EntitySnapshot*> shrines;
  friendly_by_id.reserve(snapshot.friendly_units.size());
  for (const auto& unit : snapshot.friendly_units) {
    if (unit.health <= 0) {
      continue;
    }
    friendly_by_id.emplace(unit.id, &unit);
    if (unit.is_building && unit.spawn_type == Game::Units::SpawnType::Barracks) {
      shrines.push_back(&unit);
    }
  }

  std::unordered_set<Engine::Core::EntityID> committed_units;

  for (auto it = context.sepulcher_expeditions.begin();
       it != context.sepulcher_expeditions.end();) {
    std::erase_if(it->members, [&](Engine::Core::EntityID id) {
      const auto found = friendly_by_id.find(id);
      return found == friendly_by_id.end() || found->second->is_building;
    });

    const auto* target = find_capturable_target(snapshot, it->target_barracks_id);
    const bool timed_out =
        (snapshot.game_time - it->started_at) > k_expedition_timeout_seconds;
    const bool target_invalid =
        target == nullptr || target->capture_blocked || !target->reachable;

    if (it->members.empty() || target_invalid || timed_out) {
      if (timed_out && target != nullptr) {
        context.sepulcher_target_cooldowns[it->target_barracks_id] =
            snapshot.game_time + k_target_cooldown_seconds;
      }
      if (!it->members.empty()) {
        release_units(it->members, context);
      }
      it = context.sepulcher_expeditions.erase(it);
      continue;
    }

    auto claimed = claim_units(it->members,
                               get_priority(),
                               "sepulcher_expedition",
                               context,
                               snapshot.game_time,
                               k_decision_interval + 0.6F);
    for (const auto id : claimed) {
      committed_units.insert(id);
    }

    const float defender_r2 = k_defender_engage_radius * k_defender_engage_radius;
    const float member_r2 = k_member_engage_radius * k_member_engage_radius;
    std::vector<const ContactSnapshot*> blocking_enemies;
    for (const auto& enemy : snapshot.visible_enemies) {
      if (!is_defender_or_tower(enemy)) {
        continue;
      }
      bool blocks =
          distance_squared(
              enemy.pos_x, 0.0F, enemy.pos_z, target->pos_x, 0.0F, target->pos_z) <=
          defender_r2;
      if (!blocks) {
        for (const auto member_id : claimed) {
          const auto* member = friendly_by_id[member_id];
          if (distance_squared(
                  enemy.pos_x, 0.0F, enemy.pos_z, member->pos_x, 0.0F, member->pos_z) <=
              member_r2) {
            blocks = true;
            break;
          }
        }
      }
      if (blocks) {
        blocking_enemies.push_back(&enemy);
      }
    }

    if (!blocking_enemies.empty()) {
      float cx = 0.0F;
      float cz = 0.0F;
      for (const auto member_id : claimed) {
        const auto* member = friendly_by_id[member_id];
        cx += member->pos_x;
        cz += member->pos_z;
      }
      cx /= static_cast<float>(claimed.size());
      cz /= static_cast<float>(claimed.size());

      const ContactSnapshot* focus = nullptr;
      float best_d2 = std::numeric_limits<float>::infinity();
      for (const auto* foe : blocking_enemies) {
        const float d2 = distance_squared(cx, 0.0F, cz, foe->pos_x, 0.0F, foe->pos_z);
        if (d2 < best_d2) {
          best_d2 = d2;
          focus = foe;
        }
      }

      if (focus != nullptr) {
        std::vector<Engine::Core::EntityID> attackers;
        for (const auto member_id : claimed) {
          const auto* member = friendly_by_id[member_id];
          const bool already_fighting_blocker =
              std::any_of(blocking_enemies.begin(),
                          blocking_enemies.end(),
                          [member](const ContactSnapshot* b) {
                            return b->id == member->attack_target_id;
                          });
          if (!already_fighting_blocker) {
            attackers.push_back(member_id);
          }
        }
        if (!attackers.empty()) {
          AICommand atk;
          atk.type = AICommandType::AttackTarget;
          atk.owner = get_priority();
          atk.units = std::move(attackers);
          atk.target_id = focus->id;
          atk.should_chase = true;
          out_commands.push_back(std::move(atk));
        }
      }
      ++it;
      continue;
    }

    AICommand move;
    move.type = AICommandType::MoveUnits;
    move.owner = get_priority();
    constexpr float k_two_pi = 6.2831853F;
    const std::size_t count = std::max<std::size_t>(1, claimed.size());
    for (std::size_t idx = 0; idx < claimed.size(); ++idx) {
      const auto* member = friendly_by_id[claimed[idx]];
      const float d2 = distance_squared(
          member->pos_x, 0.0F, member->pos_z, target->pos_x, 0.0F, target->pos_z);
      const bool attacking_barracks = member->attack_target_id == target->id;
      if (!attacking_barracks &&
          d2 <= (k_capture_hold_radius * k_capture_hold_radius)) {
        continue;
      }
      const float angle =
          (k_two_pi * static_cast<float>(idx)) / static_cast<float>(count);
      move.units.push_back(member->id);
      move.move_target_x.push_back(target->pos_x +
                                   std::cos(angle) * k_capture_ring_radius);
      move.move_target_y.push_back(0.0F);
      move.move_target_z.push_back(target->pos_z +
                                   std::sin(angle) * k_capture_ring_radius);
    }
    if (!move.units.empty()) {
      out_commands.push_back(std::move(move));
    }

    ++it;
  }

  if (shrines.empty()) {
    return;
  }

  const std::size_t home_guard_reserve =
      (context.barracks_under_threat || context.any_base_under_threat ||
       context.nearby_threat_count > 0)
          ? 2U
          : 0U;

  std::vector<const EntitySnapshot*> available_units;
  for (const auto& unit : snapshot.friendly_units) {
    if (unit.is_building || unit.health <= 0 ||
        !Game::Units::is_combatant_spawn(unit.spawn_type) ||
        committed_units.contains(unit.id)) {
      continue;
    }
    available_units.push_back(&unit);
  }
  std::sort(
      available_units.begin(),
      available_units.end(),
      [](const EntitySnapshot* a, const EntitySnapshot* b) { return a->id < b->id; });

  if (available_units.size() <= home_guard_reserve) {
    return;
  }
  const std::size_t launchable_count = available_units.size() - home_guard_reserve;

  std::unordered_set<Engine::Core::EntityID> targeted_barracks;
  for (const auto& exp : context.sepulcher_expeditions) {
    targeted_barracks.insert(exp.target_barracks_id);
  }

  auto select_best_target = [&](bool allow_already_targeted,
                                Engine::Core::EntityID& out_origin_shrine)
      -> const CapturableBarracksSnapshot* {
    const CapturableBarracksSnapshot* best_target = nullptr;
    float best_score = std::numeric_limits<float>::infinity();
    out_origin_shrine = shrines.front()->id;

    for (const auto& candidate : snapshot.capturable_barracks) {
      if (!candidate.reachable || candidate.capture_blocked ||
          context.sepulcher_target_cooldowns.contains(candidate.id)) {
        continue;
      }
      if (!allow_already_targeted && targeted_barracks.contains(candidate.id)) {
        continue;
      }
      if (launchable_count < required_squads_for(candidate)) {
        continue;
      }

      for (const auto* shrine : shrines) {
        float score = distance_squared(
            shrine->pos_x, 0.0F, shrine->pos_z, candidate.pos_x, 0.0F, candidate.pos_z);
        if (candidate.is_neutral && candidate.nearby_hostile_defenders == 0) {
          score *= 0.72F;
        }
        if (score < best_score) {
          best_score = score;
          best_target = &candidate;
          out_origin_shrine = shrine->id;
        }
      }
    }
    return best_target;
  };

  Engine::Core::EntityID origin_shrine_id = 0;
  const CapturableBarracksSnapshot* chosen_target =
      select_best_target(false, origin_shrine_id);
  if (chosen_target == nullptr && context.sepulcher_expeditions.empty()) {
    chosen_target = select_best_target(true, origin_shrine_id);
  }

  if (chosen_target != nullptr) {
    const std::size_t needed = required_squads_for(*chosen_target);
    const std::size_t assign_count =
        std::min({launchable_count, k_max_expedition_squads, needed + 2U});

    std::sort(available_units.begin(),
              available_units.end(),
              [chosen_target](const EntitySnapshot* a, const EntitySnapshot* b) {
                const float da = distance_squared(a->pos_x,
                                                  0.0F,
                                                  a->pos_z,
                                                  chosen_target->pos_x,
                                                  0.0F,
                                                  chosen_target->pos_z);
                const float db = distance_squared(b->pos_x,
                                                  0.0F,
                                                  b->pos_z,
                                                  chosen_target->pos_x,
                                                  0.0F,
                                                  chosen_target->pos_z);
                if (da != db) {
                  return da < db;
                }
                return a->id < b->id;
              });

    std::vector<Engine::Core::EntityID> requested;
    requested.reserve(assign_count);
    for (std::size_t i = 0; i < assign_count; ++i) {
      requested.push_back(available_units[i]->id);
    }

    auto claimed = claim_units(requested,
                               get_priority(),
                               "sepulcher_expedition",
                               context,
                               snapshot.game_time,
                               k_decision_interval + 0.6F);
    if (claimed.size() < needed) {
      release_units(claimed, context);
      return;
    }

    AICommand move;
    move.type = AICommandType::MoveUnits;
    move.owner = get_priority();
    constexpr float k_two_pi = 6.2831853F;
    for (std::size_t idx = 0; idx < claimed.size(); ++idx) {
      const float angle =
          (k_two_pi * static_cast<float>(idx)) / static_cast<float>(claimed.size());
      move.units.push_back(claimed[idx]);
      move.move_target_x.push_back(chosen_target->pos_x +
                                   std::cos(angle) * k_capture_ring_radius);
      move.move_target_y.push_back(0.0F);
      move.move_target_z.push_back(chosen_target->pos_z +
                                   std::sin(angle) * k_capture_ring_radius);
    }
    out_commands.push_back(std::move(move));

    context.sepulcher_expeditions.push_back(
        AIContext::SepulcherExpedition{.target_barracks_id = chosen_target->id,
                                       .origin_shrine_id = origin_shrine_id,
                                       .members = std::move(claimed),
                                       .started_at = snapshot.game_time});
    return;
  }

  if (snapshot.capturable_barracks.empty() &&
      launchable_count >= k_enemy_expedition_min_squads) {
    const ContactSnapshot* sweep_target = nullptr;
    float best_d2 = std::numeric_limits<float>::infinity();
    const float ref_x = shrines.front()->pos_x;
    const float ref_z = shrines.front()->pos_z;
    for (const auto& obj : snapshot.strategic_objectives) {
      if (obj.health <= 0 || !is_war_contact(obj)) {
        continue;
      }
      const float d2 = distance_squared(ref_x, 0.0F, ref_z, obj.pos_x, 0.0F, obj.pos_z);
      if (d2 < best_d2) {
        best_d2 = d2;
        sweep_target = &obj;
      }
    }
    if (sweep_target != nullptr) {
      std::vector<Engine::Core::EntityID> sweep_ids;
      for (std::size_t i = 0; i < launchable_count; ++i) {
        if (available_units[i]->attack_target_id != sweep_target->id) {
          sweep_ids.push_back(available_units[i]->id);
        }
      }
      if (!sweep_ids.empty()) {
        auto claimed_sweep = claim_units(sweep_ids,
                                         get_priority(),
                                         "sepulcher_sweep",
                                         context,
                                         snapshot.game_time,
                                         k_decision_interval + 0.6F);
        if (!claimed_sweep.empty()) {
          AICommand atk;
          atk.type = AICommandType::AttackTarget;
          atk.owner = get_priority();
          atk.units = std::move(claimed_sweep);
          atk.target_id = sweep_target->id;
          atk.should_chase = true;
          out_commands.push_back(std::move(atk));
        }
      }
    }
  }
}

auto SepulcherExpeditionBehavior::should_execute(
    const AISnapshot& snapshot, const AIContext& context) const -> bool {
  if (context.nation == nullptr ||
      context.nation->id != Game::Systems::NationID::IronSepulcher ||
      !snapshot.sepulcher_expansion_enabled) {
    return false;
  }
  return context.barracks_count > 0 || !context.sepulcher_expeditions.empty();
}

} // namespace Game::Systems::AI
