#pragma once

#include <cmath>
#include <cstdint>

namespace Game::Systems::WallWalk {

inline constexpr float k_deck_height = 2.00F;

inline constexpr float k_deck_inner_edge = 0.26F;
inline constexpr float k_deck_outer_edge = 1.30F;

inline constexpr float k_deck_lane = 0.78F;
inline constexpr float k_deck_thickness = 0.06F;

inline constexpr float k_stair_run = 2.05F;
inline constexpr float k_stair_half_width = 0.34F;
inline constexpr int k_stair_steps = 10;

inline constexpr int k_stair_period = 4;
inline constexpr int k_stair_phase = 1;

inline constexpr float k_crest_height = 2.95F;

inline constexpr float k_gate_crest_height = 3.95F;

// A gatehouse is drawn half again as large as the wall it stands in: two
// towers either side of the road and a bridge between them. These are its
// masses as drawn, a stone gatehouse and a timber one.
struct GateMasses {
  float tower_offset;
  float tower_half_along;
  float tower_half_across;
  float tower_top;
  float bridge_half_across;
  float bridge_top;
};
inline constexpr GateMasses k_stone_gate{
    5.475F, 1.20F, 1.20F, k_gate_crest_height * 1.5F, 0.915F, 4.83F};
inline constexpr GateMasses k_timber_gate{5.025F, 0.69F, 0.66F, 5.30F, 0.60F, 4.85F};

inline constexpr float k_ladder_run = 1.05F;
inline constexpr float k_ladder_half_width = 0.24F;
inline constexpr int k_ladder_rungs = 7;

inline constexpr float k_ladder_host_reach = 1.10F;

inline constexpr float k_ladder_climb_speed = 0.55F;

inline constexpr float k_tower_climb_speed = 0.9F;

struct Point {
  float x{0.0F};
  float z{0.0F};
};

[[nodiscard]] constexpr auto lane_point(float node_x,
                                        float node_z,
                                        std::int8_t inner_x,
                                        std::int8_t inner_z) noexcept -> Point {
  return {node_x + static_cast<float>(inner_x) * k_deck_lane,
          node_z + static_cast<float>(inner_z) * k_deck_lane};
}

[[nodiscard]] constexpr auto stair_top(float node_x,
                                       float node_z,
                                       std::int8_t inner_x,
                                       std::int8_t inner_z) noexcept -> Point {
  return lane_point(node_x, node_z, inner_x, inner_z);
}

[[nodiscard]] constexpr auto stair_foot(float node_x,
                                        float node_z,
                                        std::int8_t inner_x,
                                        std::int8_t inner_z) noexcept -> Point {
  constexpr float reach = k_deck_outer_edge + k_stair_run + 0.25F;
  return {node_x + static_cast<float>(inner_x) * reach,
          node_z + static_cast<float>(inner_z) * reach};
}

[[nodiscard]] constexpr auto ladder_foot(float node_x,
                                         float node_z,
                                         std::int8_t inner_x,
                                         std::int8_t inner_z) noexcept -> Point {
  constexpr float reach = k_deck_outer_edge + k_ladder_run;
  return {node_x + static_cast<float>(inner_x) * reach,
          node_z + static_cast<float>(inner_z) * reach};
}

[[nodiscard]] constexpr auto ladder_approach(float node_x,
                                             float node_z,
                                             std::int8_t inner_x,
                                             std::int8_t inner_z) noexcept -> Point {
  constexpr float reach = k_deck_outer_edge + k_ladder_run + 0.35F;
  return {node_x + static_cast<float>(inner_x) * reach,
          node_z + static_cast<float>(inner_z) * reach};
}

[[nodiscard]] constexpr auto stair_slot(int along_grid) noexcept -> bool {
  int const index = along_grid / 2;
  int const phase = ((index % k_stair_period) + k_stair_period) % k_stair_period;
  return phase == k_stair_phase;
}

[[nodiscard]] inline auto is_wall_walk_order(float node_x,
                                             float node_z,
                                             std::int8_t inner_x,
                                             std::int8_t inner_z,
                                             float x,
                                             float z) noexcept -> bool {
  constexpr float k_lane_reach = 0.8F;
  constexpr float k_line_reach = 0.6F;
  auto const lane = lane_point(node_x, node_z, inner_x, inner_z);
  if (std::hypot(lane.x - x, lane.z - z) <= k_lane_reach ||
      std::hypot(node_x - x, node_z - z) <= k_line_reach) {
    return true;
  }
  bool const runs_x = inner_z != 0 && inner_x == 0;
  bool const runs_z = inner_x != 0 && inner_z == 0;
  if (!runs_x && !runs_z) {
    return false;
  }
  float const along = runs_x ? std::abs(x - node_x) : std::abs(z - node_z);
  float const across = runs_x ? z - node_z : x - node_x;
  float const inward = across * static_cast<float>(runs_x ? inner_z : inner_x);
  return along <= 1.05F && inward >= -k_line_reach &&
         inward <= k_deck_outer_edge + 0.25F;
}

} // namespace Game::Systems::WallWalk
