#pragma once

#include <cstdint>

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace App::Core {

// The breath after he cuts down a champion: the fight hangs on the blow, the
// lens leans in, and the field runs on again before the player has let go.
class CommanderFinishingBlow {
public:
  static constexpr float k_duration_seconds = 1.25F;
  static constexpr float k_slowest = 0.16F;

  // One presented frame of the commander's fight: runs the moment on by
  // `real_seconds` and starts it when his last blow felled a champion.
  void follow(const Engine::Core::World& world,
              Engine::Core::EntityID commander_id,
              float real_seconds);
  // A new hit that felled a champion starts the moment.
  void watch(std::uint32_t hit_sequence, bool felled_champion);
  void advance(float real_seconds);
  void reset();

  [[nodiscard]] auto active() const -> bool { return m_remaining > 0.0F; }
  // How fast the field runs, from `k_slowest` at the blow back to 1.
  [[nodiscard]] auto time_scale() const -> float;
  // How far the lens has leaned in, 0 to 1.
  [[nodiscard]] auto presence() const -> float;

private:
  float m_remaining{0.0F};
  std::uint32_t m_seen_sequence{0};
  bool m_primed{false};
};

} // namespace App::Core
