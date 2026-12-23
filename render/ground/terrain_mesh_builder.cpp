#include "render/ground/terrain_mesh_builder.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <vector>

#include "game/map/terrain_surface.h"
#include "render/geom/grid_mesh.h"
#include "render/geom/grid_surface.h"
#include "render/ground/terrain_vertex_masks.h"

namespace {

inline auto linstep(float a, float b, float x) -> float {
  return std::clamp((x - a) / std::max(1e-6F, (b - a)), 0.0F, 1.0F);
}
inline auto smooth(float a, float b, float x) -> float {
  float const t = linstep(a, b, x);
  return t * t * (3.0F - 2.0F * t);
}

// How far off the ground a triangle may be: metres of height, then how the ground is
// turned, then the shares it is painted by. No picture shows any of it.
constexpr Render::GL::SurfaceValues k_unseen{
    0.002F, 0.008F, 0.008F, 0.008F, 0.015F, 0.015F, 0.02F, 0.02F};

} // namespace

namespace Render::Ground {

using Render::GL::GridSurface;
using Render::GL::Mesh;
using Render::GL::Vertex;

TerrainMeshBuilder::TerrainMeshBuilder(const TerrainMeshInput& input)
    : m_width(input.width)
    , m_height(input.height)
    , m_tile_size(input.tile_size)
    , m_height_data(input.heights)
    , m_terrain_types(input.terrain_types)
    , m_hill_entrances(input.hill_entrances) {
}

auto TerrainMeshBuilder::compute_hill_entry_weights() const -> std::vector<float> {
  const std::vector<float>& height_data = m_height_data;
  std::vector<float> entry_weight;
  if (!m_hill_entrances.empty() && m_hill_entrances.size() == height_data.size()) {
    constexpr int k_entry_radius = 4;
    entry_weight.assign(height_data.size(), 0.0F);
    for (int z = 0; z < m_height; ++z) {
      for (int x = 0; x < m_width; ++x) {
        int const idx = z * m_width + x;
        if (m_terrain_types[idx] != Game::Map::TerrainType::Hill) {
          continue;
        }
        auto min_dist = float(k_entry_radius + 1);
        for (int dz = -k_entry_radius; dz <= k_entry_radius; ++dz) {
          int const nz = z + dz;
          if (nz < 0 || nz >= m_height) {
            continue;
          }
          for (int dx = -k_entry_radius; dx <= k_entry_radius; ++dx) {
            int const nx = x + dx;
            if (nx < 0 || nx >= m_width) {
              continue;
            }
            int const n_idx = nz * m_width + nx;
            if (!m_hill_entrances[n_idx]) {
              continue;
            }
            float const dist = std::sqrt(float(dx * dx + dz * dz));
            min_dist = std::min(min_dist, dist);
          }
        }
        if (min_dist <= k_entry_radius) {
          float const t = 1.0F - (min_dist / float(k_entry_radius));
          entry_weight[idx] = t * t;
        }
      }
    }
  }
  return entry_weight;
}

auto TerrainMeshBuilder::compute_feature_foot_weights() const -> std::vector<float> {
  constexpr int k_feature_foot_radius = 5;
  constexpr float k_height_edge_threshold = 0.035F;
  const auto width = static_cast<std::size_t>(m_width);
  const auto height = static_cast<std::size_t>(m_height);
  std::vector<float> feature_foot_weight(width * height, 0.0F);

  std::vector<std::uint8_t> is_feature(width * height, 0U);
  for (std::size_t i = 0; i < std::min(is_feature.size(), m_terrain_types.size());
       ++i) {
    is_feature[i] = m_terrain_types[i] == Game::Map::TerrainType::Hill ||
                            m_terrain_types[i] == Game::Map::TerrainType::Mountain
                        ? 1U
                        : 0U;
  }
  // How many cells of a feature there are above and to the left of each cell. That
  // tells how many are in a square, and most squares have none or nothing else.
  std::vector<int> counted((width + 1U) * (height + 1U), 0);
  for (std::size_t z = 0; z < height; ++z) {
    int in_row = 0;
    for (std::size_t x = 0; x < width; ++x) {
      in_row += is_feature[z * width + x];
      counted[(z + 1U) * (width + 1U) + x + 1U] =
          counted[z * (width + 1U) + x + 1U] + in_row;
    }
  }
  const auto count_up_to = [&](int x, int z) {
    return counted[static_cast<std::size_t>(z) * (width + 1U) +
                   static_cast<std::size_t>(x)];
  };

  for (int z = 0; z < m_height; ++z) {
    const int top = std::max(z - k_feature_foot_radius, 0);
    const int bottom = std::min(z + k_feature_foot_radius, m_height - 1);
    for (int x = 0; x < m_width; ++x) {
      const int left = std::max(x - k_feature_foot_radius, 0);
      const int right = std::min(x + k_feature_foot_radius, m_width - 1);
      const int features = count_up_to(right + 1, bottom + 1) -
                           count_up_to(left, bottom + 1) - count_up_to(right + 1, top) +
                           count_up_to(left, top);
      if (features == 0 || features == (right - left + 1) * (bottom - top + 1)) {
        continue;
      }
      int const idx = z * m_width + x;
      auto min_dist = float(k_feature_foot_radius + 1);
      float max_height_delta = 0.0F;
      for (int nz = top; nz <= bottom; ++nz) {
        for (int nx = left; nx <= right; ++nx) {
          int const dx = nx - x;
          int const dz = nz - z;
          if (dx * dx + dz * dz > k_feature_foot_radius * k_feature_foot_radius) {
            continue;
          }
          int const n_idx = nz * m_width + nx;
          if (is_feature[n_idx] != is_feature[idx]) {
            min_dist = std::min(min_dist, std::sqrt(float(dx * dx + dz * dz)));
          }
          max_height_delta = std::max(
              max_height_delta, std::abs(m_height_data[n_idx] - m_height_data[idx]));
        }
      }
      if (min_dist > float(k_feature_foot_radius)) {
        continue;
      }
      float const boundary_t = 1.0F - (min_dist / float(k_feature_foot_radius));
      float const height_edge_t =
          smooth(0.0F,
                 k_height_edge_threshold * float(k_feature_foot_radius),
                 max_height_delta);
      float const foot = boundary_t * boundary_t * (3.0F - 2.0F * boundary_t);
      feature_foot_weight[idx] =
          std::clamp(foot * (0.35F + 0.65F * height_edge_t), 0.0F, 1.0F);
    }
  }

  return feature_foot_weight;
}

void TerrainMeshBuilder::smooth_terrain_normals(
    const std::vector<QVector3D>& face_normals,
    std::vector<QVector3D>& normals,
    float min_height,
    float height_range) const {
  const std::vector<float>& height_data = m_height_data;
  std::vector<QVector3D> filtered = normals;
  auto get_n = [&](int x, int z) -> QVector3D& {
    return normals[z * m_width + x];
  };

  for (int z = 1; z < m_height - 1; ++z) {
    for (int x = 1; x < m_width - 1; ++x) {
      const int idx = z * m_width + x;
      const float h0 = height_data[idx];
      const float nh = (h0 - min_height) / height_range;

      const float h_l = height_data[z * m_width + (x - 1)];
      const float h_r = height_data[z * m_width + (x + 1)];
      const float h_d = height_data[(z - 1) * m_width + x];
      const float h_u = height_data[(z + 1) * m_width + x];
      const float avg_nbr = 0.25F * (h_l + h_r + h_d + h_u);
      const float convexity = h0 - avg_nbr;

      const QVector3D n0 = normals[idx];
      const float slope = 1.0F - std::clamp(n0.y(), 0.0F, 1.0F);

      const float ridge_s = smooth(0.35F, 0.70F, slope);
      const float ridge_c = smooth(-0.02F, 0.18F, convexity);
      const float ridge_factor =
          std::clamp(0.5F * ridge_s + 0.5F * ridge_c, 0.0F, 1.0F);
      const float base_boost = 0.6F * (1.0F - nh);

      QVector3D acc(0, 0, 0);
      float wsum = 0.0F;
      for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
          const int nx = x + dx;
          const int nz = z + dz;
          const int n_idx = nz * m_width + nx;

          const float dh = std::abs(height_data[n_idx] - h0);
          const QVector3D nn = get_n(nx, nz);
          const float ndot = std::max(0.0F, QVector3D::dotProduct(n0, nn));

          const float w_h = 1.0F / (1.0F + 2.0F * dh);
          const float ndot4 = (ndot * ndot) * (ndot * ndot);
          const float w_n = ndot4 * ndot4;
          const float w_b = 1.0F + base_boost;
          const float w_r = 1.0F - ridge_factor * 0.85F;

          const float w = w_h * w_n * w_b * w_r;
          acc += nn * w;
          wsum += w;
        }
      }

      QVector3D n_filtered = (wsum > 0.0F) ? (acc / wsum) : n0;
      n_filtered.normalize();

      const QVector3D n_orig = face_normals[idx];
      const QVector3D n_final =
          (ridge_factor > 0.0F)
              ? (n_filtered * (1.0F - ridge_factor) + n_orig * ridge_factor)
              : n_filtered;

      filtered[idx] = n_final.normalized();
    }
  }
  normals.swap(filtered);
}

