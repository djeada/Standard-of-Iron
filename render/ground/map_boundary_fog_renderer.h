#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "render/frame/i_draw_source.h"
#include "render/geom/mesh.h"

namespace Render::GL {
class FrameSubmitter;
class DrawResources;

class MapBoundaryFogRenderer : public IDrawSource {
public:
  MapBoundaryFogRenderer() = default;
  ~MapBoundaryFogRenderer() override = default;

  void configure(int width, int height, float tile_size);

  [[nodiscard]] auto mountain_triangle_count() const -> std::size_t {
    return m_mountain_indices.size() / 3U;
  }

  [[nodiscard]] auto mountain_geometry_signature() const -> std::uint64_t {
    return m_mountain_geometry_signature;
  }

  [[nodiscard]] auto mountain_height_span() const -> float {
    return m_mountain_max_height - m_mountain_min_height;
  }

  void submit(FrameSubmitter& renderer, const DrawResources* resources) override;

private:
  void build_mountains();
  void ensure_mountain_mesh();

  int m_width = 0;
  int m_height = 0;
  float m_tile_size = 1.0F;
  std::vector<Vertex> m_mountain_vertices;
  std::vector<unsigned int> m_mountain_indices;
  std::uint64_t m_mountain_geometry_signature = 0U;
  float m_mountain_min_height = 0.0F;
  float m_mountain_max_height = 0.0F;
  std::unique_ptr<Mesh> m_mountain_mesh;
};

} // namespace Render::GL
