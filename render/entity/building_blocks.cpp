#include "render/entity/building_blocks.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

#include "render/entity/building_archetype_desc.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

// Blocks this close together touch, and one has to go on this far to count.
constexpr float k_touching = 0.0015F;
constexpr float k_goes_on = 0.004F;
// Shorter stretches of an edge than this may stay as they are.
constexpr float k_least_stretch = 0.01F;

constexpr float k_hair = 0.00025F;

// What ends this close to the next piece is meant to reach it. It goes on beneath that
// until its worn end, 16 mm wide at most, is hidden. That also closes the finger's
// width between two porticoes, and none may reach 20 mm into its neighbour's lot.
constexpr float k_nearly_there = 0.012F;
constexpr float k_run_on = 0.0175F;
// What ended behind something else still does, by this share of what it was.
constexpr float k_stays_behind = 0.2F;

constexpr BlockEdges k_all_edges = 0x0FFFU;

// What a block measures along the axes of another one, seen from the middle of that.
struct Span3 {
  QVector3D low;
  QVector3D high;
};

auto reach_along(const BuildingBlock& block, const QVector3D& axis) -> float {
  float reach = 0.0F;
  for (int i = 0; i < 3; ++i) {
    reach += std::abs(QVector3D::dotProduct(block.axes[i], axis)) * block.half[i];
  }
  return reach;
}

auto lie_square(const BuildingBlock& a, const BuildingBlock& b) -> bool {
  return std::all_of(a.axes.begin(), a.axes.end(), [&b](const QVector3D& axis) {
    return std::any_of(b.axes.begin(), b.axes.end(), [&axis](const QVector3D& other) {
      return std::abs(QVector3D::dotProduct(axis, other)) > 0.99999F;
    });
  });
}

auto seen_from(const BuildingBlock& block, const BuildingBlock& other) -> Span3 {
  const QVector3D between = other.center - block.center;
  Span3 span;
  for (int i = 0; i < 3; ++i) {
    const float middle = QVector3D::dotProduct(between, block.axes[i]);
    const float reach = reach_along(other, block.axes[i]);
    span.low[i] = middle - reach;
    span.high[i] = middle + reach;
  }
  return span;
}

void join(BlockJoints& joints, const QVector3D& half, const Span3& other) {
  // Seen with one side uppermost: whether the other block starts at that side or
  // before and goes on beyond it, and whether it comes up to that side.
  const auto beyond = [&](int axis, bool up) {
    const float from = up ? other.low[axis] : -other.high[axis];
    const float to = up ? other.high[axis] : -other.low[axis];
    return from <= half[axis] + k_touching && to >= half[axis] + k_goes_on;
  };
  const auto level = [&](int axis, bool up) {
    const float from = up ? other.low[axis] : -other.high[axis];
    const float to = up ? other.high[axis] : -other.low[axis];
    return from <= half[axis] - std::min(k_goes_on, half[axis]) &&
           to >= half[axis] - k_touching;
  };
  const auto alongside = [&](int axis) {
    return std::min(other.high[axis], half[axis]) -
               std::max(other.low[axis], -half[axis]) >=
           std::min(k_least_stretch, half[axis]);
  };
  for (int k = 0; k < 3; ++k) {
    const int u = (k + 1) % 3;
    const int v = (k + 2) % 3;
    for (const bool up : {false, true}) {
      if (beyond(k, up) && alongside(u) && alongside(v)) {
        joints.sides |= block_side(k, up);
      }
    }
    if (!alongside(k)) {
      continue;
    }
    for (const bool up_u : {false, true}) {
      for (const bool up_v : {false, true}) {
        if ((beyond(u, up_u) && level(v, up_v)) ||
            (beyond(v, up_v) && level(u, up_u))) {
          joints.edges |= block_edge(k, up_u, up_v);
        }
      }
    }
  }
}

} // namespace

