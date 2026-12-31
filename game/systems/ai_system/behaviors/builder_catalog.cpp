#include "builder_catalog.h"

#include <array>
#include <string_view>

#include "../../building_collision_registry.h"
#include "../ai_doctrine_catalog.h"

namespace Game::Systems::AI {

auto building_type_name(const std::string& name) -> const char* {
  static constexpr std::array names{
      BUILDING_TYPE_HOME,
      BUILDING_TYPE_DEFENSE_TOWER,
      BUILDING_TYPE_WALL_SEGMENT,
      BUILDING_TYPE_WALL_GATE,
      BUILDING_TYPE_BARRACKS,
      BUILDING_TYPE_MARKETPLACE,
      BUILDING_TYPE_CATAPULT,
      BUILDING_TYPE_BALLISTA,
      BUILDING_TYPE_RAM,
      BUILDING_TYPE_SIEGE_TOWER,
      BUILDING_TYPE_FARM,
      BUILDING_TYPE_MERCENARY_CAMP,
      BUILDING_TYPE_ELEPHANT_STABLES,
      BUILDING_TYPE_FABRICA,
      BUILDING_TYPE_CASTRA,
      BUILDING_TYPE_TEMPLE,
  };
  for (const auto* candidate : names) {
    if (name == candidate) {
      return candidate;
    }
  }
  return nullptr;
}

auto is_assault_engine_building(const char* building_type) -> bool {
  if (building_type == nullptr) {
    return false;
  }
  const std::string_view type(building_type);
  return type == BUILDING_TYPE_RAM || type == BUILDING_TYPE_SIEGE_TOWER;
}

auto is_siege_engine_building(const char* building_type) -> bool {
  if (building_type == nullptr) {
    return false;
  }
  const std::string_view type(building_type);
  return type == BUILDING_TYPE_CATAPULT || type == BUILDING_TYPE_BALLISTA ||
         is_assault_engine_building(building_type);
}

auto preferred_siege_engine(const AIContext& context) -> const char* {
  const auto* doctrine = context.strategy_config.doctrine;
  if (doctrine == nullptr) {
    return BUILDING_TYPE_CATAPULT;
  }
  for (const auto& name : doctrine->recruitment.preferred) {
    if (name == BUILDING_TYPE_BALLISTA) {
      return BUILDING_TYPE_BALLISTA;
    }
    if (name == BUILDING_TYPE_CATAPULT) {
      return BUILDING_TYPE_CATAPULT;
    }
  }
  if (doctrine->town_plan != nullptr) {
    for (const auto& step : doctrine->town_plan->steps) {
      if (step.building == BUILDING_TYPE_BALLISTA) {
        return BUILDING_TYPE_BALLISTA;
      }
      if (step.building == BUILDING_TYPE_CATAPULT) {
        return BUILDING_TYPE_CATAPULT;
      }
    }
  }
  return BUILDING_TYPE_CATAPULT;
}

auto is_fortification(const char* building_type) -> bool {
  return building_type != nullptr && is_wall_link_building_type(building_type);
}

auto is_fortification_or_tower(const std::string& building) -> bool {
  return is_wall_link_building_type(building) || is_wall_tower_building_type(building);
}

} // namespace Game::Systems::AI