// The ground as a grid of half cells. Most cells are drawn in two triangles. Those of
// mountains, at the foot of a hill and at its entrances are drawn in eight, so that
// they have points of their own halfway along their sides and in the middle.
class TerrainMeshBuilder::Ground {
public:
  using Corner = GridSurface::Corner;

  explicit Ground(const TerrainMeshBuilder& map)
      : m_map(map)
      , m_foot(map.compute_feature_foot_weights())
      , m_entry(map.compute_hill_entry_weights())
      , m_landform(
            compute_landform_weights(map.m_terrain_types, map.m_width, map.m_height)) {
    const auto [low, high] =
        std::minmax_element(map.m_height_data.begin(), map.m_height_data.end());
    std::vector<QVector3D> turned(map.m_height_data.size());
    for (std::size_t i = 0; i < turned.size(); ++i) {
      const auto at = static_cast<int>(i);
      turned[i] = normal_at(static_cast<float>(at % map.m_width),
                            static_cast<float>(at / map.m_width));
    }
    std::vector<QVector3D> normals = turned;
    map.smooth_terrain_normals(turned, normals, *low, std::max(1e-4F, *high - *low));

    m_points.resize(turned.size());
    for (std::size_t i = 0; i < m_points.size(); ++i) {
      m_points[i] = {map.m_height_data[i],
                     normals[i].x(),
                     normals[i].y(),
                     normals[i].z(),
                     m_foot[i],
                     m_entry.empty() ? 0.0F : m_entry[i],
                     as_stored(m_landform.hill[i]),
                     as_stored(m_landform.mountain[i])};
    }
  }

