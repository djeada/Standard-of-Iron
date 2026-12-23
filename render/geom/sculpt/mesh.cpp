#include "render/geom/sculpt/mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <meshoptimizer.h>
#include <span>
#include <utility>
#include <vector>

namespace Render::GL::Sculpt {

namespace {

struct Corner {
  QVector3D position;
  QVector3D normal;
  float openness{1.0F};
};

struct DenseMesh {
  std::vector<Corner> corners;
  std::vector<std::uint32_t> indices;
};

auto slope_of(const Field& solid, const QVector3D& p, float step) -> QVector3D {
  return QVector3D(solid(p + QVector3D(step, 0.0F, 0.0F)) -
                       solid(p - QVector3D(step, 0.0F, 0.0F)),
                   solid(p + QVector3D(0.0F, step, 0.0F)) -
                       solid(p - QVector3D(0.0F, step, 0.0F)),
                   solid(p + QVector3D(0.0F, 0.0F, step)) -
                       solid(p - QVector3D(0.0F, 0.0F, step))) /
         (2.0F * step);
}

// Samples of a solid on a regular lattice. Only the blocks the surface can
// pass through are measured; the rest just know which side they are on.
class Lattice {
public:
  Lattice(const Carving& carving)
      : m_low(carving.low)
      , m_grain(carving.grain) {
    QVector3D const span = carving.high - carving.low;
    m_nx = static_cast<int>(std::ceil(span.x() / m_grain)) + 1;
    m_ny = static_cast<int>(std::ceil(span.y() / m_grain)) + 1;
    m_nz = static_cast<int>(std::ceil(span.z() / m_grain)) + 1;
    m_value.assign(static_cast<std::size_t>(m_nx) * static_cast<std::size_t>(m_ny) *
                       static_cast<std::size_t>(m_nz),
                   k_far);
    measure(carving.solid);
  }

  [[nodiscard]] auto nx() const -> int { return m_nx; }
  [[nodiscard]] auto ny() const -> int { return m_ny; }
  [[nodiscard]] auto nz() const -> int { return m_nz; }

  [[nodiscard]] auto index(int x, int y, int z) const -> std::size_t {
    return static_cast<std::size_t>(x) +
           (static_cast<std::size_t>(m_nx) *
            (static_cast<std::size_t>(y) +
             (static_cast<std::size_t>(m_ny) * static_cast<std::size_t>(z))));
  }

  [[nodiscard]] auto value(int x, int y, int z) const -> float {
    return m_value[index(x, y, z)];
  }

  [[nodiscard]] auto position(float x, float y, float z) const -> QVector3D {
    return m_low + (QVector3D(x, y, z) * m_grain);
  }

private:
  static constexpr int k_block = 8;

  void measure(const Field& solid) {
    std::vector<std::array<int, 3>> near_surface;
    // A carved field is only roughly a distance, so blocks are kept with room
    // to spare rather than exactly to their corner.
    float const reach = 0.87F * static_cast<float>(k_block) * m_grain * 1.8F;
    for (int z = 0; z < m_nz; z += k_block) {
      for (int y = 0; y < m_ny; y += k_block) {
        for (int x = 0; x < m_nx; x += k_block) {
          auto const middle = static_cast<float>(k_block) * 0.5F;
          float const distance = solid(position(static_cast<float>(x) + middle,
                                                static_cast<float>(y) + middle,
                                                static_cast<float>(z) + middle));
          if (std::abs(distance) < reach) {
            near_surface.push_back({x, y, z});
          } else if (distance < 0.0F) {
            each_node(x, y, z, [this](int nx, int ny, int nz) {
              m_value[index(nx, ny, nz)] = -k_far;
            });
          }
        }
      }
    }
    for (auto const& [x, y, z] : near_surface) {
      each_node(x, y, z, [this, &solid](int nx, int ny, int nz) {
        float& value = m_value[index(nx, ny, nz)];
        if (std::abs(value) >= k_far) {
          value = solid(position(
              static_cast<float>(nx), static_cast<float>(ny), static_cast<float>(nz)));
        }
      });
    }
  }

  template <typename Visit>
  void each_node(int x, int y, int z, Visit&& visit) const {
    for (int nz = z; nz <= std::min(z + k_block, m_nz - 1); ++nz) {
      for (int ny = y; ny <= std::min(y + k_block, m_ny - 1); ++ny) {
        for (int nx = x; nx <= std::min(x + k_block, m_nx - 1); ++nx) {
          visit(nx, ny, nz);
        }
      }
    }
  }

