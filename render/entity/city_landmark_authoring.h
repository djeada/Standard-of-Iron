#pragma once

#include <array>
#include <string_view>

#include "render/entity/building_archetype_desc.h"

namespace Render::GL {

auto build_pantheon_desc(BuildingState state) -> BuildingArchetypeDesc;
auto build_triumphal_arch_desc(BuildingState state) -> BuildingArchetypeDesc;
auto build_trajan_column_desc(BuildingState state) -> BuildingArchetypeDesc;
auto build_curia_julia_desc(BuildingState state) -> BuildingArchetypeDesc;
auto build_byrsa_palace_desc(BuildingState state) -> BuildingArchetypeDesc;
auto build_admiralty_desc(BuildingState state) -> BuildingArchetypeDesc;

struct CityLandmark {
  std::string_view nation;
  std::string_view type;
  std::string_view style;
  std::string_view prefix;
  BuildingArchetypeDesc (*build)(BuildingState);
};

inline constexpr std::array<CityLandmark, 6> k_city_landmarks{{
    {"roman",
     "marketplace",
     "curia_julia",
     "roman_curia_julia_",
     &build_curia_julia_desc},
    {"roman", "marketplace", "pantheon", "roman_pantheon_", &build_pantheon_desc},
    {"roman",
     "marketplace",
     "triumphal_arch",
     "roman_triumphal_arch_",
     &build_triumphal_arch_desc},
    {"roman",
     "marketplace",
     "trajan_column",
     "roman_trajan_column_",
     &build_trajan_column_desc},
    {"carthage",
     "marketplace",
     "byrsa_palace",
     "carthage_byrsa_palace_",
     &build_byrsa_palace_desc},
    {"carthage", "temple", "admiralty", "carthage_admiralty_", &build_admiralty_desc},
}};

// Tier coordinates in authored metres, shared by the stonework and spectators.
namespace Colosseum {
inline constexpr float k_front = 7.0F;
inline constexpr float k_row_depth = 0.75F;
inline constexpr float k_row_rise = 0.586F;

constexpr auto row_front(int row) -> float {
  return -k_front + k_row_depth * static_cast<float>(row);
}

constexpr auto row_top(int row) -> float {
  return 1.50F + k_row_rise * static_cast<float>(row);
}

// Every tier has a bench along its back, half as high as the tier. Whoever sits there
// has his feet before it, this far from the edge.
inline constexpr float k_bench_front = 0.5F * k_row_depth;
inline constexpr float k_foothold = 0.24F;
inline constexpr float k_gallery_floor = 10.92F;
inline constexpr float k_gallery_half_width = 2.36F;

// The four tiers around the tunnel mouth have an open aisle, all others a stair.
constexpr auto has_stair(int row) -> bool {
  return row >= 0 && row < 16 && (row < 6 || row > 9);
}

constexpr auto aisle_half_width(int row) -> float {
  return has_stair(row) ? 0.48F : 0.94F;
}

// Half as wide as the tier is, up to the next section.
[[nodiscard]] auto bench_half_width(int row, float turn) -> float;
} // namespace Colosseum

// Two pitches make the oval. At each end of a run the upper gallery continues
// over one half of a working gate, leaving the passage clear at street level.
struct ColosseumBay {
  std::string_view style;
  std::string_view prefix;
  float turn;
  int gate_side;
};

inline constexpr std::array<ColosseumBay, 6> k_colosseum_bays{{
    {"colosseum", "roman_colosseum_", 7.5F, 0},
    {"colosseum_left", "roman_colosseum_left_", 7.5F, -1},
    {"colosseum_right", "roman_colosseum_right_", 7.5F, 1},
    {"colosseum_turn", "roman_colosseum_turn_", 11.25F, 0},
    {"colosseum_turn_left", "roman_colosseum_turn_left_", 11.25F, -1},
    {"colosseum_turn_right", "roman_colosseum_turn_right_", 11.25F, 1},
}};

// The moving pennants and the stonework share these attachment points in
// authored metres. The sails shorten around the bends and above the gates.
namespace Colosseum {
constexpr auto velarium_spar(const ColosseumBay& bay) -> QVector3D {
  if (bay.gate_side != 0) {
    return {0.0F, 15.30F, 0.25F};
  }
  return bay.turn > k_colosseum_bays.front().turn ? QVector3D(0.0F, 14.98F, -1.65F)
                                                  : QVector3D(0.0F, 14.72F, -2.80F);
}

constexpr auto standard_bar(int gate_side) -> QVector3D {
  return {-0.88F * static_cast<float>(gate_side),
          3.50F,
          row_front(0) + 0.5F * k_row_depth - 0.10F};
}
} // namespace Colosseum

auto build_colosseum_desc(BuildingState state,
                          const ColosseumBay& bay = k_colosseum_bays.front())
    -> BuildingArchetypeDesc;

// The chamber behind a gate of the arena, where a champion waits for his turn. It is
// authored in the frame of the gate, with the street on the far side.
inline constexpr std::string_view k_colosseum_carcer = "roman_colosseum_carcer";
auto build_colosseum_carcer_desc(BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL
