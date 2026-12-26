#pragma once

#include <QString>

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
  IronDragon
};

inline constexpr std::size_t k_spawn_type_count =
    static_cast<std::size_t>(SpawnType::IronDragon) + 1U;

constexpr auto spawn_type_name(SpawnType type) -> std::string_view {
  switch (type) {
  case SpawnType::Slinger:
    return "slinger";
  case SpawnType::Velites:
    return "velites";
  case SpawnType::SupplyWagon:
    return "supply_wagon";
  case SpawnType::Archer:
    return "archer";
  case SpawnType::Swordsman:
    return "swordsman";
  case SpawnType::Spearman:
    return "spearman";
  case SpawnType::SkeletonSwordsman:
    return "skeleton_swordsman";
  case SpawnType::SkeletonArcher:
    return "skeleton_archer";
  case SpawnType::GravePriest:
    return "grave_priest";
  case SpawnType::IronDragon:
    return "iron_dragon";
  case SpawnType::MountedSwordsman:
    return "horse_swordsman";
  case SpawnType::HorseArcher:
    return "horse_archer";
  case SpawnType::HorseSpearman:
    return "horse_spearman";
  case SpawnType::Healer:
    return "healer";
  case SpawnType::Philosopher:
    return "philosopher";
  case SpawnType::Catapult:
    return "catapult";
  case SpawnType::Ballista:
    return "ballista";
  case SpawnType::Ram:
    return "ram";
  case SpawnType::SiegeTower:
    return "siege_tower";
  case SpawnType::Elephant:
    return "elephant";
  case SpawnType::RomanLegionOrganizer:
    return "roman_legion_organizer";
  case SpawnType::RomanVeteranConsul:
    return "roman_veteran_consul";
  case SpawnType::RomanFieldCommander:
    return "roman_field_commander";
  case SpawnType::CarthageSpearCommander:
    return "carthage_spear_commander";
  case SpawnType::CarthageBowCommander:
    return "carthage_bow_commander";
  case SpawnType::CarthageSwordCommander:
    return "carthage_sword_commander";
  case SpawnType::Civilian:
    return "civilian";
  case SpawnType::Builder:
    return "builder";
  case SpawnType::Barracks:
    return "barracks";
  case SpawnType::DefenseTower:
    return "defense_tower";
  case SpawnType::Home:
    return "home";
  case SpawnType::WallSegment:
    return "wall_segment";
  case SpawnType::Marketplace:
    return "marketplace";
  case SpawnType::WallGate:
    return "wall_gate";
  case SpawnType::Temple:
    return "temple";
  case SpawnType::Sheep:
    return "sheep";
  case SpawnType::Wolf:
    return "wolf";
  case SpawnType::Monkey:
    return "monkey";
  case SpawnType::Farm:
    return "farm";
  case SpawnType::WallLadder:
    return "wall_ladder";
  case SpawnType::MercenaryCamp:
    return "mercenary_camp";
  case SpawnType::ElephantStables:
    return "elephant_stables";
  case SpawnType::Fabrica:
    return "fabrica";
  case SpawnType::Castra:
    return "castra";
  }
  return "archer";
}

