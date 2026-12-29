#pragma once

#include <vector>

#include "core/entity_id.h"
#include "game/map/skirmish_options.h"

namespace Engine::Core {
class World;
}

namespace Game::Map {

struct CampStartReport {
  int owner_id = 0;
  Engine::Core::EntityID barracks = 0;
  std::vector<Engine::Core::EntityID> homes;
  std::vector<Engine::Core::EntityID> farms;
  std::vector<Engine::Core::EntityID> builders;
  std::vector<Engine::Core::EntityID> squads;
};

auto apply_skirmish_camp_start(Engine::Core::World& world, const CampStart& camp = {})
    -> std::vector<CampStartReport>;

} // namespace Game::Map
