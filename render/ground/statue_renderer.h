#pragma once

#include <QVector3D>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "game/map/biome_settings.h"
#include "game/map/map_definition.h"
#include "game/map/terrain.h"
#include "render/frame/decoration_gpu.h"
#include "render/geom/props/sculpted_props.h"
#include "render/ground/scatter_renderer_base.h"

namespace Render::GL {
class FrameSubmitter;

// Draws the statues of a map. There are several figures, and one command draws
// only one of them, so each figure keeps its own instances.
class StatueRenderer : public IScatterSource {
public:
  StatueRenderer();
  ~StatueRenderer() override;

  void configure(const Game::Map::TerrainHeightMap& height_map,
                 const Game::Map::BiomeSettings& biome_settings,
                 const std::vector<Game::Map::WorldProp>& world_props = {});

  [[nodiscard]] auto
  plan_world_props_refresh(std::vector<Game::Map::WorldProp> world_props,
                           std::shared_ptr<const Game::Map::ScatterWorld> world)
      -> Render::Ground::Scatter::ScatterJob;

  void submit(FrameSubmitter& renderer, const DrawResources* resources) override;

  [[nodiscard]] auto is_gpu_ready() const -> bool override;
  [[nodiscard]] auto instance_count() const -> std::size_t override;
  [[nodiscard]] auto instance_bytes() const -> std::size_t override;
  [[nodiscard]] auto instance_stride() const -> std::size_t override;
  [[nodiscard]] auto
  last_sync_stats() const -> Render::Ground::Scatter::SyncStats override;
  void clear() override;
  void set_instance_budget(std::size_t budget) override;
  [[nodiscard]] auto instance_budget() const -> std::size_t override;
  [[nodiscard]] auto budget_hit() const -> bool override;
  void set_light_direction(const QVector3D& dir) override;

private:
  using Instances = std::vector<PropInstanceGpu>;

  class Figure final : public ScatterRendererBase<PropInstanceGpu, PropBatchParams> {
  public:
    Figure();
    void adopt(Instances instances);
    void
    show(FrameSubmitter& renderer, const DrawResources* resources, std::uint8_t model);
    void light_votives(FrameSubmitter& renderer, float night) const;

    void set_light_direction(const QVector3D& dir) override;
    void submit(FrameSubmitter& renderer, const DrawResources* resources) override;
  };

  static constexpr std::size_t k_figures = k_statues.size();
  using Cast = std::array<Instances, k_figures>;

  [[nodiscard]] static auto
  cast_of(const Render::Ground::Scatter::ScatterRequest& request) -> Cast;
  void adopt(Cast cast);

  std::array<Figure, k_figures> m_figures;
  Game::Map::BiomeSettings m_biome_settings;
};

} // namespace Render::GL
