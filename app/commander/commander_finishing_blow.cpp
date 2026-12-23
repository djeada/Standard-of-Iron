#include "app/commander/commander_finishing_blow.h"

#include <algorithm>
#include <cmath>

#include "app/commander/champion_foe.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"

namespace App::Core {

namespace {

// Shares of the moment: held on the blow, then released.
constexpr float k_release_from = 0.38F;
constexpr float k_lean_out_from = 0.55F;

auto smooth(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

} // namespace

void CommanderFinishingBlow::follow(const Engine::Core::World& world,
                                    Engine::Core::EntityID commander_id,
                                    float real_seconds) {
  auto const* struck =
      world.try_get<Engine::Core::RpgCommanderTargetComponent>(commander_id);
  if (struck == nullptr) {
    reset();
    return;
  }
  advance(real_seconds);
  watch(struck->hit_confirm_sequence,
        struck->recent_hit_killed && is_champion(world, struck->recent_hit_target_id));
}

void CommanderFinishingBlow::watch(std::uint32_t hit_sequence, bool felled_champion) {
  bool const fresh = m_primed && hit_sequence != m_seen_sequence;
  m_seen_sequence = hit_sequence;
  m_primed = true;
  if (fresh && felled_champion) {
    m_remaining = k_duration_seconds;
  }
}

void CommanderFinishingBlow::advance(float real_seconds) {
  m_remaining = std::max(0.0F, m_remaining - std::max(real_seconds, 0.0F));
}

void CommanderFinishingBlow::reset() {
  m_remaining = 0.0F;
  m_primed = false;
}

auto CommanderFinishingBlow::time_scale() const -> float {
  if (!active()) {
    return 1.0F;
  }
  float const progress = 1.0F - (m_remaining / k_duration_seconds);
  return std::lerp(
      k_slowest, 1.0F, smooth((progress - k_release_from) / (1.0F - k_release_from)));
}

auto CommanderFinishingBlow::presence() const -> float {
  if (!active()) {
    return 0.0F;
  }
  float const progress = 1.0F - (m_remaining / k_duration_seconds);
  return 1.0F - smooth((progress - k_lean_out_from) / (1.0F - k_lean_out_from));
}

} // namespace App::Core
