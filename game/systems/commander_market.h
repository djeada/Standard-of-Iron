#pragma once

#include <optional>
#include <string_view>
#include <vector>

#include "../core/entity_id.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Systems::CommanderMarket {

struct Offer {
  std::string_view item;
  int price;
  bool owned = false;
  bool available = false;
};

struct Market {
  Engine::Core::EntityID id;
  float x;
  float z;
  float distance;
  bool in_reach;
  bool carthaginian;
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
