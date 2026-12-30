#include "render/backend/command_executor_common.h"

namespace Render::GL {

// Nothing takes as long as painting the ground, and in a city most of it lies under
// streets. Where there are roads it only leaves its depth at first. Then they mark
// where they hide it, and it is painted around those places.
void Backend::draw_ground(PipelineDrawContext& context) {
  const auto for_each = [&context](DrawCmdType type, const auto& draw) {
    for (const PreparedBatch& batch : context.queue.prepared_batches()) {
      if (batch.type == type) {
        draw(batch);
      }
    }
  };
  const auto paint = [&] {
    for_each(DrawCmdType::TerrainSurface, [&](const PreparedBatch& ground) {
      m_terrain_pipeline->draw_surfaces(ground, context);
    });
  };

  bool roads = false;
  if (m_water_pipeline != nullptr) {
    for_each(DrawCmdType::TerrainFeature, [&](const PreparedBatch& features) {
      roads = roads || BackendPipelines::WaterPipeline::shows_road(features, context);
    });
  }
  if (!roads) {
    paint();
    return;
  }

  {
    NoColorScope const no_color;
    for_each(DrawCmdType::TerrainSurface, [&](const PreparedBatch& ground) {
      m_terrain_pipeline->draw_depth(ground, context);
    });
    DepthMaskScope const no_depth(false);
    StencilScope const mark(GL_ALWAYS, GL_REPLACE);
    for_each(DrawCmdType::TerrainFeature, [&](const PreparedBatch& features) {
      m_water_pipeline->draw_solid_roads(features, context);
    });
  }
  DepthMaskScope const no_depth(false);
  DepthFuncScope const where_it_was(GL_LEQUAL);
  StencilScope const around_the_marks(GL_NOTEQUAL, GL_KEEP);
  paint();
}

} // namespace Render::GL
