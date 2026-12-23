#pragma once

#include <QColor>
#include <QString>

#include <algorithm>
#include <array>
#include <string_view>

#include "game/wildlife/wildlife_species.h"

namespace MapEditor {

// How the editor names and draws the ground a species is anchored to.
struct WildlifeRange {
  Game::Wildlife::Species species;
  const char* label;
  const char* glyph;
  float default_radius;
  QColor fill;
  QColor outline;

  [[nodiscard]] auto key() const -> QString {
    std::string_view const name = Game::Wildlife::species_map_key(species);
    return QString::fromLatin1(name.data(), static_cast<qsizetype>(name.size()));
  }
};

[[nodiscard]] inline auto
wildlife_ranges() -> const std::array<WildlifeRange, Game::Wildlife::k_species_count>& {
  using Game::Wildlife::Species;
  static const std::array<WildlifeRange, Game::Wildlife::k_species_count> ranges{{
      {Species::Sheep,
       "sheep pasture",
       "S",
       14.0F,
       {190, 190, 170, 48},
       {226, 224, 190, 195}},
      {Species::Wolf, "wolf pack", "W", 22.0F, {120, 60, 50, 46}, {214, 118, 92, 190}},
      {Species::Bird,
       "bird roost",
       "∧",
       26.0F,
       {60, 96, 130, 44},
       {126, 184, 226, 185}},
      {Species::Monkey,
       "monkey troop",
       "M",
       15.0F,
       {150, 110, 50, 48},
       {222, 176, 100, 190}},
  }};
  return ranges;
}

// An unknown key falls back to sheep, as the map loader's species names do.
[[nodiscard]] inline auto wildlife_range(const QString& key) -> const WildlifeRange& {
  auto const& ranges = wildlife_ranges();
  auto const found =
      std::find_if(ranges.begin(), ranges.end(), [&](const WildlifeRange& range) {
        return range.key() == key;
      });
  return found != ranges.end() ? *found : ranges.front();
}

} // namespace MapEditor
