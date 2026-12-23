#include "render/creature/gpu/rigged_mesh_reduce.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <future>
#include <limits>
#include <map>
#include <memory>
#include <meshoptimizer.h>
#include <numeric>
#include <utility>
#include <vector>

#include "render/geom/rigged_mesh.h"

namespace Render::GL {

namespace {

constexpr std::size_t k_attribute_count = 5;

constexpr float k_weight_steps = 16.0F;

auto skin_class(const RiggedVertex& vertex) noexcept -> std::uint64_t {
  std::uint64_t key = 0;
  for (std::size_t k = 0; k < vertex.bone_indices.size(); ++k) {
    const auto steps = static_cast<std::uint64_t>(
        std::lround(vertex.bone_weights[k] * k_weight_steps));
    const std::uint64_t bone = steps != 0U ? vertex.bone_indices[k] : 0U;
    key = (key << 16U) | (bone << 8U) | steps;
  }
  return key;
}

struct SimplifyRule {
  float max_error{0.0F};
  float normal_weight{0.0F};
  float tex_coord_weight{0.0F};
  std::size_t target_indices{0U};
  unsigned options{0U};
  bool keep_skin_seams{false};
};

auto locked_vertices(const std::vector<RiggedVertex>& vertices,
                     const std::vector<std::uint32_t>& indices,
                     bool keep_skin_seams) -> std::vector<unsigned char> {
  std::vector<unsigned char> locked(vertices.size(), 0U);
  std::vector<std::uint64_t> classes(vertices.size(), 0U);
  if (keep_skin_seams) {
    std::transform(vertices.begin(), vertices.end(), classes.begin(), skin_class);
  }
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    const auto a = indices[i];
    const auto b = indices[i + 1U];
    const auto c = indices[i + 2U];
    if (classes[a] != classes[b] || classes[a] != classes[c] ||
        vertices[a].color_role != vertices[b].color_role ||
        vertices[a].color_role != vertices[c].color_role) {
      locked[a] = locked[b] = locked[c] = 1U;
    }
  }
  return locked;
}

auto has_whole_triangles(const RiggedMesh& mesh) -> bool {
  const auto& indices = mesh.get_indices();
  const auto count = mesh.get_vertices().size();
  return !indices.empty() && indices.size() % 3U == 0U &&
         std::all_of(
             indices.begin(), indices.end(), [count](auto i) { return i < count; });
}

// Fewer triangles over the original vertices, or nothing when the mesh barely
// shrinks and a second copy wouldn't pay for its memory.
auto simplify(const RiggedMesh& mesh,
              const SimplifyRule& rule) -> std::vector<std::uint32_t> {
  static_assert(offsetof(RiggedVertex, tex_coord) ==
                    offsetof(RiggedVertex, normal_bone_local) + 3U * sizeof(float),
                "normal and texture coordinates must be adjacent attributes");
  const auto& vertices = mesh.get_vertices();
  const auto& indices = mesh.get_indices();
  const auto locked = locked_vertices(vertices, indices, rule.keep_skin_seams);
  const std::array<float, k_attribute_count> weights{rule.normal_weight,
                                                     rule.normal_weight,
                                                     rule.normal_weight,
                                                     rule.tex_coord_weight,
                                                     rule.tex_coord_weight};
  const bool shaded = rule.normal_weight > 0.0F || rule.tex_coord_weight > 0.0F;

  std::vector<std::uint32_t> reduced(indices.size());
  const std::size_t count = meshopt_simplifyWithAttributes(
      reduced.data(),
      indices.data(),
      indices.size(),
      vertices.front().position_bone_local.data(),
      vertices.size(),
      sizeof(RiggedVertex),
      shaded ? vertices.front().normal_bone_local.data() : nullptr,
      shaded ? sizeof(RiggedVertex) : 0U,
      shaded ? weights.data() : nullptr,
      shaded ? k_attribute_count : 0U,
      locked.data(),
      rule.target_indices,
      rule.max_error,
      rule.options,
      nullptr);
  if (count < 3U || count > indices.size() * 9U / 10U) {
    return {};
  }
  reduced.resize(count);
  meshopt_optimizeVertexCache(reduced.data(), reduced.data(), count, vertices.size());
  return reduced;
}

// Vertices with equal keys stay together in every pose, so a surface that is
// closed over these keys never opens.
using JoinKey = std::array<int, 3U + 2U * 4U>;

auto join_key(const RiggedVertex& vertex) -> JoinKey {
  constexpr float k_positions_per_metre = 10000.0F;
  constexpr float k_join_weight_steps = 50.0F;
  std::array<std::pair<int, int>, 4> influences{};
  for (std::size_t k = 0; k < influences.size(); ++k) {
    const int steps =
        static_cast<int>(std::lround(vertex.bone_weights[k] * k_join_weight_steps));
    influences[k] =
        steps != 0 ? std::pair{vertex.bone_indices[k] + 1, steps} : std::pair{0, 0};
  }
  std::sort(influences.begin(), influences.end());
  JoinKey key{};
  for (std::size_t axis = 0; axis < 3U; ++axis) {
    key[axis] = static_cast<int>(
        std::lround(vertex.position_bone_local[axis] * k_positions_per_metre));
  }
  for (std::size_t k = 0; k < influences.size(); ++k) {
    key[3U + 2U * k] = influences[k].first;
    key[4U + 2U * k] = influences[k].second;
  }
  return key;
}

// Moves the triangles of closed surfaces that are wound outwards to the front and
// returns how many indices they take. The rest keeps its order too.
auto closed_surfaces_first(const std::vector<RiggedVertex>& vertices,
                           std::vector<std::uint32_t>& indices) -> std::size_t {
  std::vector<std::uint32_t> joined(vertices.size());
  std::map<JoinKey, std::uint32_t> first_with_key;
  for (std::uint32_t i = 0; i < vertices.size(); ++i) {
    joined[i] = first_with_key.try_emplace(join_key(vertices[i]), i).first->second;
  }

  std::vector<std::uint32_t> parent(vertices.size());
  std::iota(parent.begin(), parent.end(), 0U);
  const auto surface_of = [&](std::uint32_t vertex) {
    while (parent[vertex] != vertex) {
      vertex = parent[vertex] = parent[parent[vertex]];
    }
    return vertex;
  };

  // On a closed surface every edge is walked as often one way as the other.
  std::map<std::pair<std::uint32_t, std::uint32_t>, int> open_edges;
  const auto walk = [&](std::uint32_t from, std::uint32_t to) {
    if (from != to) {
      open_edges[std::minmax(from, to)] += from < to ? 1 : -1;
      parent[surface_of(from)] = surface_of(to);
    }
  };
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    const auto a = joined[indices[i]];
    const auto b = joined[indices[i + 1U]];
    const auto c = joined[indices[i + 2U]];
    walk(a, b);
    walk(b, c);
    walk(c, a);
  }

