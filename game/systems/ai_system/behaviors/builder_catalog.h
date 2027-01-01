#pragma once

#include <array>
#include <string>
#include <string_view>

#include "../../builder_product_types.h"
#include "../ai_types.h"
#include "units/spawn_type.h"

namespace Game::Systems::AI {

// Builder orders keep const char* names, and callers rely on stable
// identities across translation units. Give each canonical spelling one address.
template <Game::Units::SpawnType Type>
inline constexpr auto k_builder_name = [] {
  constexpr auto name = Game::Units::spawn_type_name(Type);
  std::array<char, name.size() + 1> storage{};
  name.copy(storage.data(), name.size());
  return storage;
}();

inline constexpr auto BUILDING_TYPE_HOME =
    k_builder_name<Game::Units::SpawnType::Home>.data();
inline constexpr auto BUILDING_TYPE_DEFENSE_TOWER =
    k_builder_name<Game::Units::SpawnType::DefenseTower>.data();
inline constexpr auto BUILDING_TYPE_WALL_SEGMENT =
    k_builder_name<Game::Units::SpawnType::WallSegment>.data();
inline constexpr auto BUILDING_TYPE_WALL_GATE =
    k_builder_name<Game::Units::SpawnType::WallGate>.data();
inline constexpr auto BUILDING_TYPE_BARRACKS =
    k_builder_name<Game::Units::SpawnType::Barracks>.data();
inline constexpr auto BUILDING_TYPE_MARKETPLACE =
    k_builder_name<Game::Units::SpawnType::Marketplace>.data();
inline constexpr auto BUILDING_TYPE_CATAPULT =
    k_builder_name<Game::Units::SpawnType::Catapult>.data();
inline constexpr auto BUILDING_TYPE_BALLISTA =
    k_builder_name<Game::Units::SpawnType::Ballista>.data();
inline constexpr auto BUILDING_TYPE_RAM =
    k_builder_name<Game::Units::SpawnType::Ram>.data();
inline constexpr auto BUILDING_TYPE_SIEGE_TOWER =
    k_builder_name<Game::Units::SpawnType::SiegeTower>.data();
inline constexpr auto BUILDING_TYPE_FARM =
    k_builder_name<Game::Units::SpawnType::Farm>.data();
inline constexpr auto BUILDING_TYPE_MERCENARY_CAMP =
    k_builder_name<Game::Units::SpawnType::MercenaryCamp>.data();
inline constexpr auto BUILDING_TYPE_ELEPHANT_STABLES =
    k_builder_name<Game::Units::SpawnType::ElephantStables>.data();
inline constexpr auto BUILDING_TYPE_FABRICA =
    k_builder_name<Game::Units::SpawnType::Fabrica>.data();
inline constexpr auto BUILDING_TYPE_CASTRA =
    k_builder_name<Game::Units::SpawnType::Castra>.data();
inline constexpr auto BUILDING_TYPE_TEMPLE =
    k_builder_name<Game::Units::SpawnType::Temple>.data();
inline constexpr auto HARVEST_TREE = k_builder_product_cut_tree.data();
inline constexpr auto HARVEST_STONE = k_builder_product_collect_stone.data();
inline constexpr auto HARVEST_IRON = k_builder_product_collect_iron_ore.data();
inline constexpr auto HARVEST_GRAIN = k_builder_product_harvest_grain.data();

inline constexpr int MAX_HOMES = 20;
inline constexpr int MAX_DEFENSE_TOWERS = 12;
inline constexpr int MAX_WALL_SEGMENTS = 128;
inline constexpr int MAX_WALL_GATES = 4;
inline constexpr int MAX_BARRACKS = 6;
inline constexpr int MAX_FARMS = 8;
inline constexpr int MAX_MARKETPLACES = 2;
inline constexpr int MAX_CATAPULTS = 5;

[[nodiscard]] auto building_type_name(const std::string& name) -> const char*;

[[nodiscard]] auto preferred_siege_engine(const AIContext& context) -> const char*;

[[nodiscard]] auto is_siege_engine_building(const char* building_type) -> bool;

[[nodiscard]] auto is_assault_engine_building(const char* building_type) -> bool;

[[nodiscard]] auto is_fortification(const char* building_type) -> bool;
[[nodiscard]] auto is_fortification_or_tower(const std::string& building) -> bool;

} // namespace Game::Systems::AI
