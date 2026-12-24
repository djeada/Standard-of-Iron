#include "render/ground/statue_renderer.h"

#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <utility>

#include "game/map/scatter/scatter_world.h"
#include "map/terrain_service.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/frame_submitter.h"
#include "render/ground/scatter/scatter_generators.h"

namespace {

// Between the two lamps at the foot of the plinth, in units of the model.
constexpr float k_votive_reach = 0.56F;
constexpr float k_votive_height = 0.20F;
constexpr float k_votive_radius_scale = 2.4F;
constexpr float k_votive_intensity = 0.42F;

} // namespace

namespace Render::GL {

StatueRenderer::Figure::Figure() {
  m_state.track_visible_instances = true;
}

void StatueRenderer::Figure::adopt(Instances instances) {
  m_state.reset_instances();
  adopt_generated(std::move(instances));
}

void StatueRenderer::Figure::set_light_direction(const QVector3D& dir) {
  set_light_direction_common(dir, PropBatchParams::default_light_direction());
}

void StatueRenderer::Figure::submit(FrameSubmitter& renderer,
                                    const DrawResources* resources) {
  show(renderer, resources, 0U);
}

void StatueRenderer::Figure::show(FrameSubmitter& renderer,
                                  const DrawResources* resources,
                                  std::uint8_t model) {
  submit_prop_common(renderer, resources, TerrainScatterCmd::Species::Statue, model);
}

void StatueRenderer::Figure::light_votives(FrameSubmitter& renderer,
                                           float night) const {
  float const time = m_state.params.time;
  for (const auto& inst : m_state.visible_instances) {
    QVector3D const statue_pos = inst.pos_scale.toVector3D();
    float const scale = std::max(inst.pos_scale.w(), 0.1F);
    if (!renderer.submission_visibility().accepts_sphere(
            statue_pos, scale, SubmissionFogMode::Revealed)) {
      continue;
    }
    float const rotation = inst.color_rot.w();
    float const phase = rotation * 2.3F + statue_pos.x() * 0.11F;
    float const flicker = 0.88F + 0.12F * std::sin(time * 6.1F + phase) *
                                      std::sin(time * 2.3F + phase * 0.7F);
    Render::LocalLight votive;
    votive.position = statue_pos + (QVector3D(std::cos(rotation) * k_votive_reach,
                                              k_votive_height,
                                              -std::sin(rotation) * k_votive_reach) *
                                    scale);
    votive.color = QVector3D(1.0F, 0.66F, 0.30F);
    votive.radius = std::clamp(scale * k_votive_radius_scale, 1.8F, 4.5F);
    votive.intensity = k_votive_intensity * night * flicker;
    renderer.local_light(votive);
  }
}

StatueRenderer::StatueRenderer() = default;
StatueRenderer::~StatueRenderer() = default;

void StatueRenderer::configure(const Game::Map::TerrainHeightMap& /*height_map*/,
                               const Game::Map::BiomeSettings& biome_settings,
                               const std::vector<Game::Map::WorldProp>& world_props) {
  m_biome_settings = biome_settings;
  adopt(cast_of(
      {{}, nullptr, m_biome_settings, world().terrain_or_empty(), world_props}));
}

auto StatueRenderer::plan_world_props_refresh(
    std::vector<Game::Map::WorldProp> world_props,
    std::shared_ptr<const Game::Map::ScatterWorld> world)
    -> Ground::Scatter::ScatterJob {
  return [this,
          biome = m_biome_settings,
          world_props = std::move(world_props),
          world = std::move(world)]() -> Ground::Scatter::ScatterAdoption {
    return [this,
            cast = cast_of({{},
                            nullptr,
                            biome,
                            world->terrain(),
                            world_props,
                            world.get()})]() mutable {
      adopt(std::move(cast));
    };
  };
}

auto StatueRenderer::cast_of(const Ground::Scatter::ScatterRequest& request) -> Cast {
  Cast cast;
  for (auto const& statue : Ground::Scatter::generate_statues(request)) {
    auto const model =
        std::distance(k_statues.begin(),
                      std::find(k_statues.begin(), k_statues.end(), statue.figure));
    cast[static_cast<std::size_t>(model)].push_back(statue.instance);
  }
  return cast;
}

void StatueRenderer::adopt(Cast cast) {
  for (std::size_t i = 0; i < k_figures; ++i) {
    m_figures[i].adopt(std::move(cast[i]));
  }
}

void StatueRenderer::submit(FrameSubmitter& renderer, const DrawResources* resources) {
  float const night = environment_night_amount(renderer.environment_lighting());
  for (std::size_t i = 0; i < k_figures; ++i) {
    m_figures[i].show(renderer, resources, static_cast<std::uint8_t>(i));
    // Nobody brings oil to a king whose name is forgotten.
    if (night > 0.01F && k_statues[i] != SculptedProp::StatueColossus) {
      m_figures[i].light_votives(renderer, night);
    }
  }
}

auto StatueRenderer::is_gpu_ready() const -> bool {
  return std::all_of(m_figures.begin(), m_figures.end(), [](const Figure& figure) {
    return figure.is_gpu_ready();
  });
}

auto StatueRenderer::instance_count() const -> std::size_t {
  std::size_t count = 0;
  for (auto const& figure : m_figures) {
    count += figure.instance_count();
  }
  return count;
}

auto StatueRenderer::instance_bytes() const -> std::size_t {
  return instance_count() * instance_stride();
}

auto StatueRenderer::instance_stride() const -> std::size_t {
  return sizeof(PropInstanceGpu);
}

auto StatueRenderer::last_sync_stats() const -> Ground::Scatter::SyncStats {
  Ground::Scatter::SyncStats stats{};
  for (auto const& figure : m_figures) {
    stats += figure.last_sync_stats();
  }
  return stats;
}

void StatueRenderer::clear() {
  for (auto& figure : m_figures) {
    figure.clear();
  }
}

void StatueRenderer::set_instance_budget(std::size_t budget) {
  for (auto& figure : m_figures) {
    figure.set_instance_budget(budget);
  }
}

auto StatueRenderer::instance_budget() const -> std::size_t {
  return m_figures.front().instance_budget();
}

auto StatueRenderer::budget_hit() const -> bool {
  return std::any_of(m_figures.begin(), m_figures.end(), [](const Figure& figure) {
    return figure.budget_hit();
  });
}

void StatueRenderer::set_light_direction(const QVector3D& dir) {
  for (auto& figure : m_figures) {
    figure.set_light_direction(dir);
  }
}

} // namespace Render::GL
