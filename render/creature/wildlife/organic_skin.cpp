#include "render/creature/wildlife/organic_skin.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <utility>

namespace Render::Wildlife {

namespace {

using Render::Creature::Quadruped::CustomMeshNode;
using Render::Creature::Quadruped::MeshNode;
using Render::GL::Vertex;

constexpr int k_block = 4;
constexpr int k_projection_steps = 3;

auto scaled(const QVector3D& v, const QVector3D& s) -> QVector3D {
  return {v.x() / s.x(), v.y() / s.y(), v.z() / s.z()};
}

auto distance_to(const Flesh& piece, const QVector3D& point) -> float {
  QVector3D const p = scaled(point - piece.a, piece.squash);
  QVector3D const axis = scaled(piece.b - piece.a, piece.squash);
  float const length_sq = axis.lengthSquared();
  float const t =
      length_sq > 1.0e-10F
          ? std::clamp(QVector3D::dotProduct(p, axis) / length_sq, 0.0F, 1.0F)
          : 0.0F;
  float const radius = piece.radius_a + ((piece.radius_b - piece.radius_a) * t);
  float const shrink = std::min({piece.squash.x(), piece.squash.y(), piece.squash.z()});
  return ((p - (axis * t)).length() - radius) * shrink;
}

class Field {
public:
  explicit Field(const SkinRecipe& recipe)
      : m_recipe(recipe) {}

  [[nodiscard]] auto operator()(const QVector3D& point) const -> float {
    float merged = std::numeric_limits<float>::max();
    float fluff = 0.0F;
    for (const Flesh& piece : m_recipe.flesh) {
      float const d = distance_to(piece, point);
      float const gap = std::fabs(d - merged);
      float const overlap = std::max(piece.blend - gap, 0.0F) / piece.blend;
      if (d < merged) {
        fluff += (piece.fluff - fluff) * (1.0F - (0.5F * overlap));
      } else {
        fluff += (piece.fluff - fluff) * (0.5F * overlap);
      }
      merged = std::min(d, merged) - (overlap * overlap * piece.blend * 0.25F);
    }
    if (fluff > 1.0e-4F && m_recipe.coat && std::fabs(merged) < 0.12F) {
      merged -= fluff * m_recipe.coat(point);
    }
    return merged;
  }

  [[nodiscard]] auto normal(const QVector3D& p) const -> QVector3D {
    float const h = m_recipe.cell * 0.35F;
    QVector3D const g((*this)(p + QVector3D(h, 0, 0)) - (*this)(p - QVector3D(h, 0, 0)),
                      (*this)(p + QVector3D(0, h, 0)) - (*this)(p - QVector3D(0, h, 0)),
                      (*this)(p + QVector3D(0, 0, h)) -
                          (*this)(p - QVector3D(0, 0, h)));
    return g.lengthSquared() > 1.0e-14F ? g.normalized() : QVector3D(0, 1, 0);
  }

  void skin(Vertex& vertex, const QVector3D& point) const {
    std::array<float, k_bone_count> share{};
    float nearest = std::numeric_limits<float>::max();
    for (const Flesh& piece : m_recipe.flesh) {
      nearest = std::min(nearest, distance_to(piece, point));
    }
    for (const Flesh& piece : m_recipe.flesh) {
      float const away =
          (distance_to(piece, point) - nearest) / m_recipe.weight_softness;
      auto& slot = share[static_cast<std::size_t>(piece.bone)];
      slot = std::max(slot, std::exp(-away));
    }
    float total = 0.0F;
    for (std::size_t slot = 0; slot < 4U; ++slot) {
      auto const best = std::max_element(share.begin(), share.end());
      vertex.bone_indices[slot] = static_cast<std::uint8_t>(best - share.begin());
      vertex.bone_weights[slot] = *best > 0.02F ? *best : 0.0F;
      total += vertex.bone_weights[slot];
      *best = 0.0F;
    }
    for (float& weight : vertex.bone_weights) {
      weight /= total;
    }
  }

