#pragma once

#include <QCoreApplication>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <set>

#include "../systems/nation_id.h"

namespace Game::Visuals {

struct Swatch {
  const char* name;
  std::uint32_t rgb;
};

// Seat indices are part of saved skirmishes and lobby messages.
inline constexpr std::array k_skirmish_colors{
    Swatch{QT_TRANSLATE_NOOP("Theme", "Red"), 0xC51637},
    Swatch{QT_TRANSLATE_NOOP("Theme", "Blue"), 0x3065C6},
    Swatch{QT_TRANSLATE_NOOP("Theme", "Brown"), 0x944D23},
    Swatch{QT_TRANSLATE_NOOP("Theme", "Green"), 0x41873E},
    Swatch{QT_TRANSLATE_NOOP("Theme", "Yellow"), 0xF5C13D},
    Swatch{QT_TRANSLATE_NOOP("Theme", "Orange"), 0xE66A22},
    Swatch{QT_TRANSLATE_NOOP("Theme", "Purple"), 0x701E91},
    Swatch{QT_TRANSLATE_NOOP("Theme", "Cyan"), 0x48D9C6},
    Swatch{QT_TRANSLATE_NOOP("Theme", "Pink"), 0xEB5399}};

[[nodiscard]] constexpr auto
faction_swatches(Game::Systems::NationID nation) -> std::array<int, 2> {
  using Game::Systems::NationID;
  switch (nation) {
  case NationID::RomanRepublic:
    return {0, 5};
  case NationID::Carthage:
    return {6, 4};
  case NationID::IronSepulcher:
    return {7, 1};
  case NationID::Gauls:
    return {3, 2};
  case NationID::Iberians:
    return {5, 2};
  }
  return {0, 1};
}

[[nodiscard]] inline auto
preferred_player_color_index(Game::Systems::NationID nation,
                             const std::set<int>& used) -> int {
  for (int const index : faction_swatches(nation)) {
    if (!used.contains(index)) {
      return index;
    }
  }
  int index = 0;
  while (used.contains(index)) {
    ++index;
  }
  return index;
}

[[nodiscard]] inline auto
preferred_player_color_index(const QString& nation, const std::set<int>& used) -> int {
  return preferred_player_color_index(
      Game::Systems::authored_nation_or(nation, Game::Systems::NationID::RomanRepublic),
      used);
}

[[nodiscard]] constexpr auto rgb_channels(std::uint32_t rgb) -> std::array<float, 3> {
  return {static_cast<float>((rgb >> 16) & 255U) / 255.0F,
          static_cast<float>((rgb >> 8) & 255U) / 255.0F,
          static_cast<float>(rgb & 255U) / 255.0F};
}

[[nodiscard]] inline auto
named_player_color(const QString& name) -> std::optional<std::uint32_t> {
  auto const key = name.trimmed();
  if (key.size() == 7 && key.front() == '#') {
    bool ok = false;
    auto const rgb = key.mid(1).toUInt(&ok, 16);
    if (ok) {
      return rgb;
    }
  }
  for (auto const& swatch : k_skirmish_colors) {
    if (key.compare(QLatin1String(swatch.name), Qt::CaseInsensitive) == 0) {
      return swatch.rgb;
    }
  }
  if (key.compare(QLatin1String("white"), Qt::CaseInsensitive) == 0) {
    return 0xF4EBD5;
  }
  if (key.compare(QLatin1String("black"), Qt::CaseInsensitive) == 0) {
    return 0x242731;
  }
  return std::nullopt;
}

inline auto skirmish_color(std::size_t index) -> std::uint32_t {
  if (index < k_skirmish_colors.size()) {
    return k_skirmish_colors[index].rgb;
  }

  // Custom maps may have more seats than named swatches. The odd step walks
  // distinct 24-bit colors, skipping the named swatches.
  std::size_t next_index = k_skirmish_colors.size();
  for (std::uint32_t color = 0x6D54AE;; color = (color + 0x9E3779) & 0xFFFFFF) {
    if (std::ranges::find(k_skirmish_colors, color, &Swatch::rgb) ==
            k_skirmish_colors.end() &&
        next_index++ == index) {
      return color;
    }
  }
}

} // namespace Game::Visuals
