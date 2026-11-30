#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>

namespace Game::Visuals {

inline constexpr std::array<std::uint32_t, 9> k_skirmish_colors{
    0xE74C3C, // Red
    0x3C78DE, // Blue
    0x8B4513, // Brown
    0x60BF3C, // Green
    0xF1C40F, // Yellow
    0xE67E22, // Orange
    0xA463C9, // Purple
    0x38C9CE, // Cyan
    0xE91E63, // Pink
};

inline auto skirmish_color(std::size_t index) -> std::uint32_t {
  if (index < k_skirmish_colors.size()) {
    return k_skirmish_colors[index];
  }

  // Custom maps may have more seats than named swatches. The odd step walks
  // distinct 24-bit colors, skipping the named swatches.
  std::size_t next_index = k_skirmish_colors.size();
  for (std::uint32_t color = 0x6D54AE;; color = (color + 0x9E3779) & 0xFFFFFF) {
    if (std::ranges::find(k_skirmish_colors, color) == k_skirmish_colors.end() &&
        next_index++ == index) {
      return color;
    }
  }
}

} // namespace Game::Visuals