  [[nodiscard]] auto role(const QVector3D& point) const -> std::uint8_t {
    float nearest = std::numeric_limits<float>::max();
    std::uint8_t role = 1U;
    for (const Flesh& piece : m_recipe.flesh) {
      float const d = distance_to(piece, point);
      if (d < nearest) {
        nearest = d;
        role = piece.role;
      }
    }
    return role;
  }

private:
  const SkinRecipe& m_recipe;
};

struct Grid {
  QVector3D origin{};
  float cell{0.02F};
  int nx{0};
  int ny{0};
  int nz{0};
  std::vector<float> value{};

  [[nodiscard]] auto at(int x, int y, int z) const -> std::size_t {
    return (static_cast<std::size_t>((z * ny) + y) * static_cast<std::size_t>(nx)) +
           static_cast<std::size_t>(x);
  }
  [[nodiscard]] auto point(int x, int y, int z) const -> QVector3D {
    return origin + (QVector3D(static_cast<float>(x),
                               static_cast<float>(y),
                               static_cast<float>(z)) *
                     cell);
  }
};

auto sample_field(const SkinRecipe& recipe, const Field& field) -> Grid {
  QVector3D low(1.0e9F, 1.0e9F, 1.0e9F);
  QVector3D high = -low;
  for (const Flesh& piece : recipe.flesh) {
    float const reach =
        std::max(piece.radius_a, piece.radius_b) *
            std::max({piece.squash.x(), piece.squash.y(), piece.squash.z()}) +
        piece.fluff + piece.blend;
    for (const QVector3D& end : {piece.a, piece.b}) {
      for (int axis = 0; axis < 3; ++axis) {
        low[axis] = std::min(low[axis], end[axis] - reach);
        high[axis] = std::max(high[axis], end[axis] + reach);
      }
    }
  }

  Grid grid;
  grid.cell = recipe.cell;
  grid.origin = low - QVector3D(recipe.cell, recipe.cell, recipe.cell);
  auto const count = [&](int axis) {
    return static_cast<int>(std::ceil((high[axis] - low[axis]) / recipe.cell)) + 3;
  };
  grid.nx = count(0);
  grid.ny = count(1);
  grid.nz = count(2);
  grid.value.resize(static_cast<std::size_t>(grid.nx) *
                    static_cast<std::size_t>(grid.ny) *
                    static_cast<std::size_t>(grid.nz));

  // A block whose centre lies further from the surface than its own corners holds none
  // of it, so one sample stands for the whole block.
  float const block_reach = recipe.cell * static_cast<float>(k_block) * 0.95F + 0.03F;
  for (int bz = 0; bz < grid.nz; bz += k_block) {
    for (int by = 0; by < grid.ny; by += k_block) {
      for (int bx = 0; bx < grid.nx; bx += k_block) {
        QVector3D const centre =
            grid.point(bx, by, bz) +
            (QVector3D(1, 1, 1) * (static_cast<float>(k_block - 1) * 0.5F * grid.cell));
        float const middle = field(centre);
        bool const empty = std::fabs(middle) > block_reach;
        for (int z = bz; z < std::min(bz + k_block, grid.nz); ++z) {
          for (int y = by; y < std::min(by + k_block, grid.ny); ++y) {
            for (int x = bx; x < std::min(bx + k_block, grid.nx); ++x) {
              grid.value[grid.at(x, y, z)] =
                  empty ? middle : field(grid.point(x, y, z));
            }
          }
        }
      }
    }
  }
  return grid;
}

struct Surface {
  std::vector<Vertex> vertices{};
  std::vector<std::array<unsigned int, 3>> faces{};
};

auto position_of(const Vertex& vertex) -> QVector3D {
  return {vertex.position[0], vertex.position[1], vertex.position[2]};
}

auto normal_of(const Vertex& vertex) -> QVector3D {
  return {vertex.normal[0], vertex.normal[1], vertex.normal[2]};
}

auto make_vertex(const QVector3D& p, const QVector3D& n) -> Vertex {
  Vertex vertex;
  vertex.position = {p.x(), p.y(), p.z()};
  vertex.normal = {n.x(), n.y(), n.z()};
  return vertex;
}

// Naive surface nets: a vertex per crossed cell, a quad per crossed edge.
auto polygonise(const Grid& grid, const Field& field) -> Surface {
  Surface out;
  constexpr unsigned int k_none = std::numeric_limits<unsigned int>::max();
  std::vector<unsigned int> cell_vertex(grid.value.size(), k_none);

  for (int z = 0; z + 1 < grid.nz; ++z) {
    for (int y = 0; y + 1 < grid.ny; ++y) {
      for (int x = 0; x + 1 < grid.nx; ++x) {
        QVector3D sum;
        int crossings = 0;
        auto cross = [&](std::array<int, 3> from, int axis) {
          std::array<int, 3> to = from;
          to[static_cast<std::size_t>(axis)] += 1;
          float const va = grid.value[grid.at(from[0], from[1], from[2])];
          float const vb = grid.value[grid.at(to[0], to[1], to[2])];
          if ((va < 0.0F) == (vb < 0.0F)) {
            return;
          }
          QVector3D const pa = grid.point(from[0], from[1], from[2]);
          QVector3D const pb = grid.point(to[0], to[1], to[2]);
          sum += pa + ((pb - pa) * (va / (va - vb)));
          ++crossings;
        };
        for (int u = 0; u < 2; ++u) {
          for (int v = 0; v < 2; ++v) {
            cross({x, y + u, z + v}, 0);
            cross({x + u, y, z + v}, 1);
            cross({x + u, y + v, z}, 2);
          }
        }
        if (crossings == 0) {
          continue;
        }
        QVector3D point = sum / static_cast<float>(crossings);
        QVector3D const start = point;
        QVector3D normal = field.normal(point);
        for (int step = 0; step < k_projection_steps; ++step) {
          point -= normal * (field(point) * 0.85F);
          normal = field.normal(point);
        }
        if ((point - start).length() > grid.cell) {
          point = start;
          normal = field.normal(point);
        }
        Vertex vertex = make_vertex(point, normal);
        field.skin(vertex, point);
        cell_vertex[grid.at(x, y, z)] = static_cast<unsigned int>(out.vertices.size());
        out.vertices.push_back(vertex);
      }
    }
  }

  auto add_face = [&](unsigned int a, unsigned int b, unsigned int c) {
    QVector3D const pa = position_of(out.vertices[a]);
    QVector3D const facing = QVector3D::crossProduct(position_of(out.vertices[b]) - pa,
                                                     position_of(out.vertices[c]) - pa);
    QVector3D const outward = normal_of(out.vertices[a]) + normal_of(out.vertices[b]) +
                              normal_of(out.vertices[c]);
    if (QVector3D::dotProduct(facing, outward) < 0.0F) {
      std::swap(b, c);
    }
    out.faces.push_back({a, b, c});
  };

  for (int z = 1; z + 1 < grid.nz; ++z) {
    for (int y = 1; y + 1 < grid.ny; ++y) {
      for (int x = 1; x + 1 < grid.nx; ++x) {
        bool const inside = grid.value[grid.at(x, y, z)] < 0.0F;
        for (int axis = 0; axis < 3; ++axis) {
          std::array<int, 3> next{x, y, z};
          next[static_cast<std::size_t>(axis)] += 1;
          if (inside == (grid.value[grid.at(next[0], next[1], next[2])] < 0.0F)) {
            continue;
          }
          auto const u = static_cast<std::size_t>((axis + 1) % 3);
          auto const v = static_cast<std::size_t>((axis + 2) % 3);
          std::array<unsigned int, 4> ring{};
          bool complete = true;
          constexpr std::array<std::array<int, 2>, 4> k_steps{
              {{0, 0}, {-1, 0}, {-1, -1}, {0, -1}}};
          for (std::size_t corner = 0; corner < 4U; ++corner) {
            std::array<int, 3> cell{x, y, z};
            cell[u] += k_steps[corner][0];
            cell[v] += k_steps[corner][1];
            ring[corner] = cell_vertex[grid.at(cell[0], cell[1], cell[2])];
            complete = complete && ring[corner] != k_none;
          }
          if (!complete) {
            continue;
          }
          auto span = [&](std::size_t i, std::size_t j) {
            return (position_of(out.vertices[ring[i]]) -
                    position_of(out.vertices[ring[j]]))
                .lengthSquared();
          };
          if (span(0, 2) <= span(1, 3)) {
            add_face(ring[0], ring[1], ring[2]);
            add_face(ring[0], ring[2], ring[3]);
          } else {
            add_face(ring[0], ring[1], ring[3]);
            add_face(ring[1], ring[2], ring[3]);
          }
        }
      }
    }
  }
  return out;
}

auto lattice_hash(int x, int y, int z) noexcept -> std::uint32_t {
  std::uint32_t h = (static_cast<std::uint32_t>(x) * 374761393U) +
                    (static_cast<std::uint32_t>(y) * 668265263U) +
                    (static_cast<std::uint32_t>(z) * 2246822519U);
  h = (h ^ (h >> 13U)) * 1274126177U;
  return h ^ (h >> 16U);
}

auto unit(std::uint32_t bits) noexcept -> float {
  return static_cast<float>(bits & 0x3FFU) / 1023.0F;
}

} // namespace

auto coat_noise(const QVector3D& point) noexcept -> float {
  int const x = static_cast<int>(std::floor(point.x()));
  int const y = static_cast<int>(std::floor(point.y()));
  int const z = static_cast<int>(std::floor(point.z()));
  auto ease = [](float t) {
    return t * t * (3.0F - (2.0F * t));
  };
  float const u = ease(point.x() - static_cast<float>(x));
  float const v = ease(point.y() - static_cast<float>(y));
  float const w = ease(point.z() - static_cast<float>(z));
  float sum = 0.0F;
  for (int corner = 0; corner < 8; ++corner) {
    int const dx = corner & 1;
    int const dy = (corner >> 1) & 1;
    int const dz = (corner >> 2) & 1;
    sum += unit(lattice_hash(x + dx, y + dy, z + dz)) * (dx != 0 ? u : 1.0F - u) *
           (dy != 0 ? v : 1.0F - v) * (dz != 0 ? w : 1.0F - w);
  }
  return sum;
}

auto coat_curls(const QVector3D& point) noexcept -> float {
  int const x = static_cast<int>(std::floor(point.x()));
  int const y = static_cast<int>(std::floor(point.y()));
  int const z = static_cast<int>(std::floor(point.z()));
  float nearest = 4.0F;
  for (int dz = -1; dz <= 1; ++dz) {
    for (int dy = -1; dy <= 1; ++dy) {
      for (int dx = -1; dx <= 1; ++dx) {
        std::uint32_t const h = lattice_hash(x + dx, y + dy, z + dz);
        QVector3D const centre(static_cast<float>(x + dx) + unit(h),
                               static_cast<float>(y + dy) + unit(h >> 10U),
                               static_cast<float>(z + dz) + unit(h >> 20U));
        nearest = std::min(nearest, (point - centre).lengthSquared());
      }
    }
  }
  return std::clamp(1.0F - nearest, 0.0F, 1.0F);
}

auto grow_skin(const SkinRecipe& recipe) -> std::vector<MeshNode> {
  Field const field(recipe);
  Surface const surface = polygonise(sample_field(recipe, field), field);

  std::map<std::uint8_t, CustomMeshNode> by_role;
  std::map<std::pair<std::uint8_t, unsigned int>, unsigned int> placed;
  for (const auto& face : surface.faces) {
    QVector3D centre;
    QVector3D normal;
    for (unsigned int const index : face) {
      centre += position_of(surface.vertices[index]) / 3.0F;
      normal += normal_of(surface.vertices[index]);
    }
    std::uint8_t role = field.role(centre);
    if (recipe.paint) {
      role = recipe.paint(centre, normal.normalized(), role);
    }
    CustomMeshNode& mesh = by_role[role];
    for (unsigned int const index : face) {
      auto const [slot, fresh] = placed.try_emplace(
          {role, index}, static_cast<unsigned int>(mesh.vertices.size()));
      if (fresh) {
        mesh.vertices.push_back(surface.vertices[index]);
      }
      mesh.indices.push_back(slot->second);
    }
  }

  std::vector<MeshNode> nodes;
  nodes.reserve(by_role.size());
  for (auto& [role, mesh] : by_role) {
    MeshNode node;
    node.debug_name = recipe.name;
    node.anchor_bone = bone_index(recipe.flesh.front().bone);
    node.color_role = role;
    node.data = std::move(mesh);
    nodes.push_back(std::move(node));
  }
  return nodes;
}

auto grow_leaf(const Leaf& leaf) -> std::vector<MeshNode> {
  constexpr int k_rows = 5;
  constexpr int k_columns = 4;
  QVector3D const along = leaf.tip - leaf.base;
  QVector3D const axis = along.normalized();
  QVector3D const open =
      (leaf.opening - (axis * QVector3D::dotProduct(leaf.opening, axis))).normalized();
  QVector3D const across = QVector3D::crossProduct(axis, open).normalized();

  auto width_at = [&](float t) {
    float const rise = std::sin(std::pow(t, leaf.fullness) * 3.14159265F * 0.5F);
    return leaf.half_width * (0.62F + (0.38F * rise)) *
           std::sqrt(std::max(0.0F, 1.0F - (t * t)));
  };
  auto point_at = [&](int row, int column, float depth) {
    float const t = static_cast<float>(row) / static_cast<float>(k_rows);
    float const s =
        (static_cast<float>(column) / static_cast<float>(k_columns) * 2.0F) - 1.0F;
    float const width = width_at(t);
    return leaf.base + (along * t) + (across * (s * width)) +
           (open * ((s * s * width * leaf.cup) - depth));
  };

  auto side = [&](float depth, bool flip, std::uint8_t role) {
    CustomMeshNode mesh;
    for (int row = 0; row <= k_rows; ++row) {
      for (int column = 0; column <= k_columns; ++column) {
        mesh.vertices.push_back(
            make_vertex(point_at(row, column, depth), flip ? -open : open));
      }
    }
    auto index = [&](int row, int column) {
      return static_cast<unsigned int>((row * (k_columns + 1)) + column);
    };
    for (int row = 0; row < k_rows; ++row) {
      for (int column = 0; column < k_columns; ++column) {
        std::array<unsigned int, 6> quad{index(row, column),
                                         index(row, column + 1),
                                         index(row + 1, column + 1),
                                         index(row, column),
                                         index(row + 1, column + 1),
                                         index(row + 1, column)};
        for (std::size_t corner = 0; corner < 6U; corner += 3U) {
          QVector3D const a = position_of(mesh.vertices[quad[corner]]);
          QVector3D const b = position_of(mesh.vertices[quad[corner + 1U]]);
          QVector3D const c = position_of(mesh.vertices[quad[corner + 2U]]);
          float const facing =
              QVector3D::dotProduct(QVector3D::crossProduct(b - a, c - a), open);
          if ((facing < 0.0F) != flip) {
            std::swap(quad[corner + 1U], quad[corner + 2U]);
          }
          mesh.indices.insert(mesh.indices.end(),
                              {quad[corner], quad[corner + 1U], quad[corner + 2U]});
        }
      }
    }
    MeshNode node;
    node.debug_name = leaf.name;
    node.anchor_bone = bone_index(leaf.bone);
    node.color_role = role;
    node.smooth_shading = true;
    node.data = std::move(mesh);
    return node;
  };

  // The back bulges away from the hollow and meets it at the rim.
  std::vector<MeshNode> nodes;
  nodes.push_back(side(0.0F, false, leaf.inner_role));
  nodes.push_back(side(leaf.half_width * 0.16F, true, leaf.outer_role));
  return nodes;
}

} // namespace Render::Wildlife
