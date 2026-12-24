#pragma once

#include <QVector3D>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "render/geom/detail_levels.h"

namespace Render::GL {

struct Vertex {
  std::array<float, 3> position{};
  std::array<float, 3> normal{};
  std::array<float, 2> tex_coord{};
  std::uint8_t color_role{0};
  std::array<std::uint8_t, 3> padding{};

  std::array<std::uint8_t, 4> bone_indices{};
  std::array<float, 4> bone_weights{};
};

// A part of a mesh that is drawn or left out as a whole: a stretch of its indices, and
// the box around what they draw.
struct MeshPiece {
  QVector3D low;
  QVector3D high;
  std::uint32_t first_index{0};
  std::uint32_t index_count{0};
};

// What a mesh is drawn as from further away.
struct CoarserMeshes {
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  // Every version, the mesh itself first. In the buffers the others follow it.
  DetailLevels levels;
  // They differ from the mesh around the y axis alone, so that stretching it along
  // that axis makes them no worse.
  bool about_axis{false};
};

class Mesh {
public:
  Mesh(const std::vector<Vertex>& vertices, const std::vector<unsigned int>& indices);
  ~Mesh();

  Mesh(const Mesh&) = delete;
  auto operator=(const Mesh&) -> Mesh& = delete;
  Mesh(Mesh&&) = delete;
  auto operator=(Mesh&&) -> Mesh& = delete;

  [[nodiscard]] auto id() const noexcept -> std::uint64_t { return m_id; }
  [[nodiscard]] auto lifetime() const noexcept -> std::weak_ptr<const void> {
    return m_lifetime;
  }

  [[nodiscard]] auto get_vertices() const -> const std::vector<Vertex>& {
    return m_vertices;
  }
  [[nodiscard]] auto get_indices() const -> const std::vector<unsigned int>& {
    return m_indices;
  }
  // Whoever reads the vertices and indices above gets the mesh itself and nothing else.
  [[nodiscard]] auto coarser() const noexcept -> const CoarserMeshes& {
    return m_coarser;
  }
  [[nodiscard]] auto levels() const noexcept -> const DetailLevels& {
    return m_coarser.levels;
  }
  void set_coarser(CoarserMeshes coarser) { m_coarser = std::move(coarser); }

  // One piece with all of it, unless whoever made the mesh cut it up. The pieces follow
  // each other in the indices.
  [[nodiscard]] auto pieces() const noexcept -> std::span<const MeshPiece> {
    return m_pieces.empty() ? std::span<const MeshPiece>(&m_whole, 1U)
                            : std::span<const MeshPiece>(m_pieces);
  }
  // Cuts the mesh into pieces with so many indices each.
  void cut_into_pieces(std::span<const std::uint32_t> index_counts);

  [[nodiscard]] auto bounds_center() const noexcept -> const QVector3D& {
    return m_bounds_center;
  }
  [[nodiscard]] auto bounds_radius() const noexcept -> float { return m_bounds_radius; }

  [[nodiscard]] auto clone_with_filtered_indices(
      const std::function<
          bool(unsigned int, unsigned int, unsigned int, const std::vector<Vertex>&)>&
          predicate) const -> std::unique_ptr<Mesh> {
    if (!predicate) {
      return nullptr;
    }

    std::vector<unsigned int> filtered;
    filtered.reserve(m_indices.size());
    for (std::size_t i = 0; i + 2 < m_indices.size(); i += 3) {
      unsigned int a = m_indices[i];
      unsigned int b = m_indices[i + 1];
      unsigned int c = m_indices[i + 2];
      if (!predicate(a, b, c, m_vertices)) {
        filtered.push_back(a);
        filtered.push_back(b);
        filtered.push_back(c);
      }
    }

    if (filtered.empty()) {
      return nullptr;
    }

    return std::make_unique<Mesh>(m_vertices, filtered);
  }

private:
  std::vector<Vertex> m_vertices;
  std::vector<unsigned int> m_indices;
  CoarserMeshes m_coarser;
  MeshPiece m_whole;
  std::vector<MeshPiece> m_pieces;
  QVector3D m_bounds_center;
  float m_bounds_radius = 0.0F;
  std::uint64_t m_id;
  std::shared_ptr<const int> m_lifetime;
};

using MeshVisitor = std::function<void(const Mesh&)>;

// One mesh with a piece for each of `parts`, in their order; null if they are all
// empty.
[[nodiscard]] auto
join_as_pieces(std::span<const std::unique_ptr<Mesh>> parts) -> std::unique_ptr<Mesh>;

auto create_quad_mesh() -> std::unique_ptr<Mesh>;
auto create_cube_mesh() -> std::unique_ptr<Mesh>;
auto create_plane_mesh(float width,
                       float height,
                       int subdivisions = 1) -> std::unique_ptr<Mesh>;

} // namespace Render::GL