  QVector3D m_low;
  float m_grain;
  int m_nx{0};
  int m_ny{0};
  int m_nz{0};
  std::vector<float> m_value;
};

constexpr std::uint32_t k_no_corner = std::numeric_limits<std::uint32_t>::max();

// One corner per lattice cell the surface crosses, in the middle of its
// crossings, then slid onto the surface itself.
auto place_corners(const Lattice& lattice,
                   const Carving& carving,
                   std::vector<Corner>& corners) -> std::vector<std::uint32_t> {
  std::vector<std::uint32_t> corner_of(
      lattice.index(lattice.nx() - 1, lattice.ny() - 1, lattice.nz() - 1) + 1,
      k_no_corner);
  constexpr std::array<std::array<int, 2>, 12> k_edges{{{0, 1},
                                                        {2, 3},
                                                        {4, 5},
                                                        {6, 7},
                                                        {0, 2},
                                                        {1, 3},
                                                        {4, 6},
                                                        {5, 7},
                                                        {0, 4},
                                                        {1, 5},
                                                        {2, 6},
                                                        {3, 7}}};
  for (int z = 0; z + 1 < lattice.nz(); ++z) {
    for (int y = 0; y + 1 < lattice.ny(); ++y) {
      for (int x = 0; x + 1 < lattice.nx(); ++x) {
        std::array<float, 8> value{};
        int inside = 0;
        for (int c = 0; c < 8; ++c) {
          value[static_cast<std::size_t>(c)] =
              lattice.value(x + (c & 1), y + ((c >> 1) & 1), z + ((c >> 2) & 1));
          inside += value[static_cast<std::size_t>(c)] < 0.0F ? 1 : 0;
        }
        if (inside == 0 || inside == 8) {
          continue;
        }
        QVector3D sum;
        int crossings = 0;
        for (auto const& [a, b] : k_edges) {
          float const va = value[static_cast<std::size_t>(a)];
          float const vb = value[static_cast<std::size_t>(b)];
          if ((va < 0.0F) == (vb < 0.0F)) {
            continue;
          }
          float const t = std::clamp(va / (va - vb), 0.0F, 1.0F);
          auto const at = [](int c) {
            return QVector3D(static_cast<float>(c & 1),
                             static_cast<float>((c >> 1) & 1),
                             static_cast<float>((c >> 2) & 1));
          };
          sum += at(a) + ((at(b) - at(a)) * t);
          ++crossings;
        }
        sum /= static_cast<float>(crossings);
        Corner corner;
        corner.position = lattice.position(static_cast<float>(x) + sum.x(),
                                           static_cast<float>(y) + sum.y(),
                                           static_cast<float>(z) + sum.z());
        for (int pass = 0; pass < 2; ++pass) {
          QVector3D const slope =
              slope_of(carving.solid, corner.position, carving.grain * 0.4F);
          float const steepness = std::max(length_of(slope), 0.4F);
          float const slide =
              std::clamp(carving.solid(corner.position) / (steepness * steepness),
                         -0.35F * carving.grain,
                         0.35F * carving.grain);
          corner.position -= slope * slide;
        }
        corner.normal =
            unit(slope_of(carving.solid, corner.position, carving.grain * 0.45F));
        corner_of[lattice.index(x, y, z)] = static_cast<std::uint32_t>(corners.size());
        corners.push_back(corner);
      }
    }
  }
  return corner_of;
}

void add_quad(DenseMesh& mesh,
              std::uint32_t a,
              std::uint32_t b,
              std::uint32_t c,
              std::uint32_t d) {
  auto const& at = mesh.corners;
  // Split along the diagonal whose ends face the same way.
  float const ac = QVector3D::dotProduct(at[a].normal, at[c].normal);
  float const bd = QVector3D::dotProduct(at[b].normal, at[d].normal);
  if (ac >= bd) {
    mesh.indices.insert(mesh.indices.end(), {a, b, c, a, c, d});
  } else {
    mesh.indices.insert(mesh.indices.end(), {b, c, d, b, d, a});
  }
}

auto polygonise(const Carving& carving) -> DenseMesh {
  Lattice const lattice(carving);
  DenseMesh mesh;
  auto const corner_of = place_corners(lattice, carving, mesh.corners);
  auto const cell = [&](int x, int y, int z) {
    return corner_of[lattice.index(x, y, z)];
  };
  for (int z = 1; z + 1 < lattice.nz(); ++z) {
    for (int y = 1; y + 1 < lattice.ny(); ++y) {
      for (int x = 1; x + 1 < lattice.nx(); ++x) {
        bool const here = lattice.value(x, y, z) < 0.0F;
        auto const face = [&](bool there,
                              std::uint32_t a,
                              std::uint32_t b,
                              std::uint32_t c,
                              std::uint32_t d) {
          if (here == there || a == k_no_corner || b == k_no_corner ||
              c == k_no_corner || d == k_no_corner) {
            return;
          }
          if (here) {
            add_quad(mesh, a, b, c, d);
          } else {
            add_quad(mesh, d, c, b, a);
          }
        };
        face(lattice.value(x + 1, y, z) < 0.0F,
             cell(x, y - 1, z - 1),
             cell(x, y, z - 1),
             cell(x, y, z),
             cell(x, y - 1, z));
        face(lattice.value(x, y + 1, z) < 0.0F,
             cell(x - 1, y, z - 1),
             cell(x - 1, y, z),
             cell(x, y, z),
             cell(x, y, z - 1));
        face(lattice.value(x, y, z + 1) < 0.0F,
             cell(x - 1, y - 1, z),
             cell(x, y - 1, z),
             cell(x, y, z),
             cell(x - 1, y, z));
      }
    }
  }
  return mesh;
}

// Leaves out triangles that lie well inside the rest of the monument.
void drop_buried(DenseMesh& mesh, const Carving& carving, const Field& everything) {
  std::vector<bool> buried(mesh.corners.size());
  for (std::size_t i = 0; i < mesh.corners.size(); ++i) {
    buried[i] = everything(mesh.corners[i].position) < -1.4F * carving.grain;
  }
  std::vector<std::uint32_t> kept;
  kept.reserve(mesh.indices.size());
  for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    if (buried[mesh.indices[i]] && buried[mesh.indices[i + 1]] &&
        buried[mesh.indices[i + 2]]) {
      continue;
    }
    kept.insert(kept.end(),
                mesh.indices.begin() + static_cast<std::ptrdiff_t>(i),
                mesh.indices.begin() + static_cast<std::ptrdiff_t>(i + 3));
  }
  mesh.indices = std::move(kept);
}

void thin_out(DenseMesh& mesh, int triangles) {
  std::size_t const target = static_cast<std::size_t>(triangles) * 3U;
  if (mesh.indices.size() <= target) {
    return;
  }
  // Shade counts as much as shape: a crevice that loses its corners smears dirt
  // across the whole wall.
  constexpr std::array<float, 4> k_weight{0.35F, 0.35F, 0.35F, 0.22F};
  std::vector<std::uint32_t> reduced(mesh.indices.size());
  float error = 0.0F;
  std::size_t const count = meshopt_simplifyWithAttributes(
      reduced.data(),
      mesh.indices.data(),
      mesh.indices.size(),
      reinterpret_cast<const float*>(mesh.corners.data()),
      mesh.corners.size(),
      sizeof(Corner),
      reinterpret_cast<const float*>(&mesh.corners.front().normal),
      sizeof(Corner),
      k_weight.data(),
      k_weight.size(),
      nullptr,
      target,
      0.2F,
      0,
      &error);
  reduced.resize(count);
  mesh.indices = std::move(reduced);
}

} // namespace

