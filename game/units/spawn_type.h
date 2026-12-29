#pragma once

#include <QString>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "troop_type.h"

namespace Game::Units {

enum class SpawnType : std::uint8_t {
  Archer,
  Swordsman,
  Spearman,
  SkeletonSwordsman,
  SkeletonArcher,
  GravePriest,
  MountedSwordsman,
  HorseArcher,
  HorseSpearman,
  Healer,
  Catapult,
  Ballista,
  Ram,
  SiegeTower,
  Elephant,
  RomanLegionOrganizer,
  RomanVeteranConsul,
  RomanFieldCommander,
  CarthageSpearCommander,
  CarthageBowCommander,
  CarthageSwordCommander,
  Civilian,
  Builder,
  Barracks,
  DefenseTower,
  Home,
  WallSegment,
  Marketplace,
  WallGate,
  Temple,
  Sheep,
  Wolf,
  Farm,
  WallLadder,
  Slinger,
  Velites,

  MercenaryCamp,
  ElephantStables,
  Fabrica,
  Castra,
  SupplyWagon,
  Philosopher,
  Monkey,
  IronDragon,
  Barricade,
  BurningOil,
  SnareTrap,
  Spikes,
  IncendiaryBarrel
};

namespace Detail {

struct SpawnEntry {
  SpawnType type;
  std::string_view name;
  std::optional<TroopType> troop;

  constexpr SpawnEntry(SpawnType spawn, TroopType unit)
      : type(spawn)
      , name(troop_type_name(unit))
      , troop(unit) {}

