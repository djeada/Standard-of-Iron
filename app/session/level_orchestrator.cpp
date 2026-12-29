#include "app/session/level_orchestrator.h"

#include <QCoreApplication>
#include <QDebug>

#include <cstdint>
#include <optional>
#include <utility>

#include "app/session/loading_progress_tracker.h"
#include "app/session/skirmish_loader.h"
#include "app/world/minimap_manager.h"
#include "app/world/visibility_coordinator.h"
#include "game/core/startup_profiler.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/map_context.h"
#include "game/map/terrain_service.h"
#include "game/session/map_session.h"
#include "game/session/session_context.h"
#include "game/systems/ai_system.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/systems/troop_count_registry.h"
#include "game/systems/victory_service.h"
#include "render/frame/world_view.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"
#include "utils/resource_utils.h"

void prewarm_match_render_templates(Engine::Core::World& world,
                                    const AppSceneContext& scene,
                                    LoadingProgressTracker* progress_tracker) {
  if (scene.renderer == nullptr) {
    return;
  }
  const Engine::Core::ScopedStartupPhase prewarm_phase("render.template_prewarm");

  auto& session =
      scene.session != nullptr ? *scene.session : Game::Session::session_for(world);
  scene.renderer->set_world_view(Render::WorldView::of(session));
  scene.renderer->prewarm_unit_templates(
      &world,
      [progress_tracker](
          const Render::GL::Renderer::TemplatePrewarmProgress& progress) -> bool {
        if (progress_tracker == nullptr) {
          return true;
        }

        QString detail;
        using Phase = Render::GL::Renderer::TemplatePrewarmProgress::Phase;
        switch (progress.phase) {
        case Phase::CollectingProfiles:
          detail = QCoreApplication::translate("LevelOrchestrator",
                                               "Mustering battle standards...");
          break;
        case Phase::BuildingCoreTemplates:
          detail = QCoreApplication::translate(
                       "LevelOrchestrator", "Preparing troop formations (%1 / %2)...")
                       .arg(progress.completed)
                       .arg(progress.total);
          break;
        case Phase::QueueingExtendedTemplates:
          detail = QCoreApplication::translate("LevelOrchestrator",
                                               "Staging reserve cohorts (%1)...")
                       .arg(progress.total);
          break;
        case Phase::Completed:
          detail = QCoreApplication::translate("LevelOrchestrator",
                                               "Army mustered and ready");
          break;
        case Phase::Cancelled:
          detail = QCoreApplication::translate("LevelOrchestrator", "Muster cancelled");
          break;
        }

        const float fraction = progress.total == 0
                                   ? 0.0F
                                   : static_cast<float>(progress.completed) /
                                         static_cast<float>(progress.total);
        const float muster =
            progress.phase == Phase::CollectingProfiles      ? 0.15F * fraction
            : progress.phase == Phase::BuildingCoreTemplates ? 0.15F + 0.85F * fraction
            : progress.phase == Phase::Cancelled             ? 0.0F
                                                             : 1.0F;
        progress_tracker->report_muster(detail, muster);
        QCoreApplication::processEvents();
        return !progress_tracker->has_failed();
      });
  scene.renderer->prime_building_ground(world);
}