  const auto corner = [&](std::size_t i) {
    const auto& p = vertices[joined[indices[i]]].position_bone_local;
    return std::array<double, 3>{p[0], p[1], p[2]};
  };
  std::vector<double> volume(vertices.size(), 0.0);
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    const auto a = corner(i);
    const auto b = corner(i + 1U);
    const auto c = corner(i + 2U);
    volume[surface_of(joined[indices[i]])] += (a[0] * (b[1] * c[2] - b[2] * c[1])) +
                                              (a[1] * (b[2] * c[0] - b[0] * c[2])) +
                                              (a[2] * (b[0] * c[1] - b[1] * c[0]));
  }
  for (const auto& [edge, balance] : open_edges) {
    if (balance != 0) {
      volume[surface_of(edge.first)] = 0.0;
    }
  }

  std::vector<std::uint32_t> ordered;
  ordered.reserve(indices.size());
  std::size_t closed_count = 0U;
  for (const bool closed : {true, false}) {
    for (std::size_t i = 0; i < indices.size(); i += 3U) {
      if ((volume[surface_of(joined[indices[i]])] > 0.0) == closed) {
        const auto triangle = indices.begin() + static_cast<std::ptrdiff_t>(i);
        ordered.insert(ordered.end(), triangle, triangle + 3);
      }
    }
    closed_count = closed ? ordered.size() : closed_count;
  }
  indices = std::move(ordered);
  return closed_count;
}

