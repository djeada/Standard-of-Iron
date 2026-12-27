#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Render::GL {
class Camera;
}

namespace App::Core {

struct FinishingShot {
  QVector3D focus{};
  float presence{0.0F};
  float sweep{0.0F};
};

// The breath after he cuts down a champion: the fight hangs on the blow, the
// lens leans in, and the field runs on again before the player has let go.
class CommanderFinishingBlow {
public:
  static constexpr float k_duration_seconds = 1.25F;
  static constexpr float k_slowest = 0.16F;

  // Only a new kill within reach and in the current shot can slow the field.
  void follow(const Engine::Core::World& world,
              Engine::Core::EntityID commander_id,
              const Render::GL::Camera& camera,
              float real_seconds);
  void reset();

  [[nodiscard]] auto active() const -> bool { return m_remaining > 0.0F; }
  // How fast the field runs, from `k_slowest` at the blow back to 1.
  [[nodiscard]] auto time_scale() const -> float;
  [[nodiscard]] auto shot() const -> FinishingShot;

private:
  QVector3D m_focus{};
  float m_remaining{0.0F};
  std::optional<std::uint32_t> m_seen_sequence;
};

} // namespace App::Core
