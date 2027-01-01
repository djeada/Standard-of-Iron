#include "minimap_land.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "../../map/terrain.h"
#include "minimap_palette.h"
#include "minimap_raster.h"
#include "minimap_utils.h"

namespace Game::Map::Minimap {

namespace {

constexpr float k_light_x = -0.55F;
constexpr float k_light_y = -0.62F;
constexpr float k_light_up = 0.56F;
// Ground this much steeper than life still reads as a hill at 200 pixels.
constexpr float k_relief = 2.2F;
constexpr float k_max_light = 0.62F;
constexpr float k_max_shade = 0.50F;
constexpr float k_snow_line = 0.42F;
constexpr int k_enough_cells = 160;

// Beyond the edge of the map the land goes on for as far as a blur can reach.
constexpr float k_unseen_margin = -12.0F;

struct GroundCover {
  Coverage height;
  Coverage rock;
  Coverage hill;
  Coverage field;
  Coverage wood;
  Coverage water;
  Coverage road;
  Coverage crossing;
  Coverage cursed;
  Coverage on_map;

  GroundCover(int width, int height_px)
      : height(width, height_px)
      , rock(width, height_px)
      , hill(width, height_px)
      , field(width, height_px)
      , wood(width, height_px)
      , water(width, height_px)
      , road(width, height_px)
      , crossing(width, height_px)
      , cursed(width, height_px)
      , on_map(width, height_px) {}
};

constexpr std::size_t k_terrain_types = 6;

using TerrainPresence = std::array<bool, k_terrain_types>;

// Where the cells of each type of terrain are painted, if there are any.
[[nodiscard]] auto layer_rows(GroundCover& cover,
                              const TerrainPresence& present,
                              int y) -> std::array<float*, k_terrain_types> {
  std::array<float*, k_terrain_types> rows{};
  const auto set = [&](TerrainType type, Coverage& layer) {
    const auto index = static_cast<std::size_t>(type);
    if (present[index]) {
      rows[index] = layer.row(y);
    }
  };
  set(TerrainType::Mountain, cover.rock);
  set(TerrainType::Hill, cover.hill);
  set(TerrainType::Forest, cover.wood);
  set(TerrainType::River, cover.water);
  set(TerrainType::Lake, cover.water);
  return rows;
}

[[nodiscard]] auto grass_of(GroundType type) -> Pigment {
  switch (type) {
  case GroundType::GrassDry:
    return Palette::GRASS_DRY;
  case GroundType::SoilRocky:
    return Palette::GROUND_ROCKY;
  case GroundType::AlpineMix:
    return Palette::GRASS_ALPINE;
  case GroundType::SoilFertile:
    return Palette::GRASS_FERTILE;
  case GroundType::ArenaSand:
    return Palette::ARENA_SAND;
  case GroundType::ForestMud:
    break;
  }
  return Palette::GRASS_LUSH;
}

// The land worked out from the definition, for a picture made before the match. It is
// coarser than the land of the match, which takes ten times as long.
[[nodiscard]] auto build_ground(const MapDefinition& map_def) -> TerrainHeightMap {
  const int longest = std::max(map_def.grid.width, map_def.grid.height);
  const int step = std::max(1, (longest + k_enough_cells - 1) / k_enough_cells);
  TerrainHeightMap ground((map_def.grid.width + step - 1) / step,
                          (map_def.grid.height + step - 1) / step,
                          std::max(map_def.grid.tile_size, Constants::k_min_tile_size) *
                              static_cast<float>(step));
  ground.build_from_features(map_def.terrain);
  ground.add_lakes(map_def.lakes);
  return ground;
}

void read_terrain(GroundCover& cover,
                  const MapDefinition& map_def,
                  const MinimapProjection& projection,
                  const TerrainHeightMap& ground) {
  const int cells_x = ground.get_width();
  const int cells_z = ground.get_height();
  const auto& heights = ground.get_height_data();
  const auto& types = ground.getTerrainTypes();
  TerrainPresence present{};
  for (const TerrainType type : types) {
    present[static_cast<std::size_t>(type)] = true;
  }
  const bool any_field = std::any_of(map_def.terrain.begin(),
                                     map_def.terrain.end(),
                                     [](const auto& land) { return land.fields; });

  const float tile = std::max(map_def.grid.tile_size, Constants::k_min_tile_size);
  const float cell = ground.get_tile_size();
  const float world_per_pixel = 1.0F / projection.to_pixel_size(1.0F);
  const float cells_per_pixel = world_per_pixel / cell;
  const float edge_x = static_cast<float>(map_def.grid.width) * tile * 0.5F;
  const float edge_z = static_cast<float>(map_def.grid.height) * tile * 0.5F;
  const auto& orient = MinimapOrientation::instance();
  const float right_x = orient.cos_yaw();
  const float right_z = -orient.sin_yaw();
  const float down_x = orient.sin_yaw();
  const float down_z = orient.cos_yaw();
  const float centre_x = static_cast<float>(cover.height.width()) * 0.5F;
  const float centre_y = static_cast<float>(cover.height.height()) * 0.5F;
  const float last_x = static_cast<float>(cells_x) - 1.0F;
  const float last_z = static_cast<float>(cells_z) - 1.0F;

  for (int y = 0; y < cover.height.height(); ++y) {
    const float py = static_cast<float>(y) + 0.5F - centre_y;
    float* height = cover.height.row(y);
    float* field = any_field ? cover.field.row(y) : nullptr;
    float* on_map = cover.on_map.row(y);
    const auto layer = layer_rows(cover, present, y);
    for (int x = 0; x < cover.height.width(); ++x) {
      const float px = static_cast<float>(x) + 0.5F - centre_x;
      const float map_x = px * right_x + py * down_x;
      const float map_z = px * right_z + py * down_z;
      const float margin = std::min(edge_x / world_per_pixel - std::abs(map_x),
                                    edge_z / world_per_pixel - std::abs(map_z));
      on_map[x] = std::clamp(margin + 0.5F, 0.0F, 1.0F);
      if (margin < k_unseen_margin) {
        continue;
      }

      const float gx =
          std::clamp(map_x * cells_per_pixel + (last_x * 0.5F), 0.0F, last_x);
      const float gz =
          std::clamp(map_z * cells_per_pixel + (last_z * 0.5F), 0.0F, last_z);
      const int x0 = static_cast<int>(gx);
      const int z0 = static_cast<int>(gz);
      const int x1 = std::min(x0 + 1, cells_x - 1);
      const int z1 = std::min(z0 + 1, cells_z - 1);
      const float fx = gx - static_cast<float>(x0);
      const float fz = gz - static_cast<float>(z0);
      const std::pair<int, float> corners[] = {
          {z0 * cells_x + x0, (1.0F - fx) * (1.0F - fz)},
          {z0 * cells_x + x1, fx * (1.0F - fz)},
          {z1 * cells_x + x0, (1.0F - fx) * fz},
          {z1 * cells_x + x1, fx * fz}};
      for (const auto& [index, weight] : corners) {
        const auto place = static_cast<std::size_t>(index);
        height[x] += heights[place] * weight;
        if (float* cover_row = layer[static_cast<std::size_t>(types[place])]) {
          cover_row[x] += weight;
        }
        if (field != nullptr && ground.is_fields(index % cells_x, index / cells_x)) {
          field[x] += weight;
        }
      }
    }
  }
}

// A river whose end stops just short of the map's edge runs on to it. Ends that
// another stretch takes up are not ends.
[[nodiscard]] auto river_end(const MapDefinition& map_def,
                             const RiverSegment& river,
                             const QVector3D& end,
                             const QVector3D& other) -> QVector3D {
  constexpr float k_edge_reach = 0.12F;
  const float half_x =
      static_cast<float>(map_def.grid.width) * map_def.grid.tile_size * 0.5F;
  const float half_z =
      static_cast<float>(map_def.grid.height) * map_def.grid.tile_size * 0.5F;
  const float to_edge =
      std::min(half_x - std::abs(end.x()), half_z - std::abs(end.z()));
  if (to_edge >
      std::max(river.width * 2.4F, std::min(half_x, half_z) * k_edge_reach * 2.0F)) {
    return end;
  }
  for (const auto& stretch : map_def.rivers) {
    if (&stretch != &river && ((stretch.start - end).length() < river.width * 0.5F ||
                               (stretch.end - end).length() < river.width * 0.5F)) {
      return end;
    }
  }
  QVector3D along(end.x() - other.x(), 0.0F, end.z() - other.z());
  if (along.lengthSquared() < 1.0e-6F) {
    return end;
  }
  along.normalize();
  return end + along * (std::max(to_edge, 0.0F) * 1.5F + river.width);
}

void add_water(GroundCover& cover,
               const MapDefinition& map_def,
               const MinimapProjection& projection,
               float unit,
               float cell_size) {
  for (const auto& river : map_def.rivers) {
    const QVector3D start = river_end(map_def, river, river.start, river.end);
    const QVector3D end = river_end(map_def, river, river.end, river.start);
    const auto [x1, y1] = projection.to_pixel(start.x(), start.z());
    const auto [x2, y2] = projection.to_pixel(end.x(), end.z());
    cover.water.stroke(
        x1, y1, x2, y2, std::max(projection.to_pixel_size(river.width), 2.2F * unit));
  }

  const auto& orient = MinimapOrientation::instance();
  const float world_per_pixel = 1.0F / projection.to_pixel_size(1.0F);
  const float centre_x = static_cast<float>(cover.water.width()) * 0.5F;
  const float centre_y = static_cast<float>(cover.water.height()) * 0.5F;
  const float pixels_per_cell = projection.to_pixel_size(cell_size);
  for (const auto& lake : map_def.lakes) {
    // The cells of the land show a big lake well enough, and tell of it at once.
    constexpr float k_big = 12.0F;
    if (pixels_per_cell <= 1.5F &&
        std::min(lake.width, lake.depth) > k_big * cell_size) {
      continue;
    }
    const auto [cx, cy] = projection.to_pixel(lake.center.x(), lake.center.z());
    const float reach =
        projection.to_pixel_size(std::hypot(lake.width, lake.depth)) * 0.56F +
        2.0F * unit;
    // A pond too small to see still gets a drop of blue.
    const float padding = std::max(
        0.0F, unit * world_per_pixel - std::min(lake.width, lake.depth) * 0.5F);
    const int left = std::max(0, static_cast<int>(cx - reach));
    const int right =
        std::min(cover.water.width() - 1, static_cast<int>(std::ceil(cx + reach)));
    const int top = std::max(0, static_cast<int>(cy - reach));
    const int bottom =
        std::min(cover.water.height() - 1, static_cast<int>(std::ceil(cy + reach)));
    for (int y = top; y <= bottom; ++y) {
      const float ry = (static_cast<float>(y) + 0.5F - centre_y) * world_per_pixel;
      float* water = cover.water.row(y);
      for (int x = left; x <= right; ++x) {
        const float rx = (static_cast<float>(x) + 0.5F - centre_x) * world_per_pixel;
        if (point_in_lake(lake,
                          rx * orient.cos_yaw() + ry * orient.sin_yaw(),
                          -rx * orient.sin_yaw() + ry * orient.cos_yaw(),
                          padding)) {
          water[x] = 1.0F;
        }
      }
    }
  }
}

void add_roads(GroundCover& cover,
               const MapDefinition& map_def,
               const MinimapProjection& projection,
               float unit) {
  for (const auto& road : map_def.roads) {
    const auto [x1, y1] = projection.to_pixel(road.start.x(), road.start.z());
    const auto [x2, y2] = projection.to_pixel(road.end.x(), road.end.z());
    const float width = projection.to_pixel_size(road.width) / unit;
    // An alley thinner than a pixel is fainter, never wider than it is.
    cover.road.stroke(x1,
                      y1,
                      x2,
                      y2,
                      std::clamp(width, 0.9F, 1.9F) * unit,
                      std::clamp(width, 0.35F, 1.0F));
  }
}

void add_crossings(GroundCover& cover,
                   const MapDefinition& map_def,
                   const MinimapProjection& projection,
                   float unit) {
  for (const auto& bridge : map_def.bridges) {
    const auto [x1, y1] = projection.to_pixel(bridge.start.x(), bridge.start.z());
    const auto [x2, y2] = projection.to_pixel(bridge.end.x(), bridge.end.z());
    cover.crossing.stroke(
        x1,
        y1,
        x2,
        y2,
        std::clamp(projection.to_pixel_size(bridge.width) / unit, 1.8F, 4.0F) * unit);
  }

  for (const auto& ford : map_def.fords) {
    const RiverSegment* host = nullptr;
    float host_distance = std::numeric_limits<float>::max();
    for (const auto& river : map_def.rivers) {
      const QVector3D run(river.end - river.start);
      const float length_sq = run.x() * run.x() + run.z() * run.z();
      if (length_sq < 1.0e-6F) {
        continue;
      }
      const float t = std::clamp(((ford.position.x() - river.start.x()) * run.x() +
                                  (ford.position.z() - river.start.z()) * run.z()) /
                                     length_sq,
                                 0.0F,
                                 1.0F);
      const float distance =
          std::hypot(ford.position.x() - (river.start.x() + run.x() * t),
                     ford.position.z() - (river.start.z() + run.z() * t));
      if (distance < host_distance) {
        host_distance = distance;
        host = &river;
      }
    }
    if (host == nullptr || host_distance > host->width + ford.length) {
      continue;
    }
    QVector3D along(
        host->end.x() - host->start.x(), 0.0F, host->end.z() - host->start.z());
    along.normalize();
    const float span = host->width * 0.5F + 1.5F;
    const auto [x1, y1] = projection.to_pixel(ford.position.x() - along.z() * span,
                                              ford.position.z() + along.x() * span);
    const auto [x2, y2] = projection.to_pixel(ford.position.x() + along.z() * span,
                                              ford.position.z() - along.x() * span);
    constexpr float k_shallows = 0.72F;
    cover.crossing.stroke(
        x1,
        y1,
        x2,
        y2,
        std::clamp(projection.to_pixel_size(ford.length) / unit, 2.4F, 4.5F) * unit,
        k_shallows);
  }
}

void add_cursed_ground(GroundCover& cover,
                       const MapDefinition& map_def,
                       const MinimapProjection& projection,
                       float unit) {
  for (const auto& zone : map_def.undead_zones) {
    const auto [world_x, world_z] = grid_to_world_coords(zone.x, zone.z, map_def);
    const auto [px, py] = projection.to_pixel(world_x, world_z);
    cover.cursed.stroke(
        px,
        py,
        px,
        py,
        std::max(6.0F * unit, projection.to_pixel_size(zone.radius * 2.0F)));
  }
}

} // namespace

void paint_land(QImage& image,
                const MapDefinition& map_def,
                const MinimapProjection& projection,
                const TerrainHeightMap* ground) {
  const int width = image.width();
  const int height = image.height();
  const float unit = stroke_unit(width);
  const auto whole = [](float value) {
    return std::max(1, static_cast<int>(std::lround(value)));
  };

  GroundCover cover(width, height);
  std::optional<TerrainHeightMap> worked_out;
  if (ground == nullptr) {
    ground = &worked_out.emplace(build_ground(map_def));
  }
  read_terrain(cover, map_def, projection, *ground);
  add_water(cover, map_def, projection, unit, ground->get_tile_size());
  add_roads(cover, map_def, projection, unit);
  add_crossings(cover, map_def, projection, unit);
  add_cursed_ground(cover, map_def, projection, unit);

  const float pixels_per_cell = projection.to_pixel_size(ground->get_tile_size());
  const int cell_blur = whole(std::max(0.35F * unit, 0.55F * pixels_per_cell));
  float summit = 0.0F;
  for (int y = 0; y < height; ++y) {
    summit = std::max(
        summit, *std::max_element(cover.height.row(y), cover.height.row(y) + width));
  }
  cover.height.soften(whole(1.1F * unit));
  cover.rock.round_off(cell_blur);
  cover.hill.round_off(cell_blur);
  cover.field.round_off(cell_blur);
  cover.wood.round_off(cell_blur);
  cover.water.round_off(whole(0.35F * unit));
  cover.cursed.soften(whole(2.2F * unit));

  const Coverage& water_cover = cover.water;
  Coverage depth = water_cover;
  depth.soften(whole(2.4F * unit));

  const Pigment grass = grass_of(map_def.biome.ground_type);
  const bool snowy = map_def.biome.snow_coverage > 0.25F;
  const float light_length = std::sqrt(k_light_x * k_light_x + k_light_y * k_light_y +
                                       k_light_up * k_light_up);
  const float flat_light = k_light_up / light_length;
  const float slope_scale = 0.5F * k_relief * projection.to_pixel_size(1.0F);
  const int throw_x = whole(1.0F * unit);
  const int throw_y = whole(1.1F * unit);

  const GroundCover& laid = cover;
  for (int y = 0; y < height; ++y) {
    auto* out = reinterpret_cast<QRgb*>(image.scanLine(y));
    const float* rock = laid.rock.row(y);
    const float* hill = laid.hill.row(y);
    const float* field = laid.field.row(y);
    const float* wood = laid.wood.row(y);
    const float* water = laid.water.row(y);
    const float* road = laid.road.row(y);
    const float* crossing = laid.crossing.row(y);
    const float* cursed = laid.cursed.row(y);
    const float* on_map = laid.on_map.row(y);
    const float* heights = laid.height.row(y);
    const float* heights_above = laid.height.row(std::max(0, y - 1));
    const float* heights_below = laid.height.row(std::min(height - 1, y + 1));
    const float* deep = std::as_const(depth).row(y);
    const int lit_y = std::max(0, y - throw_y);
    const float* wood_above = laid.wood.row(lit_y);
    const float* water_above = laid.water.row(lit_y);
    const float* crossing_above = laid.crossing.row(lit_y);
    for (int x = 0; x < width; ++x) {
      if (on_map[x] <= 0.0F) {
        out[x] = 0U;
        continue;
      }
      const int lit_x = std::max(0, x - throw_x);
      const float nx =
          (heights[std::max(0, x - 1)] - heights[std::min(width - 1, x + 1)]) *
          slope_scale;
      const float ny = (heights_above[x] - heights_below[x]) * slope_scale;
      float lit = 0.0F;
      float shaded = 0.0F;
      if (nx != 0.0F || ny != 0.0F) {
        const float light = (nx * k_light_x + ny * k_light_y + k_light_up) /
                                (light_length * std::sqrt(nx * nx + ny * ny + 1.0F)) -
                            flat_light;
        lit = std::clamp(light * 1.25F, 0.0F, k_max_light);
        shaded = std::clamp(-light * 1.15F, 0.0F, k_max_shade);
      }

      Pigment land = grass;
      land.lay(Palette::FIELD, field[x] * 0.70F);
      land.lay(Palette::SUNLIGHT, hill[x] * 0.16F);
      land.lay(Palette::ROCK, rock[x] * 0.85F);
      if (snowy && summit > 1.0F) {
        const float snow =
            std::clamp((heights[x] / summit - k_snow_line) * 6.0F, 0.0F, 1.0F);
        land.lay(Palette::SNOW, snow * rock[x]);
      }
      land.lay(Palette::CURSED, cursed[x] * 0.75F);
      land.lay(Palette::SUNLIGHT, lit);
      land.lay(Palette::SHADOW, shaded);

      const float towards_light = wood_above[lit_x];
      land.lay(Palette::SHADOW, std::max(towards_light - wood[x], 0.0F) * 0.42F);
      if (wood[x] > 0.0F) {
        Pigment canopy = Palette::WOOD;
        canopy.lay(Palette::WOOD_LIT, std::max(wood[x] - towards_light, 0.0F));
        canopy.lay(Palette::SUNLIGHT, lit * 0.6F);
        canopy.lay(Palette::SHADOW, shaded * 0.7F);
        canopy.lay(Palette::CURSED, cursed[x] * 0.45F);
        land.lay(canopy, wood[x]);
      }
      land.lay(Palette::ROAD, road[x] * 0.80F * (1.0F - 0.55F * wood[x]));

      if (water[x] > 0.0F) {
        Pigment sea = Palette::WATER_SHALLOW;
        sea.lay(Palette::WATER_DEEP, std::clamp(deep[x] * 2.0F - 1.0F, 0.0F, 1.0F));
        const float bank = 1.0F - water_above[lit_x];
        sea.lay(Palette::SHADOW, bank * 0.35F);
        const float bridge_above = crossing_above[lit_x];
        sea.lay(Palette::SHADOW, std::max(bridge_above - crossing[x], 0.0F) * 0.45F);
        land.lay(sea, water[x]);
      }
      land.lay(Palette::ROAD, crossing[x]);

      const QRgb paint = land.rgb();
      out[x] = qRgba(qRed(paint),
                     qGreen(paint),
                     qBlue(paint),
                     static_cast<int>(on_map[x] * 255.0F + 0.5F));
    }
  }
}

} // namespace Game::Map::Minimap
