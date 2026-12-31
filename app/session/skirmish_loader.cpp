#include "app/session/skirmish_loader.h"

#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QString>
#include <qdir.h>
#include <qfiledevice.h>
#include <qglobal.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlist.h>
#include <qset.h>
#include <qstringview.h>
#include <qvariant.h>
#include <qvectornd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <mutex>
#include <ranges>
#include <set>
#include <vector>

#include "app/session/level_loader.h"
#include "app/session/loading_progress_tracker.h"
#include "game/command/command_queue.h"
#include "game/command/replay.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/map/json_keys.h"
#include "game/map/map_context.h"
#include "game/map/map_transformer.h"
#include "game/map/skirmish_camp_start.h"
#include "game/map/skirmish_options.h"
#include "game/map/skirmish_roster.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/session/deterministic_rng.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/ai_system.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/nation_id.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/troop_count_registry.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "game/visuals/faction_colors.h"
#include "render/frame/mist_volume.h"
#include "render/frame/world_view.h"
#include "render/ground/ambient_fog_renderer.h"
#include "render/ground/biome_renderer.h"
#include "render/ground/firecamp_renderer.h"
#include "render/ground/fog_renderer.h"
#include "render/ground/map_boundary_fog_renderer.h"
#include "render/ground/mist_volume_builder.h"
#include "render/ground/plant_renderer.h"
#include "render/ground/rain_renderer.h"
#include "render/ground/stone_renderer.h"
#include "render/ground/terrain_feature_manager.h"
#include "render/ground/terrain_renderer.h"
#include "render/ground/terrain_scatter_manager.h"
#include "render/ground/tree_renderer.h"
#include "render/scene/scene_renderer.h"
#include "utils/resource_utils.h"

