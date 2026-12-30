#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "forest_outline.h"
#include "json_keys.h"
#include "map/map_definition.h"
#include "map_loader_internal.h"
#include "mod_force.h"
#include "systems/resource_json.h"
#include "units/commander_catalog.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"
#include "visuals/building_asset_key.h"
#include "wildlife/wildlife_placement.h"

namespace Game::Map::loader_detail {

using namespace JsonKeys;

namespace {

void read_wildlife_species(const QJsonObject& obj,
                           const GridDefinition& grid,
                           CoordSystem coord_sys,
                           Game::Wildlife::SpeciesConfig& out) {
  out.enabled = obj.value(WILDLIFE_ENABLED).toBool(out.enabled);
  out.group_count = obj.value(WILDLIFE_GROUPS).toInt(out.group_count);
  out.group_size_min = obj.value(WILDLIFE_GROUP_SIZE_MIN).toInt(out.group_size_min);
  out.group_size_max = obj.value(WILDLIFE_GROUP_SIZE_MAX).toInt(out.group_size_max);
  out.roam_radius = float(obj.value(WILDLIFE_ROAM_RADIUS).toDouble(out.roam_radius));
  out.move_speed = float(obj.value(WILDLIFE_MOVE_SPEED).toDouble(out.move_speed));
  out.flee_speed = float(obj.value(WILDLIFE_FLEE_SPEED).toDouble(out.flee_speed));
  out.alert_radius = float(obj.value(WILDLIFE_ALERT_RADIUS).toDouble(out.alert_radius));
  out.aggression = float(obj.value(WILDLIFE_AGGRESSION).toDouble(out.aggression));
  out.respawn = obj.value(WILDLIFE_RESPAWN).toBool(out.respawn);
  out.respawn_delay =
      float(obj.value(WILDLIFE_RESPAWN_DELAY).toDouble(out.respawn_delay));
  out.flight_height =
      float(obj.value(WILDLIFE_FLIGHT_HEIGHT).toDouble(out.flight_height));
  out.flyover_interval_min = float(
      obj.value(WILDLIFE_FLYOVER_INTERVAL_MIN).toDouble(out.flyover_interval_min));
  out.flyover_interval_max = float(
      obj.value(WILDLIFE_FLYOVER_INTERVAL_MAX).toDouble(out.flyover_interval_max));

  const float tile =
      coord_sys == CoordSystem::Grid ? std::max(0.0001F, grid.tile_size) : 1.0F;

  if (obj.value(WILDLIFE_WAVES).isArray()) {
    out.waves.clear();
    for (const auto value : obj.value(WILDLIFE_WAVES).toArray()) {
      if (!value.isObject()) {
        continue;
      }
      const QJsonObject wave_obj = value.toObject();
      Game::Wildlife::WildlifeWave wave;
      wave.timing = float(wave_obj.value(WILDLIFE_WAVE_TIMING).toDouble(0.0));
      wave.pack_size = wave_obj.value(WILDLIFE_WAVE_PACK_SIZE).toInt(wave.pack_size);
      wave.label = wave_obj.value(WILDLIFE_WAVE_LABEL).toString().toStdString();
      const QVector3D center = authored_position(float(wave_obj.value(X).toDouble(0.0)),
                                                 float(wave_obj.value(Z).toDouble(0.0)),
                                                 grid,
                                                 coord_sys);
      wave.area.x = center.x();
      wave.area.z = center.z();
      wave.area.radius =
          float(wave_obj.value(WILDLIFE_RADIUS).toDouble(double(out.roam_radius))) *
          tile;
      out.waves.push_back(wave);
    }
  }

  if (!obj.value(WILDLIFE_SPAWN_AREAS).isArray()) {
    return;
  }
  out.spawn_areas.clear();
  for (const auto value : obj.value(WILDLIFE_SPAWN_AREAS).toArray()) {
    if (!value.isObject()) {
      continue;
    }
    const QJsonObject area_obj = value.toObject();
    const QVector3D center = authored_position(float(area_obj.value(X).toDouble(0.0)),
                                               float(area_obj.value(Z).toDouble(0.0)),
                                               grid,
                                               coord_sys);
    Game::Wildlife::SpawnArea area;
    area.x = center.x();
    area.z = center.z();
    area.radius =
        float(area_obj.value(WILDLIFE_RADIUS).toDouble(double(out.roam_radius))) * tile;
    out.spawn_areas.push_back(area);
  }
}

void read_wildlife_config(const QJsonObject& obj,
                          const GridDefinition& grid,
                          CoordSystem coord_sys,
                          Game::Wildlife::WildlifeSettings& out) {
  out = Game::Wildlife::default_settings();
  out.enabled = obj.value(WILDLIFE_ENABLED).toBool(true);
  out.seed =
      static_cast<std::uint32_t>(obj.value(WILDLIFE_SEED).toVariant().toULongLong());
  out.near_simulation_radius =
      float(obj.value(WILDLIFE_NEAR_RADIUS).toDouble(out.near_simulation_radius));
  out.far_simulation_radius =
      float(obj.value(WILDLIFE_FAR_RADIUS).toDouble(out.far_simulation_radius));

  // A species lives on the map when the map says something about it.
  for (auto const species : Game::Wildlife::k_all_species) {
    auto& config = out.for_species(species);
    const QJsonValue authored =
        obj.value(QLatin1String(Game::Wildlife::species_map_key(species).data()));
    config.enabled = authored.isObject();
    if (config.enabled) {
      read_wildlife_species(authored.toObject(), grid, coord_sys, config);
    }
  }

  Game::Wildlife::sanitize(out);
}

auto read_spawns(const QJsonArray& arr,
                 std::vector<UnitSpawn>& out,
                 QString* error) -> bool {
  out.clear();
  out.reserve(arr.size());
  for (const auto spawn_val : arr) {
    auto spawn_obj = spawn_val.toObject();
    UnitSpawn spawn;
    QString type_str = spawn_obj.value(TYPE).toString();
    QString nation_str = spawn_obj.value(NATION).toString();
    if (!ModForce::resolve_troop(type_str, nation_str, {}, spawn.mod_troop_id, error)) {
      return false;
    }
    const auto* cameo = Game::Units::historical_commander_definition(
        type_str.trimmed().toLower().toStdString());
    if (cameo != nullptr) {
      spawn.commander_id = QString::fromStdString(cameo->id);
      spawn.type = Game::Units::spawn_typeFromTroopType(cameo->troop_type);
    } else if (!Game::Units::try_parse_spawn_type(type_str, spawn.type)) {
      qWarning() << "MapLoader: unknown spawn type" << type_str << "- skipping";
      continue;
    }
    spawn.id = spawn_obj.value(ID).toString();
    spawn.group = spawn_obj.value(GROUP).toString();
    spawn.x = float(spawn_obj.value(X).toDouble(0.0));
    spawn.z = float(spawn_obj.value(Z).toDouble(0.0));
    if (spawn_obj.contains(ROTATION)) {
      spawn.rotation = float(spawn_obj.value(ROTATION).toDouble(0.0));
    }

    if (spawn_obj.contains(PLAYER_ID) && !spawn_obj.value(PLAYER_ID).isNull()) {
      spawn.player_id = spawn_obj.value(PLAYER_ID).toInt(0);
    } else {
      spawn.player_id = -1;
    }

    spawn.team_id = spawn_obj.value(TEAM_ID).toInt(0);
    constexpr int default_max_population = 60;
    spawn.max_population =
        spawn_obj.value(MAX_POPULATION).toInt(default_max_population);

    if (spawn_obj.contains(NATION)) {
      if (Game::Systems::NationID parsed_nation_id;
          Game::Systems::try_parse_nation_id(nation_str, parsed_nation_id)) {
        spawn.nation = parsed_nation_id;
      } else {
        qWarning() << "MapLoader: unknown nation" << nation_str << "- will use default";
      }
    }

    if (spawn_obj.contains(QStringLiteral("commander_id"))) {
      const QString commander_id =
          spawn_obj.value(QStringLiteral("commander_id")).toString().trimmed();
      const auto* authored = Game::Units::historical_commander_definition(
          commander_id.toLower().toStdString());
      const auto troop = Game::Units::spawn_typeToTroopType(spawn.type);
      if (authored == nullptr) {
        qWarning() << "MapLoader: unknown commander_id" << commander_id
                   << "- spawning the plain" << type_str;
      } else if (!troop.has_value() || !Game::Units::is_commander_troop(*troop)) {
        qWarning() << "MapLoader: commander_id" << commander_id
                   << "needs a commander spawn type, not" << type_str;
      } else {
        spawn.commander_id = QString::fromStdString(authored->id);
      }
    }
    if (const auto* fielded = Game::Units::historical_commander_definition(
            spawn.commander_id.toStdString());
        fielded != nullptr && spawn.nation.has_value()) {
      spawn.type = Game::Units::spawn_typeFromTroopType(
          Game::Units::historical_commander_troop_for_nation(*fielded, *spawn.nation));
    }

    spawn.behavior = spawn_obj.value(QStringLiteral("behavior")).toString();
    spawn.on_wall = spawn_obj.value(QStringLiteral("on_wall")).toBool(false);
    spawn.guard_radius =
        float(spawn_obj.value(QStringLiteral("guard_radius")).toDouble(10.0));
    const QJsonArray patrol_waypoints =
        spawn_obj.value(QStringLiteral("patrol_waypoints")).toArray();
    spawn.patrol_waypoints.reserve(patrol_waypoints.size());
    for (const auto waypoint_val : patrol_waypoints) {
      const QJsonObject waypoint_obj = waypoint_val.toObject();
      spawn.patrol_waypoints.emplace_back(float(waypoint_obj.value(X).toDouble(0.0)),
                                          0.0F,
                                          float(waypoint_obj.value(Z).toDouble(0.0)));
    }

    out.push_back(spawn);
  }
  return true;
}

void append_fire_camps_as_world_props(const QJsonArray& arr,
                                      std::vector<WorldProp>& out) {
  out.reserve(out.size() + arr.size());
  for (const auto camp_val : arr) {
    auto camp_obj = camp_val.toObject();
    WorldProp fire_camp;
    fire_camp.type = WorldProp::Type::FireCamp;
    fire_camp.x = float(camp_obj.value("x").toDouble(0.0));
    fire_camp.z = float(camp_obj.value("z").toDouble(0.0));
    fire_camp.intensity = float(camp_obj.value("intensity").toDouble(1.0));
    constexpr double default_firecamp_radius = 3.0;
    fire_camp.radius =
        float(camp_obj.value("radius").toDouble(default_firecamp_radius));
    fire_camp.persistent = camp_obj.value("persistent").toBool(true);
    out.push_back(fire_camp);
  }
}

void append_world_props(const QJsonArray& arr, std::vector<WorldProp>& out) {
  out.reserve(out.size() + arr.size());
  for (const auto val : arr) {
    auto obj = val.toObject();
    const QString type_str = obj.value(JsonKeys::TYPE).toString();
    WorldProp prop;
    if (!world_prop_type_from_string(type_str, prop.type)) {
      qWarning() << "MapLoader: unknown world_prop type" << type_str << "- skipping";
      continue;
    }
    prop.x = float(obj.value(JsonKeys::X).toDouble(0.0));
    prop.z = float(obj.value(JsonKeys::Z).toDouble(0.0));
    prop.scale = float(obj.value(JsonKeys::SCALE).toDouble(1.0));
    prop.rotation = float(obj.value(JsonKeys::ROTATION).toDouble(0.0));
    prop.intensity = float(obj.value(JsonKeys::INTENSITY).toDouble(1.0));
    prop.radius = float(obj.value(JsonKeys::RADIUS).toDouble(prop.radius));
    prop.persistent = obj.value(JsonKeys::PERSISTENT).toBool(true);
    out.push_back(prop);
  }
}

void append_undead_wave_units_from_object(const QJsonObject& obj, UndeadWave& out) {
  for (auto it = obj.begin(); it != obj.end(); ++it) {
    Game::Units::SpawnType spawn_type;
    if (!Game::Units::try_parse_spawn_type(it.key(), spawn_type)) {
      continue;
    }
    const auto entry = it.value().toObject();
    const int count =
        it.value().isObject() ? entry["count"].toInt() : it.value().toInt();
    if (count <= 0) {
      continue;
    }
    out.units.push_back({spawn_type, count, entry["source_zone"].toString().trimmed()});
  }
}

void read_forests(const QJsonArray& arr, std::vector<Forest>& out) {
  out.clear();
  out.reserve(arr.size());
  int next_forest_index = 1;
  for (const auto val : arr) {
    auto obj = val.toObject();
    Forest forest;
    forest.id = obj.value(ID).toString().trimmed();
    if (forest.id.isEmpty()) {
      forest.id = QStringLiteral("forest_%1").arg(next_forest_index++);
    }
    forest.x = float(obj.value(X).toDouble(0.0));
    forest.z = float(obj.value(Z).toDouble(0.0));
    forest.radius = float(obj.value(RADIUS).toDouble(forest.radius));
    if (forest.radius <= 0.0F) {
      continue;
    }
    forest.outline_seed = forest_outline_seed(forest.x, forest.z);
    out.push_back(forest);
  }
}

void read_landmarks(const QJsonArray& arr,
                    std::vector<Landmark>& out,
                    const GridDefinition& grid,
                    CoordSystem coord_sys) {
  out.clear();
  out.reserve(arr.size());
  constexpr float grid_center_offset = 0.5F;
  const float tile = std::max(0.0001F, grid.tile_size);
  for (const auto val : arr) {
    const auto obj = val.toObject();
    Landmark landmark;
    landmark.id = obj.value(ID).toString().trimmed();
    landmark.x = static_cast<float>(obj.value(X).toDouble(0.0));
    landmark.z = static_cast<float>(obj.value(Z).toDouble(0.0));
    if (coord_sys == CoordSystem::Grid) {
      landmark.x =
          (landmark.x - (grid.width * grid_center_offset - grid_center_offset)) * tile;
      landmark.z =
          (landmark.z - (grid.height * grid_center_offset - grid_center_offset)) * tile;
    }
    out.push_back(landmark);
  }
}

void read_farmland(const QJsonArray& arr,
                   std::vector<Farmland>& out,
                   const GridDefinition& grid,
                   CoordSystem coord_sys) {
  out.clear();
  out.reserve(arr.size());
  constexpr float grid_center_offset = 0.5F;
  const float tile = std::max(0.0001F, grid.tile_size);
  int next_index = 0;
  for (const auto val : arr) {
    const auto obj = val.toObject();
    Farmland land;
    land.id = obj.value(ID).toString().trimmed();
    if (land.id.isEmpty()) {
      land.id = QStringLiteral("farmland_%1").arg(next_index);
    }
    ++next_index;
    land.x = static_cast<float>(obj.value(X).toDouble(0.0));
    land.z = static_cast<float>(obj.value(Z).toDouble(0.0));
    land.width = static_cast<float>(obj.value(WIDTH).toDouble(land.width));
    land.depth = static_cast<float>(obj.value("depth").toDouble(land.depth));
    land.rotation_deg = static_cast<float>(obj.value(ROTATION).toDouble(0.0));
    if (coord_sys == CoordSystem::Grid) {
      land.x = (land.x - (grid.width * grid_center_offset - grid_center_offset)) * tile;
      land.z =
          (land.z - (grid.height * grid_center_offset - grid_center_offset)) * tile;
      land.width *= tile;
      land.depth *= tile;
    }
    if (land.width <= 0.0F || land.depth <= 0.0F) {
      continue;
    }
    out.push_back(land);
  }
}

void read_undead_zones(const QJsonArray& arr, std::vector<UndeadZone>& out) {
  out.clear();
  out.reserve(arr.size());
  int next_zone_index = 1;
  for (const auto val : arr) {
    auto obj = val.toObject();
    UndeadZone zone;
    zone.id = obj.value(ID).toString().trimmed();
    zone.name = obj.value("name").toString().trimmed();
    if (zone.id.isEmpty()) {
      zone.id = QStringLiteral("undead_zone_%1").arg(next_zone_index++);
    }

    if (!world_prop_type_from_string(obj.value(ANCHOR_TYPE).toString(),
                                     zone.anchor_type)) {
      zone.anchor_type = WorldProp::Type::Ruins;
    }

    zone.x = float(obj.value(X).toDouble(0.0));
    zone.z = float(obj.value(Z).toDouble(0.0));
    zone.radius = float(obj.value(RADIUS).toDouble(zone.radius));
    zone.leash_radius = float(
        obj.value(LEASH_RADIUS).toDouble(std::max(zone.radius, zone.leash_radius)));
    zone.owner_id = obj.value(OWNER_ID).toInt(zone.owner_id);
    zone.team_id = obj.value(TEAM_ID).toInt(zone.team_id);
    zone.fog_density = float(obj.value(FOG_DENSITY).toDouble(zone.fog_density));
    zone.wave_timeout_seconds =
        float(obj.value(WAVE_TIMEOUT).toDouble(zone.wave_timeout_seconds));
    zone.wave_delay_seconds =
        std::max(0.0F, float(obj.value(WAVE_DELAY).toDouble(zone.wave_delay_seconds)));

    if (obj.contains(AWAKEN_ON) && obj.value(AWAKEN_ON).isArray()) {
      const auto awaken_on = obj.value(AWAKEN_ON).toArray();
      for (const auto trigger_value : awaken_on) {
        QString const trigger = trigger_value.toString().trimmed().toLower();
        if (!trigger.isEmpty()) {
          zone.awaken_on.push_back(trigger);
        }
      }
    }

    if (zone.awaken_on.empty()) {
      zone.awaken_on.push_back(QStringLiteral("unit_enters_radius"));
    }

    if (obj.contains(CLEAR_REWARD) && obj.value(CLEAR_REWARD).isObject()) {
      Game::Systems::read_resource_overlay(obj.value(CLEAR_REWARD).toObject())
          .apply_to(zone.clear_reward);
    }

    if (obj.contains(WAVES) && obj.value(WAVES).isArray()) {
      const auto waves = obj.value(WAVES).toArray();
      for (const auto wave_value : waves) {
        auto wave_obj = wave_value.toObject();
        UndeadWave wave;
        wave.trigger =
            wave_obj.value(TRIGGER).toString(wave.trigger).trimmed().toLower();
        if (wave_obj.contains(UNITS) && wave_obj.value(UNITS).isObject()) {
          append_undead_wave_units_from_object(wave_obj.value(UNITS).toObject(), wave);
        }
        append_undead_wave_units_from_object(wave_obj, wave);
        if (!wave.units.empty()) {
          std::sort(wave.units.begin(),
                    wave.units.end(),
                    [](auto const& lhs, auto const& rhs) {
                      return static_cast<std::uint8_t>(lhs.type) <
                             static_cast<std::uint8_t>(rhs.type);
                    });
          zone.waves.push_back(std::move(wave));
        }
      }
    }

    if (zone.waves.empty()) {
      zone.waves = default_undead_waves();
    }

    out.push_back(std::move(zone));
  }
}

auto rockfall_trigger_from_string(const QString& raw) -> RockfallTriggerMode {
  QString const trigger = raw.trimmed().toLower();
  if (trigger == QStringLiteral("ai") || trigger == QStringLiteral("ai_defender")) {
    return RockfallTriggerMode::AiDefender;
  }
  if (trigger == QStringLiteral("scripted")) {
    return RockfallTriggerMode::Scripted;
  }
  if (trigger == QStringLiteral("claim") || trigger == QStringLiteral("claimable")) {
    return RockfallTriggerMode::Claimable;
  }
  if (!trigger.isEmpty() && trigger != QStringLiteral("zone")) {
    qWarning() << "Unknown rockfall trigger" << raw << "- using zone";
  }
  return RockfallTriggerMode::Zone;
}

auto read_xz(const QJsonValue& value, float& x, float& z) -> bool {
  if (value.isArray()) {
    auto const arr = value.toArray();
    if (arr.size() < 2) {
      return false;
    }
    x = float(arr.at(0).toDouble(x));
    z = float(arr.at(arr.size() >= 3 ? 2 : 1).toDouble(z));
    return true;
  }
  if (value.isObject()) {
    auto const obj = value.toObject();
    x = float(obj.value(X).toDouble(x));
    z = float(obj.value(Z).toDouble(z));
    return true;
  }
  return false;
}

void read_rockfall_traps(const QJsonArray& arr, std::vector<RockfallTrap>& out) {
  out.clear();
  out.reserve(arr.size());
  int next_trap_index = 1;
  for (const auto val : arr) {
    auto obj = val.toObject();
    RockfallTrap trap;
    trap.id = obj.value(ID).toString().trimmed();
    if (trap.id.isEmpty()) {
      trap.id = QStringLiteral("rockfall_%1").arg(next_trap_index);
    }
    ++next_trap_index;
    if (!read_xz(
            obj.value(QStringLiteral("release")), trap.release_x, trap.release_z) ||
        !read_xz(obj.value(QStringLiteral("target")), trap.target_x, trap.target_z)) {
      qWarning() << "Rockfall trap" << trap.id
                 << "needs both a release and a target point - skipping";
      continue;
    }
    trap.zone_radius =
        std::max(1.0F, float(obj.value(RADIUS).toDouble(trap.zone_radius)));
    trap.trigger = rockfall_trigger_from_string(obj.value(TRIGGER).toString());
    trap.owner_id = obj.value(OWNER_ID).toInt(trap.owner_id);
    trap.boulder_count = std::clamp(
        obj.value(QStringLiteral("boulders")).toInt(trap.boulder_count), 1, 24);
    trap.boulder_radius = std::clamp(
        float(
            obj.value(QStringLiteral("boulder_radius")).toDouble(trap.boulder_radius)),
        0.3F,
        2.5F);
    trap.release_spread = std::max(
        0.0F, float(obj.value(QStringLiteral("spread")).toDouble(trap.release_spread)));
    trap.release_interval = std::max(
        0.0F,
        float(obj.value(QStringLiteral("interval")).toDouble(trap.release_interval)));
    trap.damage = std::max(0, obj.value(QStringLiteral("damage")).toInt(trap.damage));
    trap.casualty_fraction =
        std::clamp(float(obj.value(QStringLiteral("casualty_fraction"))
                             .toDouble(trap.casualty_fraction)),
                   0.0F,
                   1.0F);
    trap.rearm_seconds = std::max(
        0.0F, float(obj.value(QStringLiteral("rearm")).toDouble(trap.rearm_seconds)));
    trap.ai_min_targets = std::max(
        1, obj.value(QStringLiteral("ai_min_targets")).toInt(trap.ai_min_targets));
    out.push_back(std::move(trap));
  }
}

void read_rafts(const QJsonArray& arr, std::vector<RaftCrossing>& out) {
  out.clear();
  out.reserve(arr.size());
  int next_raft_index = 1;
  for (const auto val : arr) {
    auto obj = val.toObject();
    RaftCrossing raft;
    raft.id = obj.value(ID).toString().trimmed();
    if (raft.id.isEmpty()) {
      raft.id = QStringLiteral("raft_%1").arg(next_raft_index);
    }
    ++next_raft_index;
    bool const has_position =
        read_xz(obj.value(QStringLiteral("position")), raft.x, raft.z) ||
        (obj.contains(X) && obj.contains(Z));
    if (!has_position) {
      qWarning() << "Raft" << raft.id << "needs a position on a river - skipping";
      continue;
    }
    if (!obj.contains(QStringLiteral("position"))) {
      raft.x = float(obj.value(X).toDouble());
      raft.z = float(obj.value(Z).toDouble());
    }
    raft.speed = std::clamp(
        float(obj.value(QStringLiteral("speed")).toDouble(raft.speed)), 0.3F, 6.0F);
    out.push_back(std::move(raft));
  }
}

void append_undead_zone_fog(MapDefinition& out_map) {
  constexpr float grid_center_offset = 0.5F;
  constexpr float min_tile_size = 0.0001F;

  for (const auto& zone : out_map.undead_zones) {
    if (!(zone.fog_density > 0.0F)) {
      continue;
    }

    float world_x = zone.x;
    float world_z = zone.z;
    float world_radius = zone.radius;
    if (out_map.coordSystem == CoordSystem::Grid) {
      const float tile = std::max(min_tile_size, out_map.grid.tile_size);
      world_x =
          (zone.x - (out_map.grid.width * grid_center_offset - grid_center_offset)) *
          tile;
      world_z =
          (zone.z - (out_map.grid.height * grid_center_offset - grid_center_offset)) *
          tile;
      world_radius = zone.radius * tile;
    }

    out_map.fog_zones.push_back(
        undead_zone_fog(world_x, world_z, world_radius, zone.fog_density));
  }
}

auto read_structures(const QJsonArray& arr,
                     std::vector<StructureEntry>& out,
                     const GridDefinition& grid,
                     CoordSystem coord_sys,
                     QString* out_error) -> bool {
  out.clear();
  out.reserve(static_cast<std::size_t>(arr.size()));

  for (qsizetype index = 0; index < arr.size(); ++index) {
    const QJsonObject obj = arr[index].toObject();
    StructureEntry entry;
    const QString type_name = obj.value(TYPE).toString();
    if (!Game::Units::try_parse_spawn_type(type_name, entry.type) ||
        !Game::Units::is_building_spawn(entry.type)) {
      if (out_error != nullptr) {
        *out_error = QString("Invalid structure type '%1' at structures[%2]")
                         .arg(type_name)
                         .arg(index);
      }
      return false;
    }
    entry.id = obj.value("id").toString();
    entry.group = obj.value(GROUP).toString();
    entry.player_id = obj.value("player_id").toInt(0);
    entry.team_id = obj.value(TEAM_ID).toInt(0);
    entry.max_population = obj.value(MAX_POPULATION).toInt(60);
    entry.rotation = float(obj.value(ROTATION).toDouble(0.0));
    entry.nation = obj.value("nation").toString();
    entry.style = obj.value(STRUCTURE_STYLE).toString();
    if (!entry.style.isEmpty() &&
        !Game::Visuals::is_building_visual_style(
            Game::Units::spawn_typeToString(entry.type), entry.style.toStdString())) {
      if (out_error != nullptr) {
        *out_error = QString("Unknown style '%1' for a %2 at structures[%3]")
                         .arg(entry.style, type_name)
                         .arg(index);
      }
      return false;
    }

    if (entry.type == Game::Units::SpawnType::WallSegment) {
      const QJsonArray start = obj.value(START).toArray();
      const QJsonArray end = obj.value(END).toArray();
      if (start.size() < 2 || end.size() < 2) {
        if (out_error != nullptr) {
          *out_error =
              QString("Wall structure at structures[%1] requires start and end")
                  .arg(index);
        }
        return false;
      }
      entry.geometry = LineStructureGeometry{
          .start = authored_position(
              float(start[0].toDouble()), float(start[1].toDouble()), grid, coord_sys),
          .end = authored_position(
              float(end[0].toDouble()), float(end[1].toDouble()), grid, coord_sys),
          .width = float(obj.value(WIDTH).toDouble(2.0)),
      };
    } else {
      if (!obj.value(X).isDouble() || !obj.value(Z).isDouble()) {
        if (out_error != nullptr) {
          *out_error =
              QString("Point structure at structures[%1] requires x and z").arg(index);
        }
        return false;
      }
      entry.geometry =
          PointStructureGeometry{authored_position(float(obj.value(X).toDouble()),
                                                   float(obj.value(Z).toDouble()),
                                                   grid,
                                                   coord_sys)};
    }
    out.push_back(std::move(entry));
  }
  return true;
}

void read_fog_zones(const QJsonArray& arr,
                    std::vector<FogZone>& out,
                    const GridDefinition& grid,
                    CoordSystem coord_sys) {
  out.clear();
  out.reserve(arr.size());

  constexpr float grid_center_offset = 0.5F;
  constexpr float min_tile_size = 0.0001F;

  for (const auto val : arr) {
    auto obj = val.toObject();
    FogZone zone;

    const float raw_x = static_cast<float>(obj.value(X).toDouble(0.0));
    const float raw_z = static_cast<float>(obj.value(Z).toDouble(0.0));
    const float raw_w = static_cast<float>(obj.value(WIDTH).toDouble(10.0));
    const float raw_h = static_cast<float>(obj.value(HEIGHT).toDouble(10.0));
    zone.density = static_cast<float>(obj.value(DENSITY).toDouble(0.6));

    if (coord_sys == CoordSystem::Grid) {
      const float tile = std::max(min_tile_size, grid.tile_size);
      zone.x = (raw_x - (grid.width * grid_center_offset - grid_center_offset)) * tile;
      zone.z = (raw_z - (grid.height * grid_center_offset - grid_center_offset)) * tile;
      zone.width = raw_w * tile;
      zone.height = raw_h * tile;
    } else {
      zone.x = raw_x;
      zone.z = raw_z;
      zone.width = raw_w;
      zone.height = raw_h;
    }

    out.push_back(zone);
  }
}

auto find_structure_in_spawns(const QJsonArray& authored_spawns,
                              QString* out_error) -> bool {
  for (qsizetype index = 0; index < authored_spawns.size(); ++index) {
    Game::Units::SpawnType type;
    const QString type_name = authored_spawns[index].toObject().value(TYPE).toString();
    if (Game::Units::try_parse_spawn_type(type_name, type) &&
        Game::Units::is_building_spawn(type)) {
      if (out_error != nullptr) {
        *out_error = QString("Structure '%1' found in spawns[%2]; use 'structures'")
                         .arg(type_name)
                         .arg(index);
      }
      return true;
    }
  }
  return false;
}

} // namespace

auto read_map_units(const QJsonObject& root,
                    MapDefinition& out_map,
                    QString* out_error) -> bool {
  if (root.contains(SPAWNS) && root.value(SPAWNS).isArray()) {
    if (find_structure_in_spawns(root.value(SPAWNS).toArray(), out_error)) {
      return false;
    }
    if (!read_spawns(root.value(SPAWNS).toArray(), out_map.spawns, out_error)) {
      return false;
    }
  } else {
    out_map.spawns.clear();
  }

  if (root.contains(STRUCTURES)) {
    if (!root.value(STRUCTURES).isArray()) {
      if (out_error != nullptr) {
        *out_error = "Map 'structures' must be an array";
      }
      return false;
    }
    if (!read_structures(root.value(STRUCTURES).toArray(),
                         out_map.structures,
                         out_map.grid,
                         out_map.coordSystem,
                         out_error)) {
      return false;
    }
  } else {
    out_map.structures.clear();
  }
  return true;
}

void read_map_scenery(const QJsonObject& root, MapDefinition& out_map) {
  out_map.world_props.clear();
  if (root.contains(FIRECAMPS) && root.value(FIRECAMPS).isArray()) {
    append_fire_camps_as_world_props(root.value(FIRECAMPS).toArray(),
                                     out_map.world_props);
  }

  if (root.contains(WORLD_PROPS) && root.value(WORLD_PROPS).isArray()) {
    append_world_props(root.value(WORLD_PROPS).toArray(), out_map.world_props);
  }

  if (root.contains(UNDEAD_ZONES) && root.value(UNDEAD_ZONES).isArray()) {
    read_undead_zones(root.value(UNDEAD_ZONES).toArray(), out_map.undead_zones);
  } else {
    out_map.undead_zones.clear();
  }

  out_map.hill_rockfall_caches =
      root.value(QStringLiteral("hill_rockfall_caches")).toBool(true);
  out_map.field_defences = root.value(QStringLiteral("field_defences")).toBool(false);
  out_map.arena_games = root.value(QStringLiteral("arena_games")).toBool(false);
  if (root.contains(ROCKFALL_TRAPS) && root.value(ROCKFALL_TRAPS).isArray()) {
    read_rockfall_traps(root.value(ROCKFALL_TRAPS).toArray(), out_map.rockfall_traps);
  } else {
    out_map.rockfall_traps.clear();
  }

  if (root.contains(RAFTS) && root.value(RAFTS).isArray()) {
    read_rafts(root.value(RAFTS).toArray(), out_map.rafts);
  } else {
    out_map.rafts.clear();
  }

  if (root.contains(FORESTS) && root.value(FORESTS).isArray()) {
    read_forests(root.value(FORESTS).toArray(), out_map.forests);
  } else {
    out_map.forests.clear();
  }

  read_landmarks(root.value(LANDMARKS).toArray(),
                 out_map.landmarks,
                 out_map.grid,
                 out_map.coordSystem);
  read_farmland(root.value(FARMLAND).toArray(),
                out_map.farmland,
                out_map.grid,
                out_map.coordSystem);
}

void read_scouted_areas(const QJsonArray& arr,
                        std::vector<ScoutedArea>& out,
                        const GridDefinition& grid,
                        CoordSystem coord_sys) {
  out.clear();
  out.reserve(arr.size());
  constexpr float grid_center_offset = 0.5F;
  const float tile = std::max(0.0001F, grid.tile_size);
  for (const auto val : arr) {
    const auto obj = val.toObject();
    ScoutedArea area;
    area.x = static_cast<float>(obj.value(X).toDouble(0.0));
    area.z = static_cast<float>(obj.value(Z).toDouble(0.0));
    area.radius = static_cast<float>(obj.value(RADIUS).toDouble(0.0));
    if (coord_sys == CoordSystem::Grid) {
      area.x = (area.x - (grid.width * grid_center_offset - grid_center_offset)) * tile;
      area.z =
          (area.z - (grid.height * grid_center_offset - grid_center_offset)) * tile;
      area.radius *= tile;
    }
    if (area.radius > 0.0F) {
      out.push_back(area);
    }
  }
}

void read_map_fog(const QJsonObject& root, MapDefinition& out_map) {
  if (root.contains(SCOUTED_AREAS) && root.value(SCOUTED_AREAS).isArray()) {
    read_scouted_areas(root.value(SCOUTED_AREAS).toArray(),
                       out_map.scouted_areas,
                       out_map.grid,
                       out_map.coordSystem);
  } else {
    out_map.scouted_areas.clear();
  }

  if (root.contains(FOG_ZONES) && root.value(FOG_ZONES).isArray()) {
    read_fog_zones(root.value(FOG_ZONES).toArray(),
                   out_map.fog_zones,
                   out_map.grid,
                   out_map.coordSystem);
  } else {
    out_map.fog_zones.clear();
  }

  append_undead_zone_fog(out_map);
}

auto read_map_wildlife(const QJsonObject& root, MapDefinition& out_map) -> bool {
  const bool wildlife_authored =
      root.contains(WILDLIFE) && root.value(WILDLIFE).isObject();
  if (wildlife_authored) {
    read_wildlife_config(root.value(WILDLIFE).toObject(),
                         out_map.grid,
                         out_map.coordSystem,
                         out_map.wildlife);
  }
  return wildlife_authored;
}

void finish_map_wildlife(MapDefinition& out_map, bool wildlife_authored) {
  if (!wildlife_authored) {
    out_map.wildlife = Game::Wildlife::default_settings_for_map(out_map);
  }
  Game::Wildlife::populate_missing_spawn_areas(out_map, out_map.wildlife);
}

} // namespace Game::Map::loader_detail