auto LevelOrchestrator::load_skirmish(const QString& map_path,
                                      const QVariantList& player_configs,
                                      int selected_player_id,
                                      Engine::Core::World& world,
                                      const AppSceneContext& scene,
                                      Game::Systems::LevelSnapshot& level,
                                      EntityCache& entity_cache,
                                      Game::Systems::VictoryService* victory_service,
                                      MinimapManager* minimap_manager,
                                      VisibilityCoordinator* visibility_coordinator,
                                      OwnerUpdateCallback owner_update,
                                      bool allow_default_player_barracks,
                                      bool defer_ai_initialization,
                                      LoadingProgressTracker* progress_tracker)
    -> LevelLoadResult {

  LevelLoadResult result;
  result.updated_player_id = selected_player_id;

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(LoadingProgressTracker::LoadingStage::LOADING_MAP_DATA);
    QCoreApplication::processEvents();
  }

  entity_cache.reset();

  App::Core::SkirmishLoader loader(world, *scene.renderer, *scene.active_camera);

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(LoadingProgressTracker::LoadingStage::LOADING_TERRAIN);
    QCoreApplication::processEvents();
  }

  loader.set_terrain_renderer(scene.terrain);

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(LoadingProgressTracker::LoadingStage::LOADING_BIOME);
    QCoreApplication::processEvents();
  }

  loader.set_scatter_manager(scene.scatter);

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(
        LoadingProgressTracker::LoadingStage::LOADING_WATER_FEATURES);
    QCoreApplication::processEvents();
  }

  loader.set_feature_manager(scene.features);

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(LoadingProgressTracker::LoadingStage::LOADING_ROADS);
    QCoreApplication::processEvents();
  }

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(
        LoadingProgressTracker::LoadingStage::LOADING_ENVIRONMENT);
    QCoreApplication::processEvents();
  }

  loader.set_rain_renderer(scene.rain);

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(LoadingProgressTracker::LoadingStage::LOADING_FOG);
    QCoreApplication::processEvents();
  }

  loader.set_fog_renderer(scene.fog);
  loader.set_boundary_fog_renderer(scene.boundary_fog);
  loader.set_ambient_fog_renderer(scene.ambient_fog);

  loader.set_camp_start_enabled(allow_default_player_barracks);
  loader.set_on_owners_updated(std::move(owner_update));
  loader.set_on_visibility_initialized(
      [visibility_coordinator](
          Engine::Core::World& loaded_world,
          int local_owner_id,
          int map_width,
          int map_height,
          float tile_size,
          bool spectator_mode,
          const std::vector<Game::Map::ScoutedArea>& scouted_areas) {
        if (visibility_coordinator == nullptr) {
          return;
        }
        visibility_coordinator->initialize_for_world(loaded_world,
                                                     local_owner_id,
                                                     map_width,
                                                     map_height,
                                                     tile_size,
                                                     spectator_mode,
                                                     scouted_areas);
      });

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(LoadingProgressTracker::LoadingStage::LOADING_ENTITIES);
    QCoreApplication::processEvents();
  }

  std::optional<Engine::Core::ScopedStartupPhase> spawn_phase;
  spawn_phase.emplace("world.map_and_spawns");
  auto load_result = loader.start(map_path,
                                  player_configs,
                                  selected_player_id,
                                  allow_default_player_barracks,
                                  result.updated_player_id);
  if (Engine::Core::StartupProfiler::reporting_enabled()) {
    std::int64_t spawned_units = 0;
    for ([[maybe_unused]] auto entry : world.view<Engine::Core::UnitComponent>()) {
      ++spawned_units;
    }
    spawn_phase->add_items(spawned_units);
  }
  spawn_phase.reset();

  if (!load_result.ok) {
    result.success = false;
    result.error_message = load_result.error_message;
    if (progress_tracker != nullptr) {
      progress_tracker->report_error(load_result.error_message);
    }
    return result;
  }

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(LoadingProgressTracker::LoadingStage::LOADING_AUDIO);
    QCoreApplication::processEvents();
  }

  result.resolved_player_configs = load_result.resolved_player_configs;
  level.map_name = load_result.map_name;
  level.player_unit_id = load_result.player_unit_id;
  level.cam_fov = load_result.cam_fov;
  level.cam_near = load_result.cam_near;
  level.cam_far = load_result.cam_far;
  level.max_troops_per_player = load_result.max_troops_per_player;
  level.grid_width = load_result.grid_width;
  level.grid_height = load_result.grid_height;
  level.tile_size = load_result.tile_size;
  level.is_spectator_mode = load_result.is_spectator_mode;
  level.rain = load_result.rain_settings;
  level.biome_seed = load_result.biome_seed;
  level.lighting = load_result.lighting_state;
  level.environment = load_result.environment;

  Game::GameConfig::instance().set_max_troops_per_player(
      load_result.max_troops_per_player);

  if (load_result.has_focus_position && (scene.active_camera != nullptr)) {
    const auto framing = Game::GameConfig::instance().camera_reset_framing();
    scene.active_camera->set_rts_view(
        load_result.focus_position, framing.distance, framing.pitch, framing.yaw);
  }

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(
        LoadingProgressTracker::LoadingStage::GENERATING_MINIMAP);
    QCoreApplication::processEvents();
  }

  std::optional<Engine::Core::ScopedStartupPhase> map_systems_phase;
  map_systems_phase.emplace("world.map_systems");
  QString map_error;
  const Game::Map::MapContext map_context =
      Game::Map::MapContextStore::acquire(map_path, &map_error);
  if (map_context.valid()) {
    const auto& map_def = *map_context.definition();
    level.starting_resources = map_def.starting_resources;
    Game::Session::configure_map_systems(world, map_def, victory_service);
    if (minimap_manager != nullptr) {
      minimap_manager->generate_for_map(map_def,
                                        scene.session != nullptr
                                            ? scene.session->terrain().get_height_map()
                                            : nullptr);
      if (visibility_coordinator != nullptr) {
        visibility_coordinator->publish_current_frame(true);
      }
    }
  } else {
    qWarning() << "LevelOrchestrator: Failed to load map for minimap:" << map_error;
  }
  if (scene.session != nullptr) {
    scene.session->terrain().seal();
  } else {
    qWarning()
        << "LevelOrchestrator: no session in scene context; terrain left unsealed";
  }
  map_systems_phase.reset();

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(
        LoadingProgressTracker::LoadingStage::INITIALIZING_SYSTEMS);
    QCoreApplication::processEvents();
  }

  if (!defer_ai_initialization) {
    if (auto* ai_system = world.get_system<Game::Systems::AISystem>()) {
      ai_system->reinitialize();
    }
  }

  {
    const Engine::Core::ScopedStartupPhase registry_phase("world.registry_rebuild");
    auto& session = Game::Session::session_for(world);
    auto& troops = session.troop_counts();
    troops.rebuild_from_world(world);

    auto& stats_registry = session.stats();
    stats_registry.rebuild_from_world(world);

    auto& owner_registry = session.owners();
    const auto& all_owners = owner_registry.get_all_owners();
    for (const auto& owner : all_owners) {
      if (owner.type == Game::Systems::OwnerType::Player ||
          owner.type == Game::Systems::OwnerType::AI) {
        stats_registry.mark_game_start(owner.owner_id);
      }
    }
  }

  {
    const Engine::Core::ScopedStartupPhase nav_phase("world.nav_prewarm");
    Game::Systems::NavGrid::prewarm();
  }

  prewarm_match_render_templates(world, scene, progress_tracker);

  if (progress_tracker != nullptr) {
    progress_tracker->set_stage(LoadingProgressTracker::LoadingStage::FINALIZING);
    QCoreApplication::processEvents();
  }

  result.success = true;
  return result;
}
