#pragma once

#include <QVector3D>

#include <memory>
#include <vector>

#include "game/map/terrain.h"
#include "render/frame/i_draw_source.h"
#include "render/frame/terrain_scene_types.h"
#include "render/geom/mesh.h"

namespace Render::GL {
class FrameSubmitter;
class DrawResources;

class RoadRenderer : public IDrawSource {
public:
  RoadRenderer();
  ~RoadRenderer() override;

  void configure(const std::vector<Game::Map::RoadSegment>& road_segments,
                 const Game::Map::TerrainHeightMap& height_map);

  void submit(FrameSubmitter& renderer, const DrawResources* resources) override;

  void for_each_mesh(const MeshVisitor& visit) const override;

private:
  void build_meshes();

  std::vector<Game::Map::RoadSegment> m_road_segments;
  const Game::Map::TerrainHeightMap* m_height_map = nullptr;
  float m_tile_size = 1.0F;

  // All the roads of one style, or all the junctions, with a piece for each of them.
  struct Roads {
    std::unique_ptr<Mesh> mesh;
    QVector3D color;
    RoadSurfaceKind surface{RoadSurfaceKind::PackedEarth};
  };
  std::vector<Roads> m_roads;
};

} // namespace Render::GL
