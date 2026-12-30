#pragma once

#include <QVector3D>

#include <cstdint>

#include "skirmish_colors.h"

namespace Game::Visuals {

inline constexpr std::uint32_t k_command_gold = 0xFFCC64;
inline constexpr std::uint32_t k_parchment_light = 0xFFE8A8;
inline constexpr std::uint32_t k_charcoal = 0x101115;
// Marks on the open field are poured in lime, those of an attack in red ochre.
inline constexpr std::uint32_t k_lime = 0xF5F0E0;
inline constexpr std::uint32_t k_attack_red = 0xFF6B4D;

struct FactionAccent {
  std::uint32_t light;
  std::uint32_t deep;
};

// Use the same enamel on the order controls and the ground preview.
[[nodiscard]] constexpr auto
faction_accent(Game::Systems::NationID id) -> FactionAccent {
  using Game::Systems::NationID;
  switch (id) {
  case NationID::RomanRepublic:
    return {0xFFC364, 0x9F1736};
  case NationID::Carthage:
    return {0xDFAFF6, 0x651D79};
  case NationID::IronSepulcher:
    return {0x88EBD5, 0x345564};
  case NationID::Gauls:
    return {0xB6D685, 0x3D5A26};
  case NationID::Iberians:
    return {0xF9A26F, 0x8B3E29};
  }
  return {k_command_gold, k_charcoal};
}

[[nodiscard]] constexpr auto overlay_color(std::uint32_t rgb) -> QVector3D {
  auto const [r, g, b] = rgb_channels(rgb);
  return {r, g, b};
}

} // namespace Game::Visuals
