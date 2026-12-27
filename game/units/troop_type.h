#pragma once

#include <QString>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "../systems/nation_id.h"

namespace Game::Units {

enum class TroopType {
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
  Sheep,
  Wolf,
  Slinger,
  Velites,
  Philosopher,
  Monkey,
  IronDragon
};

// Enum ordinals travel in saves. Keep the table in that order and append new
// types. Spawns with a troop counterpart share the same spelling.
inline constexpr auto k_troop_names = std::to_array<std::string_view>({
    "archer",
    "swordsman",
    "spearman",
    "skeleton_swordsman",
    "skeleton_archer",
    "grave_priest",
    "horse_swordsman",
    "horse_archer",
    "horse_spearman",
    "healer",
    "catapult",
    "ballista",
    "ram",
    "siege_tower",
    "elephant",
    "roman_legion_organizer",
    "roman_veteran_consul",
    "roman_field_commander",
    "carthage_spear_commander",
    "carthage_bow_commander",
    "carthage_sword_commander",
    "civilian",
    "builder",
    "sheep",
    "wolf",
    "slinger",
    "velites",
    "philosopher",
    "monkey",
    "iron_dragon",
});
inline constexpr int k_troop_type_count = static_cast<int>(k_troop_names.size());
static_assert(k_troop_type_count == static_cast<int>(TroopType::IronDragon) + 1);

constexpr auto troop_type_name(TroopType type) -> std::string_view {
  const auto index = static_cast<std::size_t>(type);
  return index < k_troop_names.size() ? k_troop_names[index] : k_troop_names.front();
}

inline auto troop_typeToQString(TroopType type) -> QString {
  const auto name = troop_type_name(type);
  return QString::fromLatin1(name.data(), static_cast<qsizetype>(name.size()));
}

inline auto troop_typeToString(TroopType type) -> std::string {
  return std::string(troop_type_name(type));
}

inline auto try_parse_troop_type(const QString& value, TroopType& out) -> bool {
  const auto key = value.trimmed().toLower();
  for (std::size_t i = 0; i < k_troop_names.size(); ++i) {
    const auto name = k_troop_names[i];
    if (key == QLatin1String(name.data(), static_cast<qsizetype>(name.size()))) {
      out = static_cast<TroopType>(i);
      return true;
    }
  }

  // Compact horse names are accepted only in the troop vocabulary.
  if (key == QStringLiteral("horseswordsman")) {
    out = TroopType::MountedSwordsman;
  } else if (key == QStringLiteral("horsearcher")) {
    out = TroopType::HorseArcher;
  } else if (key == QStringLiteral("horsespearman")) {
    out = TroopType::HorseSpearman;
  } else {
    return false;
  }
  return true;
}

inline auto troop_typeFromString(const std::string& str) -> TroopType {
  TroopType result;
  if (try_parse_troop_type(QString::fromStdString(str), result)) {
    return result;
  }
  return TroopType::Archer;
}

inline auto try_parse_troop_type(const std::string& str) -> std::optional<TroopType> {
  TroopType result;
  if (try_parse_troop_type(QString::fromStdString(str), result)) {
    return result;
  }
  return std::nullopt;
}

[[nodiscard]] inline auto is_skirmisher_troop(TroopType type) noexcept -> bool {
  return type == TroopType::Slinger || type == TroopType::Velites;
}

[[nodiscard]] inline auto is_wildlife_troop(TroopType type) noexcept -> bool {
  return type == TroopType::Sheep || type == TroopType::Wolf ||
         type == TroopType::Monkey;
}

[[nodiscard]] inline auto commander_troop_nation(TroopType type) noexcept
    -> std::optional<Game::Systems::NationID> {
  switch (type) {
  case TroopType::RomanLegionOrganizer:
  case TroopType::RomanVeteranConsul:
  case TroopType::RomanFieldCommander:
    return Game::Systems::NationID::RomanRepublic;
  case TroopType::CarthageSpearCommander:
  case TroopType::CarthageBowCommander:
  case TroopType::CarthageSwordCommander:
    return Game::Systems::NationID::Carthage;
  default:
    return std::nullopt;
  }
}

[[nodiscard]] inline auto is_commander_troop(TroopType type) noexcept -> bool {
  return commander_troop_nation(type).has_value();
}

[[nodiscard]] inline auto default_commander_troop_for_nation(
    Game::Systems::NationID nation) noexcept -> TroopType {
  if (nation == Game::Systems::NationID::Carthage) {
    return TroopType::CarthageSwordCommander;
  }
  return TroopType::RomanVeteranConsul;
}

[[nodiscard]] inline auto
default_commander_troop_for_nation(const QString& nation) -> QString {
  Game::Systems::NationID nation_id = Game::Systems::NationID::RomanRepublic;
  Game::Systems::try_parse_nation_id(nation, nation_id);
  return troop_typeToQString(default_commander_troop_for_nation(nation_id));
}

} // namespace Game::Units

namespace std {
template <>
struct hash<Game::Units::TroopType> {
  auto operator()(Game::Units::TroopType type) const -> size_t {
    return hash<int>()(static_cast<int>(type));
  }
};
} // namespace std
