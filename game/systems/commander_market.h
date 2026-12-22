#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "../core/entity_id.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Systems::CommanderMarket {

// A weapon goes into the pack. The rest is used at the counter: a dressing heals
// and is always in stock, a shield rim and a cloak are fitted once and for good.
enum class Ware : std::uint8_t {
  Weapon,
  Dressing,
  ShieldRim,
  Cloak
};

struct Offer {
  std::string_view item;
  int price;
  Ware ware = Ware::Weapon;
  bool owned = false;
  // A dressing is no use to a whole man.
  bool needed = true;
  bool available = false;
};

struct Market {
  Engine::Core::EntityID id;
  float x;
  float z;
  float distance;
  bool in_reach;
  bool carthaginian;
  // Which of the city's shopkeepers stands at this stall. It follows the
  // stall's place in the street, so a shop keeps its keeper across saves.
  std::uint32_t keeper = 0;
  int gold = 0;
  std::vector<Offer> offers;
};

// The compass only needs a location. Opening the panel or making a
// purchase also asks for current prices and availability at that stall.
enum class Detail {
  Bearing,
  Trade
};
[[nodiscard]] auto nearest(const Engine::Core::World& world,
                           Engine::Core::EntityID commander_id,
                           Detail detail = Detail::Bearing) -> std::optional<Market>;

// Resolve the stall, stock and price again when the action reaches the simulation.
auto buy(Engine::Core::World& world,
         Engine::Core::Entity& commander,
         std::string_view item) -> bool;

} // namespace Game::Systems::CommanderMarket
