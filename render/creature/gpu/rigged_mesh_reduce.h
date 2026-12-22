#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "render/frame/creature_lod.h"

namespace Render::GL {

class RiggedMesh;

// On-screen heights, in pixels, below which a creature is drawn from a reduced
// copy. Every copy may be off by the same fraction of a pixel at the height it
// takes over, so a smaller creature gets a coarser copy, not a rougher look.
inline constexpr std::array<float, 3> k_reduced_max_height_px{60.0F, 40.0F, 20.0F};
inline constexpr float k_reduced_max_error_px = 0.36F;

[[nodiscard]] constexpr auto reduced_mesh_error(std::size_t copy) noexcept -> float {
  return k_reduced_max_error_px / k_reduced_max_height_px[copy];
}

// The reduced copies of one creature mesh. An empty slot is served by the finer
// copy before it.
struct ReducedMeshes {
  std::array<std::shared_ptr<RiggedMesh>, k_reduced_max_height_px.size()> copies;

  // Level 0 is the full mesh, which this set doesn't hold; level n is copy n - 1.
  [[nodiscard]] auto at_level(std::size_t level) const noexcept -> RiggedMesh* {
    for (; level > 0U; --level) {
      if (const auto& copy = copies[level - 1U]) {
        return copy.get();
      }
    }
    return nullptr;
  }

  [[nodiscard]] auto unreferenced() const noexcept -> bool;

  auto operator==(const ReducedMeshes&) const -> bool = default;
};

[[nodiscard]] auto
build_reduced_meshes(const RiggedMesh& mesh,
                     Render::Creature::CreatureLOD lod) -> ReducedMeshes;

[[nodiscard]] auto reduce_rigged_mesh(const RiggedMesh& mesh,
                                      float max_error) -> std::shared_ptr<RiggedMesh>;

// Reduces across joints as well. The bend at a joint is then drawn by fewer
// triangles, which only shows on a creature larger than 40 pixels.
[[nodiscard]] auto reduce_small_rigged_mesh(const RiggedMesh& mesh, float max_error)
    -> std::shared_ptr<RiggedMesh>;

[[nodiscard]] auto
reduce_distant_rigged_mesh(const RiggedMesh& mesh) -> std::shared_ptr<RiggedMesh>;

[[nodiscard]] auto
build_rigged_silhouette(const RiggedMesh& mesh) -> std::shared_ptr<RiggedMesh>;

[[nodiscard]] auto rigged_mesh_height(const RiggedMesh& mesh) -> float;

} // namespace Render::GL