inline auto spawn_typeToQString(SpawnType type) -> QString {
  switch (type) {
  case SpawnType::Slinger:
    return QStringLiteral("slinger");
  case SpawnType::Velites:
    return QStringLiteral("velites");
  case SpawnType::SupplyWagon:
    return QStringLiteral("supply_wagon");
  case SpawnType::Archer:
    return QStringLiteral("archer");
  case SpawnType::Swordsman:
    return QStringLiteral("swordsman");
  case SpawnType::Spearman:
    return QStringLiteral("spearman");
  case SpawnType::SkeletonSwordsman:
    return QStringLiteral("skeleton_swordsman");
  case SpawnType::SkeletonArcher:
    return QStringLiteral("skeleton_archer");
  case SpawnType::GravePriest:
    return QStringLiteral("grave_priest");
  case SpawnType::IronDragon:
    return QStringLiteral("iron_dragon");
  case SpawnType::MountedSwordsman:
    return QStringLiteral("horse_swordsman");
  case SpawnType::HorseArcher:
    return QStringLiteral("horse_archer");
  case SpawnType::HorseSpearman:
    return QStringLiteral("horse_spearman");
  case SpawnType::Healer:
    return QStringLiteral("healer");
  case SpawnType::Philosopher:
    return QStringLiteral("philosopher");
  case SpawnType::Catapult:
    return QStringLiteral("catapult");
  case SpawnType::Ballista:
    return QStringLiteral("ballista");
  case SpawnType::Ram:
    return QStringLiteral("ram");
  case SpawnType::SiegeTower:
    return QStringLiteral("siege_tower");
  case SpawnType::Elephant:
    return QStringLiteral("elephant");
  case SpawnType::RomanLegionOrganizer:
    return QStringLiteral("roman_legion_organizer");
  case SpawnType::RomanVeteranConsul:
    return QStringLiteral("roman_veteran_consul");
  case SpawnType::RomanFieldCommander:
    return QStringLiteral("roman_field_commander");
  case SpawnType::CarthageSpearCommander:
    return QStringLiteral("carthage_spear_commander");
  case SpawnType::CarthageBowCommander:
    return QStringLiteral("carthage_bow_commander");
  case SpawnType::CarthageSwordCommander:
    return QStringLiteral("carthage_sword_commander");
  case SpawnType::Civilian:
    return QStringLiteral("civilian");
  case SpawnType::Builder:
    return QStringLiteral("builder");
  case SpawnType::Barracks:
    return QStringLiteral("barracks");
  case SpawnType::DefenseTower:
    return QStringLiteral("defense_tower");
  case SpawnType::Home:
    return QStringLiteral("home");
  case SpawnType::WallSegment:
    return QStringLiteral("wall_segment");
  case SpawnType::Marketplace:
    return QStringLiteral("marketplace");
  case SpawnType::WallGate:
    return QStringLiteral("wall_gate");
  case SpawnType::Temple:
    return QStringLiteral("temple");
  case SpawnType::Sheep:
    return QStringLiteral("sheep");
  case SpawnType::Wolf:
    return QStringLiteral("wolf");
  case SpawnType::Monkey:
    return QStringLiteral("monkey");
  case SpawnType::Farm:
    return QStringLiteral("farm");
  case SpawnType::WallLadder:
    return QStringLiteral("wall_ladder");
  case SpawnType::MercenaryCamp:
    return QStringLiteral("mercenary_camp");
  case SpawnType::ElephantStables:
    return QStringLiteral("elephant_stables");
  case SpawnType::Fabrica:
    return QStringLiteral("fabrica");
  case SpawnType::Castra:
    return QStringLiteral("castra");
  }
  return QStringLiteral("archer");
}

inline auto spawn_typeToString(SpawnType type) -> std::string {
  return std::string(spawn_type_name(type));
}

