#pragma once

#include <array>
#include <string_view>

#include "render/entity/building_archetype_desc.h"

namespace Render::GL {

auto build_curia_julia_desc(BuildingState state) -> BuildingArchetypeDesc;
auto build_byrsa_palace_desc(BuildingState state) -> BuildingArchetypeDesc;
auto build_admiralty_desc(BuildingState state) -> BuildingArchetypeDesc;

struct CityLandmark {
  std::string_view nation;
  std::string_view type;
  std::string_view style;
  std::string_view prefix;
  BuildingArchetypeDesc (*build)(BuildingState);
  float selection_radius;
};

inline constexpr std::array<CityLandmark, 3> k_city_landmarks{{
    {"roman",
     "marketplace",
     "curia_julia",
     "roman_curia_julia_",
     &build_curia_julia_desc,
     5.2F},
    {"carthage",
     "marketplace",
     "byrsa_palace",
     "carthage_byrsa_palace_",
     &build_byrsa_palace_desc,
     9.9F},
    {"carthage",
     "temple",
     "admiralty",
     "carthage_admiralty_",
     &build_admiralty_desc,
     4.5F},
}};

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

auto build_colosseum_desc(BuildingState state,
                          const ColosseumBay& bay = k_colosseum_bays.front())
    -> BuildingArchetypeDesc;

} // namespace Render::GL
