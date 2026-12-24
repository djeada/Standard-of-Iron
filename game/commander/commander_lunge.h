#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_motor.h"
#include "game/systems/combat_actions/blow_step.h"

namespace Game::Commander {

struct StrikeCarry {
  std::uint8_t sequence = 0xFFU;
  // He has set off at his man, and stays on him to the end of the blow.
  bool on_target = false;
  float aim_offset = 0.0F;
};

// The step a blow takes him into: at the man it is meant for, to where it
// lands, or its own length the way he faces when there is nobody.
class CommanderLunge {
public:
  // Returns the way it took him this tick.
  auto advance(Engine::Core::World& world,
               const CommanderHandles& body,
               CommanderMotor& motor,
               float view_yaw,
               float dt) -> QVector3D;

  [[nodiscard]] auto aim_offset() const -> float { return m_carry.aim_offset; }

  void reset() { m_carry = {}; }

private:
  friend class CommanderRuntime;

  auto step_into(const Game::Systems::CombatActions::CombatActionDefinition& blow,
                 const Engine::Core::RpgCommanderActionComponent& action,
                 const std::optional<Game::Systems::CombatActions::Mark>& mark,
                 const CommanderHandles& body,
                 const CommanderMotor& motor,
                 float dt) -> QVector3D;

  StrikeCarry m_carry;
};

} // namespace Game::Commander
