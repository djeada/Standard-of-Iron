#pragma once

#include "world.h"

namespace Game::Systems {

// How far the curse reaches from a vein. Shown on the ground to its owner.
inline constexpr float k_cursed_gold_vein_curse_radius = 9.0F;

// Capture, delivery and statistics need to distinguish a vein's flag from a
// barracks without depending on the system that spawns it and pays out gold.
class GoldVeinQuery {
public:
  virtual ~GoldVeinQuery() = default;
  [[nodiscard]] virtual auto is_anchor(Engine::Core::EntityID id) const -> bool = 0;
};

[[nodiscard]] inline auto is_gold_vein_anchor(const Engine::Core::World& world,
                                              Engine::Core::EntityID id) -> bool {
  const auto* veins = world.get_system<GoldVeinQuery>();
  return veins != nullptr && veins->is_anchor(id);
}

} // namespace Game::Systems
