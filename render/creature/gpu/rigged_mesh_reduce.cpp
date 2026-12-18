#include "render/creature/gpu/rigged_mesh_reduce.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <meshoptimizer.h>
#include <utility>
#include <vector>

#include "render/geom/rigged_mesh.h"

namespace Render::GL {

namespace {

constexpr std::size_t k_attribute_count = 5;
constexpr float k_normal_weight = 0.5F;
constexpr float k_tex_coord_weight = 1.0F;
constexpr float k_min_saving = 0.10F;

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

auto locked_vertices(const std::vector<RiggedVertex>& vertices,
                     const std::vector<std::uint32_t>& indices,
                     std::size_t triangle_index_count) -> std::vector<unsigned char> {
  std::vector<unsigned char> locked(vertices.size(), 0U);
  std::vector<std::uint64_t> classes(vertices.size());
  for (std::size_t v = 0; v < vertices.size(); ++v) {
    classes[v] = skin_class(vertices[v]);
  }
  for (std::size_t i = 0; i < triangle_index_count; i += 3U) {
    const std::uint32_t ia = indices[i];
    const std::uint32_t ib = indices[i + 1U];
    const std::uint32_t ic = indices[i + 2U];
    const bool same_skin = classes[ia] == classes[ib] && classes[ia] == classes[ic];
    const auto& a = vertices[ia];
    const auto& b = vertices[ib];
    const auto& c = vertices[ic];
    const bool same_role = a.color_role == b.color_role && a.color_role == c.color_role;
    if (!same_skin || !same_role) {
      locked[indices[i]] = 1U;
      locked[indices[i + 1U]] = 1U;
      locked[indices[i + 2U]] = 1U;
    }
  }
  return locked;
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
  return std::make_shared<RiggedMesh>(std::move(compact), std::move(reduced));
}

} // namespace

auto reduce_rigged_mesh(const RiggedMesh& mesh,
                        float max_error) -> std::shared_ptr<RiggedMesh> {
  const auto& vertices = mesh.get_vertices();
  const auto& indices = mesh.get_indices();
  const std::size_t triangle_index_count = indices.size() - (indices.size() % 3U);
  if (vertices.empty() || triangle_index_count < 3U) {
    return nullptr;
  }
  for (std::size_t i = 0; i < triangle_index_count; ++i) {
    if (indices[i] >= vertices.size()) {
      return nullptr;
    }
  }

  const std::vector<unsigned char> locked =
      locked_vertices(vertices, indices, triangle_index_count);
  const std::array<float, k_attribute_count> attribute_weights{k_normal_weight,
                                                               k_normal_weight,
                                                               k_normal_weight,
                                                               k_tex_coord_weight,
                                                               k_tex_coord_weight};
  static_assert(offsetof(RiggedVertex, tex_coord) ==
                    offsetof(RiggedVertex, normal_bone_local) + 3U * sizeof(float),
                "normal and texture coordinates must be adjacent attributes");

  std::vector<std::uint32_t> reduced(triangle_index_count);
  float result_error = 0.0F;

  const std::size_t reduced_count =
      meshopt_simplifyWithAttributes(reduced.data(),
                                     indices.data(),
                                     triangle_index_count,
                                     vertices.front().position_bone_local.data(),
                                     vertices.size(),
                                     sizeof(RiggedVertex),
                                     vertices.front().normal_bone_local.data(),
                                     sizeof(RiggedVertex),
                                     attribute_weights.data(),
                                     k_attribute_count,
                                     locked.data(),
                                     0U,
                                     max_error,
                                     meshopt_SimplifyLockBorder,
                                     &result_error);
  if (reduced_count == 0U ||
      static_cast<float>(reduced_count) >
          static_cast<float>(triangle_index_count) * (1.0F - k_min_saving)) {
    return nullptr;
  }
  reduced.resize(reduced_count);
  meshopt_optimizeVertexCache(
      reduced.data(), reduced.data(), reduced.size(), vertices.size());
  return std::make_shared<RiggedMesh>(vertices, std::move(reduced));
}

auto reduce_distant_rigged_mesh(const RiggedMesh& mesh) -> std::shared_ptr<RiggedMesh> {
  const auto& vertices = mesh.get_vertices();
  const auto& indices = mesh.get_indices();
  // Low draws this copy only for small, already minimal characters. At
  // 60 pixels the error allowance is roughly a pixel. Keep original bone
  // weights and material seams, but allow subpixel components to disappear.
  constexpr std::size_t k_target_indices = 3U * 128U;
  constexpr float k_distant_error = 0.020F;
  if (indices.size() <= k_target_indices || indices.size() % 3U != 0U ||
      std::any_of(indices.begin(), indices.end(), [&](auto i) {
        return i >= vertices.size();
      })) {
    return nullptr;
  }

  std::vector<unsigned char> locked(vertices.size(), 0U);
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    const auto a = indices[i];
    const auto b = indices[i + 1U];
    const auto c = indices[i + 2U];
    if (vertices[a].color_role != vertices[b].color_role ||
        vertices[a].color_role != vertices[c].color_role) {
      locked[a] = locked[b] = locked[c] = 1U;
    }
  }
  std::vector<std::uint32_t> reduced(indices.size());
  const auto count =
      meshopt_simplifyWithAttributes(reduced.data(),
                                     indices.data(),
                                     indices.size(),
                                     vertices.front().position_bone_local.data(),
                                     vertices.size(),
                                     sizeof(RiggedVertex),
                                     nullptr,
                                     0U,
                                     nullptr,
                                     0U,
                                     locked.data(),
                                     k_target_indices,
                                     k_distant_error,
                                     meshopt_SimplifyPrune,
                                     nullptr);
  if (count < 3U || count > indices.size() * 9U / 10U) {
    return nullptr;
  }
  reduced.resize(count);
  meshopt_optimizeVertexCache(reduced.data(), reduced.data(), count, vertices.size());
  return compact_mesh(vertices, std::move(reduced));
}

auto build_rigged_silhouette(const RiggedMesh& mesh) -> std::shared_ptr<RiggedMesh> {
  const auto& vertices = mesh.get_vertices();
  const auto& indices = mesh.get_indices();
  if (indices.size() <= 3U * 128U || indices.size() % 3U != 0U ||
      std::any_of(indices.begin(), indices.end(), [&](auto i) {
        return i >= vertices.size();
      })) {
    return nullptr;
  }
  // Pick the original surface points nearest each corner of each joint's
  // material bounds. The projected patch is only a few pixels wide. Retain
  // original normals, UVs and weights, including on weapons and shields.
  struct Patch {
    std::array<float, 3> low;
    std::array<float, 3> high;
    std::array<float, 8> errors;
    std::array<std::uint32_t, 8> corners{};
  };
  const auto patch_key = [](const RiggedVertex& v) {
    auto const joint = std::max_element(v.bone_weights.begin(), v.bone_weights.end()) -
                       v.bone_weights.begin();
    return (static_cast<unsigned>(v.bone_indices[joint]) << 8U) | v.color_role;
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
  return compact_mesh(vertices, std::move(reduced));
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
