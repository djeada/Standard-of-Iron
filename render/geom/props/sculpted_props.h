#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

// The props that are carved while the game is built. The sculptor in
// render/geom/sculpt makes them, tools/prop_baker stores them, and the game only
// ever loads the result.
namespace Render::GL {

enum class SculptedProp : std::uint8_t {
  StatueOrator,
  StatueMinerva,
  StatueVictory,
  StatueLion,
  StatueElephant,
  StatueGuardian,
  StatueColossus,
  StatueWolf,
  StatueBaal,
  StatueTanit,
  StatuePriest,
  VotiveStela,
  RuinedTemple,
  AbandonedHome,
  Graves,
  Mausoleum,
  FallenTree
};

inline constexpr std::array<std::string_view, 17> k_sculpted_prop_names{
    "prop/statue_orator",
    "prop/statue_minerva",
    "prop/statue_victory",
    "prop/statue_lion",
    "prop/statue_elephant",
    "prop/statue_guardian",
    "prop/statue_colossus",
    "prop/statue_wolf",
    "prop/statue_baal",
    "prop/statue_tanit",
    "prop/statue_priest",
    "prop/votive_stela",
    "prop/ruined_temple",
    "prop/abandoned_home",
    "prop/graves",
    "prop/mausoleum",
    "prop/fallen_tree",
};

// The figures a statue may show. Their order here is the number of the model a
// draw command asks for.
inline constexpr std::array<SculptedProp, 12> k_statues{
    SculptedProp::StatueOrator,
    SculptedProp::StatueMinerva,
    SculptedProp::StatueVictory,
    SculptedProp::StatueLion,
    SculptedProp::StatueElephant,
    SculptedProp::StatueGuardian,
    SculptedProp::StatueColossus,
    SculptedProp::StatueWolf,
    SculptedProp::StatueBaal,
    SculptedProp::StatueTanit,
    SculptedProp::StatuePriest,
    SculptedProp::VotiveStela,
};

// Where the two fire bowls stand beside the steps of the mausoleum, so that their
// fire and its light can be drawn on top of them.
inline constexpr float k_mausoleum_bowl_x = 0.78F;
inline constexpr float k_mausoleum_bowl_height = 0.62F;
inline constexpr float k_mausoleum_bowl_z = 0.98F;

inline constexpr std::string_view k_sculpted_prop_pack = "props.smpk";

[[nodiscard]] constexpr auto name_of(SculptedProp prop) -> std::string_view {
  return k_sculpted_prop_names[static_cast<std::size_t>(prop)];
}

} // namespace Render::GL
