#include "render/ground/map_boundary_fog_renderer.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include "game/map/biome_settings.h"
#include "game/map/bridge_geometry.h"
#include "game/map/terrain.h"
#include "game/map/terrain_erosion.h"
#include "game/map/terrain_features.h"
#include "game/map/terrain_noise.h"
#include "game/map/terrain_service.h"
#include "render/frame/frame_submitter.h"
#include "render/geom/grid_mesh.h"
#include "render/geom/grid_surface.h"
#include "render/ground/terrain_renderer.h"
#include "scene/camera.h"

namespace Render::GL {

namespace {

const QMatrix4x4 k_identity_matrix;

constexpr float k_foothill_tiles = 4.5F;
constexpr float k_apron_clearance_tiles = 0.18F;
constexpr float k_mountain_outer_tiles = 28.0F;
constexpr float k_mountain_peak_tiles = 21.0F;
constexpr float k_mountain_edge_step_tiles = 0.75F;
constexpr float k_gully_width_tiles = 11.0F;
constexpr float k_gully_depth_share = 0.20F;
constexpr int k_mountain_depth_segments = 40;
constexpr int k_mountain_min_side_segments = 12;
constexpr int k_mountain_max_side_segments = 768;

inline auto smoothstep(float edge0, float edge1, float value) -> float {
  if (edge0 == edge1) {
    return value >= edge1 ? 1.0F : 0.0F;
  }
  const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

auto edge_height_at(const Game::Map::TerrainHeightMap* height_map,
                    float world_x,
                    float world_z) -> float {
  if (height_map == nullptr) {
    return 0.0F;
  }
  const int width = height_map->get_width();
  const int height = height_map->get_height();
  const auto& data = height_map->get_height_data();
  if (width <= 0 || height <= 0 ||
      data.size() <
          static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
    return 0.0F;
  }
  const float tile = std::max(height_map->get_tile_size(), 0.0001F);
  const float gx =
      std::clamp(world_x / tile + (static_cast<float>(width) * 0.5F - 0.5F),
                 0.0F,
                 static_cast<float>(width - 1));
  const float gz =
      std::clamp(world_z / tile + (static_cast<float>(height) * 0.5F - 0.5F),
                 0.0F,
                 static_cast<float>(height - 1));
  const int x0 = std::min(static_cast<int>(std::floor(gx)), width - 1);
  const int z0 = std::min(static_cast<int>(std::floor(gz)), height - 1);
  const int x1 = std::min(x0 + 1, width - 1);
  const int z1 = std::min(z0 + 1, height - 1);
  const float tx = gx - static_cast<float>(x0);
  const float tz = gz - static_cast<float>(z0);
  const auto at = [&](int x, int z) {
    return data[static_cast<std::size_t>(z) * static_cast<std::size_t>(width) +
                static_cast<std::size_t>(x)];
  };
  const float h0 = at(x0, z0) * (1.0F - tx) + at(x1, z0) * tx;
  const float h1 = at(x0, z1) * (1.0F - tx) + at(x1, z1) * tx;
  return h0 * (1.0F - tz) + h1 * tz;
}

struct BoundaryMountainConfig {
  float edge_half_width = 0.0F;
  float edge_half_height = 0.0F;
  float foothill = 0.0F;
  float band = 0.0F;
  float tile_size = 1.0F;
  float peak = 0.0F;
  Game::Map::MountainNoiseSettings noise_settings{};
  const Game::Map::TerrainHeightMap* height_map = nullptr;
};

struct BoundaryMountainSample {
  float height = 0.0F;
  float foot = 0.0F;
};

auto resolve_mountain_noise_settings(const Game::Map::TerrainService& terrain_service,
                                     int width,
                                     int height) -> Game::Map::MountainNoiseSettings {
  if (terrain_service.is_initialized()) {
    auto const& biome = terrain_service.biome_settings();
    return {biome.seed == 0U ? 1337U : biome.seed,
            std::clamp(biome.height_noise_frequency, 0.01F, 2.0F),
            4};
  }

  return {static_cast<std::uint32_t>((width * 92821) ^ (height * 68917)) ^ 0x7F4A7C15U,
          0.07F,
          4};
}

auto distance_outside_map(float world_x,
                          float world_z,
                          const BoundaryMountainConfig& config) -> float {
  return std::hypot(std::max(0.0F, std::abs(world_x) - config.edge_half_width),
                    std::max(0.0F, std::abs(world_z) - config.edge_half_height));
}

// The biome's peaks and passes continue round a corner in world space; distance
// from the playable rectangle only controls the foothill transition.
auto horizon_range_height(float world_x,
                          float world_z,
                          const BoundaryMountainConfig& config) -> float {
  const auto& noise = config.noise_settings;
  const float distance = distance_outside_map(world_x, world_z, config);
  const float rise = smoothstep(config.foothill, config.band * 0.82F, distance);
  if (rise <= 0.0F) {
    return 0.0F;
  }

  const int octaves = Game::Map::clamp_noise_octaves(noise.octaves);
  const float warp_frequency = std::clamp(noise.frequency * 0.55F, 0.01F, 1.25F);
  const float warp_strength =
      config.tile_size * (1.8F + 3.2F * std::clamp(distance / config.band, 0.0F, 1.0F));
  const auto warped = [&](float coordinate, std::uint32_t salt) {
    return coordinate + (Game::Map::fbm_noise(world_x * warp_frequency,
                                              world_z * warp_frequency,
                                              noise.seed ^ salt,
                                              std::max(2, octaves - 1)) -
                         0.5F) *
                            warp_strength;
  };
  const float x = warped(world_x, 0x4B1D5A37U);
  const float z = warped(world_z, 0x91E10DA5U);

  const float chain_frequency = std::clamp(noise.frequency * 0.16F, 0.006F, 0.12F);
  const float chain =
      Game::Map::sample_mountain_region(x, z, {noise.seed, chain_frequency, 3});
  const float pass_frequency = std::clamp(chain_frequency * 2.2F, 0.01F, 0.22F);
  const float pass = smoothstep(
      0.60F,
      0.86F,
      Game::Map::fbm_noise(
          x * pass_frequency, z * pass_frequency, noise.seed ^ 0x5D8E123FU, 2));
  const float cluster_frequency = std::clamp(noise.frequency * 0.32F, 0.01F, 0.4F);
  const float crest = smoothstep(
      0.30F,
      0.72F,
      Game::Map::fbm_noise(
          x * cluster_frequency, z * cluster_frequency, noise.seed ^ 0x18D42F7BU, 2));
  return rise * config.peak * (0.18F + 0.82F * crest) * (0.55F + 0.65F * chain) *
         (1.0F - 0.58F * pass);
}

auto horizon_gullies(float world_x,
                     float world_z,
                     float range_height,
                     const BoundaryMountainConfig& config) -> float {
  const float probe = config.tile_size;
  const auto slope_towards = [&](float dx, float dz) {
    return (horizon_range_height(world_x + dx, world_z + dz, config) - range_height) /
           probe;
  };
  const float prominence = range_height / config.peak;
  const float relief = Game::Map::Erosion::gully_relief(
      {.x = world_x / config.tile_size,
       .z = world_z / config.tile_size,
       .gradient_x = slope_towards(probe, 0.0F),
       .gradient_z = slope_towards(0.0F, probe),
       .prominence = std::clamp(prominence * 2.0F - 1.0F, -1.0F, 1.0F)},
      {.widest_cells = k_gully_width_tiles,
       .seed = config.noise_settings.seed ^ 0xA4215F71U});
  return relief * config.peak * k_gully_depth_share *
         smoothstep(0.05F, 0.45F, prominence);
}

auto sample_boundary_mountain(float world_x,
                              float world_z,
                              const BoundaryMountainConfig& config)
    -> BoundaryMountainSample {
  const float tile = config.tile_size;
  // At a sea edge the drawn lake continues beyond the playable grid. Keep the
  // backdrop below its troughs instead of growing foothills through the water.
  if (config.height_map != nullptr) {
    const auto& lakes = config.height_map->get_lakes();
    const float padding = Game::Map::drawn_lake_padding(tile);
    for (const auto& lake : lakes) {
      if (Game::Map::point_in_lake(lake, world_x, world_z, padding)) {
        return {.height = lake.center.y() - Game::Map::k_lake_bed_depth, .foot = 1.0F};
      }
    }
  }
  const float distance = distance_outside_map(world_x, world_z, config);
  const float seam = smoothstep(0.0F, tile * 0.9F, distance);

  const float carry = 1.0F - smoothstep(0.0F, config.foothill * 1.6F, distance);
  const float carried_edge =
      edge_height_at(config.height_map, world_x, world_z) * carry;

  const auto& noise = config.noise_settings;
  const float roll_frequency = std::clamp(noise.frequency * 1.6F, 0.02F, 0.6F);
  const float roll = Game::Map::fbm_noise(
      world_x * roll_frequency, world_z * roll_frequency, noise.seed ^ 0x2C9F51E3U, 3);
  const float foothills =
      std::max((roll - 0.5F) * 2.0F, 0.0F) * tile *
      (0.30F + 1.10F * smoothstep(0.0F, config.foothill, distance)) * seam;

  const float range = horizon_range_height(world_x, world_z, config);
  const float gullies =
      range > 0.0F ? horizon_gullies(world_x, world_z, range, config) : 0.0F;
  return {.height = carried_edge + foothills + k_apron_clearance_tiles * tile * seam +
                    range + gullies,
          .foot = 1.0F -
                  smoothstep(config.foothill * 0.4F, config.foothill * 2.6F, distance)};
}

auto build_boundary_mountain_params(const Game::Map::TerrainService& terrain_service,
                                    float tile_size) -> TerrainChunkParams {
  Game::Map::BiomeSettings biome;
  if (terrain_service.is_initialized()) {
    biome = terrain_service.biome_settings();
  }
  const auto profiles = Game::Map::make_biome_profiles(biome);
  return make_terrain_chunk_params(
      biome, profiles.surface, profiles.climate, tile_size, biome.seed);
}

// Spend the outer quarter of the mesh rows on distant scenery. The shared
// world-space mapping keeps the four corner patches stitched to both sides.
auto extend_backdrop(float coordinate, float half_extent, float band) -> float {
  const float outer = std::max(0.0F, std::abs(coordinate) - half_extent - band * 0.75F);
  const float t = outer / (band * 0.25F);
  constexpr float k_distant_ground_span = CameraDefaults::k_max_rts_distance * 3.0F;
  return coordinate + std::copysign(k_distant_ground_span * t * t, coordinate);
}

// The land around the map as one grid. The map is the hole in its middle; the innermost
// row dips under the map's own ground, so that no gap can open between the two.
class Backdrop {
public:
  using Corner = GridSurface::Corner;
  static constexpr int k_piece = 32;

  explicit Backdrop(const BoundaryMountainConfig& config)
      : m_config(config)
      , m_across(side_segments(config.edge_half_width, config.tile_size))
      , m_down(side_segments(config.edge_half_height, config.tile_size))
      , m_places_x(places(config.edge_half_width, m_across))
      , m_places_z(places(config.edge_half_height, m_down))
      , m_values(m_places_x.size() * m_places_z.size()) {
    for_each_corner([this](const Corner& corner, SurfaceValues& values) {
      const auto [x, z] = place_of(corner);
      if (is_under_the_map(corner)) {
        values = {edge_height_at(m_config.height_map, x, z), 1.0F};
      } else {
        const auto sample = sample_boundary_mountain(x, z, m_config);
        values = {sample.height, sample.foot};
      }
    });
    turn_normals();
    for_each_corner([this](const Corner& corner, SurfaceValues& values) {
      if (is_under_the_map(corner)) {
        values[k_height] -= k_dip_tiles * m_config.tile_size;
      }
    });
  }

  [[nodiscard]] auto mesh() const -> std::unique_ptr<Mesh> {
    GridSurface surface(columns(), rows(), k_piece);
    surface.leave_out({k_depth + 1, k_depth + 1},
                      {k_depth + m_across - 1, k_depth + m_down - 1});
    surface.find_corners([this](const GridSurface::Triangle& triangle) {
      return strays_from_grid(
          triangle,
          1,
          [this](const Corner& corner) { return place_of(corner); },
          [this](const Corner& corner) -> const SurfaceValues& {
            return m_values[index_of(corner)];
          },
          unseen_from_the_map(triangle));
    });
    return make_grid_mesh(surface, columns(), rows(), [this](const Corner& corner) {
      const SurfaceValues& values = m_values[index_of(corner)];
      const auto [x, z] = place_of(corner);
      Vertex vertex{};
      vertex.position = {x, values[k_height], z};
      vertex.normal = {values[k_normal], values[k_normal + 1U], values[k_normal + 2U]};
      vertex.tex_coord = {values[k_foot], 0.0F};
      return vertex;
    });
  }

private:
  static constexpr int k_depth = k_mountain_depth_segments;
  static constexpr float k_dip_tiles = 0.3F;
  static constexpr std::size_t k_height = 0;
  static constexpr std::size_t k_foot = 1;
  static constexpr std::size_t k_normal = 2;

  [[nodiscard]] static auto side_segments(float half_extent, float tile_size) -> int {
    const float step = tile_size * k_mountain_edge_step_tiles;
    return std::clamp(
        static_cast<int>(std::ceil(std::max(half_extent * 2.0F, step) / step)),
        k_mountain_min_side_segments,
        k_mountain_max_side_segments);
  }

  // Where the columns or the rows of the grid are, from one end to the other.
  [[nodiscard]] auto places(float half_extent, int side) const -> std::vector<float> {
    std::vector<float> places;
    const auto depth = static_cast<float>(k_depth);
    for (int i = -k_depth; i <= side + k_depth; ++i) {
      const float along =
          static_cast<float>(std::clamp(i, 0, side)) / static_cast<float>(side);
      const float beyond =
          static_cast<float>(std::min(i, 0) + std::max(i - side, 0)) / depth;
      places.push_back(
          extend_backdrop(half_extent * (along * 2.0F - 1.0F) + beyond * m_config.band,
                          half_extent,
                          m_config.band));
    }
    return places;
  }

  [[nodiscard]] auto columns() const -> int {
    return static_cast<int>(m_places_x.size());
  }
  [[nodiscard]] auto rows() const -> int { return static_cast<int>(m_places_z.size()); }

  [[nodiscard]] auto index_of(const Corner& corner) const -> std::size_t {
    return (static_cast<std::size_t>(corner.row) * m_places_x.size()) +
           static_cast<std::size_t>(corner.column);
  }

  [[nodiscard]] auto place_of(const Corner& corner) const -> std::array<float, 2> {
    return {m_places_x[static_cast<std::size_t>(corner.column)],
            m_places_z[static_cast<std::size_t>(corner.row)]};
  }

  // How many steps a corner lies inside the map's border; negative outside of it.
  [[nodiscard]] auto steps_inside(const Corner& corner) const -> int {
    return std::min({corner.column - k_depth,
                     k_depth + m_across - corner.column,
                     corner.row - k_depth,
                     k_depth + m_down - corner.row});
  }
  [[nodiscard]] auto is_under_the_map(const Corner& corner) const -> bool {
    return steps_inside(corner) > 0;
  }

  // Every corner that is drawn.
  template <typename Visit>
  void for_each_corner(const Visit& visit) {
    for (int row = 0; row < rows(); ++row) {
      for (int column = 0; column < columns(); ++column) {
        const Corner corner{column, row};
        if (steps_inside(corner) > 1) {
          column = columns() - 1 - column;
        } else {
          visit(corner, m_values[index_of(corner)]);
        }
      }
    }
  }

  // A corner faces the way the squares around it face, large ones above all.
  void turn_normals() {
    std::vector<QVector3D> sums(m_values.size());
    const auto point = [this](const Corner& corner) {
      const auto [x, z] = place_of(corner);
      return QVector3D(x, m_values[index_of(corner)][k_height], z);
    };
    for (int row = 0; row + 1 < rows(); ++row) {
      for (int column = 0; column + 1 < columns(); ++column) {
        const Corner corner{column, row};
        const Corner across{column + 1, row};
        const Corner below{column, row + 1};
        const Corner opposite{column + 1, row + 1};
        if (std::min(steps_inside(corner), steps_inside(opposite)) > 0) {
          continue;
        }
        const QVector3D faces = QVector3D::crossProduct(
            point(below) - point(across), point(opposite) - point(corner));
        for (const Corner& of : {corner, across, below, opposite}) {
          sums[index_of(of)] += faces;
        }
      }
    }
    for (std::size_t i = 0; i < sums.size(); ++i) {
      const QVector3D normal = sums[i].normalized();
      for (int axis = 0; axis < 3; ++axis) {
        m_values[i][k_normal + static_cast<std::size_t>(axis)] = normal[axis];
      }
    }
  }

  // Nobody gets closer to this land than the border of the map, so a triangle may be
  // the further off the further out it is: by a third of a pixel, as seen from there.
  [[nodiscard]] auto
  unseen_from_the_map(const GridSurface::Triangle& triangle) const -> SurfaceValues {
    float distance = std::numeric_limits<float>::max();
    for (const Corner& corner : triangle) {
      const auto [x, z] = place_of(corner);
      distance = std::min(distance, distance_outside_map(x, z, m_config));
    }
    return {0.002F + distance * 0.0003F, 0.015F, 0.01F, 0.01F, 0.01F, 1.0F, 1.0F, 1.0F};
  }

  const BoundaryMountainConfig& m_config;
  int m_across;
  int m_down;
  std::vector<float> m_places_x;
  std::vector<float> m_places_z;
  std::vector<SurfaceValues> m_values;
};

} // namespace

void MapBoundaryFogRenderer::configure(int width, int height, float tile_size) {
  m_width = std::max(0, width);
  m_height = std::max(0, height);
  m_tile_size = std::max(0.0001F, tile_size);
  build_mountains();
}

void MapBoundaryFogRenderer::for_each_mesh(const MeshVisitor& visit) const {
  if (m_mesh != nullptr) {
    visit(*m_mesh);
  }
}

void MapBoundaryFogRenderer::submit(FrameSubmitter& renderer,
                                    const DrawResources* resources) {
  if (resources == nullptr || m_mesh == nullptr) {
    return;
  }

  TerrainSurfaceCmd cmd;
  cmd.mesh = m_mesh.get();
  cmd.model = k_identity_matrix;
  cmd.params = build_boundary_mountain_params(world().terrain_or_empty(), m_tile_size);
  cmd.visibility = renderer.visibility_mask();
  cmd.sort_key = 0x0080U;
  cmd.depth_write = true;
  cmd.horizon_dressing = true;
  renderer.terrain_surface(cmd);
}

void MapBoundaryFogRenderer::build_mountains() {
  m_mesh.reset();
  if (m_width <= 0 || m_height <= 0) {
    return;
  }

  const auto& terrain = world().terrain_or_empty();
  const BoundaryMountainConfig mountain_config{
      .edge_half_width = (static_cast<float>(m_width) * 0.5F - 0.5F) * m_tile_size,
      .edge_half_height = (static_cast<float>(m_height) * 0.5F - 0.5F) * m_tile_size,
      .foothill = k_foothill_tiles * m_tile_size,
      .band = k_mountain_outer_tiles * m_tile_size,
      .tile_size = m_tile_size,
      .peak = k_mountain_peak_tiles * m_tile_size,
      .noise_settings = resolve_mountain_noise_settings(terrain, m_width, m_height),
      .height_map = terrain.is_initialized() ? terrain.get_height_map() : nullptr};
  m_mesh = Backdrop(mountain_config).mesh();
}

} // namespace Render::GL
