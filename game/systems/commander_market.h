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

struct Market {
  Engine::Core::EntityID id;
  float x;
  float z;
  float distance;
  bool in_reach;
  bool carthaginian;
};

struct Offer {
  std::string_view item;
  int price;
  bool owned = false;
  bool available = false;
};

// The nearest friendly stall gives a bearing even outside trading range.
[[nodiscard]] auto
nearest(const Engine::Core::World& world,
        Engine::Core::EntityID commander_id) -> std::optional<Market>;
[[nodiscard]] auto offers(Engine::Core::World& world,
                          Engine::Core::EntityID commander_id) -> std::vector<Offer>;
[[nodiscard]] auto gold(Engine::Core::World& world, int owner) -> int;

// Resolve the stall, stock and price again when the action reaches the simulation.
auto buy(Engine::Core::World& world,
         Engine::Core::Entity& commander,
         std::string_view item) -> bool;

} // namespace Game::Systems::CommanderMarket
