#include "render/ground/graveyard_renderer.h"

#include <QVector4D>

#include <algorithm>
#include <cmath>

#include "game/map/scatter/ground_utils.h"
#include "game/map/scatter/scatter_world.h"
#include "map/biome_settings.h"
#include "map/terrain.h"
#include "map/terrain_service.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/frame_submitter.h"
#include "render/geom/props/graveyard_mesh.h"
#include "render/ground/scatter/scatter_generators.h"
#include "render/ground/scatter_runtime.h"

namespace {

using namespace Render::Ground;

const QVector3D k_grave_fire(0.30F, 1.00F, 0.72F);
const QVector3D k_grave_fire_light(0.34F, 0.92F, 0.70F);

} // namespace

namespace Render::GL {

GraveyardRenderer::GraveyardRenderer(Game::Map::WorldProp::Type type)
    : m_type(type) {
}

GraveyardRenderer::~GraveyardRenderer() = default;

void GraveyardRenderer::configure(
    const Game::Map::TerrainHeightMap& height_map,
    const Game::Map::BiomeSettings& biome_settings,
    const std::vector<Game::Map::WorldProp>& world_props) {
  configure_biome_common(biome_settings);
  m_state.track_visible_instances = true;
  m_state.params.light_direction = m_light_direction;
  (void)height_map;
  adopt_generated(Ground::Scatter::generate_graveyard_props(
      {{}, nullptr, m_biome_settings, world().terrain_or_empty(), world_props},
      m_type));
}

void GraveyardRenderer::set_light_direction(const QVector3D& dir) {
  set_light_direction_common(dir, PropBatchParams::default_light_direction());
}

void GraveyardRenderer::submit(FrameSubmitter& renderer,
                               const DrawResources* resources) {
  bool const mausoleum = m_type == Game::Map::WorldProp::Type::Mausoleum;
  auto const species = mausoleum ? TerrainScatterCmd::Species::Mausoleum
                                 : TerrainScatterCmd::Species::Graves;
  if (submit_prop_common(renderer, resources, species) == 0) {
    return;
  }
  if (environment_night_amount(renderer.environment_lighting()) <= 0.01F) {
    return;
  }
  for (const auto& inst : m_state.visible_instances) {
    if (mausoleum) {
      submit_bowl_fires(renderer, inst);
    } else {
      submit_soul_light(renderer, inst);
    }
  }
}

void GraveyardRenderer::submit_soul_light(FrameSubmitter& renderer,
                                          const PropInstanceGpu& inst) {
  // Only some plots are restless; a light over every one would flatten the
  // dark the yard is meant to keep.
  float const rotation = inst.color_rot.w();
  if (std::fabs(std::sin(rotation * 7.0F)) > 0.45F) {
    return;
  }
  const QVector3D at = inst.pos_scale.toVector3D();
  const float scale = std::max(inst.pos_scale.w(), 0.1F);
  if (!renderer.submission_visibility().accepts_sphere(
          at, scale, SubmissionFogMode::VisibleOnly)) {
    return;
  }
  const float time = m_state.params.time;
  const float phase = rotation * 3.1F + at.x() * 0.17F;
  const float drift = std::sin(time * 0.7F + phase);
  const QVector3D wisp = at + QVector3D(std::cos(time * 0.41F + phase) * scale * 0.45F,
                                        scale * (0.42F + 0.10F * drift),
                                        std::sin(time * 0.33F + phase) * scale * 0.45F);
  const float breath = 0.65F + 0.35F * std::sin(time * 1.9F + phase * 2.0F);
  renderer.burning_flame(wisp, k_grave_fire, 0.09F, 0.55F * breath, time + phase);

  Render::LocalLight light;
  light.position = wisp;
  light.color = k_grave_fire_light;
  light.radius = 3.6F * scale;
  light.intensity = 0.30F * breath;
  renderer.local_light(light);
}

void GraveyardRenderer::submit_bowl_fires(FrameSubmitter& renderer,
                                          const PropInstanceGpu& inst) {
  namespace Mesh = Render::GL::BackendPipelines;
  const QVector3D at = inst.pos_scale.toVector3D();
  const float scale = std::max(inst.pos_scale.w(), 0.1F);
  if (!renderer.submission_visibility().accepts_sphere(
          at, scale * 2.0F, SubmissionFogMode::VisibleOnly)) {
    return;
  }
  // The prop shaders turn a model as [[c, s], [-s, c]] * local.
  const float rotation = inst.color_rot.w();
  const float cosine = std::cos(rotation);
  const float sine = std::sin(rotation);
  const float time = m_state.params.time;
  for (float const side : {-1.0F, 1.0F}) {
    const float lx = side * Mesh::k_mausoleum_bowl_x * scale;
    const float lz = Mesh::k_mausoleum_bowl_z * scale;
    const QVector3D bowl =
        at + QVector3D(cosine * lx + sine * lz,
                       (Mesh::k_mausoleum_bowl_height + 0.08F) * scale,
                       -sine * lx + cosine * lz);
    const float phase = rotation + side * 1.7F + at.z() * 0.13F;
    const float flicker = 0.86F + 0.10F * std::sin(time * 7.1F + phase) +
                          0.04F * std::sin(time * 13.3F + phase * 1.7F);
    renderer.burning_flame(
        bowl, k_grave_fire, 0.14F * scale, 1.10F * flicker, time + phase);

    Render::LocalLight light;
    light.position = bowl + QVector3D(0.0F, 0.25F * scale, 0.0F);
    light.color = k_grave_fire_light;
    light.radius = 2.8F * scale;
    light.intensity = 0.34F * flicker;
    renderer.local_light(light);
  }
}

auto GraveyardRenderer::plan_world_props_refresh(
    std::vector<Game::Map::WorldProp> world_props,
    std::shared_ptr<const Game::Map::ScatterWorld> world)
    -> Ground::Scatter::ScatterJob {
  return [this,
          type = m_type,
          biome = m_biome_settings,
          world_props = std::move(world_props),
          world = std::move(world)]() mutable -> Ground::Scatter::ScatterAdoption {
    auto instances = Ground::Scatter::generate_graveyard_props(
        {{}, nullptr, biome, world->terrain(), world_props, world.get()}, type);
    return [this, instances = std::move(instances)]() mutable {
      adopt_generated(std::move(instances));
    };
  };
}

} // namespace Render::GL
