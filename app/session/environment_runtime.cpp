#include "app/session/environment_runtime.h"

#include <QMatrix4x4>

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "app/audio/weather_audio.h"
#include "game/core/component.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/map/environment_lighting.h"
#include "game/map/scatter/scatter_world.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/rain_manager.h"
#include "game/visuals/farm_hedgerow.h"
#include "game/visuals/town_layout.h"
#include "render/entity/home_renderer_common.h"
#include "render/ground/rain_renderer.h"
#include "render/ground/terrain_scatter_manager.h"
#include "render/ground/tree_renderer.h"
#include "render/scene/scene_renderer.h"

namespace App::Session {

EnvironmentRuntime::EnvironmentRuntime()
    : m_rain_manager(std::make_unique<Game::Systems::RainManager>())
    , m_weather_audio(std::make_unique<App::Core::WeatherAudio>())
    , m_clock(std::make_unique<Game::Map::EnvironmentClock>())
    , m_ambient(std::make_unique<AmbientStateManager>()) {
}

EnvironmentRuntime::~EnvironmentRuntime() = default;

void EnvironmentRuntime::configure_rain(const Game::Systems::LevelSnapshot& level,
                                        Render::GL::RainRenderer* rain) {
  if (m_rain_manager) {
    m_rain_manager->configure(level.rain, level.biome_seed);
  }

  if (m_weather_audio) {
    m_weather_audio->stop();
    if (level.rain.enabled) {
      m_weather_audio->preload(level.rain.type);
    }
  }

  if (rain == nullptr) {
    return;
  }

  rain->configure(level.rain.type);
  rain->set_enabled(level.rain.enabled);
  rain->set_wind_strength(level.rain.wind_strength);
  rain->set_wind_direction_deg(level.rain.wind_direction_deg);

  const float initial_intensity =
      m_rain_manager ? m_rain_manager->get_intensity()
                     : (level.rain.enabled ? level.rain.intensity : 0.0F);
  rain->set_intensity(initial_intensity);
}

void EnvironmentRuntime::reset_clock(const Game::Systems::LevelSnapshot& level) {
  if (m_clock) {
    m_clock->reset(level.environment);
  }
}

void EnvironmentRuntime::restore_after_load(const Game::Systems::LevelSnapshot& level,
                                            Render::GL::Renderer* renderer,
                                            Render::GL::RainRenderer* rain) {
  if (m_clock) {
    m_clock->restore(level.environment, level.environment_clock);
    if (renderer != nullptr) {
      renderer->set_environment_lighting(m_clock->lighting());
    }
  }

  if (m_rain_manager) {
    configure_rain(level, rain);
    m_rain_manager->restore(level.weather_runtime);
    if (rain != nullptr) {
      rain->set_intensity(m_rain_manager->get_intensity());
    }
  }
}

void EnvironmentRuntime::capture_into(Game::Systems::LevelSnapshot& level) const {
  if (m_clock) {
    level.environment = m_clock->definition();
    level.environment_clock = m_clock->snapshot();
  }
  if (m_rain_manager) {
    level.weather_runtime = m_rain_manager->snapshot();
  }
}

namespace {

struct LocalTree {
  float x;
  float z;
  float scale;
  float y{0.0F};
};

// Off the platform (it reaches x 1.92, z 1.62) and far enough from the keep
// and its corner towers that the fronds clear the merlons: nearer in, the
// trunk rose out of the front tower and the crowns sat in the walls.
constexpr std::array<LocalTree, 2> k_punic_barracks_palms{
    {{1.70F, 2.45F, 0.42F}, {-2.55F, -0.55F, 0.50F}}};
constexpr LocalTree k_punic_roof_cypress{0.62F, 0.62F, 0.17F, 1.33F};

auto building_is_standing(const Engine::Core::UnitComponent& unit) -> bool {
  return unit.health > 0;
}

void anchor(std::vector<Render::GL::AnchoredTree>& out,
            const Engine::Core::TransformComponent& transform,
            const LocalTree& local,
            Game::Map::TreeSpecies species,
            std::uint32_t seed) {
  QMatrix4x4 model;
  model.translate(transform.position.x, transform.position.y, transform.position.z);
  model.rotate(transform.rotation.y, 0.0F, 1.0F, 0.0F);
  model.scale(transform.scale.x, transform.scale.y, transform.scale.z);
  const QVector3D world = model.map(QVector3D(local.x, local.y, local.z));
  const float rotation = static_cast<float>(seed % 360U);
  out.push_back(Render::GL::AnchoredTree{.species = species,
                                         .position = world,
                                         .scale = local.scale * transform.scale.y,
                                         .rotation = rotation,
                                         .seed = seed,
                                         .grounded = local.y <= 0.0F});
}

auto collect_building_trees(Game::Session::SessionContext& session)
    -> std::vector<Render::GL::AnchoredTree> {
  std::vector<Render::GL::AnchoredTree> trees;
  auto& world = session.world();
  const auto& biome = session.terrain().biome_settings();
  const bool cold = biome.ground_type == Game::Map::GroundType::AlpineMix ||
                    biome.snow_coverage >= 0.30F;
  for (auto [entity_id, farm, transform, unit] :
       world.view<const Engine::Core::FarmComponent,
                  const Engine::Core::TransformComponent,
                  const Engine::Core::UnitComponent>()) {
    if (!building_is_standing(unit)) {
      continue;
    }
    const auto seed = static_cast<std::uint32_t>(entity_id) * 2654435761U;
    const float yaw = transform.rotation.y * 0.01745329252F;
    const float cos_yaw = std::cos(yaw);
    const float sin_yaw = std::sin(yaw);
    std::uint32_t salt = 0;
    for (const auto& plant : Game::Visuals::farm_hedge_plants(farm.harvests, seed)) {
      const QVector3D at(transform.position.x + plant.x * cos_yaw + plant.z * sin_yaw,
                         transform.position.y,
                         transform.position.z - plant.x * sin_yaw + plant.z * cos_yaw);
      const std::uint32_t plant_seed = seed + (++salt) * 7919U;
      trees.push_back(
          Render::GL::AnchoredTree{.species = cold ? Game::Map::TreeSpecies::Pine
                                                   : Game::Map::TreeSpecies::Olive,
                                   .position = at,
                                   .scale = plant.scale,
                                   .rotation = static_cast<float>(plant_seed % 360U),
                                   .seed = plant_seed,
                                   .grounded = true});
    }
  }
  for (auto [entity_id, unit] : world.view<Engine::Core::UnitComponent>()) {
    if (unit.nation_id != Game::Systems::NationID::Carthage ||
        !building_is_standing(unit)) {
      continue;
    }
    const bool barracks = unit.spawn_type == Game::Units::SpawnType::Barracks;
    const bool home = unit.spawn_type == Game::Units::SpawnType::Home;
    if (!barracks && !home) {
      continue;
    }
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(entity_id);
    if (transform == nullptr) {
      continue;
    }
    const auto id = static_cast<std::uint32_t>(entity_id);
    if (barracks) {
      std::uint32_t salt = 0;
      for (const LocalTree& palm : k_punic_barracks_palms) {
        anchor(trees,
               *transform,
               palm,
               cold ? Game::Map::TreeSpecies::Pine : Game::Map::TreeSpecies::Palm,
               id * 2654435761U + (++salt));
      }
      continue;
    }
    const auto seed = Render::GL::home_placement_seed(
        transform->position.x, transform->position.z, id);
    using Terrace = Game::Visuals::Town::TerraceTraits;
    auto const terrace =
        Game::Visuals::Town::terrace_traits(Render::GL::home_visual_variant(seed));
    if (terrace.feature == Terrace::Feature::LightWell) {
      anchor(trees,
             *transform,
             k_punic_roof_cypress,
             Game::Map::TreeSpecies::Cypress,
             seed);
    }
  }
  return trees;
}

} // namespace

void EnvironmentRuntime::reset_ambient() {
  m_ambient = std::make_unique<AmbientStateManager>();
  Engine::Core::EventManager::instance().publish(Engine::Core::AmbientStateChangedEvent(
      Engine::Core::AmbientState::PEACEFUL, Engine::Core::AmbientState::PEACEFUL));
}

void EnvironmentRuntime::sync_scatter_world_props(
    Game::Session::SessionContext& session,
    Render::GL::TerrainScatterManager* scatter) {
  auto& terrain_service = session.terrain();
  if (scatter == nullptr || !terrain_service.is_initialized() ||
      terrain_service.get_height_map() == nullptr) {
    return;
  }

  std::shared_ptr<const Game::Map::ScatterWorld> snapshot;
  const auto world_snapshot = [&]() -> std::shared_ptr<const Game::Map::ScatterWorld> {
    if (snapshot == nullptr) {

      snapshot = Game::Map::ScatterWorld::capture(terrain_service,
                                                  session.building_collision());
    }
    return snapshot;
  };

  const auto visibility = session.visibility().snapshot_ptr();
  if (m_remembered_props.sync(terrain_service.world_props(),
                              terrain_service.world_props_revision(),
                              terrain_service.authored_world_props_revision(),
                              visibility.get(),
                              [&terrain_service](const Game::Map::WorldProp& prop) {
                                return terrain_service.world_prop_world_position(prop);
                              })) {
    scatter->set_world_view(Render::WorldView::of(session));
    scatter->schedule_runtime_world_props_refresh(m_remembered_props.props(),
                                                  world_snapshot());
  }

  std::vector<Render::GL::AnchoredTree> trees = collect_building_trees(session);
  if (!m_anchored_trees_synced || trees != m_anchored_trees) {
    scatter->set_world_view(Render::WorldView::of(session));
    scatter->schedule_anchored_trees(trees, world_snapshot());
    m_anchored_trees = std::move(trees);
    m_anchored_trees_synced = true;
  }

  if (scatter->wants_world_snapshot()) {
    scatter->provide_world_snapshot(world_snapshot());
  }
}

void EnvironmentRuntime::release() {
  if (m_weather_audio) {
    m_weather_audio->stop();
  }
  m_weather_audio.reset();
  m_rain_manager.reset();
}

} // namespace App::Session
