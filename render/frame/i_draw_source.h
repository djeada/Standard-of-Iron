#pragma once

#include "render/frame/world_view.h"
#include "render/geom/mesh.h"

namespace Render::GL {

class FrameSubmitter;
class DrawResources;

struct IDrawSource {
  virtual ~IDrawSource() = default;
  virtual void submit(FrameSubmitter& renderer, const DrawResources* resources) = 0;

  // Every mesh it will ever draw, for sending them while a map loads.
  virtual void for_each_mesh(const MeshVisitor& visit) const { (void)visit; }

  virtual void set_world_view(const Render::WorldView& view) noexcept {
    m_world_view = view;
  }
  [[nodiscard]] auto world() const noexcept -> const Render::WorldView& {
    return m_world_view;
  }

protected:
  Render::WorldView m_world_view;
};

} // namespace Render::GL
