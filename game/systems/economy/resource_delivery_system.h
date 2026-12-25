#pragma once

#include <cstdint>

#include "core/entity_id.h"
#include "core/system.h"

namespace Game::Systems {

class ResourceDeliverySystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;

  // Puts what a hauler carries straight into its owner's stores.
  static void bank_load(Engine::Core::World& world, Engine::Core::EntityID hauler);

  [[nodiscard]] static auto gather_success_due(std::uint32_t delivery_index,
                                               std::uint32_t hauler_id) -> bool;

private:
  std::uint32_t m_deliveries = 0;
};

} // namespace Game::Systems
