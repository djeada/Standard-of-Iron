#pragma once

#include <QVector3D>

#include <array>
#include <string>
#include <string_view>
#include <utility>

#include "game/core/wall_walk_geometry.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_battlements.h"

namespace Render::GL {

enum class WallVariant {
  Isolated,
  End,
  Straight,
  Corner,
  Tee,
  Cross,
};

struct WallPalette {
  QVector3D wood_light{0.67F, 0.50F, 0.31F};
  QVector3D wood_mid{0.54F, 0.39F, 0.23F};
  QVector3D wood_dark{0.36F, 0.25F, 0.14F};
  QVector3D rope{0.46F, 0.38F, 0.24F};
  QVector3D masonry_accent{0.67F, 0.50F, 0.31F};
  QVector3D earth_light{0.34F, 0.25F, 0.15F};
  QVector3D earth_dark{0.22F, 0.16F, 0.10F};
  QVector3D rubble{0.44F, 0.42F, 0.40F};
  QVector3D iron{0.25F, 0.24F, 0.23F};
  bool alternate_starts_light{true};
  // How a stone wall is crowned, and the painted band under its parapet.
  Battlement::Crenel crenel{Battlement::Crenel::Plain};
  bool painted_band{false};
  QVector3D band{0.5F, 0.5F, 0.5F};
};

// How a nation builds its walls. Heights are set against the walk behind the wall, so
// that a man on it always has the same cover.
struct WallGeometry {
  // Of stone, or a palisade on a bank of earth.
  bool solid_masonry{false};
  float masonry_half_width{0.48F};
  float masonry_height{Game::Systems::WallWalk::k_deck_height + 0.70F};

  bool irregular_stakes{false};
  float stake_height{Game::Systems::WallWalk::k_deck_height + 0.48F};
  float stake_radius{0.12F};
  float tip_height{0.40F};
  float post_radius{0.22F};
  float post_extra_height{0.14F};
  float lower_rail_y{Game::Systems::WallWalk::k_deck_height * 0.39F};
  float upper_rail_y{Game::Systems::WallWalk::k_deck_height * 0.79F};
  float rail_radius{0.07F};
  float berm_half_width{0.40F};
  float berm_height{0.26F};
};

// Punic merlons are whitewashed whole; Roman ones are wall stone under a
// pale capstone.
[[nodiscard]] inline auto
wall_merlon_colors(const WallPalette& palette) -> Battlement::MerlonColors {
  if (palette.crenel == Battlement::Crenel::Rounded) {
    return {palette.wood_light, palette.wood_light};
  }
  return {palette.wood_mid, palette.wood_light};
}

[[nodiscard]] inline auto wall_band_color(const WallPalette& palette) -> QVector3D {
  return palette.painted_band ? palette.band : palette.masonry_accent;
}

// The leaning course a stone wall stands on, and its towers and stairs with it.
[[nodiscard]] inline auto wall_base_color(const WallPalette& palette) -> QVector3D {
  return (palette.wood_mid + palette.earth_light) * 0.5F;
}

// Of stone a walk lies on corbels, of timber on struts.
auto build_wall_walk_span_desc(std::string_view name_prefix,
                               const WallPalette& palette,
                               bool masonry) -> BuildingArchetypeDesc;
auto build_wall_walk_landing_desc(std::string_view name_prefix,
                                  const WallPalette& palette,
                                  bool masonry) -> BuildingArchetypeDesc;
// The stair on either hand of a man who looks out of the town: 1 right, -1 left.
inline auto wall_stair_name(std::string_view name_prefix, int hand) -> std::string {
  return std::string(name_prefix) +
         (hand > 0 ? "_walk_stair_right" : "_walk_stair_left");
}
auto build_wall_walk_stair_desc(std::string_view name_prefix,
                                const WallPalette& palette,
                                bool masonry,
                                int hand) -> BuildingArchetypeDesc;
auto build_wall_ladder_desc(std::string_view name_prefix,
                            const WallPalette& palette) -> BuildingArchetypeDesc;
auto build_wall_variant_desc(std::string_view name_prefix,
                             const WallPalette& palette,
                             const WallGeometry& geometry,
                             WallVariant variant) -> BuildingArchetypeDesc;

auto wall_renderer_variants()
    -> const std::array<std::pair<std::string_view, WallVariant>, 7>&;

} // namespace Render::GL
