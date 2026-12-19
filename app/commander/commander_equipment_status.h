#pragma once

#include <QVariantMap>

#include <cstdint>

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace App::Core {

struct CommanderEquipmentStatusInput {
  Engine::Core::World* world = nullptr;
  Engine::Core::EntityID commander_id = 0;
  // Weapons taken after this number are marked new.
  std::uint32_t seen_serial = 0;
  // Descriptions and icons for the training and trade pages are only needed
  // while the player can act on them.
  bool panel_open = false;
};

// What the equipment panel shows: the two hands, the pack, a weapon lying
// close enough to take, and for every weapon its name, its look, its numbers
// in this commander's hands and how they compare with what he holds. The
// numbers are the ones the simulation fights with.
//
// The map always has every key, empty when there is no commander.
[[nodiscard]] auto build_commander_equipment_status(
    const CommanderEquipmentStatusInput& input) -> QVariantMap;

} // namespace App::Core
