#pragma once

#include "../../core/system.h"

namespace Engine::Core {
class SystemContext;
} // namespace Engine::Core

namespace Game::Systems {

// A company is sent to one spot. Who stands where is settled when its first troops
// come near: by then the ground is what they really find, and who gets there first
// is known. Until then everybody only walks towards where his place would be.
class CompanyArrivalSystem : public Engine::Core::System {
public:
  CompanyArrivalSystem() = default;
  ~CompanyArrivalSystem() override = default;

  void run(Engine::Core::SystemContext& context) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;
};

} // namespace Game::Systems
