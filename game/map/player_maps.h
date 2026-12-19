#pragma once

#include <QDir>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <QString>

#include "base_options.h"
#include "map_loader.h"

namespace Game::Map::PlayerMaps {

// The game and the editor have different application identities. A fixed
// directory under GenericDataLocation lets both resolve the same files.
inline auto directory() -> QString {
  const QString base =
      QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  return base.isEmpty() ? QString()
                        : QDir(base).filePath(QStringLiteral("standard_of_iron/maps"));
}

inline constexpr auto k_version_key = "player_map_version";
inline constexpr int k_version = 1;
inline constexpr qint64 k_max_bytes = 16 * 1024 * 1024;

// Bound allocations before passing local maps to either preview or simulation.
// These limits match the editor's Resize dialog.
inline auto validation_error(const QJsonObject& map,
                             const QByteArray& bytes) -> QString {
  if (bytes.size() > k_max_bytes) {
    return QStringLiteral("This map exceeds 16 MiB. Reduce the amount of scenery.");
  }
  if (map.value(QLatin1String(k_version_key)).toInt() != k_version) {
    return QStringLiteral("Unsupported player map version. Export with this editor.");
  }
  const auto grid = map.value(QStringLiteral("grid")).toObject();
  const int width = grid.value(QStringLiteral("width")).toInt();
  const int height = grid.value(QStringLiteral("height")).toInt();
  if (width < 10 || width > 1000 || height < 10 || height > 1000) {
    return QStringLiteral("Use Edit > Resize Map to set each side to 10–1000 cells.");
  }
  if (map.contains(QStringLiteral("map_path")) ||
      map.value(QStringLiteral("skirmish_hidden")).toBool()) {
    return QStringLiteral("Export a standalone skirmish battlefield.");
  }
  if (map.value(QStringLiteral("name")).toString().trimmed().isEmpty()) {
    return QStringLiteral("Give the battlefield a name.");
  }
  MapDefinition parsed;
  QString error;
  if (!MapLoader::load_from_json_bytes(bytes, parsed, &error)) {
    return error.isEmpty() ? QStringLiteral("The game cannot load this map.") : error;
  }

  // Match Skirmish's seat and base pickers. Troop-only maps have no base picker.
  QSet<int> seats;
  for (const auto& spawn : parsed.spawns) {
    if (spawn.player_id > 0) {
      seats.insert(spawn.player_id);
    }
  }
  for (const auto& structure : parsed.structures) {
    if (structure.player_id > 0) {
      seats.insert(structure.player_id);
    }
  }
  if (seats.size() < 2) {
    return QStringLiteral("Place troops or buildings for at least two players.");
  }
  QSet<QString> bases;
  for (const auto& base : collect_base_options(parsed)) {
    bases.insert(base.key);
  }
  if (!bases.isEmpty() && bases.size() < seats.size()) {
    return QStringLiteral(
        "Place a starting barracks for each player or remove all barracks.");
  }
  return {};
}

} // namespace Game::Map::PlayerMaps
