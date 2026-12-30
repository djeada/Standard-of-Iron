#include "game_state_serializer.h"

#include <QDebug>
#include <qglobal.h>
#include <qjsonarray.h>
#include <qjsonobject.h>
#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "../map/explored_mask_codec.h"
#include "../map/terrain_service.h"
#include "../map/visibility_service.h"
#include "../session/session_context.h"
#include "../systems/nation_id.h"
#include "../systems/nation_registry.h"
#include "../util/json_vec_utils.h"
#include "game/game_config.h"
#include "scene/camera.h"

namespace Game::Systems {

namespace {

auto read_float(const QJsonValue& value, float fallback) -> float {
  const double number = value.toDouble(fallback);
  return std::abs(number) <= std::numeric_limits<float>::max()
             ? static_cast<float>(number)
             : fallback;
}

auto read_counter(const QJsonValue& value) -> std::uint64_t {
  // The writer stores all 64 bits as a signed integer. The load preflight
  // checks replay budgets separately, before the match is changed.
  if (value.isString()) {
    return value.toString().toULongLong();
  }
  return static_cast<std::uint64_t>(value.toInteger());
}

auto resources_to_json(const ResourceAmounts& amounts) -> QJsonObject {
  QJsonObject resources;
  for (const auto type : k_all_resource_types) {
    resources[QLatin1String(resource_type_key(type))] = amounts.get(type);
  }
  return resources;
}

auto resources_from_json(const QJsonObject& resources) -> ResourceAmounts {
  ResourceAmounts amounts;
  for (const auto type : k_all_resource_types) {
    amounts.set(type, resources.value(QLatin1String(resource_type_key(type))).toInt());
  }
  return amounts;
}

auto owner_resources_to_json(const std::vector<OwnerResourceState>& rows)
    -> QJsonArray {
  QJsonArray rows_array;
  for (const auto& row : rows) {
    QJsonObject row_obj;
    row_obj["owner_id"] = row.owner_id;
    row_obj["resources"] = resources_to_json(row.amounts);
    rows_array.append(row_obj);
  }
  return rows_array;
}

void owner_resources_from_json(const QJsonArray& rows_array,
                               std::vector<OwnerResourceState>& out_rows) {
  out_rows.clear();
  out_rows.reserve(rows_array.size());
  for (const auto value : rows_array) {
    const auto row_obj = value.toObject();
    OwnerResourceState row;
    row.owner_id = row_obj.value("owner_id").toInt(0);
    row.amounts = resources_from_json(row_obj.value("resources").toObject());
    out_rows.push_back(row);
  }
}

} // namespace

auto GameStateSerializer::build_metadata(const Engine::Core::World& world,
                                         const Render::GL::Camera* camera,
                                         const LevelSnapshot& level,
                                         const RuntimeSnapshot& runtime)
    -> QJsonObject {

  auto& session = Game::Session::session_for(world);
  QJsonObject metadata;
  metadata["map_path"] = level.map_path;
  metadata["map_name"] = level.map_name;
  metadata["max_troops_per_player"] = level.max_troops_per_player;
  metadata["local_owner_id"] = runtime.local_owner_id;
  metadata["player_unit_id"] = static_cast<qint64>(level.player_unit_id);
  metadata["is_spectator_mode"] = level.is_spectator_mode;
  metadata["biome_seed"] = static_cast<qint64>(level.biome_seed);
  metadata["starting_resources"] = resources_to_json(level.starting_resources);
  metadata["cam_fov"] = level.cam_fov;
  metadata["cam_near"] = level.cam_near;
  metadata["cam_far"] = level.cam_far;

  QJsonObject environment_obj;
  environment_obj["start_time"] = level.environment.start_time;
  environment_obj["time_mode"] =
      QString::fromLatin1(Game::Map::time_mode_name(level.environment.time_mode));
  environment_obj["day_length_seconds"] = level.environment.day_length_seconds;
  environment_obj["lighting_profile"] = level.environment.lighting_profile;
  if (level.environment.fog_density_override >= 0.0F) {
    environment_obj["fog_density"] = level.environment.fog_density_override;
  }
  if (level.environment.exposure_override >= 0.0F) {
    environment_obj["exposure"] = level.environment.exposure_override;
  }
  if (level.environment.cloud_cover_floor >= 0.0F) {
    environment_obj["cloud_cover"] = level.environment.cloud_cover_floor;
  }
  environment_obj["current_time"] = level.environment_clock.hour;
  environment_obj["transition_active"] = level.environment_clock.transition_active;
  environment_obj["transition_start_time"] =
      level.environment_clock.transition_start_hour;
  environment_obj["transition_target_time"] =
      level.environment_clock.transition_target_hour;
  environment_obj["transition_duration"] = level.environment_clock.transition_duration;
  environment_obj["transition_elapsed"] = level.environment_clock.transition_elapsed;
  metadata["environment"] = environment_obj;

  QJsonObject weather_obj;
  weather_obj["enabled"] = level.rain.enabled;
  weather_obj["type"] = level.rain.type == Game::Map::WeatherType::Snow
                            ? QStringLiteral("snow")
                            : QStringLiteral("rain");
  weather_obj["cycle_duration"] = level.rain.cycle_duration;
  weather_obj["active_duration"] = level.rain.active_duration;
  weather_obj["fade_duration"] = level.rain.fade_duration;
  weather_obj["peak_intensity"] = level.rain.intensity;
  weather_obj["state"] =
      QString::fromLatin1(rain_state_name(level.weather_runtime.state));
  weather_obj["cycle_time"] = level.weather_runtime.cycle_time;
  weather_obj["state_time"] = level.weather_runtime.state_time;
  weather_obj["intensity"] = level.weather_runtime.intensity;
  weather_obj["wind_strength"] = level.rain.wind_strength;
  weather_obj["wind_direction"] = level.rain.wind_direction_deg;
  metadata["weather"] = weather_obj;

  metadata["game_max_troops_per_player"] =
      Game::GameConfig::instance().get_max_troops_per_player();

  const auto* height_map = session.terrain().get_height_map();
  metadata["grid_width"] =
      height_map != nullptr ? height_map->get_width() : level.grid_width;
  metadata["grid_height"] =
      height_map != nullptr ? height_map->get_height() : level.grid_height;
  metadata["tile_size"] =
      height_map != nullptr ? height_map->get_tile_size() : level.tile_size;

  if (camera != nullptr) {
    QJsonObject camera_obj;
    camera_obj["position"] =
        Game::JsonUtils::vec3_to_json_array(camera->get_position());
    camera_obj["target"] = Game::JsonUtils::vec3_to_json_array(camera->get_target());
    camera_obj["distance"] = camera->get_distance();
    camera_obj["pitch_deg"] = camera->get_pitch_deg();
    camera_obj["fov"] = camera->get_fov();
    camera_obj["near"] = camera->get_near();
    camera_obj["far"] = camera->get_far();
    metadata["camera"] = camera_obj;
  }

  QJsonObject runtime_obj;
  runtime_obj["paused"] = runtime.paused;
  runtime_obj["time_scale"] = runtime.time_scale;
  runtime_obj["victory_state"] = runtime.victory_state;
  runtime_obj["cursor_mode"] = runtime.cursor_mode;
  runtime_obj["selected_player_id"] = runtime.selected_player_id;
  runtime_obj["follow_selection"] = runtime.follow_selection;
  runtime_obj["resources_by_owner"] =
      owner_resources_to_json(runtime.resources_by_owner);
  runtime_obj["harvested_by_owner"] =
      owner_resources_to_json(runtime.harvested_by_owner);
  runtime_obj["simulation_tick"] = static_cast<qint64>(runtime.simulation_tick);
  runtime_obj["world_tick"] = static_cast<qint64>(runtime.world_tick);
  runtime_obj["rng_seed"] = static_cast<qint64>(runtime.rng_seed);
  runtime_obj["rng_draw_count"] = static_cast<qint64>(runtime.rng_draw_count);
  if (runtime.rng_words) {
    QJsonArray words;
    for (const auto word : *runtime.rng_words) {
      words.append(static_cast<qint64>(word));
    }
    runtime_obj["rng_words"] = words;
  }
  metadata["runtime"] = runtime_obj;

  QJsonArray nations_array;
  for (const auto& [player_id, nation_id] :
       session.nations().player_nation_assignments()) {
    QJsonObject nation_obj;
    nation_obj["owner_id"] = player_id;
    nation_obj["nation"] = nation_id_to_qstring(nation_id);
    nations_array.append(nation_obj);
  }
  metadata["player_nations"] = nations_array;

  const auto& visibility = session.visibility();
  if (visibility.is_initialized()) {
    const auto snapshot = visibility.snapshot();
    const auto mask = Game::Map::explored_mask_from_cells(
        snapshot.cells, snapshot.width, snapshot.height);
    const QString encoded = Game::Map::encode_explored_mask(mask);
    if (!encoded.isEmpty()) {
      QJsonObject visibility_obj;
      visibility_obj["width"] = mask.width;
      visibility_obj["height"] = mask.height;
      visibility_obj["explored_rle"] = encoded;
      metadata["visibility"] = visibility_obj;
    }
  }

  return metadata;
}

void GameStateSerializer::restore_visibility_from_metadata(
    Game::Session::SessionContext& session,
    int local_owner_id,
    const QJsonObject& metadata) {
  if (!metadata.contains("visibility")) {
    return;
  }

  const auto visibility_obj = metadata.value("visibility").toObject();
  const int width = visibility_obj.value("width").toInt(0);
  const int height = visibility_obj.value("height").toInt(0);
  auto& picture = session.visibility();
  // The decoder reserves the declared number of cells before reading the runs.
  if (!picture.is_initialized() || width != picture.get_width() ||
      height != picture.get_height()) {
    qWarning() << "GameStateSerializer: saved exploration mask does not match the "
                  "restored map grid; ignoring it";
    return;
  }
  const QString encoded = visibility_obj.value("explored_rle").toString();

  const auto mask = Game::Map::decode_explored_mask(encoded, width, height);
  if (!mask.is_valid()) {
    qWarning() << "GameStateSerializer: saved exploration mask is unreadable; the "
                  "match restores with fog recomputed from unit sight";
    return;
  }

  if (!picture.restore_explored(mask.explored, mask.width, mask.height)) {
    return;
  }

  // Crews that look for work on their own go by the simulation's record.
  auto& known = session.simulation_visibility().grid_for(local_owner_id);
  known.initialize(mask.width, mask.height, picture.get_tile_size());
  known.compute_immediate(session.world(), local_owner_id);
  static_cast<void>(known.restore_explored(mask.explored, mask.width, mask.height));
}

void GameStateSerializer::restore_camera_from_metadata(const QJsonObject& metadata,
                                                       Render::GL::Camera* camera,
                                                       int viewport_width,
                                                       int viewport_height) {
  if (!metadata.contains("camera") || (camera == nullptr)) {
    return;
  }

  const auto camera_obj = metadata.value("camera").toObject();
  const QVector3D position = Game::JsonUtils::json_array_to_vec3(
      camera_obj.value("position"), camera->get_position());
  const QVector3D target = Game::JsonUtils::json_array_to_vec3(
      camera_obj.value("target"), camera->get_target());
  camera->look_at(position, target, QVector3D(0.0F, 1.0F, 0.0F));

  const float near_plane = read_float(camera_obj.value("near"), camera->get_near());
  const float far_plane = read_float(camera_obj.value("far"), camera->get_far());
  const float fov = read_float(camera_obj.value("fov"), camera->get_fov());
  if (fov <= 0.0F || fov >= 180.0F || near_plane <= 0.0F || far_plane <= near_plane) {
    return;
  }

  float aspect = camera->get_aspect();
  if (viewport_width > 0 && viewport_height > 0) {
    aspect = static_cast<float>(viewport_width) / static_cast<float>(viewport_height);
  }
  camera->set_perspective(fov, aspect, near_plane, far_plane);
}

void GameStateSerializer::restore_runtime_from_metadata(const QJsonObject& metadata,
                                                        RuntimeSnapshot& runtime) {
  // An older save can omit sections. Never carry the previous match into it.
  runtime = {};
  runtime.local_owner_id =
      metadata.value("local_owner_id").toInt(runtime.local_owner_id);
  const auto runtime_obj = metadata.value("runtime").toObject();
  runtime.paused = runtime_obj.value("paused").toBool();
  runtime.time_scale = read_float(runtime_obj.value("time_scale"), runtime.time_scale);
  runtime.victory_state = runtime_obj.value("victory_state").toString();
  runtime.cursor_mode = runtime_obj.value("cursor_mode").toInt();
  runtime.selected_player_id =
      runtime_obj.value("selected_player_id").toInt(runtime.local_owner_id);
  runtime.follow_selection = runtime_obj.value("follow_selection").toBool();
  owner_resources_from_json(runtime_obj.value("resources_by_owner").toArray(),
                            runtime.resources_by_owner);
  owner_resources_from_json(runtime_obj.value("harvested_by_owner").toArray(),
                            runtime.harvested_by_owner);
  runtime.simulation_tick = read_counter(runtime_obj.value("simulation_tick"));
  runtime.world_tick = runtime.simulation_tick;
  if (runtime_obj.contains("world_tick")) {
    runtime.world_tick = read_counter(runtime_obj.value("world_tick"));
  }
  runtime.rng_seed = Game::Session::SessionContext::Config{}.rng_seed;
  const auto seed = runtime_obj.value("rng_seed");
  // The writer stores the seed's entire bit pattern in a signed JSON integer.
  bool has_seed = seed.isDouble();
  const auto saved_seed = seed.isString() ? seed.toString().toULongLong(&has_seed)
                                          : static_cast<quint64>(seed.toInteger());
  if (has_seed) {
    runtime.rng_seed = saved_seed;
    runtime.rng_draw_count = read_counter(runtime_obj.value("rng_draw_count"));
    const auto words = runtime_obj.value("rng_words").toArray();
    if (words.size() == 4) {
      auto& state = runtime.rng_words.emplace();
      for (int i = 0; i < words.size(); ++i) {
        state[i] = read_counter(words.at(i));
      }
    }
  }
}

void GameStateSerializer::restore_player_nations_from_metadata(
    NationRegistry& nations, const QJsonObject& metadata) {
  std::vector<std::pair<int, NationID>> assignments;
  const auto nations_array = metadata.value("player_nations").toArray();
  assignments.reserve(nations_array.size());
  for (const auto value : nations_array) {
    const auto nation_obj = value.toObject();
    NationID nation_id{};
    if (!try_parse_nation_id(nation_obj.value("nation").toString(), nation_id)) {
      qWarning() << "Ignoring unknown nation in save:"
                 << nation_obj.value("nation").toString();
      continue;
    }
    assignments.emplace_back(nation_obj.value("owner_id").toInt(0), nation_id);
  }

  nations.restore_player_nations(assignments);
}

void GameStateSerializer::restore_level_from_metadata(const QJsonObject& metadata,
                                                      LevelSnapshot& level) {
  const QString map_path = metadata.value("map_path").toString();
  if (!map_path.isEmpty()) {
    level.map_path = map_path;
  }

  if (metadata.contains("map_name")) {
    level.map_name = metadata.value("map_name").toString(level.map_name);
  }

  if (metadata.contains("player_unit_id")) {
    level.player_unit_id = static_cast<Engine::Core::EntityID>(
        metadata.value("player_unit_id").toVariant().toULongLong());
  }

  level.is_spectator_mode = metadata.value("is_spectator_mode").toBool();
  const auto seed = metadata.value("biome_seed").toInteger();
  if (seed >= 0 && seed <= std::numeric_limits<std::uint32_t>::max()) {
    level.biome_seed = static_cast<std::uint32_t>(seed);
  }
  level.starting_resources =
      resources_from_json(metadata.value("starting_resources").toObject());
  const int width = metadata.value("grid_width").toInt();
  const int height = metadata.value("grid_height").toInt();
  const float tile_size = read_float(metadata.value("tile_size"), level.tile_size);
  if (width > 0 && height > 0 && tile_size > 0.0F) {
    level.grid_width = width;
    level.grid_height = height;
    level.tile_size = tile_size;
  }
  const float fov = read_float(metadata.value("cam_fov"), level.cam_fov);
  const float near_plane = read_float(metadata.value("cam_near"), level.cam_near);
  const float far_plane = read_float(metadata.value("cam_far"), level.cam_far);
  if (fov > 0.0F && fov < 180.0F && near_plane > 0.0F && far_plane > near_plane) {
    level.cam_fov = fov;
    level.cam_near = near_plane;
    level.cam_far = far_plane;
  }

  if (metadata.value("environment").isObject()) {
    const QJsonObject environment = metadata.value("environment").toObject();
    level.environment.start_time = Game::Map::normalize_hour(static_cast<float>(
        environment.value("start_time").toDouble(level.environment.start_time)));
    level.environment.time_mode = Game::Map::parse_time_mode(
        environment.value("time_mode")
            .toString(QString::fromLatin1(
                Game::Map::time_mode_name(level.environment.time_mode))));
    level.environment.day_length_seconds = std::max(
        1.0F,
        static_cast<float>(environment.value("day_length_seconds")
                               .toDouble(level.environment.day_length_seconds)));
    level.environment.lighting_profile =
        environment.value("lighting_profile")
            .toString(level.environment.lighting_profile);
    level.environment.fog_density_override =
        environment.contains("fog_density")
            ? std::max(
                  0.0F,
                  static_cast<float>(environment.value("fog_density").toDouble(0.0)))
            : -1.0F;
    level.environment.exposure_override =
        environment.contains("exposure")
            ? std::max(0.01F,
                       static_cast<float>(environment.value("exposure").toDouble(1.0)))
            : -1.0F;
    level.environment.cloud_cover_floor =
        environment.contains("cloud_cover")
            ? std::clamp(
                  static_cast<float>(environment.value("cloud_cover").toDouble(0.0)),
                  0.0F,
                  1.0F)
            : -1.0F;
    level.environment_clock.hour = Game::Map::normalize_hour(static_cast<float>(
        environment.value("current_time").toDouble(level.environment.start_time)));
    level.environment_clock.transition_active =
        environment.value("transition_active").toBool(false);
    level.environment_clock.transition_start_hour = Game::Map::normalize_hour(
        static_cast<float>(environment.value("transition_start_time")
                               .toDouble(level.environment_clock.hour)));
    level.environment_clock.transition_target_hour = Game::Map::normalize_hour(
        static_cast<float>(environment.value("transition_target_time")
                               .toDouble(level.environment_clock.hour)));
    level.environment_clock.transition_duration = std::max(
        0.0F,
        static_cast<float>(environment.value("transition_duration").toDouble(0.0)));
    level.environment_clock.transition_elapsed = std::clamp(
        static_cast<float>(environment.value("transition_elapsed").toDouble(0.0)),
        0.0F,
        level.environment_clock.transition_duration);
  }

  if (metadata.value("weather").isObject()) {
    const QJsonObject weather = metadata.value("weather").toObject();
    level.rain.enabled = weather.value("enabled").toBool(level.rain.enabled);
    level.rain.type =
        weather.value("type").toString().trimmed().toLower() == QStringLiteral("snow")
            ? Game::Map::WeatherType::Snow
            : Game::Map::WeatherType::Rain;
    const float cycle =
        read_float(weather.value("cycle_duration"), level.rain.cycle_duration);
    // RainManager seeds the weather cycle in unsigned 32-bit milliseconds.
    const double cycle_ms = cycle * 1000.0F;
    if (cycle > 0.0F && cycle_ms <= std::numeric_limits<std::uint32_t>::max()) {
      level.rain.cycle_duration = cycle;
    }
    level.rain.active_duration = std::max(
        0.0F, read_float(weather.value("active_duration"), level.rain.active_duration));
    level.rain.fade_duration = std::max(
        0.0F, read_float(weather.value("fade_duration"), level.rain.fade_duration));
    level.rain.intensity = std::clamp(
        read_float(weather.value("peak_intensity"), level.rain.intensity), 0.0F, 1.0F);
    level.rain.wind_strength = std::max(
        0.0F, read_float(weather.value("wind_strength"), level.rain.wind_strength));
    level.rain.wind_direction_deg =
        read_float(weather.value("wind_direction"), level.rain.wind_direction_deg);
    level.weather_runtime.state = parse_rain_state(weather.value("state").toString());
    level.weather_runtime.cycle_time =
        std::max(0.0F, read_float(weather.value("cycle_time"), 0.0F));
    level.weather_runtime.state_time =
        std::max(0.0F, read_float(weather.value("state_time"), 0.0F));
    level.weather_runtime.intensity =
        std::clamp(read_float(weather.value("intensity"), 0.0F), 0.0F, 1.0F);
  }

  int max_troops = metadata.value("max_troops_per_player")
                       .toInt(metadata.value("game_max_troops_per_player")
                                  .toInt(level.max_troops_per_player));
  if (max_troops <= 0) {
    max_troops = Game::GameConfig::instance().get_max_troops_per_player();
  }
  level.max_troops_per_player = max_troops;
  Game::GameConfig::instance().set_max_troops_per_player(max_troops);
}

} // namespace Game::Systems
