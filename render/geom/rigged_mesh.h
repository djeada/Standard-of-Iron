#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "render/geom/detail_levels.h"

namespace Render::GL {

struct RiggedVertex {
  std::array<float, 3> position_bone_local{};
  std::array<float, 3> normal_bone_local{};
  std::array<float, 2> tex_coord{};
  std::array<std::uint8_t, 4> bone_indices{};
  std::array<float, 4> bone_weights{};
  std::uint8_t color_role{0};
  std::array<std::uint8_t, 3> padding{};
};

class RiggedMesh {
public:
  // `levels` says where the versions of the mesh lie in its indices. Left out, all of
  // them make up the only one, and any of its triangles may be seen from behind.
  RiggedMesh(std::vector<RiggedVertex> vertices,
             std::vector<std::uint32_t> indices,
             const DetailLevels& levels = {});
  ~RiggedMesh();

  RiggedMesh(const RiggedMesh&) = delete;
  auto operator=(const RiggedMesh&) -> RiggedMesh& = delete;
  RiggedMesh(RiggedMesh&&) = delete;
  auto operator=(RiggedMesh&&) -> RiggedMesh& = delete;

  [[nodiscard]] auto id() const noexcept -> std::uint64_t { return m_id; }
  [[nodiscard]] auto lifetime() const noexcept -> std::weak_ptr<const void> {
    return m_lifetime;
  }

  [[nodiscard]] auto get_vertices() const noexcept -> const std::vector<RiggedVertex>& {
    return m_vertices;
  }
  [[nodiscard]] auto get_indices() const noexcept -> const std::vector<std::uint32_t>& {
    return m_indices;
  }
  [[nodiscard]] auto vertex_count() const noexcept -> std::size_t {
    return m_vertices.size();
  }
  [[nodiscard]] auto index_count() const noexcept -> std::size_t {
    return m_indices.size();
  }
  [[nodiscard]] auto levels() const noexcept -> const DetailLevels& { return m_levels; }
  // How far its corners lie from the point it stands on.
  [[nodiscard]] auto reach() const noexcept -> float { return m_reach; }

private:
  std::uint64_t m_id = next_id();
  static auto next_id() noexcept -> std::uint64_t;
  std::vector<RiggedVertex> m_vertices;
  std::vector<std::uint32_t> m_indices;
  DetailLevels m_levels;
  float m_reach{0.0F};
  std::shared_ptr<const int> m_lifetime;
};

} // namespace Render::GL
