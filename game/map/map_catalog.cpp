#include "map_catalog.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>
#include <QTimer>

#include <set>

#include "authored_city.h"
#include "game/mods/mod_registry.h"
#include "game/util/asset_text.h"
#include "json_file.h"
#include "json_keys.h"
#include "player_maps.h"
#include "utils/resource_utils.h"

namespace Game::Map {

using namespace JsonKeys;

namespace {

// What the battlefield list shows of a map, in the words of the map itself.
auto describe(const QJsonObject& map, const QString& path) -> QVariantMap {
  std::set<int> sides;
  AuthoredCityTally cities;
  for (const char* placed : {SPAWNS, STRUCTURES}) {
    const QJsonArray entries = map.value(QLatin1String(placed)).toArray();
    for (const QJsonValue value : entries) {
      const auto entry = value.toObject();
      const int side = entry.value(PLAYER_ID).toInt();
      if (side <= 0) {
        continue;
      }
      sides.insert(side);
      cities.add(side, entry.value(TYPE).toString(), entry.value(NATION).toString());
    }
  }

  QVariantMap city_nations;
  for (const auto& [side, nation] : cities.city_nations()) {
    city_nations[QString::number(side)] = nation;
  }

  const bool homes = map.value(QStringLiteral("prefer_home_bases")).toBool();
  return {
      {QStringLiteral("preferHomeBases"), homes},
      {NAME, map.value(NAME).toString()},
      {DESCRIPTION, map.value(DESCRIPTION).toString()},
      {QStringLiteral("path"), path},
      {QStringLiteral("playerCount"), static_cast<int>(sides.size())},
      {QStringLiteral("player_ids"), QVariantList(sides.begin(), sides.end())},
      {QStringLiteral("city_nations"), city_nations},
      {QStringLiteral("soloPlayable"), !map.value(UNDEAD_ZONES).toArray().isEmpty()}};
}

// A battlefield somebody made, checked before anything is built from it.
auto load_player_map(const QString& path) -> QVariantMap {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  const auto bytes = file.read(PlayerMaps::k_max_bytes + 1);
  if (bytes.size() > PlayerMaps::k_max_bytes) {
    return {};
  }
  const auto map = QJsonDocument::fromJson(bytes).object();
  if (!PlayerMaps::validation_error(map, bytes).isEmpty()) {
    return {};
  }
  return describe(map, path);
}

} // namespace

MapCatalog::MapCatalog(QObject* parent)
    : QObject(parent) {
}

auto MapCatalog::available_maps() -> QVariantList {
  const QJsonArray listed =
      read_json_object(Utils::Resources::resolve_resource_path(
                           QStringLiteral(":/assets/data/skirmish_maps.json")))
          .value(QStringLiteral("maps"))
          .toArray();
  QVariantList maps;
  for (const QJsonValue file_name : listed) {
    const auto map =
        load_single_map(QStringLiteral(":/assets/maps/") + file_name.toString());
    if (map.isEmpty()) {
      qWarning() << "The skirmish list names a map that cannot be read:" << file_name;
      continue;
    }
    maps.append(map);
  }
  for (const QString& path : Game::Mods::registry().map_paths()) {
    // Apply the editor's size and format checks again at the point of use.
    // Like a local export, a mod cannot supply an arbitrary thumbnail URL.
    auto map = load_player_map(path);
    if (map.isEmpty()) {
      qWarning() << "Skipping missing or invalid mod battlefield" << path;
      continue;
    }
    map[NAME] = Util::tr_asset(Util::k_maps_context, map.value(NAME).toString());
    map[DESCRIPTION] =
        Util::tr_asset(Util::k_maps_context, map.value(DESCRIPTION).toString());
    maps.append(map);
  }
  return maps;
}

auto MapCatalog::load_single_map(const QString& file_path) -> QVariantMap {
  const auto path = Utils::Resources::resolve_resource_path(file_path);
  const auto map = read_json_object(path);
  if (map.isEmpty()) {
    return {};
  }
  auto entry = describe(map, path);
  entry[NAME] = Util::tr_asset(Util::k_maps_context, map.value(NAME).toString());
  entry[DESCRIPTION] =
      Util::tr_asset(Util::k_maps_context, map.value(DESCRIPTION).toString());
  entry[THUMBNAIL] = map.value(THUMBNAIL).toString();
  return entry;
}

auto MapCatalog::save_generated_map(QJsonObject map,
                                    const QString& directory) -> QVariantMap {
  if (!QDir::isAbsolutePath(directory) || QFileInfo(directory).isSymLink()) {
    return {};
  }
  map.insert(QLatin1String(PlayerMaps::k_version_key), PlayerMaps::k_version);
  // The generator provisions the player starts and leaves the other
  // barracks as neutral objectives, even when the map is reopened.
  map.insert(QStringLiteral("prefer_home_bases"), true);
  map.remove(THUMBNAIL);
  const auto bytes = QJsonDocument(map).toJson(QJsonDocument::Compact);
  if (!PlayerMaps::validation_error(map, bytes).isEmpty() ||
      !QDir().mkpath(directory)) {
    return {};
  }

  // Restarts and recordings open the original path again. Reuse an identical
  // world, but never overwrite an edited map or a previous roll of the dice.
  const auto digest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
  const QDir folder(directory);
  const QString path = folder.filePath(
      QStringLiteral("generated-%1.json").arg(QString::fromLatin1(digest.toHex())));
  const QFileInfo target(path);
  if (target.isSymLink()) {
    return {};
  }
  if (target.exists()) {
    QFile existing(path);
    if (!target.isFile() || target.size() != bytes.size() ||
        !existing.open(QIODevice::ReadOnly) || existing.readAll() != bytes) {
      return {};
    }
  } else {
    QTemporaryFile output(folder.filePath(QStringLiteral(".battlefield-XXXXXX")));
    if (!output.open() || output.write(bytes) != bytes.size() || !output.flush() ||
        !output.rename(path)) {
      return {};
    }
    output.setAutoRemove(false);
  }
  return describe(map, path);
}

void MapCatalog::load_player_maps_async(const QString& directory) {
  if (isLoading()) {
    return;
  }
  m_maps.clear();
  if (QDir::isAbsolutePath(directory) && !QFileInfo(directory).isSymLink()) {
    const QDir folder(directory);
    for (const QString& file_name : folder.entryList(
             {QStringLiteral("*.json")}, QDir::Files | QDir::NoSymLinks, QDir::Name)) {
      m_pending_files.append(folder.filePath(file_name));
    }
  }
  emit loading_changed();
  if (isLoading()) {
    QTimer::singleShot(0, this, &MapCatalog::load_next_map);
  }
}

void MapCatalog::load_next_map() {
  const auto map = load_player_map(m_pending_files.first());
  if (!map.isEmpty()) {
    m_maps.append(map);
  }
  m_pending_files.removeFirst();
  if (!isLoading()) {
    emit loading_changed();
    return;
  }
  QTimer::singleShot(0, this, &MapCatalog::load_next_map);
}

} // namespace Game::Map
