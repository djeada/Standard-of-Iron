#include "ai_command_filter.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <unordered_map>
#include <utility>
#include <vector>

#include "systems/ai_system/ai_types.h"

namespace Game::Systems::AI {

namespace {

auto is_arbitrated_unit_command(AICommandType type) -> bool {
  return type == AICommandType::MoveUnits || type == AICommandType::AttackTarget;
}

auto target_coord(const std::vector<float>& coords, std::size_t index) -> float {
  if (coords.empty()) {
    return 0.0F;
  }
  return coords[std::min(index, coords.size() - 1)];
}

} // namespace

auto AICommandFilter::arbitrate_move_ownership(const std::vector<AICommand>& commands)
    -> std::vector<AICommand> {
  // Resolve per-unit ownership across MoveUnits and AttackTarget so a lower-
  // priority behavior cannot overwrite a higher-priority Retreat/Defend order
  // in the same decision tick. Equal priorities keep the first order (except
  // AttackTarget may accompany an equal-priority MoveUnits only if not
  // conflicting with a disengage move).
  std::unordered_map<Engine::Core::EntityID, std::size_t> winner;
  winner.reserve(commands.size());

  for (std::size_t index = 0; index < commands.size(); ++index) {
    const auto& cmd = commands[index];
    if (!is_arbitrated_unit_command(cmd.type)) {
      continue;
    }
    for (const auto unit : cmd.units) {
      auto standing = winner.find(unit);
      if (standing == winner.end()) {
        winner.emplace(unit, index);
        continue;
      }
      if (cmd.owner > commands[standing->second].owner) {
        standing->second = index;
      }
    }
  }

  std::vector<AICommand> arbitrated;
  arbitrated.reserve(commands.size());

  for (std::size_t index = 0; index < commands.size(); ++index) {
    const auto& cmd = commands[index];
    if (!is_arbitrated_unit_command(cmd.type)) {
      arbitrated.push_back(cmd);
      continue;
    }

    AICommand kept = cmd;
    kept.units.clear();
    if (cmd.type == AICommandType::MoveUnits) {
      kept.move_target_x.clear();
      kept.move_target_y.clear();
      kept.move_target_z.clear();
    }

    for (std::size_t i = 0; i < cmd.units.size(); ++i) {
      auto standing = winner.find(cmd.units[i]);
      if (standing == winner.end() || standing->second != index) {
        continue;
      }
      kept.units.push_back(cmd.units[i]);
      if (cmd.type == AICommandType::MoveUnits && !cmd.move_target_x.empty()) {
        kept.move_target_x.push_back(target_coord(cmd.move_target_x, i));
        kept.move_target_y.push_back(target_coord(cmd.move_target_y, i));
        kept.move_target_z.push_back(target_coord(cmd.move_target_z, i));
      }
    }

    if (!kept.units.empty()) {
      arbitrated.push_back(std::move(kept));
    }
  }

  return arbitrated;
}

auto AICommandFilter::filter(const std::vector<AICommand>& commands,
                             float current_time) -> std::vector<AICommand> {
  const auto arbitrated = arbitrate_move_ownership(commands);

  std::vector<AICommand> filtered;
  filtered.reserve(arbitrated.size());

  for (const auto& cmd : arbitrated) {
    if (!is_arbitrated_unit_command(cmd.type) || cmd.units.empty()) {
      filtered.push_back(cmd);
      continue;
    }

    std::vector<Engine::Core::EntityID> valid_units;
    std::vector<size_t> valid_indices;
    valid_units.reserve(cmd.units.size());
    valid_indices.reserve(cmd.units.size());

    for (size_t i = 0; i < cmd.units.size(); ++i) {
      Engine::Core::EntityID const unit_id = cmd.units[i];
      Engine::Core::EntityID const target_id =
          cmd.type == AICommandType::AttackTarget ? cmd.target_id : 0;
      float const move_x = cmd.type == AICommandType::MoveUnits
                               ? target_coord(cmd.move_target_x, i)
                               : 0.0F;
      float const move_y = cmd.type == AICommandType::MoveUnits
                               ? target_coord(cmd.move_target_y, i)
                               : 0.0F;
      float const move_z = cmd.type == AICommandType::MoveUnits
                               ? target_coord(cmd.move_target_z, i)
                               : 0.0F;

      if (!is_duplicate(unit_id,
                        cmd.type,
                        target_id,
                        move_x,
                        move_y,
                        move_z,
                        cmd.disengage,
                        current_time)) {
        valid_units.push_back(unit_id);
        valid_indices.push_back(i);
      }
    }

    if (valid_units.empty()) {
      continue;
    }

    AICommand filtered_cmd = cmd;
    filtered_cmd.units = std::move(valid_units);

    if (cmd.type == AICommandType::MoveUnits && !cmd.move_target_x.empty()) {
      std::vector<float> new_target_x;
      std::vector<float> new_target_y;
      std::vector<float> new_target_z;
      new_target_x.reserve(valid_indices.size());
      new_target_y.reserve(valid_indices.size());
      new_target_z.reserve(valid_indices.size());

      for (size_t index : valid_indices) {
        new_target_x.push_back(target_coord(cmd.move_target_x, index));
        new_target_y.push_back(target_coord(cmd.move_target_y, index));
        new_target_z.push_back(target_coord(cmd.move_target_z, index));
      }

      filtered_cmd.move_target_x = std::move(new_target_x);
      filtered_cmd.move_target_y = std::move(new_target_y);
      filtered_cmd.move_target_z = std::move(new_target_z);
    }

    filtered.push_back(std::move(filtered_cmd));
    record_command(filtered.back(), current_time);
  }

  return filtered;
}

void AICommandFilter::update(float current_time) {
  cleanup_history(current_time);
}

void AICommandFilter::reset() {
  m_history.clear();
}

auto AICommandFilter::is_duplicate(Engine::Core::EntityID unit_id,
                                   AICommandType type,
                                   Engine::Core::EntityID target_id,
                                   float move_x,
                                   float move_y,
                                   float move_z,
                                   bool disengage,
                                   float current_time) const -> bool {
  for (const auto& entry : m_history) {
    if (entry.is_similar_to(type,
                            unit_id,
                            target_id,
                            move_x,
                            move_y,
                            move_z,
                            disengage,
                            current_time,
                            m_cooldown_period)) {
      return true;
    }
  }
  return false;
}

void AICommandFilter::record_command(const AICommand& cmd, float current_time) {
  if (!is_arbitrated_unit_command(cmd.type)) {
    return;
  }
  for (size_t i = 0; i < cmd.units.size(); ++i) {
    CommandHistory entry{};
    entry.unit_id = cmd.units[i];
    entry.type = cmd.type;
    entry.disengage = cmd.disengage;
    entry.issued_time = current_time;

    if (cmd.type == AICommandType::AttackTarget) {
      entry.target_id = cmd.target_id;
    } else if (cmd.type == AICommandType::MoveUnits) {
      entry.move_target_x = target_coord(cmd.move_target_x, i);
      entry.move_target_y = target_coord(cmd.move_target_y, i);
      entry.move_target_z = target_coord(cmd.move_target_z, i);
    }

    m_history.push_back(entry);
  }
}

void AICommandFilter::cleanup_history(float current_time) {
  m_history.erase(std::remove_if(m_history.begin(),
                                 m_history.end(),
                                 [&](const CommandHistory& entry) {
                                   return (current_time - entry.issued_time) >
                                          m_cooldown_period;
                                 }),
                  m_history.end());
}

auto AICommandFilter::CommandHistory::is_similar_to(const AICommandType& cmd_type,
                                                    Engine::Core::EntityID unit,
                                                    Engine::Core::EntityID target,
                                                    float x,
                                                    float y,
                                                    float z,
                                                    bool cmd_disengage,
                                                    float current_time,
                                                    float cooldown) const -> bool {
  if (unit_id != unit || type != cmd_type) {
    return false;
  }
  if ((current_time - issued_time) > cooldown) {
    return false;
  }

  switch (cmd_type) {
  case AICommandType::AttackTarget:
    return target_id == target;

  case AICommandType::MoveUnits: {
    if (disengage != cmd_disengage) {
      return false;
    }
    const float dx = move_target_x - x;
    const float dy = move_target_y - y;
    const float dz = move_target_z - z;
    const float dist_sq = dx * dx + dy * dy + dz * dz;
    constexpr float k_threshold_sq = 3.0F * 3.0F;
    return dist_sq < k_threshold_sq;
  }

  default:
    return false;
  }
}

} // namespace Game::Systems::AI
