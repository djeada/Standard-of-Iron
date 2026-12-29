#pragma once

#include <QVector3D>

#include <optional>

#include "game/commander/commander_presentation_trace.h"

namespace Engine::Core {
class Entity;
struct Mount;
class TransformComponent;
class World;
} // namespace Engine::Core

namespace Game::Systems {
struct BodyProfile;
} // namespace Game::Systems

namespace Game::Commander {

// Where the nose and the croup of the animal under him are, seen from him. On foot
// both are nothing.
struct LongBody {
  QVector3D nose{};
  QVector3D croup{};

  [[nodiscard]] auto is_ridden() const -> bool { return !nose.isNull(); }

  [[nodiscard]] static auto
  facing(const Engine::Core::Mount& mount, float yaw) -> LongBody;

  // Sweep both ends from the previous heading and check the full length
  // between them. The simulation and frame prediction take the same path.
  [[nodiscard]] auto clears_from(const LongBody& previous,
                                 const QVector3D& from,
                                 const QVector3D& to,
                                 const Game::Systems::BodyProfile& profile) const
      -> bool;
};

struct CommanderMotorRequest {
  QVector3D from{};
  QVector3D to{};
  // The step he would take at the pace and heading he asks for. What he runs
  // into takes his momentum away; this is what carries him along it.
  QVector3D wish{};
  CommanderDisplacementSource source{CommanderDisplacementSource::None};
  bool airborne{false};
  float dt{0.0F};
  LongBody body{};
};

struct CommanderMotorResult {
  QVector3D position{};
  QVector3D velocity{};
  bool moved{false};
  bool blocked{false};
  bool slid{false};
  bool turn_blocked{false};
  CommanderDisplacementSource source{CommanderDisplacementSource::None};
};

class CommanderMotor {
public:
  [[nodiscard]] static auto body_radius() -> float;

  [[nodiscard]] static auto
  is_walkable_at(const Engine::Core::Entity& commander, float x, float z) -> bool;

  void bind_world(Engine::Core::World* world) { m_world = world; }

  // Whether nothing stops him on the straight way there.
  [[nodiscard]] auto way_is_clear(const Engine::Core::Entity& commander,
                                  const QVector3D& from,
                                  const QVector3D& to) const -> bool;

  // Whether the animal under him finds room where he is, turned like this. It gives
  // way a little for it.
  [[nodiscard]] auto finds_room(const Engine::Core::Entity& commander,
                                const QVector3D& at,
                                const LongBody& body) const -> bool;

  auto advance(const Engine::Core::Entity& commander,
               Engine::Core::TransformComponent& transform,
               const CommanderMotorRequest& request) -> CommanderMotorResult;

  [[nodiscard]] auto last_result() const -> const CommanderMotorResult& {
    return m_last;
  }

  void reset() { m_last = {}; }

private:
  CommanderMotorResult m_last;
  Engine::Core::World* m_world{nullptr};
};

} // namespace Game::Commander
