#pragma once

#include <cstdint>

#include "game/commander/commander_motor.h"

namespace Engine::Core {
class World;
class Entity;
class TransformComponent;
} // namespace Engine::Core

namespace Game::Commander {

struct StrikeCarry {
  std::uint8_t sequence = 0xFFU;
  float requested = 0.0F;
  float delivered = 0.0F;
  // The lunge has already been driven at its man this strike.
  bool on_target = false;
  float aim_offset = 0.0F;
};

class CommanderLunge {
public:
  [[nodiscard]] auto apply(Engine::Core::World& world,
                           Engine::Core::Entity& commander,
                           Engine::Core::TransformComponent& transform,
                           CommanderMotor& motor,
                           bool rolling,
                           bool airborne,
                           float view_yaw,
                           float dt) -> float;

  [[nodiscard]] auto aim_offset() const -> float { return m_carry.aim_offset; }

  void reset() { m_carry = {}; }

private:
  friend class CommanderRuntime;

  void advance(Engine::Core::World& world,
               Engine::Core::Entity& commander,
               Engine::Core::TransformComponent& transform,
               CommanderMotor& motor,
               bool airborne,
               float view_yaw,
               float dt);

  StrikeCarry m_carry;
};

} // namespace Game::Commander
