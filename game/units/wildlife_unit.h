#pragma once

#include <memory>

#include "../wildlife/wildlife_species.h"
#include "troop_type.h"
#include "unit.h"

namespace Game::Units {

// The troop entry that holds a ground animal's health, speed and looks.
[[nodiscard]] constexpr auto
wildlife_troop(Game::Wildlife::Species species) noexcept -> TroopType {
  switch (species) {
  case Game::Wildlife::Species::Wolf:
    return TroopType::Wolf;
  case Game::Wildlife::Species::Monkey:
    return TroopType::Monkey;
  case Game::Wildlife::Species::Sheep:
  case Game::Wildlife::Species::Bird:
    break;
  }
  return TroopType::Sheep;
}

class WildlifeUnit : public Unit {
public:
  static auto Create(Engine::Core::World& world,
                     const SpawnParams& params,
                     Game::Wildlife::Species species) -> std::unique_ptr<WildlifeUnit>;

private:
  WildlifeUnit(Engine::Core::World& world, Game::Wildlife::Species species);
  void init(const SpawnParams& params);

  Game::Wildlife::Species m_species;
};

} // namespace Game::Units
