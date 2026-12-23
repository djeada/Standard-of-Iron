#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include "render/geom/grid_surface.h"
#include "render/geom/mesh.h"

namespace Render::GL {

// The mesh of a reduced grid, with one piece for each of its squares.
// `vertex_at(corner)` makes the vertex of a corner; it is asked once for every corner
// that is left.
template <typename VertexAt>
[[nodiscard]] auto make_grid_mesh(const GridSurface& surface,
                                  int columns,
                                  int rows,
                                  const VertexAt& vertex_at) -> std::unique_ptr<Mesh> {
  constexpr std::uint32_t k_none = std::numeric_limits<std::uint32_t>::max();
  std::vector<std::uint32_t> numbers(
      static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), k_none);
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  std::vector<std::uint32_t> pieces;
  for (int down = 0; down < surface.pieces_down(); ++down) {
    for (int across = 0; across < surface.pieces_across(); ++across) {
      const std::size_t first = indices.size();
      surface.triangles(across, down, [&](const GridSurface::Triangle& triangle) {
        for (const GridSurface::Corner& corner : triangle) {
          std::uint32_t& number = numbers[(static_cast<std::size_t>(corner.row) *
                                           static_cast<std::size_t>(columns)) +
                                          static_cast<std::size_t>(corner.column)];
          if (number == k_none) {
            number = static_cast<std::uint32_t>(vertices.size());
            vertices.push_back(vertex_at(corner));
          }
          indices.push_back(number);
        }
      });
      pieces.push_back(static_cast<std::uint32_t>(indices.size() - first));
    }
  }
  if (indices.empty()) {
    return nullptr;
  }
  auto mesh = std::make_unique<Mesh>(vertices, indices);
  mesh->cut_into_pieces(pieces);
  return mesh;
}

} // namespace Render::GL