  [[nodiscard]] auto columns() const -> int { return (m_map.m_width * 2) - 1; }
  [[nodiscard]] auto rows() const -> int { return (m_map.m_height * 2) - 1; }

  [[nodiscard]] auto is_too_far(const GridSurface::Triangle& triangle) const -> bool {
    const auto& [a, b, c] = triangle;
    if (std::max(std::abs(a.column - b.column), std::abs(a.row - b.row)) > 2) {
      return Render::GL::strays_from_grid(
          triangle,
          2,
          [](const Corner& corner) {
            return std::array<float, 2>{static_cast<float>(corner.column),
                                        static_cast<float>(corner.row)};
          },
          [this](const Corner& corner) -> const Point& {
            return cell_corner(corner.column / 2, corner.row / 2);
          },
          k_unseen);
    }
    // Within a cell there is nothing but the middle of its longest side to miss.
    const Point drawn = halfway(point_at(a), point_at(b));
    const Point there = point_at({(a.column + b.column) / 2, (a.row + b.row) / 2});
    for (std::size_t i = 0; i < drawn.size(); ++i) {
      if (std::abs(drawn[i] - there[i]) > k_unseen[i]) {
        return true;
      }
    }
    return false;
  }

  [[nodiscard]] auto vertex_at(const Corner& corner) const -> Vertex {
    const Point point = point_at(corner);
    Vertex vertex{};
    const auto place = [this](int step, int steps) {
      return (static_cast<float>(step) - static_cast<float>(steps - 1) * 0.5F) * 0.5F *
             m_map.m_tile_size;
    };
    vertex.position = {
        place(corner.column, columns()), point[k_height], place(corner.row, rows())};
    vertex.normal = {point[k_normal], point[k_normal + 1U], point[k_normal + 2U]};
    vertex.tex_coord = {point[k_foot],
                        pack_entry_and_landform(point[k_landform],
                                                point[k_landform + 1U],
                                                point[k_landform + 2U])};
    return vertex;
  }

private:
  // What the ground is like in one point: all that its shader gets to know.
  using Point = Render::GL::SurfaceValues;
  static constexpr std::size_t k_height = 0;
  static constexpr std::size_t k_normal = 1;
  static constexpr std::size_t k_foot = 4;
  // How much of an entrance, of a hill and of a mountain it is.
  static constexpr std::size_t k_landform = 5;

  [[nodiscard]] static auto as_stored(float landform) -> float {
    return std::round(std::clamp(landform, 0.0F, 1.0F) * k_landform_levels) /
           k_landform_levels;
  }

  [[nodiscard]] static auto halfway(const Point& a, const Point& b) -> Point {
    Point point{};
    for (std::size_t i = 0; i < point.size(); ++i) {
      point[i] = (a[i] + b[i]) * 0.5F;
    }
    return point;
  }

  [[nodiscard]] auto index_of(int x, int z) const -> std::size_t {
    return (static_cast<std::size_t>(z) * static_cast<std::size_t>(m_map.m_width)) +
           static_cast<std::size_t>(x);
  }

