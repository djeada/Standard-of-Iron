#pragma once

#include "unit.h"

namespace Game::Units {

class IronDragon : public Unit {
public:
  static auto Create(Engine::Core::World& world,
                     const SpawnParams& params) -> std::unique_ptr<IronDragon>;

private:
  IronDragon(Engine::Core::World& world, const SpawnParams& params);
};

} // namespace Game::Units
