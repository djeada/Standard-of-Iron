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
  // The HUD needs the pack count, nearby items and bearings. Build weapon
  // comparisons, hand slots, skills and stock only while the panel is open.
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
