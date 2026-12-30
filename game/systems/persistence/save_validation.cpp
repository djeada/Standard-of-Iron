#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonParseError>
#include <QSet>

#include <cmath>

#include "game/core/entity_id.h"
#include "save_format.h"

namespace Game::Systems::Save {
namespace {

// Bound allocations that come from an index or dimension in the save, even
// when the file itself is tiny. Generation bits are not part of a slot index.
constexpr quint32 k_max_slots = 1U << 20;
constexpr int k_max_grid_side = 4096;
constexpr qint64 k_max_cells = 4LL * 1024 * 1024;
// Only legacy snapshots need to replay every draw from the seed.
constexpr qint64 k_max_replayed_draws = 100'000'000;

auto reject(QString* error, const QString& reason) -> bool {
  if (error != nullptr) {
    *error = reason;
  }
  return false;
}

auto valid_entities(const QJsonObject& world) -> bool {
  const auto entities = world.value("entities").toArray();
  if (entities.size() > k_max_slots) {
    return false;
  }
  bool has_unit = false;
  QSet<quint32> slots_in_use;
  for (const auto& value : entities) {
    const auto entity = value.toObject();
    const auto id = entity.value("id").toInteger();
    const auto slot = Engine::Core::Handle::index_of(id);
    if (slot == 0 || slot > k_max_slots || slots_in_use.contains(slot)) {
      return false;
    }
    slots_in_use.insert(slot);
    if (entity.contains("unit")) {
      const auto unit = entity.value("unit").toObject();
      if (unit.value("unit_type").toString().isEmpty()) {
        return false;
      }
      has_unit = true;
    }
  }
  if (world.contains("schemaVersion") && !has_unit) {
    return false;
  }
  const auto next = world.value("nextEntityId").toInteger(-1);
  return !world.contains("nextEntityId") || (next > 0 && next <= k_max_slots + 1);
}

auto valid_grid(int width, int height, double tile) -> bool {
  const auto size = static_cast<float>(tile);
  const qint64 cells = static_cast<qint64>(width) * height;
  return width > 0 && height > 0 && width <= k_max_grid_side &&
         height <= k_max_grid_side && cells <= k_max_cells && std::isfinite(size) &&
         size > 0.0F;
}

auto valid_terrain(const QJsonObject& world, const QJsonObject& metadata) -> bool {
  if (metadata.contains("grid_width") || metadata.contains("grid_height")) {
    if (!valid_grid(metadata.value("grid_width").toInt(),
                    metadata.value("grid_height").toInt(),
                    metadata.value("tile_size").toDouble(1.0))) {
      return false;
    }
  }
  if (!world.contains("terrain")) {
    return true;
  }
  const auto terrain = world.value("terrain").toObject();
  const auto width = terrain.value("width").toInt();
  const auto height = terrain.value("height").toInt();
  if (!valid_grid(width, height, terrain.value("tile_size").toDouble())) {
    return false;
  }
  const qint64 cells = static_cast<qint64>(width) * height;
  return terrain.value("heights").toArray().size() == cells &&
         terrain.value("terrain_types").toArray().size() == cells;
}

auto valid_rng_state(const QJsonArray& words) -> bool {
  if (words.size() != 4) {
    return false;
  }
  bool nonzero = false;
  for (const auto& word : words) {
    if (word.toInteger(0) != word.toInteger(1)) {
      return false;
    }
    nonzero = nonzero || word.toInteger() != 0;
  }
  return nonzero;
}

auto valid_capture(const QJsonObject& world, const QJsonObject& metadata) -> bool {
  const auto runtime = metadata.value("runtime").toObject();
  if (metadata.contains("runtime") && !metadata.value("runtime").isObject()) {
    return false;
  }
  const auto tick = runtime.value("simulation_tick").toInteger(-1);
  const auto draws = runtime.value("rng_draw_count").toInteger(-1);
  const auto seed = runtime.value("rng_seed");
  // All signed 64-bit patterns are valid seeds. Distinct fallback values
  // distinguish a failed conversion without reserving any valid seed.
  if (runtime.contains("rng_draw_count") && seed.toInteger(0) != seed.toInteger(1)) {
    return false;
  }
  if (runtime.contains("world_tick") && runtime.value("world_tick").toInteger(-1) < 0) {
    return false;
  }
  if ((runtime.contains("simulation_tick") && tick < 0) ||
      (runtime.contains("rng_draw_count") && draws < 0)) {
    return false;
  }
  if (runtime.contains("rng_words")) {
    if (draws < 0 || !valid_rng_state(runtime.value("rng_words").toArray())) {
      return false;
    }
  } else if (draws > k_max_replayed_draws) {
    return false;
  }
  if (!world.contains("captureTick") && !world.contains("captureRngDraws")) {
    return true; // Older captures did not stamp the world.
  }
  return tick >= 0 && draws >= 0 && world.value("captureTick").toInteger(-1) == tick &&
         world.value("captureRngDraws").toInteger(-1) == draws;
}

} // namespace

auto validate_world(const QJsonDocument& document,
                    const QJsonObject& metadata,
                    QString* out_error) -> bool {
  const auto world = document.object();
  if (!world.value("entities").isArray()) {
    return reject(out_error,
                  QCoreApplication::translate(
                      "SaveFile", "The battlefield is missing its units array."));
  }
  if (world.contains("schemaVersion") &&
      world.value("schemaVersion").toInt(-1) != k_snapshot_version) {
    return reject(out_error,
                  QCoreApplication::translate(
                      "SaveFile", "Unsupported battlefield schema version."));
  }
  if (!valid_entities(world)) {
    return reject(out_error,
                  QCoreApplication::translate(
                      "SaveFile", "Invalid or duplicate battlefield entities."));
  }
  if (!valid_terrain(world, metadata)) {
    return reject(out_error,
                  QCoreApplication::translate(
                      "SaveFile", "Invalid terrain dimensions or incomplete grid."));
  }
  if (!valid_capture(world, metadata)) {
    return reject(out_error,
                  QCoreApplication::translate(
                      "SaveFile", "Invalid or mismatched simulation counters."));
  }
  return true;
}

auto decode_world(const Record& record,
                  QJsonDocument& document,
                  QString* out_error) -> bool {
  QByteArray bytes;
  if (!unpack(record.world, bytes, out_error)) {
    return false;
  }
  QJsonParseError error{};
  const auto parsed = QJsonDocument::fromJson(bytes, &error);
  if (error.error != QJsonParseError::NoError || !parsed.isObject()) {
    return reject(out_error,
                  QCoreApplication::translate(
                      "SaveFile", "'%1' does not contain a readable world: %2")
                      .arg(record.slot_name, error.errorString()));
  }
  if (!validate_world(parsed, record.metadata, out_error)) {
    return false;
  }
  document = parsed;
  return true;
}

} // namespace Game::Systems::Save
