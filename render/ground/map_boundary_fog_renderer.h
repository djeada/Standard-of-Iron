#pragma once

#include <memory>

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

  // The land around the map; null without a map.
  [[nodiscard]] auto mesh() const -> const Mesh* { return m_mesh.get(); }

  void submit(FrameSubmitter& renderer, const DrawResources* resources) override;
  void for_each_mesh(const MeshVisitor& visit) const override;

private:
  void build_mountains();

  int m_width = 0;
  int m_height = 0;
  float m_tile_size = 1.0F;
  std::unique_ptr<Mesh> m_mesh;
};

} // namespace Render::GL