auto joints_of(std::span<const BuildingBlock> blocks) -> std::vector<BlockJoints> {
  std::vector<BlockJoints> joints(blocks.size());
  const QVector3D along(1.0F, 0.0F, 0.0F);
  std::vector<std::pair<float, float>> reach(blocks.size());
  for (std::size_t i = 0; i < blocks.size(); ++i) {
    const float half = reach_along(blocks[i], along) + k_touching;
    reach[i] = {blocks[i].center.x() - half, blocks[i].center.x() + half};
  }
  std::vector<std::size_t> order(blocks.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::sort(order.begin(), order.end(), [&reach](std::size_t a, std::size_t b) {
    return reach[a].first < reach[b].first;
  });
  for (std::size_t i = 0; i < order.size(); ++i) {
    const std::size_t a = order[i];
    for (std::size_t j = i + 1U;
         j < order.size() && reach[order[j]].first <= reach[a].second;
         ++j) {
      const std::size_t b = order[j];
      if (lie_square(blocks[a], blocks[b])) {
        join(joints[a], blocks[a].half, seen_from(blocks[a], blocks[b]));
        join(joints[b], blocks[b].half, seen_from(blocks[b], blocks[a]));
      }
    }
  }
  return joints;
}

void reach_into_neighbours(BuildingBlock& block, BlockSides joined) {
  for (int axis = 0; axis < 3; ++axis) {
    for (const bool up : {false, true}) {
      if ((joined & block_side(axis, up)) != 0U) {
        block.half[axis] += 0.5F * k_hair;
        block.center += block.axes[axis] * ((up ? 0.5F : -0.5F) * k_hair);
      }
    }
  }
}

void run_on(BuildingBlock& block, std::span<const BuildingContinuation> pieces) {
  for (const auto& [axis, at] : pieces) {
    for (int own = 0; own < 3; ++own) {
      if (std::abs(block.axes[own][axis]) < 0.99999F) {
        continue;
      }
      const float out = at > 0.0F ? 1.0F : -1.0F;
      const float end = (out * block.center[axis]) + block.half[own];
      const float missing = std::abs(at) - end;
      if (std::abs(missing) <= k_nearly_there) {
        const float more = 0.5F * (k_run_on + ((1.0F - k_stays_behind) * missing));
        block.half[own] += more;
        block.center[axis] += out * more;
      }
    }
  }
}

namespace {

// One that is worn off along some of its edges. Every side is cut back where it meets
// a worn edge, and a facet lies along that edge.
class WornBox {
public:
  WornBox(const QVector3D& inset, BlockEdges sharp)
      : m_inner(QVector3D(1.0F, 1.0F, 1.0F) - inset)
      , m_sharp(sharp) {
    for (int axis = 0; axis < 3; ++axis) {
      for (const int side : {-1, 1}) {
        add_side(axis, side);
      }
      for (const int u : {-1, 1}) {
        for (const int v : {-1, 1}) {
          add_facet(axis, u, v);
        }
      }
    }
    for (const int x : {-1, 1}) {
      for (const int y : {-1, 1}) {
        for (const int z : {-1, 1}) {
          add_corner({x, y, z});
        }
      }
    }
  }

  [[nodiscard]] auto mesh() const -> std::unique_ptr<Mesh> {
    return std::make_unique<Mesh>(m_vertices, m_indices);
  }

private:
  using Corner = std::array<int, 3>;

  // Whether the sides that face along these two axes meet in a worn edge at a corner.
  [[nodiscard]] auto worn(const Corner& at, int a, int b) const -> bool {
    const int k = 3 - a - b;
    return (m_sharp & block_edge(k, at[(k + 1) % 3] > 0, at[(k + 2) % 3] > 0)) == 0U;
  }

  // Where the side that faces along `axis` has its corner, inset beside worn edges.
  [[nodiscard]] auto on_side(const Corner& at, int axis) const -> QVector3D {
    QVector3D point;
    for (int i = 0; i < 3; ++i) {
      const bool cut = i != axis && worn(at, axis, i);
      point[i] = static_cast<float>(at[i]) * (cut ? m_inner[i] : 1.0F);
    }
    return point;
  }

  void add_side(int axis, int side) {
    const int u = (axis + 1) % 3;
    const int v = (axis + 2) % 3;
    std::vector<QVector3D> outline;
    for (const auto& [a, b] : {std::pair{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
      Corner at{};
      at[axis] = side;
      at[u] = a;
      at[v] = b;
      if (worn(at, axis, u) || worn(at, axis, v) || !worn(at, u, v)) {
        outline.push_back(on_side(at, axis));
        continue;
      }
      // The worn edge ends here and takes the corner with it.
      const std::array<QVector3D, 2> cut{on_side(at, u), on_side(at, v)};
      const bool u_first = a * b > 0;
      outline.push_back(cut[u_first ? 0 : 1]);
      outline.push_back(cut[u_first ? 1 : 0]);
    }
    add(outline);
  }

  void add_facet(int k, int a, int b) {
    const int u = (k + 1) % 3;
    const int v = (k + 2) % 3;
    Corner from{};
    from[k] = -1;
    from[u] = a;
    from[v] = b;
    if (!worn(from, u, v)) {
      return;
    }
    Corner to = from;
    to[k] = 1;
    add({on_side(from, u), on_side(from, v), on_side(to, v), on_side(to, u)});
  }

  void add_corner(const Corner& at) {
    if (worn(at, 0, 1) && worn(at, 1, 2) && worn(at, 2, 0)) {
      add({on_side(at, 0), on_side(at, 1), on_side(at, 2)});
    }
  }

  void add(std::vector<QVector3D> outline) {
    QVector3D normal =
        QVector3D::crossProduct(outline[1] - outline[0], outline[2] - outline[0])
            .normalized();
    if (QVector3D::dotProduct(normal, outline[0]) < 0.0F) {
      std::reverse(outline.begin(), outline.end());
      normal = -normal;
    }
    const auto base = static_cast<unsigned int>(m_vertices.size());
    for (const QVector3D& point : outline) {
      m_vertices.push_back({{point.x(), point.y(), point.z()},
                            {normal.x(), normal.y(), normal.z()},
                            {(point.x() + 1.0F) * 0.5F, (point.z() + 1.0F) * 0.5F}});
    }
    for (unsigned int i = 1; i + 1 < outline.size(); ++i) {
      m_indices.insert(m_indices.end(), {base, base + i, base + i + 1});
    }
  }

  QVector3D m_inner;
  BlockEdges m_sharp;
  std::vector<Vertex> m_vertices;
  std::vector<unsigned int> m_indices;
};

} // namespace

auto building_block_mesh(const QVector3D& half,
                         int material,
                         BlockEdges joined) -> Mesh* {
  float const shortest = std::min({half.x(), half.y(), half.z()});
  if (joined == k_all_edges || shortest < 0.025F ||
      (material != k_building_material_stone && material != k_building_material_wood &&
       material != k_building_material_ceramic &&
       material != k_building_material_limewash)) {
    return get_unit_cube();
  }

  float const bevel = std::min(0.012F, shortest * 0.10F);
  constexpr std::array<float, 7> levels{
      0.0F, 0.00390625F, 0.0078125F, 0.015625F, 0.03125F, 0.0625F, 0.125F};
  QVector3D inset;
  std::uint64_t variant = 0;
  for (int axis = 0; axis < 3; ++axis) {
    float const wanted = bevel / half[axis];
    std::size_t closest = 0;
    for (std::size_t level = 1; level < levels.size(); ++level) {
      if (std::abs(levels[level] - wanted) < std::abs(levels[closest] - wanted)) {
        closest = level;
      }
    }
    inset[axis] = levels[closest];
    variant = variant * levels.size() + closest;
  }
  if (inset.x() == 0.0F || inset.y() == 0.0F || inset.z() == 0.0F) {
    return get_unit_cube();
  }
  variant = (variant << 12U) | joined;
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("building/worn_box", variant),
      [inset, joined] { return WornBox(inset, joined).mesh(); });
}

} // namespace Render::GL