inline auto try_parse_spawn_type(const QString& value, SpawnType& out) -> bool {
  const QString lowered = value.trimmed().toLower();
  if (lowered == QStringLiteral("slinger")) {
    out = SpawnType::Slinger;
    return true;
  }
  if (lowered == QStringLiteral("velites")) {
    out = SpawnType::Velites;
    return true;
  }
  if (lowered == QStringLiteral("supply_wagon")) {
    out = SpawnType::SupplyWagon;
    return true;
  }
  if (lowered == QStringLiteral("archer")) {
    out = SpawnType::Archer;
    return true;
  }
  if (lowered == QStringLiteral("swordsman")) {
    out = SpawnType::Swordsman;
    return true;
  }
  if (lowered == QStringLiteral("spearman")) {
    out = SpawnType::Spearman;
    return true;
  }
  if (lowered == QStringLiteral("skeleton_swordsman")) {
    out = SpawnType::SkeletonSwordsman;
    return true;
  }
  if (lowered == QStringLiteral("skeleton_archer")) {
    out = SpawnType::SkeletonArcher;
    return true;
  }
  if (lowered == QStringLiteral("grave_priest")) {
    out = SpawnType::GravePriest;
    return true;
  }
  if (lowered == QStringLiteral("iron_dragon")) {
    out = SpawnType::IronDragon;
    return true;
  }
  if (lowered == QStringLiteral("horse_swordsman")) {
    out = SpawnType::MountedSwordsman;
    return true;
  }
  if (lowered == QStringLiteral("horse_archer")) {
    out = SpawnType::HorseArcher;
    return true;
  }
  if (lowered == QStringLiteral("horse_spearman")) {
    out = SpawnType::HorseSpearman;
    return true;
  }
  if (lowered == QStringLiteral("healer")) {
    out = SpawnType::Healer;
    return true;
  }
  if (lowered == QStringLiteral("philosopher")) {
    out = SpawnType::Philosopher;
    return true;
  }
  if (lowered == QStringLiteral("catapult")) {
    out = SpawnType::Catapult;
    return true;
  }
  if (lowered == QStringLiteral("ballista")) {
    out = SpawnType::Ballista;
    return true;
  }
  if (lowered == QStringLiteral("ram")) {
    out = SpawnType::Ram;
    return true;
  }
  if (lowered == QStringLiteral("siege_tower")) {
    out = SpawnType::SiegeTower;
    return true;
  }
  if (lowered == QStringLiteral("elephant")) {
    out = SpawnType::Elephant;
    return true;
  }
  if (lowered == QStringLiteral("roman_legion_organizer")) {
    out = SpawnType::RomanLegionOrganizer;
    return true;
  }
  if (lowered == QStringLiteral("roman_veteran_consul")) {
    out = SpawnType::RomanVeteranConsul;
    return true;
  }
  if (lowered == QStringLiteral("roman_field_commander")) {
    out = SpawnType::RomanFieldCommander;
    return true;
  }
  if (lowered == QStringLiteral("carthage_spear_commander")) {
    out = SpawnType::CarthageSpearCommander;
    return true;
  }
  if (lowered == QStringLiteral("carthage_bow_commander")) {
    out = SpawnType::CarthageBowCommander;
    return true;
  }
  if (lowered == QStringLiteral("carthage_sword_commander")) {
    out = SpawnType::CarthageSwordCommander;
    return true;
  }
  if (lowered == QStringLiteral("civilian")) {
    out = SpawnType::Civilian;
    return true;
  }
  if (lowered == QStringLiteral("builder")) {
    out = SpawnType::Builder;
    return true;
  }
  if (lowered == QStringLiteral("sheep")) {
    out = SpawnType::Sheep;
    return true;
  }
  if (lowered == QStringLiteral("monkey")) {
    out = SpawnType::Monkey;
    return true;
  }
  if (lowered == QStringLiteral("wolf")) {
    out = SpawnType::Wolf;
    return true;
  }
  if (lowered == QStringLiteral("barracks")) {
    out = SpawnType::Barracks;
    return true;
  }
  if (lowered == QStringLiteral("village")) {
    out = SpawnType::Barracks;
    return true;
  }
  if (lowered == QStringLiteral("defense_tower")) {
    out = SpawnType::DefenseTower;
    return true;
  }
  if (lowered == QStringLiteral("home")) {
    out = SpawnType::Home;
    return true;
  }
  if (lowered == QStringLiteral("wall_segment")) {
    out = SpawnType::WallSegment;
    return true;
  }
  if (lowered == QStringLiteral("marketplace")) {
    out = SpawnType::Marketplace;
    return true;
  }
  if (lowered == QStringLiteral("wall_gate")) {
    out = SpawnType::WallGate;
    return true;
  }
  if (lowered == QStringLiteral("temple")) {
    out = SpawnType::Temple;
    return true;
  }
  if (lowered == QStringLiteral("farm")) {
    out = SpawnType::Farm;
    return true;
  }
  if (lowered == QStringLiteral("wall_ladder")) {
    out = SpawnType::WallLadder;
    return true;
  }
  if (lowered == QStringLiteral("mercenary_camp")) {
    out = SpawnType::MercenaryCamp;
    return true;
  }
  if (lowered == QStringLiteral("elephant_stables")) {
    out = SpawnType::ElephantStables;
    return true;
  }
  if (lowered == QStringLiteral("fabrica")) {
    out = SpawnType::Fabrica;
    return true;
  }
  if (lowered == QStringLiteral("castra")) {
    out = SpawnType::Castra;
    return true;
  }
  return false;
}

