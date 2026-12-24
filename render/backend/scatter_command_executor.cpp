#include "render/backend/command_executor_common.h"

namespace Render::GL {

void Backend::execute_scatter_commands(const PreparedBatch& prepared,
                                       PipelineDrawContext& context) {
  m_scatter_run.clear();
  for (std::size_t i = 0; i < prepared.count; ++i) {
    m_scatter_run.push_back(&std::get<TerrainScatterCmdIndex>(
        context.queue.get_sorted(prepared.start + i)));
  }
  draw_scatter(m_scatter_run, context);
}

void Backend::draw_scatter(ScatterRun run, PipelineDrawContext& context) {
  if (run.empty()) {
    return;
  }
  using Species = TerrainScatterCmd::Species;
  const Species species = run.front()->species;
  if (species == Species::Grass) {
    m_terrain_pipeline->draw_grass(run, context);
    return;
  }
  if (!m_vegetation_pipeline) {
    return;
  }
  switch (species) {
  case Species::Grass:
    break;
  case Species::Stone:
    m_vegetation_pipeline->draw_stone(run, context);
    break;
  case Species::Plant:
  case Species::Pine:
  case Species::Olive:
  case Species::Cypress:
  case Species::Palm:
    m_vegetation_pipeline->draw_foliage(run, context);
    break;
  case Species::FireCamp:
    m_vegetation_pipeline->draw_firecamp(run, context);
    break;
  case Species::Tent:
  case Species::SupplyCart:
  case Species::WeaponRack:
  case Species::Ruins:
  case Species::DeadTree:
  case Species::IronOre:
  case Species::MagicShrine:
  case Species::CursedGoldVein:
  case Species::AbandonedHome:
  case Species::Statue:
  case Species::Graves:
  case Species::Mausoleum:
    m_vegetation_pipeline->draw_prop(run, context);
    break;
  }
}

} // namespace Render::GL