namespace App::Core {

using namespace Game::Map;

using namespace JsonKeys;

namespace {

auto requested_player_color(const QVariantMap& config) -> QColor {
  const QString hex = config.value("colorHex").toString();
  return hex.size() == 7 && hex.startsWith('#') ? QColor(hex) : QColor();
}

auto owner_color(const Game::Accessibility::TeamColor& rgb) -> QColor {
  return QColor::fromRgbF(rgb[0], rgb[1], rgb[2]);
}

void set_owner_color(Game::Systems::OwnerRegistry& owners,
                     int player_id,
                     const QColor& color) {
  owners.set_owner_color(player_id, color.redF(), color.greenF(), color.blueF());
}

void assign_unused_player_colors(Game::Systems::OwnerRegistry& owners,
                                 std::set<QRgb>& used_colors,
                                 const std::set<int>& assigned_players) {
  using namespace Game::Accessibility;
  std::vector<int> need_color;
  for (const auto& owner : owners.get_all_owners()) {
    if (owner.type == Game::Systems::OwnerType::Neutral ||
        assigned_players.contains(owner.owner_id)) {
      continue;
    }
    const std::array defaults{
        owner_color(owner.color).rgb(),
        owner_color(
            TeamIdentity::color_for_slot(owner.owner_id, PaletteVariant::Deuteranopia))
            .rgb(),
        owner_color(
            TeamIdentity::color_for_slot(owner.owner_id, PaletteVariant::Tritanopia))
            .rgb()};
    // A vision preset has four seats. Reserve all its alternatives before
    // assigning the extra seats so changing presets cannot merge two armies.
    if (!owner.color_is_default || std::ranges::any_of(defaults, [&](QRgb color) {
          return used_colors.contains(color);
        })) {
      need_color.push_back(owner.owner_id);
      continue;
    }
    used_colors.insert(defaults.begin(), defaults.end());
  }

  std::size_t next = 0;
  for (int const player_id : need_color) {
    QColor color;
    do {
      color = QColor::fromRgb(Game::Visuals::skirmish_color(next++));
    } while (!used_colors.insert(color.rgb()).second);
    set_owner_color(owners, player_id, color);
  }
}

void apply_player_colors(Game::Systems::OwnerRegistry& owners,
                         QVariantList& configs,
                         bool skirmish) {
  using Game::Systems::OwnerType;
  std::set<QRgb> used_colors;
  std::set<int> assigned_players;
  // Hold all the valid requests before filling in missing or duplicate colors.
  for (const auto& entry : configs) {
    const auto config = entry.toMap();
    const int player_id = config.value("player_id", -1).toInt();
    const QColor color = requested_player_color(config);
    if (!color.isValid() || player_id < 0) {
      continue;
    }
    if (skirmish && !config.value("colorPicked", true).toBool()) {
      owners.set_default_owner_color(player_id,
                                     {color.redF(), color.greenF(), color.blueF()});
      continue;
    }
    if (!skirmish || (owners.get_owner_type(player_id) != OwnerType::Neutral &&
                      used_colors.insert(color.rgb()).second)) {
      set_owner_color(owners, player_id, color);
      assigned_players.insert(player_id);
    }
  }
  if (!skirmish) {
    return;
  }

  assign_unused_player_colors(owners, used_colors, assigned_players);

  for (auto& entry : configs) {
    auto config = entry.toMap();
    const int player_id = config.value("player_id", -1).toInt();
    if (owners.get_owner_type(player_id) != OwnerType::Neutral) {
      config["colorHex"] = owner_color(owners.get_owner_color(player_id)).name();
      entry = config;
    }
  }
}

} // namespace

void restore_skirmish_player_colors(Game::Systems::OwnerRegistry& owners) {
  using Game::Systems::OwnerType;
  std::set<QRgb> used_colors;
  std::set<int> assigned_players;
  for (const auto& owner : owners.get_all_owners()) {
    if (owner.type != OwnerType::Neutral && !owner.color_is_default &&
        used_colors.insert(owner_color(owner.color).rgb()).second) {
      assigned_players.insert(owner.owner_id);
    }
  }
  assign_unused_player_colors(owners, used_colors, assigned_players);
}

SkirmishLoader::SkirmishLoader(Engine::Core::World& world,
                               Render::GL::Renderer& renderer,
                               Render::GL::Camera& camera)
    : m_world(world)
    , m_renderer(renderer)
    , m_camera(camera) {
}

void SkirmishLoader::reset_game_state() {
  if (auto* selection_system = &Game::Session::session_for(m_world).selection()) {
    selection_system->clear_selection();
    selection_system->clear_control_groups();
  }

  m_renderer.pause();
  m_renderer.lock_world_for_modification();
  const std::lock_guard<std::recursive_mutex> world_lock(m_world.get_entity_mutex());

  if (auto* ai_system = m_world.get_system<Game::Systems::AISystem>()) {
    ai_system->shutdown_workers();
  }

  m_renderer.set_selected_entities({});
  m_renderer.set_hovered_entity_id(0);

  m_world.clear();
  // A new battlefield starts with the same entity IDs and tick as a fresh world.
  // The replay log addresses entities by their full generational IDs.
  (void)m_world.registry().restore_checkpoint(
      {.generations = {0}, .free_slots = {}, .component_orders = {}});
  m_world.restore_tick_id(0);

  m_world.shutdown_systems();

  m_renderer.clear_entity_render_caches(/*keep_formation_assets=*/true);

  auto& session = Game::Session::session_for(m_world);
  session.building_collision().clear();

  session.owners().clear();

  session.visibility().reset();

  session.terrain().clear();

  session.stats().clear();

  session.troop_counts().clear();

  session.nations().clear_player_assignments();

  session.set_replay_recorder(nullptr);
  session.set_replay_player(nullptr);
  session.commands().clear();
  Game::Systems::register_runtime_systems(m_world);

  session.clock().reset();

  session.rng().reseed(session.rng_seed());

  if (m_fog != nullptr) {
    m_fog->set_enabled(true);
    m_fog->update_mask(0, 0, 1.0F, {});
  }
}

auto SkirmishLoader::start(const QString& map_path,
                           const QVariantList& player_configs,
                           int selected_player_id,
                           bool allow_default_player_barracks,
                           int& out_selected_player_id,
                           LoadingProgressTracker* progress_tracker)
    -> SkirmishLoadResult {
  SkirmishLoadResult result;

  using Stage = LoadingProgressTracker::LoadingStage;

  reset_game_state();
  QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

  auto& session = Game::Session::session_for(m_world);
  auto& owner_registry = session.owners();
  const Game::Map::SkirmishRoster roster = Game::Map::resolve_skirmish_roster(
      map_path, player_configs, selected_player_id, session);
  const int player_owner_id = roster.local_owner;
  if (player_owner_id != selected_player_id) {
    out_selected_player_id = player_owner_id;
  }
  const bool is_spectator_mode = roster.spectator;
  QVariantList saved_player_configs = roster.configs;

  if (!roster.error.isEmpty()) {
    result.error_message = roster.error;
    m_renderer.unlock_world_for_modification();
    m_renderer.resume();
    qWarning() << "SkirmishLoader: " << result.error_message;
    return result;
  }

  present_loading_stage(progress_tracker, Stage::LOADING_ENTITIES);
  auto level_result =
      App::Core::LevelLoader::loadFromAssets(map_path,
                                             m_world,
                                             m_renderer,
                                             m_camera,
                                             allow_default_player_barracks,
                                             roster.transform);
  QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

  if (!level_result.ok && !level_result.error_message.isEmpty()) {
    result.error_message = level_result.error_message;
    m_renderer.unlock_world_for_modification();
    m_renderer.resume();
    return result;
  }

  if (allow_default_player_barracks) {
    Game::Visuals::assign_faction_colors(owner_registry, session.nations());
  }
  apply_player_colors(
      owner_registry, saved_player_configs, allow_default_player_barracks);
  result.resolved_player_configs = std::move(saved_player_configs);

  if (m_on_owners_updated) {
    m_on_owners_updated();
  }

  auto& terrain_service = session.terrain();

  if (m_terrain != nullptr) {
    if (terrain_service.is_initialized() &&
        (terrain_service.get_height_map() != nullptr)) {
      present_loading_stage(progress_tracker, Stage::LOADING_TERRAIN);
      m_terrain->configure(*terrain_service.get_height_map(),
                           terrain_service.biome_settings());
    }
  }

  if (m_scatter != nullptr) {
    if (terrain_service.is_initialized() &&
        (terrain_service.get_height_map() != nullptr)) {
      present_loading_stage(progress_tracker, Stage::LOADING_BIOME);
      // First, because the layers take the rivers and the slopes from it.
      m_scatter->set_world_view(Render::WorldView::of(session));
      m_scatter->configure(*terrain_service.get_height_map(),
                           terrain_service.biome_settings(),
                           terrain_service.authored_world_props(),
                           terrain_service.world_props());
    }
  }

  if (m_features != nullptr) {
    if (terrain_service.is_initialized() &&
        (terrain_service.get_height_map() != nullptr)) {
      // Water and roads share one configuration pass. Name a feature on this map.
      if (!level_result.rivers.empty() || !level_result.lakes.empty()) {
        present_loading_stage(progress_tracker, Stage::LOADING_WATER_FEATURES);
      } else if (!terrain_service.road_segments().empty()) {
        present_loading_stage(progress_tracker, Stage::LOADING_ROADS);
      }
      m_features->configure(*terrain_service.get_height_map(),
                            terrain_service.road_segments(),
                            terrain_service.biome_settings());
    }
  }

  present_loading_stage(progress_tracker, Stage::LOADING_ENVIRONMENT);
  if (level_result.ok) {
    const auto& lighting = level_result.lighting_state;
    const QVector3D light_dir = lighting.primary_direction;
    m_renderer.set_environment_lighting(lighting);
    if (m_terrain != nullptr) {
      m_terrain->set_light_direction(light_dir);
    }
    if (m_scatter != nullptr) {
      m_scatter->set_light_direction(light_dir);
    }
  }

  if (m_rain != nullptr) {
    m_rain->configure(Game::Map::WeatherType::Rain);
    m_rain->set_enabled(level_result.rain_settings.enabled);
    m_rain->set_intensity(level_result.rain_settings.enabled
                              ? level_result.rain_settings.intensity
                              : 0.0F);
  }

  present_loading_stage(progress_tracker, Stage::LOADING_FOG);
  if (m_boundary_fog != nullptr) {
    m_boundary_fog->configure(
        level_result.grid_width, level_result.grid_height, level_result.tile_size);
  }

  if (m_ambient_fog != nullptr && !level_result.fog_zones.empty()) {
    std::vector<Game::Map::FogZone> fog_zones = level_result.fog_zones;
    for (auto& zone : fog_zones) {
      zone.y = terrain_service.resolve_surface_world_y(zone.x, zone.z, 0.0F);
    }
    m_ambient_fog->configure(fog_zones);
  }

  m_renderer.set_mist_volumes(Render::build_mist_volumes(
      {.fog_zones = &level_result.fog_zones,
       .rivers = &level_result.rivers,
       .lakes = &level_result.lakes},
      [&terrain_service](float world_x, float world_z) {
        return terrain_service.is_initialized()
                   ? terrain_service.resolve_surface_world_y(world_x, world_z, 0.0F)
                   : 0.0F;
      }));

  constexpr int default_map_size = 100;
  const int map_width = level_result.ok ? level_result.grid_width : default_map_size;
  const int map_height = level_result.ok ? level_result.grid_height : default_map_size;
  Game::Systems::NavGrid::initialize(map_width, map_height);
  Game::Systems::WallNetworkService::refresh_world(m_world);
  if (m_camp_start && level_result.ok) {
    const auto options = Game::Map::SkirmishOptions::read(player_configs);
    m_camp_reports = Game::Map::apply_skirmish_camp_start(m_world, options.camp);
  }

  if (m_on_visibility_initialized) {
    m_on_visibility_initialized(m_world,
                                player_owner_id,
                                map_width,
                                map_height,
                                level_result.tile_size,
                                is_spectator_mode,
                                level_result.scouted_areas);
  }
  QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

  if (m_scatter != nullptr) {
    m_scatter->refresh_grass();
  }

  m_renderer.unlock_world_for_modification();
  m_renderer.resume();

  Engine::Core::Entity* focus_entity = nullptr;

  auto candidates = m_world.collect_entities_with<Engine::Core::UnitComponent>();
  for (auto* entity : candidates) {
    if (entity == nullptr) {
      continue;
    }
    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if (unit == nullptr) {
      continue;
    }
    if (unit->spawn_type == Game::Units::SpawnType::Barracks &&
        unit->owner_id == player_owner_id && unit->health > 0) {
      focus_entity = entity;
      break;
    }
  }

  if ((focus_entity == nullptr) && level_result.player_unit_id != 0U) {
    focus_entity = m_world.get_entity(level_result.player_unit_id);
  }

  if (focus_entity != nullptr) {
    if (auto* transform =
            focus_entity->get_component<Engine::Core::TransformComponent>()) {
      result.focus_position = QVector3D(
          transform->position.x, transform->position.y, transform->position.z);
      result.has_focus_position = true;
    }
  }

  result.ok = true;
  result.map_name = level_result.map_name;
  result.player_unit_id = level_result.player_unit_id;
  result.cam_fov = level_result.cam_fov;
  result.cam_near = level_result.cam_near;
  result.cam_far = level_result.cam_far;
  result.grid_width = level_result.grid_width;
  result.grid_height = level_result.grid_height;
  result.tile_size = level_result.tile_size;
  result.max_troops_per_player = level_result.max_troops_per_player;
  result.victory_config = level_result.victory_config;
  result.rain_settings = level_result.rain_settings;
  result.biome_seed = level_result.biome_seed;
  result.lighting_state = level_result.lighting_state;
  result.environment = level_result.environment;
  result.is_spectator_mode = is_spectator_mode;

  return result;
}
} // namespace App::Core