auto compact_mesh(const std::vector<RiggedVertex>& vertices,
                  std::vector<std::uint32_t> reduced) -> std::shared_ptr<RiggedMesh> {
  // Integrated GPUs share system memory. Pack just the referenced vertices
  // in first-use order instead of retaining the high-detail vertex buffer.
  std::vector<RiggedVertex> compact;
  compact.reserve(std::min(reduced.size(), vertices.size()));
  constexpr auto unused = std::numeric_limits<std::uint32_t>::max();
  std::vector<std::uint32_t> remap(vertices.size(), unused);
  for (auto& i : reduced) {
    if (remap[i] == unused) {
      remap[i] = static_cast<std::uint32_t>(compact.size());
      compact.push_back(vertices[i]);
    }
    i = remap[i];
  }
  const auto closed_count = closed_surfaces_first(compact, reduced);
  return std::make_shared<RiggedMesh>(
      std::move(compact), std::move(reduced), closed_count);
}

} // namespace

auto ReducedMeshes::unreferenced() const noexcept -> bool {
  return std::all_of(copies.begin(), copies.end(), [](const auto& copy) {
    return copy.use_count() <= 1;
  });
}

auto build_reduced_meshes(const RiggedMesh& mesh,
                          Render::Creature::CreatureLOD lod) -> ReducedMeshes {
  if (lod == Render::Creature::CreatureLOD::Minimal) {
    ReducedMeshes meshes{
        {reduce_distant_rigged_mesh(mesh), nullptr, build_rigged_silhouette(mesh)}};
    const auto& distant = meshes.copies.front();
    auto& silhouette = meshes.copies.back();
    if (distant && silhouette && silhouette->index_count() >= distant->index_count()) {
      silhouette.reset();
    }
    return meshes;
  }
  // Each copy takes some milliseconds and a mission loads hundreds of meshes.
  const auto reduce_small = [&mesh](std::size_t copy) {
    return std::async(std::launch::async, [&mesh, copy] {
      return reduce_small_rigged_mesh(mesh, reduced_mesh_error(copy));
    });
  };
  auto small = reduce_small(1U);
  auto smallest = reduce_small(2U);
  return {
      {reduce_rigged_mesh(mesh, reduced_mesh_error(0U)), small.get(), smallest.get()}};
}

auto reduce_rigged_mesh(const RiggedMesh& mesh,
                        float max_error) -> std::shared_ptr<RiggedMesh> {
  if (!has_whole_triangles(mesh)) {
    return nullptr;
  }
  auto reduced = simplify(mesh,
                          {.max_error = max_error,
                           .normal_weight = 0.5F,
                           .tex_coord_weight = 1.0F,
                           .options = meshopt_SimplifyLockBorder,
                           .keep_skin_seams = true});
  return reduced.empty()
             ? nullptr
             : std::make_shared<RiggedMesh>(mesh.get_vertices(), std::move(reduced));
}

auto reduce_small_rigged_mesh(const RiggedMesh& mesh,
                              float max_error) -> std::shared_ptr<RiggedMesh> {
  if (!has_whole_triangles(mesh)) {
    return nullptr;
  }
  auto reduced = simplify(mesh,
                          {.max_error = max_error,
                           .normal_weight = 0.1F,
                           .tex_coord_weight = 0.1F,
                           .options = meshopt_SimplifyPrune});
  return reduced.empty() ? nullptr
                         : compact_mesh(mesh.get_vertices(), std::move(reduced));
}

auto reduce_distant_rigged_mesh(const RiggedMesh& mesh) -> std::shared_ptr<RiggedMesh> {
  // Low draws this copy only for small, already minimal characters. At
  // 60 pixels the error allowance is roughly a pixel. Keep original bone
  // weights and material seams, but allow subpixel components to disappear.
  constexpr std::size_t k_target_indices = 3U * 128U;
  constexpr float k_distant_error = 0.020F;
  if (mesh.index_count() <= k_target_indices || !has_whole_triangles(mesh)) {
    return nullptr;
  }
  auto reduced = simplify(mesh,
                          {.max_error = k_distant_error,
                           .target_indices = k_target_indices,
                           .options = meshopt_SimplifyPrune});
  return reduced.empty() ? nullptr
                         : compact_mesh(mesh.get_vertices(), std::move(reduced));
}