auto tagged_normal(const QVector3D& normal,
                   Material material,
                   float openness) -> QVector3D {
  return unit(normal) * (static_cast<float>(material) + 0.5F +
                         (0.5F * std::clamp(openness, 0.0F, 1.0F)));
}

auto all_of(std::span<const Carving> carvings) -> Field {
  // Nothing further away than this can shade a spot.
  constexpr float k_near = 0.18F;
  return [carvings](const QVector3D& p) {
    float nearest = k_far;
    for (Carving const& part : carvings) {
      QVector3D const below = part.low - p;
      QVector3D const above = p - part.high;
      float const gap = length_of({std::max({below.x(), above.x(), 0.0F}),
                                   std::max({below.y(), above.y(), 0.0F}),
                                   std::max({below.z(), above.z(), 0.0F})});
      // Inside a box its solid always counts: it says how deep a spot is buried.
      if (gap <= 0.0F || gap < nearest) {
        nearest = std::min(nearest, gap > k_near ? gap : part.solid(p));
      }
    }
    return nearest;
  };
}

auto on_ground(Field solid) -> Field {
  return [solid = std::move(solid)](const QVector3D& p) {
    return std::min(solid(p), p.y());
  };
}

auto openness(const Field& everything,
              const QVector3D& position,
              const QVector3D& normal) -> float {
  // Eleven cones: straight out, five leaning a little and five leaning far.
  constexpr int k_ring = 5;
  constexpr float k_spread = 0.42F;
  Pose const at = facing(position,
                         normal,
                         std::abs(normal.y()) < 0.9F ? QVector3D(0.0F, 1.0F, 0.0F)
                                                     : QVector3D(1.0F, 0.0F, 0.0F));
  auto const reach_of = [&](const QVector3D& direction) {
    float clear = 1.0F;
    float distance = 0.016F;
    for (int step = 0; step < 6; ++step) {
      float const room =
          everything(position + (normal * 0.004F) + (direction * distance));
      clear = std::min(clear, 0.5F + (0.5F * room / (distance * k_spread)));
      if (clear <= 0.0F) {
        return 0.0F;
      }
      distance *= 1.85F;
    }
    return clear;
  };
  float open = reach_of(normal);
  float weight = 1.0F;
  for (int i = 0; i < k_ring; ++i) {
    float const turn = 6.2831853F * static_cast<float>(i) / static_cast<float>(k_ring);
    float const shift = turn + 0.6283F;
    QVector3D const leaning = unit((at.x * 0.80F) + (at.y * (0.60F * std::cos(turn))) +
                                   (at.z * (0.60F * std::sin(turn))));
    QVector3D const low = unit((at.x * 0.36F) + (at.y * (0.93F * std::cos(shift))) +
                               (at.z * (0.93F * std::sin(shift))));
    open += (0.80F * reach_of(leaning)) + (0.45F * reach_of(low));
    weight += 1.25F;
  }
  open /= weight;

  // Bending: a ridge catches light and rubs clean, a groove keeps its dirt.
  constexpr float k_step = 0.012F;
  float const here = everything(position);
  float bending = -6.0F * here;
  for (QVector3D const& axis : {QVector3D(k_step, 0.0F, 0.0F),
                                QVector3D(0.0F, k_step, 0.0F),
                                QVector3D(0.0F, 0.0F, k_step)}) {
    bending += everything(position + axis) + everything(position - axis);
  }
  bending = std::clamp(bending / (k_step * k_step) * 0.016F, -1.0F, 1.0F);
  return std::clamp((open * (0.80F + (0.20F * std::max(bending, 0.0F)))) +
                        (0.22F * std::min(bending, 0.0F)),
                    0.0F,
                    1.0F);
}