  constexpr SpawnEntry(SpawnType spawn, std::string_view key)
      : type(spawn)
      , name(key) {}
};

// Both conversion directions and both string APIs use this one mapping.
// Troop and spawn enum values diverge after Builder.
inline constexpr auto k_spawns = std::to_array<SpawnEntry>({
    {SpawnType::Archer, TroopType::Archer},
    {SpawnType::Swordsman, TroopType::Swordsman},
    {SpawnType::Spearman, TroopType::Spearman},
    {SpawnType::SkeletonSwordsman, TroopType::SkeletonSwordsman},
    {SpawnType::SkeletonArcher, TroopType::SkeletonArcher},
    {SpawnType::GravePriest, TroopType::GravePriest},
    {SpawnType::MountedSwordsman, TroopType::MountedSwordsman},
    {SpawnType::HorseArcher, TroopType::HorseArcher},
    {SpawnType::HorseSpearman, TroopType::HorseSpearman},
    {SpawnType::Healer, TroopType::Healer},
    {SpawnType::Catapult, TroopType::Catapult},
    {SpawnType::Ballista, TroopType::Ballista},
    {SpawnType::Ram, TroopType::Ram},
    {SpawnType::SiegeTower, TroopType::SiegeTower},
    {SpawnType::Elephant, TroopType::Elephant},
    {SpawnType::RomanLegionOrganizer, TroopType::RomanLegionOrganizer},
    {SpawnType::RomanVeteranConsul, TroopType::RomanVeteranConsul},
    {SpawnType::RomanFieldCommander, TroopType::RomanFieldCommander},
    {SpawnType::CarthageSpearCommander, TroopType::CarthageSpearCommander},
    {SpawnType::CarthageBowCommander, TroopType::CarthageBowCommander},
    {SpawnType::CarthageSwordCommander, TroopType::CarthageSwordCommander},
    {SpawnType::Civilian, TroopType::Civilian},
    {SpawnType::Builder, TroopType::Builder},
    {SpawnType::Barracks, "barracks"},
    {SpawnType::DefenseTower, "defense_tower"},
    {SpawnType::Home, "home"},
    {SpawnType::WallSegment, "wall_segment"},
    {SpawnType::Marketplace, "marketplace"},
    {SpawnType::WallGate, "wall_gate"},
    {SpawnType::Temple, "temple"},
    {SpawnType::Sheep, TroopType::Sheep},
    {SpawnType::Wolf, TroopType::Wolf},
    {SpawnType::Farm, "farm"},
    {SpawnType::WallLadder, "wall_ladder"},
    {SpawnType::Slinger, TroopType::Slinger},
    {SpawnType::Velites, TroopType::Velites},
    {SpawnType::MercenaryCamp, "mercenary_camp"},
    {SpawnType::ElephantStables, "elephant_stables"},
    {SpawnType::Fabrica, "fabrica"},
    {SpawnType::Castra, "castra"},
    {SpawnType::SupplyWagon, "supply_wagon"},
    {SpawnType::Philosopher, TroopType::Philosopher},
    {SpawnType::Monkey, TroopType::Monkey},
    {SpawnType::IronDragon, TroopType::IronDragon},
    {SpawnType::Barricade, "barricade"},
    {SpawnType::BurningOil, "burning_oil"},
    {SpawnType::SnareTrap, "snare_trap"},
    {SpawnType::Spikes, "spikes"},
    {SpawnType::IncendiaryBarrel, "incendiary_barrel"},
});

consteval auto index_troops() {
  std::array<SpawnType, k_troop_type_count> result{};
  for (const auto& entry : k_spawns) {
    if (entry.troop) {
      result[static_cast<std::size_t>(*entry.troop)] = entry.type;
    }
  }
  return result;
}

inline constexpr auto k_troop_spawns = index_troops();

consteval auto valid_spawn_index() -> bool {
  for (std::size_t i = 0; i < k_spawns.size(); ++i) {
    const auto& entry = k_spawns[i];
    if (static_cast<std::size_t>(entry.type) != i || entry.name.empty()) {
      return false;
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (entry.name == k_spawns[j].name) {
        return false;
      }
    }
  }
  for (std::size_t i = 0; i < k_troop_spawns.size(); ++i) {
    const auto spawn = static_cast<std::size_t>(k_troop_spawns[i]);
    if (k_spawns[spawn].troop != static_cast<TroopType>(i)) {
      return false;
    }
  }
  return true;
}

static_assert(valid_spawn_index());

constexpr auto spawn_by_name(std::string_view name) -> std::optional<SpawnType> {
  if (name == "village") {
    return SpawnType::Barracks;
  }
  for (const auto& entry : k_spawns) {
    if (name == entry.name) {
      return entry.type;
    }
  }
  return std::nullopt;
}

} // namespace Detail

inline constexpr std::size_t k_spawn_type_count = Detail::k_spawns.size();
static_assert(k_spawn_type_count ==
              static_cast<std::size_t>(SpawnType::IncendiaryBarrel) + 1U);

constexpr auto spawn_type_name(SpawnType type) -> std::string_view {
  const auto index = static_cast<std::size_t>(type);
  return index < k_spawn_type_count ? Detail::k_spawns[index].name
                                    : Detail::k_spawns.front().name;
}

inline auto spawn_typeToQString(SpawnType type) -> QString {
  const auto name = spawn_type_name(type);
  return QString::fromLatin1(name.data(), static_cast<qsizetype>(name.size()));
}

inline auto spawn_typeToString(SpawnType type) -> std::string {
  return std::string(spawn_type_name(type));
}

inline auto try_parse_spawn_type(const QString& value, SpawnType& out) -> bool {
  const auto key = value.trimmed().toLower().toLatin1();
  const auto parsed =
      Detail::spawn_by_name({key.constData(), static_cast<std::size_t>(key.size())});
  if (!parsed) {
    return false;
  }
  out = *parsed;
  return true;
}

// The std::string entry point intentionally requires exact spelling.
inline auto spawn_typeFromString(const std::string& str) -> std::optional<SpawnType> {
  return Detail::spawn_by_name(str);
}

[[nodiscard]] inline auto is_skirmisher_spawn(SpawnType type) noexcept -> bool {
  return type == SpawnType::Slinger || type == SpawnType::Velites;
}

[[nodiscard]] constexpr auto is_flying(SpawnType type) noexcept -> bool {
  return type == SpawnType::IronDragon;
}

[[nodiscard]] inline auto is_wildlife_spawn(SpawnType type) noexcept -> bool {
  return type == SpawnType::Sheep || type == SpawnType::Wolf ||
         type == SpawnType::Monkey;
}

[[nodiscard]] inline auto is_siege_engine_spawn(SpawnType type) noexcept -> bool {
  return type == SpawnType::Catapult || type == SpawnType::Ballista ||
         type == SpawnType::Ram || type == SpawnType::SiegeTower;
}

[[nodiscard]] constexpr auto is_nation_building_spawn(SpawnType type) noexcept -> bool {
  return type == SpawnType::MercenaryCamp || type == SpawnType::ElephantStables ||
         type == SpawnType::Fabrica || type == SpawnType::Castra;
}

[[nodiscard]] constexpr auto is_hiring_building(SpawnType type) noexcept -> bool {
  return type == SpawnType::MercenaryCamp || type == SpawnType::ElephantStables;
}

[[nodiscard]] constexpr auto is_ground_trap(SpawnType type) noexcept -> bool {
  return type == SpawnType::SnareTrap || type == SpawnType::Spikes ||
         type == SpawnType::IncendiaryBarrel;
}

[[nodiscard]] constexpr auto is_field_defence(SpawnType type) noexcept -> bool {
  return type == SpawnType::Barricade || type == SpawnType::BurningOil ||
         is_ground_trap(type);
}

inline auto is_building_spawn(SpawnType type) -> bool {
  return type == SpawnType::Barracks || type == SpawnType::DefenseTower ||
         type == SpawnType::Home || type == SpawnType::WallSegment ||
         type == SpawnType::Marketplace || type == SpawnType::WallGate ||
         type == SpawnType::Temple || type == SpawnType::Farm ||
         type == SpawnType::WallLadder || is_nation_building_spawn(type) ||
         is_field_defence(type);
}

[[nodiscard]] inline auto is_mended_by_builders(SpawnType type) -> bool {
  return is_building_spawn(type) || is_siege_engine_spawn(type);
}

inline auto is_troop_spawn(SpawnType type) -> bool {
  return !is_building_spawn(type) && !is_wildlife_spawn(type) &&
         type != SpawnType::SupplyWagon;
}

[[nodiscard]] inline auto is_recruitment_building(SpawnType type) noexcept -> bool {
  return type == SpawnType::Barracks || type == SpawnType::Temple;
}

inline auto is_wall_network_spawn(SpawnType type) -> bool {
  return type == SpawnType::WallSegment || type == SpawnType::WallGate;
}

[[nodiscard]] inline auto is_cavalry(SpawnType type) noexcept -> bool {
  return type == SpawnType::MountedSwordsman || type == SpawnType::HorseArcher ||
         type == SpawnType::HorseSpearman;
}

// The one list of who may walk into an authored forest (#1661). A wood is a
// skirmisher's ground: the light troops that fight in open order (archers,
// slingers, velites) go in, and so they are the only fighting men that can
// hunt an ambush hidden there. The line infantry - swordsmen and spearmen -
// keep their ranks out of it, as do horse, elephants and siege engines.
// Temple recruits walk with the skirmishers, builders and civilians work the woods,
// commanders go where they please, the Sepulcher's dead are not stopped by
// trees, and wildlife lives there. Everything else is Heavy to the
// pathfinder and is stopped at the tree line.
[[nodiscard]] inline auto can_enter_forest(SpawnType type) noexcept -> bool {
  switch (type) {
  case SpawnType::Slinger:
  case SpawnType::Velites:
  case SpawnType::Archer:
  case SpawnType::Healer:
  case SpawnType::Philosopher:
  case SpawnType::Builder:
  case SpawnType::Civilian:
  case SpawnType::SkeletonSwordsman:
  case SpawnType::SkeletonArcher:
  case SpawnType::GravePriest:
  case SpawnType::IronDragon:
  case SpawnType::RomanLegionOrganizer:
  case SpawnType::RomanVeteranConsul:
  case SpawnType::RomanFieldCommander:
  case SpawnType::CarthageSpearCommander:
  case SpawnType::CarthageBowCommander:
  case SpawnType::CarthageSwordCommander:
  case SpawnType::Sheep:
  case SpawnType::Wolf:
  case SpawnType::Monkey:
    return true;
  default:
    return false;
  }
}

[[nodiscard]] inline auto body_turn_speed_degrees(SpawnType type) noexcept -> float {
  switch (type) {
  case SpawnType::IronDragon:
    return 180.0F;
  case SpawnType::Elephant:
    return 110.0F;
  case SpawnType::Catapult:
  case SpawnType::Ballista:
  case SpawnType::Ram:
  case SpawnType::SiegeTower:
    return 100.0F;
  case SpawnType::MountedSwordsman:
  case SpawnType::HorseArcher:
  case SpawnType::HorseSpearman:
    return 300.0F;
  case SpawnType::Sheep:
    return 150.0F;
  case SpawnType::Wolf:
    return 300.0F;
  case SpawnType::Monkey:
    return 420.0F;
  default:
    return 450.0F;
  }
}

[[nodiscard]] inline auto heading_locked_locomotion(SpawnType type) noexcept -> bool {
  return type == SpawnType::Elephant || is_wildlife_spawn(type);
}

[[nodiscard]] inline auto min_turn_radius(SpawnType type) noexcept -> float {
  switch (type) {
  case SpawnType::Elephant:
    return 2.6F;
  case SpawnType::Sheep:
    return 0.45F;
  case SpawnType::Wolf:
    return 0.60F;
  case SpawnType::Monkey:
    return 0.30F;
  default:
    return 0.0F;
  }
}

[[nodiscard]] inline auto
turn_in_place_speed_degrees(SpawnType type) noexcept -> float {
  switch (type) {
  case SpawnType::Elephant:
    return 60.0F;
  case SpawnType::Sheep:
    return 95.0F;
  case SpawnType::Wolf:
    return 220.0F;
  case SpawnType::Monkey:
    return 320.0F;
  default:
    return 0.0F;
  }
}

[[nodiscard]] inline auto heading_pivot_degrees(SpawnType type) noexcept -> float {
  return is_wildlife_spawn(type) ? 115.0F : 65.0F;
}

[[nodiscard]] inline auto heading_turn_carry(SpawnType type) noexcept -> float {
  return is_wildlife_spawn(type) ? 0.32F : 0.0F;
}

[[nodiscard]] inline auto heading_speed_scale(SpawnType type) noexcept -> float {
  return is_wildlife_spawn(type) ? 0.82F : 1.0F;
}

[[nodiscard]] inline auto body_deceleration(SpawnType type) noexcept -> float {
  switch (type) {
  case SpawnType::Sheep:
    return 6.5F;
  case SpawnType::Wolf:
    return 9.0F;
  case SpawnType::Monkey:
    return 12.0F;
  default:
    return 2.6F;
  }
}

[[nodiscard]] inline auto body_acceleration(SpawnType type) noexcept -> float {
  switch (type) {
  case SpawnType::Elephant:
    return 1.2F;
  case SpawnType::MountedSwordsman:
  case SpawnType::HorseArcher:
  case SpawnType::HorseSpearman:
    return 8.0F;
  case SpawnType::Sheep:
    return 4.5F;
  case SpawnType::Wolf:
    return 7.0F;
  case SpawnType::Monkey:
    return 11.0F;
  default:
    return 0.0F;
  }
}

inline auto can_use_attack_mode(SpawnType type) -> bool {
  return type != SpawnType::Healer && type != SpawnType::Builder &&
         is_troop_spawn(type);
}

[[nodiscard]] inline auto is_combatant_spawn(SpawnType type) -> bool {
  return can_use_attack_mode(type) && type != SpawnType::Civilian &&
         type != SpawnType::Philosopher;
}

inline auto can_use_guard_mode(SpawnType type) -> bool {
  return is_troop_spawn(type);
}

inline auto can_use_hold_mode(SpawnType type) -> bool {
  return type == SpawnType::Archer || type == SpawnType::Spearman;
}

inline auto can_use_patrol_mode(SpawnType type) -> bool {
  return is_troop_spawn(type);
}

[[nodiscard]] inline auto can_use_run_mode(SpawnType type) noexcept -> bool {
  switch (type) {
  case SpawnType::Slinger:
  case SpawnType::Velites:
  case SpawnType::Archer:
  case SpawnType::Swordsman:
  case SpawnType::Spearman:
  case SpawnType::Healer:
  case SpawnType::Philosopher:
  case SpawnType::Civilian:
  case SpawnType::Builder:
  case SpawnType::MountedSwordsman:
  case SpawnType::HorseArcher:
  case SpawnType::HorseSpearman:
  case SpawnType::RomanLegionOrganizer:
  case SpawnType::RomanVeteranConsul:
  case SpawnType::RomanFieldCommander:
  case SpawnType::CarthageSpearCommander:
  case SpawnType::CarthageBowCommander:
  case SpawnType::CarthageSwordCommander:
    return true;
  case SpawnType::SkeletonSwordsman:
  case SpawnType::SkeletonArcher:
  case SpawnType::GravePriest:
  case SpawnType::IronDragon:
  case SpawnType::Catapult:
  case SpawnType::Ballista:
  case SpawnType::Ram:
  case SpawnType::SiegeTower:
  case SpawnType::Barracks:
  case SpawnType::DefenseTower:
  case SpawnType::Home:
  case SpawnType::WallSegment:
  case SpawnType::Marketplace:
  case SpawnType::WallGate:
  case SpawnType::Temple:
  case SpawnType::Farm:
  case SpawnType::WallLadder:
  case SpawnType::SupplyWagon:
  case SpawnType::Sheep:
  case SpawnType::Wolf:
  case SpawnType::Monkey:
  case SpawnType::Elephant:
  case SpawnType::MercenaryCamp:
  case SpawnType::ElephantStables:
  case SpawnType::Fabrica:
  case SpawnType::Castra:
  case SpawnType::Barricade:
  case SpawnType::BurningOil:
  case SpawnType::SnareTrap:
  case SpawnType::Spikes:
  case SpawnType::IncendiaryBarrel:
    return false;
  }
  return false;
}

inline auto spawn_typeToTroopType(SpawnType type) -> std::optional<TroopType> {
  const auto index = static_cast<std::size_t>(type);
  return index < k_spawn_type_count ? Detail::k_spawns[index].troop : std::nullopt;
}

inline auto spawn_typeFromTroopType(TroopType type) -> SpawnType {
  const auto index = static_cast<std::size_t>(type);
  return index < Detail::k_troop_spawns.size() ? Detail::k_troop_spawns[index]
                                               : SpawnType::Archer;
}

} // namespace Game::Units

namespace std {
template <>
struct hash<Game::Units::SpawnType> {
  auto operator()(Game::Units::SpawnType type) const noexcept -> size_t {
    return hash<std::uint8_t>()(static_cast<std::uint8_t>(type));
  }
};
} // namespace std
