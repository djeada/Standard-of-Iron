#pragma once

#include <QVector3D>

#include <optional>

#include "game/commander/commander_presentation_trace.h"

namespace Engine::Core {
class Entity;
class TransformComponent;
class World;
} // namespace Engine::Core

namespace Game::Commander {

struct CommanderMotorRequest {
  QVector3D from{};
  QVector3D to{};
  // The step he would take at the pace and heading he asks for. What he runs
  // into takes his momentum away; this is what carries him along it.
  QVector3D wish{};
  CommanderDisplacementSource source{CommanderDisplacementSource::None};
  bool airborne{false};
  float dt{0.0F};
};

struct CommanderMotorResult {
  QVector3D position{};
  QVector3D velocity{};
  bool moved{false};
  bool blocked{false};
  bool slid{false};
  CommanderDisplacementSource source{CommanderDisplacementSource::None};
};

class CommanderMotor {
public:
  [[nodiscard]] static auto body_radius() -> float;

  [[nodiscard]] static auto
  is_walkable_at(const Engine::Core::Entity& commander, float x, float z) -> bool;

  [[nodiscard]] static auto is_on_wall(const Engine::Core::Entity& commander) -> bool;

  void bind_world(Engine::Core::World* world) { m_world = world; }

  auto advance(const Engine::Core::Entity& commander,
               Engine::Core::TransformComponent& transform,
               const CommanderMotorRequest& request) -> CommanderMotorResult;

  [[nodiscard]] auto last_result() const -> const CommanderMotorResult& {
    return m_last;
  }

  void reset() { m_last = {}; }

private:
  auto wall_step(const Engine::Core::Entity& commander,
                 Engine::Core::TransformComponent& transform,
                 const CommanderMotorRequest& request)
      -> std::optional<CommanderMotorResult>;

  CommanderMotorResult m_last;
  Engine::Core::World* m_world{nullptr};
};

} // namespace Game::Commander