auto build_rigged_silhouette(const RiggedMesh& mesh) -> std::shared_ptr<RiggedMesh> {
  const auto& vertices = mesh.get_vertices();
  const auto& indices = mesh.get_indices();
  if (indices.size() <= 3U * 128U || !has_whole_triangles(mesh)) {
    return nullptr;
  }
  // Pick the original surface points nearest each corner of each joint's
  // material bounds. The projected patch is only a few pixels wide. Retain
  // original normals and UVs, including on weapons and shields.
  struct Patch {
    std::array<float, 3> low;
    std::array<float, 3> high;
    std::array<float, 8> errors;
    std::array<std::uint32_t, 8> corners{};
  };
  const auto main_joint = [](const RiggedVertex& v) {
    auto const joint = std::max_element(v.bone_weights.begin(), v.bone_weights.end()) -
                       v.bone_weights.begin();
    return v.bone_indices[static_cast<std::size_t>(joint)];
  };
  const auto patch_key = [&](const RiggedVertex& v) {
    return (static_cast<unsigned>(main_joint(v)) << 8U) | v.color_role;
  };
  std::map<unsigned, Patch> patches;
  for (const auto i : indices) {
    auto const& v = vertices[i];
    auto const& p = v.position_bone_local;
    auto [it, inserted] = patches.try_emplace(patch_key(v));
    auto& patch = it->second;
    if (inserted) {
      patch.low = patch.high = p;
      patch.errors.fill(std::numeric_limits<float>::max());
    } else {
      for (unsigned axis = 0; axis < 3; ++axis) {
        patch.low[axis] = std::min(patch.low[axis], p[axis]);
        patch.high[axis] = std::max(patch.high[axis], p[axis]);
      }
    }
  }
  for (const auto i : indices) {
    auto const& v = vertices[i];
    auto const& p = v.position_bone_local;
    auto& patch = patches.at(patch_key(v));
    for (unsigned corner = 0; corner < 8; ++corner) {
      float error = 0.0F;
      for (unsigned axis = 0; axis < 3; ++axis) {
        const auto bound = (corner & (1U << axis)) ? patch.high[axis] : patch.low[axis];
        const float delta =
            (bound - p[axis]) / std::max(patch.high[axis] - patch.low[axis], 0.01F);
        error += delta * delta;
      }
      if (error < patch.errors[corner]) {
        patch.errors[corner] = error;
        patch.corners[corner] = i;
      }
    }
  }
  constexpr std::array<unsigned, 36> faces{0, 2, 1, 1, 2, 3, 4, 5, 6, 6, 5, 7,
                                           0, 1, 4, 4, 1, 5, 2, 6, 3, 3, 6, 7,
                                           0, 4, 2, 2, 4, 6, 1, 3, 5, 5, 3, 7};
  std::vector<std::uint32_t> reduced;
  reduced.reserve(patches.size() * faces.size());
  for (auto const& [_, patch] : patches) {
    auto const& c = patch.corners;
    for (std::size_t j = 0; j < faces.size(); j += 3) {
      const auto a = c[faces[j]];
      const auto b = c[faces[j + 1]];
      const auto d = c[faces[j + 2]];
      if (a != b && b != d && d != a) {
        reduced.insert(reduced.end(), {a, b, d});
      }
    }
  }

  if (reduced.empty() || reduced.size() > indices.size() * 9U / 10U) {
    return nullptr;
  }
  // Each patch hangs on one joint, so skin it with that joint alone. A software
  // renderer spends most of a small soldier on blending bones per vertex.
  auto rigid = vertices;
  for (auto& v : rigid) {
    v.bone_indices = {main_joint(v), 0U, 0U, 0U};
    v.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
  }
  return compact_mesh(rigid, std::move(reduced));
}

auto rigged_mesh_height(const RiggedMesh& mesh) -> float {
  float low = std::numeric_limits<float>::max();
  float high = std::numeric_limits<float>::lowest();
  for (const auto& vertex : mesh.get_vertices()) {
    low = std::min(low, vertex.position_bone_local[1]);
    high = std::max(high, vertex.position_bone_local[1]);
  }
  return high > low ? high - low : 0.0F;
}

} // namespace Render::GL