  [[nodiscard]] auto cell_corner(int x, int z) const -> const Point& {
    return m_points[index_of(x, z)];
  }

  [[nodiscard]] auto point_at(const Corner& corner) const -> Point {
    const int x = corner.column / 2;
    const int z = corner.row / 2;
    const bool between_x = corner.column % 2 != 0;
    const bool between_z = corner.row % 2 != 0;
    if (!between_x && !between_z) {
      return cell_corner(x, z);
    }
    // The cells it belongs to: one if it is in the middle, two if it is on a side.
    if (is_drawn_fine(x, z) || (!between_x && is_drawn_fine(x - 1, z)) ||
        (!between_z && is_drawn_fine(x, z - 1))) {
      return point_within(static_cast<float>(corner.column) * 0.5F,
                          static_cast<float>(corner.row) * 0.5F);
    }
    if (!between_z) {
      return halfway(cell_corner(x, z), cell_corner(x + 1, z));
    }
    if (!between_x) {
      return halfway(cell_corner(x, z), cell_corner(x, z + 1));
    }
    return Game::Map::quad_splits_along_rising_diagonal(
               cell_corner(x, z)[k_height],
               cell_corner(x + 1, z)[k_height],
               cell_corner(x, z + 1)[k_height],
               cell_corner(x + 1, z + 1)[k_height])
               ? halfway(cell_corner(x, z), cell_corner(x + 1, z + 1))
               : halfway(cell_corner(x + 1, z), cell_corner(x, z + 1));
  }

  [[nodiscard]] auto is_drawn_fine(int x, int z) const -> bool {
    if (x < 0 || z < 0 || x >= m_map.m_width - 1 || z >= m_map.m_height - 1) {
      return false;
    }
    bool hill = false;
    float entry = 0.0F;
    float foot = 0.0F;
    for (const std::size_t index : {index_of(x, z),
                                    index_of(x + 1, z),
                                    index_of(x, z + 1),
                                    index_of(x + 1, z + 1)}) {
      if (m_map.m_terrain_types[index] == Game::Map::TerrainType::Mountain) {
        return true;
      }
      hill |= m_map.m_terrain_types[index] == Game::Map::TerrainType::Hill;
      entry += 0.25F * m_points[index][k_landform];
      foot += 0.25F * m_points[index][k_foot];
    }
    return hill && (entry > 0.20F || foot > 0.16F);
  }

  [[nodiscard]] auto point_within(float gx, float gz) const -> Point {
    const auto share = [&](const std::vector<float>& field) {
      return sample_grid_bilinear(field, m_map.m_width, m_map.m_height, gx, gz);
    };
    const QVector3D normal = normal_at(gx, gz);
    return {height_at(gx, gz),
            normal.x(),
            normal.y(),
            normal.z(),
            share(m_foot),
            share(m_entry),
            as_stored(share(m_landform.hill)),
            as_stored(share(m_landform.mountain))};
  }

  [[nodiscard]] auto height_at(float gx, float gz) const -> float {
    return Game::Map::sample_triangulated_height(
        m_map.m_height_data.data(), m_map.m_width, m_map.m_height, gx, gz);
  }

  [[nodiscard]] auto normal_at(float gx, float gz) const -> QVector3D {
    const auto last_x = static_cast<float>(m_map.m_width - 1);
    const auto last_z = static_cast<float>(m_map.m_height - 1);
    const float across = height_at(std::clamp(gx + 1.0F, 0.0F, last_x), gz) -
                         height_at(std::clamp(gx - 1.0F, 0.0F, last_x), gz);
    const float down = height_at(gx, std::clamp(gz + 1.0F, 0.0F, last_z)) -
                       height_at(gx, std::clamp(gz - 1.0F, 0.0F, last_z));
    return QVector3D(-across, 2.0F * m_map.m_tile_size, -down).normalized();
  }

  const TerrainMeshBuilder& m_map;
  std::vector<float> m_foot;
  std::vector<float> m_entry;
  LandformWeights m_landform;
  std::vector<Point> m_points;
};

auto TerrainMeshBuilder::build() const -> std::unique_ptr<Mesh> {
  if (m_width < 2 || m_height < 2 || m_height_data.empty()) {
    return nullptr;
  }
  const Ground ground(*this);
  GridSurface surface(ground.columns(), ground.rows(), k_piece_cells * 2);
  surface.find_corners([&ground](const GridSurface::Triangle& triangle) {
    return ground.is_too_far(triangle);
  });
  return Render::GL::make_grid_mesh(
      surface, ground.columns(), ground.rows(), [&ground](const auto& corner) {
        return ground.vertex_at(corner);
      });
}

} // namespace Render::Ground
