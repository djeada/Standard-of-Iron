#pragma once

#include <cstdint>

#include "spawn_type.h"

namespace Game::Units {

enum class CombatRole : std::uint8_t {

  Noncombatant,

  Support,

  Fighter,

  Emplacement,

  Wildlife,
};

[[nodiscard]] constexpr auto combat_role(SpawnType type) noexcept -> CombatRole {
  switch (type) {
  case SpawnType::Slinger:
  case SpawnType::Velites:
  case SpawnType::Archer:
  case SpawnType::Swordsman:
  case SpawnType::Spearman:
  case SpawnType::SkeletonSwordsman:
  case SpawnType::SkeletonArcher:
  case SpawnType::GravePriest:
  case SpawnType::IronDragon:
  case SpawnType::MountedSwordsman:
  case SpawnType::HorseArcher:
  case SpawnType::HorseSpearman:
  case SpawnType::Catapult:
  case SpawnType::Ballista:
  case SpawnType::Ram:
  case SpawnType::SiegeTower:
  case SpawnType::Elephant:
  case SpawnType::RomanLegionOrganizer:
  case SpawnType::RomanVeteranConsul:
  case SpawnType::RomanFieldCommander:
  case SpawnType::CarthageSpearCommander:
  case SpawnType::CarthageBowCommander:
  case SpawnType::CarthageSwordCommander:
    return CombatRole::Fighter;

  case SpawnType::Healer:
    return CombatRole::Support;

  case SpawnType::Philosopher:
  case SpawnType::Civilian:
  case SpawnType::Builder:
  case SpawnType::SupplyWagon:
    return CombatRole::Noncombatant;

  case SpawnType::DefenseTower:
  case SpawnType::Barracks:
  case SpawnType::Home:
  case SpawnType::WallSegment:
  case SpawnType::WallGate:
  case SpawnType::WallLadder:
  case SpawnType::Marketplace:
  case SpawnType::Temple:
  case SpawnType::Farm:
  case SpawnType::MercenaryCamp:
  case SpawnType::ElephantStables:
  case SpawnType::Fabrica:
  case SpawnType::Castra:
  case SpawnType::Barricade:
  case SpawnType::BurningOil:
  case SpawnType::SnareTrap:
  case SpawnType::Spikes:
  case SpawnType::IncendiaryBarrel:
    return CombatRole::Emplacement;

  case SpawnType::Sheep:
  case SpawnType::Wolf:
  case SpawnType::Monkey:
    return CombatRole::Wildlife;
  }

  return CombatRole::Noncombatant;
}

[[nodiscard]] constexpr auto acquires_targets(CombatRole role) noexcept -> bool {
  return role == CombatRole::Fighter || role == CombatRole::Emplacement;
}

[[nodiscard]] constexpr auto answers_threat_alerts(CombatRole role) noexcept -> bool {
  return role == CombatRole::Fighter;
}

[[nodiscard]] constexpr auto pursues_targets(CombatRole role) noexcept -> bool {
  return role == CombatRole::Fighter;
}

[[nodiscard]] constexpr auto acquires_targets(SpawnType type) noexcept -> bool {
  return acquires_targets(combat_role(type));
}

[[nodiscard]] constexpr auto answers_threat_alerts(SpawnType type) noexcept -> bool {
  return answers_threat_alerts(combat_role(type));
}

[[nodiscard]] constexpr auto pursues_targets(SpawnType type) noexcept -> bool {
  return pursues_targets(combat_role(type));
}

} // namespace Game::Units