void carve(Mesh& mesh, const Carving& carving, const Field& everything) {
  if (carving.triangles <= 0) {
    return;
  }
  DenseMesh dense = polygonise(carving);
  drop_buried(dense, carving, everything);
  for (Corner& corner : dense.corners) {
    corner.openness =
        std::max(carving.least, openness(everything, corner.position, corner.normal));
  }
  thin_out(dense, carving.triangles);

  std::vector<std::uint32_t> ordered(dense.indices.size());
  meshopt_optimizeVertexCache(
      ordered.data(), dense.indices.data(), dense.indices.size(), dense.corners.size());

  std::vector<std::uint32_t> place(dense.corners.size(), k_no_corner);
  for (std::uint32_t const index : ordered) {
    if (place[index] == k_no_corner) {
      Corner const& corner = dense.corners[index];
      place[index] = static_cast<std::uint32_t>(mesh.vertices.size());
      mesh.vertices.emplace_back(
          corner.position,
          tagged_normal(corner.normal, carving.material, corner.openness));
    }
    mesh.indices.push_back(static_cast<std::uint16_t>(place[index]));
  }
}

void carve_all(Mesh& mesh, std::span<const Carving> carvings, const Field& everything) {
  for (Carving const& carving : carvings) {
    carve(mesh, carving, everything);
  }
}

void weather(Mesh& mesh,
             std::size_t first,
             Material material,
             const Field& everything,
             float least) {
  for (std::size_t i = first; i < mesh.vertices.size(); ++i) {
    auto& [position, normal] = mesh.vertices[i];
    normal = tagged_normal(
        normal, material, std::max(least, openness(everything, position, normal)));
  }
}

} // namespace Render::GL::Sculpt
