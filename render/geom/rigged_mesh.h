#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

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

// Triangles of a mesh that are drawn with the same settings.
struct RiggedIndexRange {
  std::size_t first{0};
  std::size_t count{0};
  // Every vertex follows a single bone.
  bool rigid{false};
  // The triangles form closed surfaces, so their back faces are never visible.
  bool closed{false};
};

class RiggedMesh {
public:
  // The first closed_index_count indices must form closed surfaces that are wound
  // outwards. Leave it at zero when that is not known.
  RiggedMesh(std::vector<RiggedVertex> vertices,
             std::vector<std::uint32_t> indices,
             std::size_t closed_index_count = 0U);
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
  // Closed ranges come first. Some ranges may be empty.
  [[nodiscard]] auto
  index_ranges() const noexcept -> const std::array<RiggedIndexRange, 4>& {
    return m_index_ranges;
  }
  [[nodiscard]] auto rigid_index_count() const noexcept -> std::size_t;
  [[nodiscard]] auto rigid_skinning() const noexcept -> bool {
    return !m_indices.empty() && rigid_index_count() == m_indices.size();
  }

private:
  std::uint64_t m_id = next_id();
  static auto next_id() noexcept -> std::uint64_t;
  std::vector<RiggedVertex> m_vertices;
  std::vector<std::uint32_t> m_indices;
  std::array<RiggedIndexRange, 4> m_index_ranges{{
      {.rigid = true, .closed = true},
      {.rigid = false, .closed = true},
      {.rigid = true, .closed = false},
      {.rigid = false, .closed = false},
  }};
  std::shared_ptr<const int> m_lifetime;
};

} // namespace Render::GL