inline auto spawn_typeFromString(const std::string& str) -> std::optional<SpawnType> {
  if (str == "slinger") {
    return SpawnType::Slinger;
  }
  if (str == "velites") {
    return SpawnType::Velites;
  }
  if (str == "supply_wagon") {
    return SpawnType::SupplyWagon;
  }
  if (str == "archer") {
    return SpawnType::Archer;
  }
  if (str == "swordsman") {
    return SpawnType::Swordsman;
  }
  if (str == "spearman") {
    return SpawnType::Spearman;
  }
  if (str == "skeleton_swordsman") {
    return SpawnType::SkeletonSwordsman;
  }
  if (str == "skeleton_archer") {
    return SpawnType::SkeletonArcher;
  }
  if (str == "grave_priest") {
    return SpawnType::GravePriest;
  }
  if (str == "iron_dragon") {
    return SpawnType::IronDragon;
  }
  if (str == "horse_swordsman") {
    return SpawnType::MountedSwordsman;
  }
  if (str == "horse_archer") {
    return SpawnType::HorseArcher;
  }
  if (str == "horse_spearman") {
    return SpawnType::HorseSpearman;
  }
  if (str == "healer") {
    return SpawnType::Healer;
  }
  if (str == "philosopher") {
    return SpawnType::Philosopher;
  }
  if (str == "catapult") {
    return SpawnType::Catapult;
  }
  if (str == "ballista") {
    return SpawnType::Ballista;
  }
  if (str == "ram") {
    return SpawnType::Ram;
  }
  if (str == "siege_tower") {
    return SpawnType::SiegeTower;
  }
  if (str == "elephant") {
    return SpawnType::Elephant;
  }
  if (str == "roman_legion_organizer") {
    return SpawnType::RomanLegionOrganizer;
  }
  if (str == "roman_veteran_consul") {
    return SpawnType::RomanVeteranConsul;
  }
  if (str == "roman_field_commander") {
    return SpawnType::RomanFieldCommander;
  }
  if (str == "carthage_spear_commander") {
    return SpawnType::CarthageSpearCommander;
  }
  if (str == "carthage_bow_commander") {
    return SpawnType::CarthageBowCommander;
  }
  if (str == "carthage_sword_commander") {
    return SpawnType::CarthageSwordCommander;
  }
  if (str == "civilian") {
    return SpawnType::Civilian;
  }
  if (str == "builder") {
    return SpawnType::Builder;
  }
  if (str == "barracks") {
    return SpawnType::Barracks;
  }
  if (str == "village") {
    return SpawnType::Barracks;
  }
  if (str == "defense_tower") {
    return SpawnType::DefenseTower;
  }
  if (str == "home") {
    return SpawnType::Home;
  }
  if (str == "wall_segment") {
    return SpawnType::WallSegment;
  }
  if (str == "marketplace") {
    return SpawnType::Marketplace;
  }
  if (str == "wall_gate") {
    return SpawnType::WallGate;
  }
  if (str == "temple") {
    return SpawnType::Temple;
  }
  if (str == "sheep") {
    return SpawnType::Sheep;
  }
  if (str == "monkey") {
    return SpawnType::Monkey;
  }
  if (str == "wolf") {
    return SpawnType::Wolf;
  }
  if (str == "farm") {
    return SpawnType::Farm;
  }
  if (str == "wall_ladder") {
    return SpawnType::WallLadder;
  }
  if (str == "mercenary_camp") {
    return SpawnType::MercenaryCamp;
  }
  if (str == "elephant_stables") {
    return SpawnType::ElephantStables;
  }
  if (str == "fabrica") {
    return SpawnType::Fabrica;
  }
  if (str == "castra") {
    return SpawnType::Castra;
  }
  return std::nullopt;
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

inline auto is_building_spawn(SpawnType type) -> bool {
  return type == SpawnType::Barracks || type == SpawnType::DefenseTower ||
         type == SpawnType::Home || type == SpawnType::WallSegment ||
         type == SpawnType::Marketplace || type == SpawnType::WallGate ||
         type == SpawnType::Temple || type == SpawnType::Farm ||
         type == SpawnType::WallLadder || is_nation_building_spawn(type);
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
    return 200.0F;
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
    return 150.0F;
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
    return false;
  }
  return false;
}

