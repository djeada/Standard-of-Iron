#include "serialization.h"

#include <QByteArray>
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <qfiledevice.h>
#include <qglobal.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qjsonvalue.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

#include "../core/component_economy.h"
#include "../core/component_gameplay.h"
#include "../core/death_sequence.h"
#include "../core/entity.h"
#include "../core/world.h"
#include "../formation/army_formation_registry.h"
#include "../map/biome_settings.h"
#include "../map/terrain.h"
#include "../map/terrain_service.h"
#include "../session/deterministic_rng.h"
#include "../session/session_context.h"
#include "../session/simulation_clock.h"
#include "../systems/economy/production_system_training.h"
#include "../systems/owner_registry.h"
#include "entity_codec.h"

namespace Engine::Core {

auto Serialization::serialize_entity(const Entity* entity) -> QJsonObject {
  return serialize_entity(entity, WorldCapture::Save);
}

auto Serialization::serialize_entity(const Entity* entity,
                                     WorldCapture capture) -> QJsonObject {
  QJsonObject entity_obj;
  entity_obj["id"] = static_cast<qint64>(entity->get_id());

  const bool replay_checkpoint = capture == WorldCapture::ReplayCheckpoint;
  EntityCodec::write_core(entity, entity_obj, replay_checkpoint);
  write_movement(entity, entity_obj, replay_checkpoint);
  EntityCodec::write_combat(entity, entity_obj);
  EntityCodec::write_ability(entity, entity_obj);
  EntityCodec::write_commander(entity, entity_obj, replay_checkpoint);
  EntityCodec::write_status(entity, entity_obj);
  EntityCodec::write_structures(entity, entity_obj);
  EntityCodec::write_economy(entity, entity_obj);

  return entity_obj;
}

void Serialization::deserialize_entity(Entity* entity, const QJsonObject& json) {
  EntityCodec::read_core(entity, json);
  read_movement(entity, json);
  EntityCodec::read_combat(entity, json);
  EntityCodec::read_ability(entity, json);
  EntityCodec::read_commander(entity, json);
  EntityCodec::read_status(entity, json);
  EntityCodec::read_structures(entity, json);
  EntityCodec::read_economy(entity, json);
}

auto Serialization::read_capture_stamp(const QJsonDocument& doc) -> CaptureStamp {
  const QJsonObject world_obj = doc.object();
  if (!world_obj.contains(QLatin1String("captureTick"))) {
    return {};
  }
  return {.present = true,
          .tick = static_cast<std::uint64_t>(
              world_obj[QLatin1String("captureTick")].toVariant().toULongLong()),
          .rng_draws = static_cast<std::uint64_t>(
              world_obj[QLatin1String("captureRngDraws")].toVariant().toULongLong())};
}

namespace {

// Forests travel in grid cells: a loaded save restores its terrain in grid
// space, so a world-space map's woods are converted on the way out, and back
// again when a replay checkpoint keeps the world coord system.
struct GridFrame {
  float tile = 1.0F;
  float half_x = 0.0F;
  float half_z = 0.0F;
};

auto grid_frame_of(const Game::Map::TerrainHeightMap& height_map) -> GridFrame {
  return {.tile = std::max(height_map.get_tile_size(), 0.0001F),
          .half_x = (static_cast<float>(height_map.get_width()) * 0.5F) - 0.5F,
          .half_z = (static_cast<float>(height_map.get_height()) * 0.5F) - 0.5F};
}

auto write_forests(const Game::Map::TerrainService& terrain) -> QJsonArray {
  QJsonArray forests;
  const GridFrame frame = grid_frame_of(*terrain.get_height_map());
  const bool world_space = terrain.coord_system() == Game::Map::CoordSystem::World;
  for (const auto& forest : terrain.forests()) {
    QJsonObject entry;
    entry["id"] = forest.id;
    entry["x"] = world_space ? (forest.x / frame.tile) + frame.half_x : forest.x;
    entry["z"] = world_space ? (forest.z / frame.tile) + frame.half_z : forest.z;
    entry["radius"] = world_space ? forest.radius / frame.tile : forest.radius;
    entry["outline_seed"] = forest.outline_seed;
    forests.append(entry);
  }
  return forests;
}

void read_forests(Game::Map::TerrainService& terrain, const QJsonObject& terrain_obj) {
  if (!terrain_obj.contains("forests") || terrain.get_height_map() == nullptr) {
    return;
  }
  const GridFrame frame = grid_frame_of(*terrain.get_height_map());
  const bool world_space = terrain.coord_system() == Game::Map::CoordSystem::World;
  std::vector<Game::Map::Forest> forests;
  for (const auto value : terrain_obj["forests"].toArray()) {
    const auto entry = value.toObject();
    Game::Map::Forest forest;
    forest.id = entry["id"].toString();
    const auto grid_x = static_cast<float>(entry["x"].toDouble());
    const auto grid_z = static_cast<float>(entry["z"].toDouble());
    const auto grid_radius = static_cast<float>(entry["radius"].toDouble(8.0));
    forest.x = world_space ? (grid_x - frame.half_x) * frame.tile : grid_x;
    forest.z = world_space ? (grid_z - frame.half_z) * frame.tile : grid_z;
    forest.radius = world_space ? grid_radius * frame.tile : grid_radius;
    forest.outline_seed = static_cast<float>(entry["outline_seed"].toDouble());
    forests.push_back(forest);
  }
  terrain.restore_forests(std::move(forests));
}

auto write_farmland(const Game::Map::TerrainService& terrain) -> QJsonArray {
  QJsonArray farmland;
  for (const auto& land : terrain.farmland()) {
    QJsonObject entry;
    entry["id"] = land.id;
    entry["x"] = land.x;
    entry["z"] = land.z;
    entry["width"] = land.width;
    entry["depth"] = land.depth;
    entry["rotation"] = land.rotation_deg;
    farmland.append(entry);
  }
  return farmland;
}

void read_farmland(Game::Map::TerrainService& terrain, const QJsonObject& terrain_obj) {
  std::vector<Game::Map::Farmland> farmland;
  for (const auto value : terrain_obj["farmland"].toArray()) {
    const auto entry = value.toObject();
    Game::Map::Farmland land;
    land.id = entry["id"].toString();
    land.x = static_cast<float>(entry["x"].toDouble());
    land.z = static_cast<float>(entry["z"].toDouble());
    land.width = static_cast<float>(entry["width"].toDouble(land.width));
    land.depth = static_cast<float>(entry["depth"].toDouble(land.depth));
    land.rotation_deg = static_cast<float>(entry["rotation"].toDouble());
    farmland.push_back(land);
  }
  terrain.restore_farmland(std::move(farmland));
}

void write_terrain(QJsonObject& world_obj,
                   const Game::Session::SessionContext& session) {
  const auto& terrain_service = session.terrain();
  if (terrain_service.is_initialized() &&
      (terrain_service.get_height_map() != nullptr)) {
    QJsonObject terrain_obj =
        Serialization::serialize_terrain(terrain_service.get_height_map(),
                                         terrain_service.biome_settings(),
                                         terrain_service.road_segments(),
                                         terrain_service.world_props(),
                                         terrain_service.authored_world_props());
    terrain_obj["forests"] = write_forests(terrain_service);
    if (!terrain_service.farmland().empty()) {
      terrain_obj["farmland"] = write_farmland(terrain_service);
    }
    world_obj["terrain"] = terrain_obj;
  }
}

void read_entities(World* world, const QJsonObject& world_obj) {
  auto entities_array = world_obj["entities"].toArray();
  for (const auto value : entities_array) {
    auto entity_obj = value.toObject();
    const auto entity_id =
        static_cast<EntityID>(entity_obj["id"].toVariant().toULongLong());
    auto* entity = entity_id == NULL_ENTITY ? world->create_entity()
                                            : world->create_entity_with_id(entity_id);
    if (entity != nullptr) {
      Serialization::deserialize_entity(entity, entity_obj);
      if (entity_obj.value("pending_removal").toBool()) {
        world->emplace<PendingRemovalComponent>(entity->get_id());
      }
    }
  }

  if (world_obj.contains("nextEntityId")) {
    const auto next_id =
        static_cast<EntityID>(world_obj["nextEntityId"].toVariant().toULongLong());
    world->set_next_entity_id(next_id);
  }
}

void read_terrain(Game::Session::SessionContext& session,
                  const QJsonObject& world_obj,
                  Serialization::WorldCapture capture) {
  if (!world_obj.contains("terrain")) {
    return;
  }

  const auto terrain_obj = world_obj["terrain"].toObject();
  const int width = terrain_obj["width"].toInt(50);
  const int height = terrain_obj["height"].toInt(50);
  const float tile_size = static_cast<float>(terrain_obj["tile_size"].toDouble(1.0));

  Game::Map::BiomeSettings biome;
  std::vector<Game::Map::RoadSegment> roads;
  std::vector<Game::Map::WorldProp> world_props;
  std::vector<Game::Map::WorldProp> authored_world_props;

  auto temp_height_map =
      std::make_unique<Game::Map::TerrainHeightMap>(width, height, tile_size);
  Serialization::deserialize_terrain(temp_height_map.get(),
                                     biome,
                                     roads,
                                     world_props,
                                     authored_world_props,
                                     terrain_obj);

  auto& terrain_service = session.terrain();
  terrain_service.restore_from_serialized(
      width,
      height,
      tile_size,
      temp_height_map->get_height_data(),
      temp_height_map->getTerrainTypes(),
      temp_height_map->get_river_segments(),
      roads,
      temp_height_map->get_bridges(),
      biome,
      world_props,
      authored_world_props,
      temp_height_map->get_lakes(),
      temp_height_map->hill_navigation(),
      temp_height_map->get_fords(),
      capture == Serialization::WorldCapture::ReplayCheckpoint);
  read_forests(terrain_service, terrain_obj);
  read_farmland(terrain_service, terrain_obj);
}

} // namespace

auto Serialization::serialize_world(const World* world,
                                    WorldCapture capture) -> QJsonDocument {
  QJsonObject world_obj;
  QJsonArray entities_array;

  world->for_each_entity([&entities_array, capture](Entity& entity) {
    const auto id = entity.get_id();
    const auto& registry = *entity.registry();
    if (capture == WorldCapture::Save) {
      const auto* unit = registry.try_get<UnitComponent>(id);
      const bool removed_recruitment =
          registry.has<PendingRemovalComponent>(id) && unit != nullptr &&
          (unit->spawn_type == Game::Units::SpawnType::Healer ||
           unit->spawn_type == Game::Units::SpawnType::Philosopher ||
           registry.has<ProductionComponent>(id));
      if (registry.has<ConstructionPreviewComponent>(id) ||
          is_collapsing_structure(entity) || removed_recruitment) {
        return;
      }
    }
    auto snapshot = serialize_entity(&entity, capture);
    if (capture == WorldCapture::ReplayCheckpoint) {
      EntityCodec::write_checkpoint_components(entity, snapshot);
      if (registry.has<PendingRemovalComponent>(id)) {
        snapshot["pending_removal"] = true;
      }
    }
    entities_array.append(snapshot);
  });

  auto& session = Game::Session::session_for(*world);
  world_obj["entities"] = entities_array;
  world_obj["nextEntityId"] = static_cast<qint64>(world->get_next_entity_id());
  world_obj["schemaVersion"] = 2;
  world_obj["captureTick"] = static_cast<qint64>(session.clock().tick());
  world_obj["captureRngDraws"] = static_cast<qint64>(session.rng().draw_count());
  world_obj["owner_registry"] = session.owners().to_json();
  world_obj["army_formations"] = session.army_formations().to_json();
  write_terrain(world_obj, session);

  return QJsonDocument(world_obj);
}

void Serialization::deserialize_world(World* world,
                                      const QJsonDocument& doc,
                                      WorldCapture capture) {
  auto world_obj = doc.object();
  read_entities(world, world_obj);

  auto& session = Game::Session::session_for(*world);
  if (world_obj.contains("owner_registry")) {
    session.owners().from_json(world_obj["owner_registry"].toObject());
  }
  Game::Systems::ProductionTasks::reconcile_temple_limits(*world);

  session.army_formations().from_json(world_obj["army_formations"].toObject());

  read_terrain(session, world_obj, capture);
}

auto Serialization::save_to_file(const QString& filename,
                                 const QJsonDocument& doc) -> bool {
  QFile file(filename);
  if (!file.open(QIODevice::WriteOnly)) {
    qWarning() << "Could not open file for writing:" << filename;
    return false;
  }
  file.write(doc.toJson());
  return true;
}

auto Serialization::load_from_file(const QString& filename) -> QJsonDocument {
  QFile file(filename);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "Could not open file for reading:" << filename;
    return {};
  }
  const QByteArray data = file.readAll();
  return QJsonDocument::fromJson(data);
}

} // namespace Engine::Core
