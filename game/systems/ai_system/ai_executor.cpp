#include "ai_executor.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "systems/ai_system/ai_behavior.h"
#include "systems/ai_system/ai_behavior_registry.h"
#include "systems/ai_system/ai_expansion_planner.h"
#include "systems/ai_system/ai_types.h"
#include "systems/ai_system/ai_utils.h"

namespace Game::Systems::AI {

namespace {

// Held back for the town, for the reserve, for a raid, or already on the march.
[[nodiscard]] auto
is_spoken_for(const EntitySnapshot& unit, const AIContext& context, float now) -> bool {
  const auto listed = [&](const std::vector<Engine::Core::EntityID>& ids) {
    return std::find(ids.begin(), ids.end(), unit.id) != ids.end();
  };
  return marches_with_the_wave(unit.id, context) ||
         is_stood_down(unit.id, context, now) ||
         is_under_recovery(unit.id, context, now) ||
         is_reserved_unit(unit.id, context) || is_harass_unit(unit.id, context) ||
         listed(context.garrison_unit_ids) || listed(context.wave.withdrawing);
}

// Do not count replacements in the front's strength while they are still
// marching from home. The existing wave planner admits them inside 30 m.
void reinforce_wave(const AISnapshot& snapshot,
                    AIContext& context,
                    std::vector<AICommand>& commands) {
  auto& wave = context.wave;
  if (!snapshot.skirmish || !wave.committed || !context.has_base_anchor ||
      context.barracks_under_threat || context.state == AIState::Retreating ||
      snapshot.game_time - wave.last_reinforcement < 18.0F ||
      static_cast<int>(wave.members.size()) >= wave.initial_size) {
    return;
  }
  float x = 0.0F;
  float z = 0.0F;
  int fighters = 0;
  for (const auto& unit : snapshot.friendly_units) {
    if (unit.health > 0 && marches_with_the_wave(unit.id, context)) {
      x += unit.pos_x;
      z += unit.pos_z;
      ++fighters;
    }
  }
  if (fighters < 3) {
    return;
  }
  x /= static_cast<float>(fighters);
  z /= static_cast<float>(fighters);
  const float dx = context.base_pos_x - x;
  const float dz = context.base_pos_z - z;
  const float distance = std::hypot(dx, dz);
  if (distance < 32.0F) {
    return;
  }

  AICommand move;
  move.owner = BehaviorPriority::High;
  for (const auto& unit : snapshot.friendly_units) {
    if (!stands_in_the_muster(unit) || unit.engaged ||
        !Game::Units::pursues_targets(unit.spawn_type) ||
        Game::Units::is_siege_engine_spawn(unit.spawn_type) ||
        unit.health < 0.75F * unit.max_health ||
        is_spoken_for(unit, context, snapshot.game_time) ||
        distance_squared(unit.pos_x, 0.0F, unit.pos_z, x, 0.0F, z) <= 900.0F ||
        claim_units(
            {unit.id}, move.owner, "reinforcing", context, snapshot.game_time, 1.0F)
            .empty()) {
      continue;
    }
    const float side = move.units.empty() ? -2.0F : 2.0F;
    move.units.push_back(unit.id);
    move.move_target_x.push_back(x + (dx * 10.0F - dz * side) / distance);
    move.move_target_y.push_back(0.0F);
    move.move_target_z.push_back(z + (dz * 10.0F + dx * side) / distance);
    if (static_cast<int>(move.units.size()) >=
        std::min(2, wave.initial_size - fighters)) {
      break;
    }
  }
  if (!move.units.empty()) {
    wave.last_reinforcement = snapshot.game_time;
    commands.push_back(std::move(move));
  }
}

void contest_checkpoints(const AISnapshot& snapshot,
                         AIContext& context,
                         std::vector<AICommand>& commands) {
  if (snapshot.checkpoints.empty() || !context.has_base_anchor ||
      context.barracks_under_threat || context.state == AIState::Retreating ||
      context.state == AIState::Defending) {
    return;
  }
  // Prefer a nearby, lightly defended site. A captured site is worth a
  // detour so that a rival cannot simply run out a domination hold.
  const CapturableBarracksSnapshot* target = nullptr;
  float best = std::numeric_limits<float>::max();
  for (const auto& site : snapshot.checkpoints) {
    if (site.capture_blocked || !site.reachable ||
        (site.is_neutral && !snapshot.domination && !takes_neutral_camps(context))) {
      continue;
    }
    const float score =
        std::hypot(site.pos_x - context.base_pos_x, site.pos_z - context.base_pos_z) +
        12.0F * site.nearby_hostile_defenders + (site.is_neutral ? 0.0F : -40.0F);
    if (score < best || (score == best && target != nullptr && site.id < target->id)) {
      target = &site;
      best = score;
    }
  }
  if (target == nullptr) {
    return;
  }

  std::vector<const EntitySnapshot*> column;
  for (const auto& unit : snapshot.friendly_units) {
    if (!stands_in_the_muster(unit) || unit.engaged ||
        !Game::Units::pursues_targets(unit.spawn_type) ||
        Game::Units::is_siege_engine_spawn(unit.spawn_type) ||
        unit.health < 0.55F * unit.max_health ||
        is_spoken_for(unit, context, snapshot.game_time)) {
      continue;
    }
    column.push_back(&unit);
  }
  if (column.size() < 2) {
    return;
  }
  const auto gap = [&](const EntitySnapshot* unit) {
    return distance_squared(
        unit->pos_x, 0.0F, unit->pos_z, target->pos_x, 0.0F, target->pos_z);
  };
  std::sort(column.begin(), column.end(), [&](const auto* a, const auto* b) {
    const float d1 = gap(a);
    const float d2 = gap(b);
    return d1 != d2 ? d1 < d2 : a->id < b->id;
  });

  // Preserve one mobile company at home. A retake needs a stronger column
  // than the initial claim. Send them into the 8 m capture radius together.
  const int wanted = target->is_neutral ? 2 : 3 + target->nearby_hostile_defenders;
  const int count = std::min({wanted, 6, static_cast<int>(column.size()) - 1});
  AICommand move;
  move.owner = BehaviorPriority::High;
  const float angle = std::atan2(context.base_pos_z - target->pos_z,
                                 context.base_pos_x - target->pos_x);
  for (int i = 0; i < count; ++i) {
    const auto* unit = column[static_cast<std::size_t>(i)];
    if (claim_units(
            {unit->id}, move.owner, "checkpoint", context, snapshot.game_time, 1.0F)
            .empty()) {
      continue;
    }
    if (gap(unit) <= 7.5F * 7.5F || (unit->movement.has_objective &&
                                     distance_squared(unit->movement.objective_x,
                                                      0.0F,
                                                      unit->movement.objective_z,
                                                      target->pos_x,
                                                      0.0F,
                                                      target->pos_z) <= 7.5F * 7.5F)) {
      continue;
    }
    const float theta = angle + (static_cast<float>(i) - (count - 1) * 0.5F) * 0.58F;
    move.units.push_back(unit->id);
    move.move_target_x.push_back(target->pos_x + 5.5F * std::cos(theta));
    move.move_target_y.push_back(0.0F);
    move.move_target_z.push_back(target->pos_z + 5.5F * std::sin(theta));
  }
  if (!move.units.empty()) {
    commands.push_back(std::move(move));
  }
}

} // namespace

void AIExecutor::run(const AISnapshot& snapshot,
                     AIContext& context,
                     float delta_time,
                     AIBehaviorRegistry& registry,
                     std::vector<AICommand>& out_commands) {

  contest_checkpoints(snapshot, context, out_commands);
  reinforce_wave(snapshot, context, out_commands);
  bool exclusive_behavior_executed = false;

  registry.for_each([&](AIBehavior& behavior) {
    if (exclusive_behavior_executed && behavior.yields_to_exclusive(context)) {
      return;
    }

    bool const should_exec = behavior.should_execute(snapshot, context);

    if (should_exec) {
      const std::size_t before = out_commands.size();
      behavior.execute(snapshot, context, delta_time, out_commands);
      const BehaviorPriority priority = behavior.get_priority();
      for (std::size_t idx = before; idx < out_commands.size(); ++idx) {
        if (out_commands[idx].owner == BehaviorPriority::Normal &&
            priority != BehaviorPriority::Normal) {
          out_commands[idx].owner = priority;
        }
      }

      if (!behavior.can_run_concurrently()) {
        exclusive_behavior_executed = true;
      }
    }
  });
}

} // namespace Game::Systems::AI