inline auto spawn_typeToTroopType(SpawnType type) -> std::optional<TroopType> {
  switch (type) {
  case SpawnType::Slinger:
    return TroopType::Slinger;
  case SpawnType::Velites:
    return TroopType::Velites;
  case SpawnType::Archer:
    return TroopType::Archer;
  case SpawnType::Swordsman:
    return TroopType::Swordsman;
  case SpawnType::Spearman:
    return TroopType::Spearman;
  case SpawnType::SkeletonSwordsman:
    return TroopType::SkeletonSwordsman;
  case SpawnType::SkeletonArcher:
    return TroopType::SkeletonArcher;
  case SpawnType::GravePriest:
    return TroopType::GravePriest;
  case SpawnType::IronDragon:
    return TroopType::IronDragon;
  case SpawnType::MountedSwordsman:
    return TroopType::MountedSwordsman;
  case SpawnType::HorseArcher:
    return TroopType::HorseArcher;
  case SpawnType::HorseSpearman:
    return TroopType::HorseSpearman;
  case SpawnType::Healer:
    return TroopType::Healer;
  case SpawnType::Philosopher:
    return TroopType::Philosopher;
  case SpawnType::Catapult:
    return TroopType::Catapult;
  case SpawnType::Ballista:
    return TroopType::Ballista;
  case SpawnType::Ram:
    return TroopType::Ram;
  case SpawnType::SiegeTower:
    return TroopType::SiegeTower;
  case SpawnType::Elephant:
    return TroopType::Elephant;
  case SpawnType::RomanLegionOrganizer:
    return TroopType::RomanLegionOrganizer;
  case SpawnType::RomanVeteranConsul:
    return TroopType::RomanVeteranConsul;
  case SpawnType::RomanFieldCommander:
    return TroopType::RomanFieldCommander;
  case SpawnType::CarthageSpearCommander:
    return TroopType::CarthageSpearCommander;
  case SpawnType::CarthageBowCommander:
    return TroopType::CarthageBowCommander;
  case SpawnType::CarthageSwordCommander:
    return TroopType::CarthageSwordCommander;
  case SpawnType::Civilian:
    return TroopType::Civilian;
  case SpawnType::Builder:
    return TroopType::Builder;
  case SpawnType::Barracks:
    return std::nullopt;
  case SpawnType::DefenseTower:
    return std::nullopt;
  case SpawnType::Home:
    return std::nullopt;
  case SpawnType::WallSegment:
    return std::nullopt;
  case SpawnType::Marketplace:
    return std::nullopt;
  case SpawnType::WallGate:
    return std::nullopt;
  case SpawnType::Temple:
    return std::nullopt;
  case SpawnType::Farm:
    return std::nullopt;
  case SpawnType::WallLadder:
  case SpawnType::MercenaryCamp:
  case SpawnType::ElephantStables:
  case SpawnType::Fabrica:
  case SpawnType::Castra:
  case SpawnType::SupplyWagon:
    return std::nullopt;
  case SpawnType::Sheep:
    return TroopType::Sheep;
  case SpawnType::Wolf:
    return TroopType::Wolf;
  case SpawnType::Monkey:
    return TroopType::Monkey;
  }
  return std::nullopt;
}

inline auto spawn_typeFromTroopType(TroopType type) -> SpawnType {
  switch (type) {
  case TroopType::Slinger:
    return SpawnType::Slinger;
  case TroopType::Velites:
    return SpawnType::Velites;
  case TroopType::Archer:
    return SpawnType::Archer;
  case TroopType::Swordsman:
    return SpawnType::Swordsman;
  case TroopType::Spearman:
    return SpawnType::Spearman;
  case TroopType::SkeletonSwordsman:
    return SpawnType::SkeletonSwordsman;
  case TroopType::SkeletonArcher:
    return SpawnType::SkeletonArcher;
  case TroopType::GravePriest:
    return SpawnType::GravePriest;
  case TroopType::IronDragon:
    return SpawnType::IronDragon;
  case TroopType::MountedSwordsman:
    return SpawnType::MountedSwordsman;
  case TroopType::HorseArcher:
    return SpawnType::HorseArcher;
  case TroopType::HorseSpearman:
    return SpawnType::HorseSpearman;
  case TroopType::Healer:
    return SpawnType::Healer;
  case TroopType::Philosopher:
    return SpawnType::Philosopher;
  case TroopType::Catapult:
    return SpawnType::Catapult;
  case TroopType::Ballista:
    return SpawnType::Ballista;
  case TroopType::Ram:
    return SpawnType::Ram;
  case TroopType::SiegeTower:
    return SpawnType::SiegeTower;
  case TroopType::Elephant:
    return SpawnType::Elephant;
  case TroopType::RomanLegionOrganizer:
    return SpawnType::RomanLegionOrganizer;
  case TroopType::RomanVeteranConsul:
    return SpawnType::RomanVeteranConsul;
  case TroopType::RomanFieldCommander:
    return SpawnType::RomanFieldCommander;
  case TroopType::CarthageSpearCommander:
    return SpawnType::CarthageSpearCommander;
  case TroopType::CarthageBowCommander:
    return SpawnType::CarthageBowCommander;
  case TroopType::CarthageSwordCommander:
    return SpawnType::CarthageSwordCommander;
  case TroopType::Civilian:
    return SpawnType::Civilian;
  case TroopType::Builder:
    return SpawnType::Builder;
  case TroopType::Sheep:
    return SpawnType::Sheep;
  case TroopType::Wolf:
    return SpawnType::Wolf;
  case TroopType::Monkey:
    return SpawnType::Monkey;
  }
  return SpawnType::Archer;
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
