#include "package_loader.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "animation/bpat/bpat_reader.h"
#include "animation/bpat/bpat_registry.h"
#include "game/map/mission_loader.h"
#include "game/map/player_maps.h"
#include "game/systems/nation_id.h"
#include "game/units/spawn_type.h"
#include "utils/resource_utils.h"

namespace Game::Mods::Detail {
namespace {

constexpr qint64 k_mib = 1024 * 1024;
constexpr int k_limit = 128;

auto valid_id(const QString& id) -> bool {
  static const QRegularExpression pattern(QStringLiteral("^[a-z][a-z0-9_-]{0,47}\\z"));
  return pattern.match(id).hasMatch();
}

auto local_file(const QString& root, const QString& relative) -> QString {
  if (root.isEmpty() || relative.isEmpty() || relative.size() > 240 ||
      relative.contains(':') || relative.contains('\\') ||
      relative.contains(QChar::Null) || QDir::isAbsolutePath(relative)) {
    return {};
  }
  QString path = root;
  const auto parts = relative.split('/');
  for (const auto& part : parts) {
    if (part.isEmpty() || part == "." || part == ".." || part.endsWith('.') ||
        part.endsWith(' ')) {
      return {};
    }
    path = QDir(path).filePath(part);
    if (QFileInfo(path).isSymLink()) {
      return {};
    }
  }
  const QFileInfo file(path);
  const auto canonical = file.canonicalFilePath();
  return file.isFile() && canonical.startsWith(root + '/') ? canonical : QString{};
}

auto read(const QString& path, qint64 maximum) -> QByteArray {
  QFile file(path);
  if (path.isEmpty() || file.size() > maximum || !file.open(QIODevice::ReadOnly)) {
    return {};
  }
  const auto data = file.read(maximum + 1);
  return file.error() == QFile::NoError && data.size() <= maximum ? data : QByteArray{};
}

auto describe(const QString& root) -> Package {
  Package p;
  p.root = root;
  const auto bytes = read(local_file(root, "manifest.json"), k_mib);
  const auto manifest = QJsonDocument::fromJson(bytes).object();
  p.manifest = manifest;
  p.id = manifest.value("id").toString();
  p.name = manifest.value("name").toString().trimmed();
  p.description = manifest.value("description").toString().left(500);
  p.version = manifest.value("version").toString();
  static const QRegularExpression version(
      QStringLiteral("^[0-9]+[.][0-9]+[.][0-9]+\\z"));
  if (manifest.isEmpty() || !valid_id(p.id) || p.name.isEmpty() ||
      p.name.size() > 100 || !version.match(p.version).hasMatch()) {
    p.error = QStringLiteral("Invalid manifest.json, id, name or version.");
    p.name = QFileInfo(root).fileName();
  } else if (manifest.value("schema").toInt() != 1 ||
             manifest.value("engine").toString() != QStringLiteral(SOI_MOD_ENGINE)) {
    p.error = QStringLiteral("Requires schema 1 and engine " SOI_MOD_ENGINE ".");
  } else if ((manifest.contains("dependencies") &&
              !read_ids(manifest.value("dependencies"), p.dependencies)) ||
             (manifest.contains("load_after") &&
              !read_ids(manifest.value("load_after"), p.load_after))) {
    p.error = QStringLiteral("Invalid dependency or load order list.");
  }
  const QStringList arrays{"troops", "nations", "missions", "maps", "battlefields"};
  const QStringList objects{"audio", "animations", "translations"};
  const QStringList metadata{"id",
                             "name",
                             "description",
                             "version",
                             "schema",
                             "engine",
                             "author",
                             "license",
                             "dependencies",
                             "load_after"};
  for (const auto& key : manifest.keys()) {
    if (!p.error.isEmpty()) {
      break;
    }
    const auto value = manifest.value(key);
    if (arrays.contains(key)) {
      if (!value.isArray() || value.toArray().size() > k_limit) {
        p.error = "Invalid or oversized list " + key;
      }
    } else if (objects.contains(key)) {
      if (!value.isObject() || value.toObject().size() > k_limit) {
        p.error = "Invalid or oversized object " + key;
      }
    } else if (!metadata.contains(key)) {
      p.error = "Unknown manifest key " + key;
    }
  }
  return p;
}

auto troop_base(const QString& base) -> bool {
  Units::SpawnType type{};
  return Units::try_parse_spawn_type(base, type) && Units::is_troop_spawn(type);
}

auto valid_stat(const QJsonObject& definition,
                const QString& key,
                double minimum,
                double maximum,
                bool integer) -> bool {
  const auto v = definition.value(key);
  return v.isUndefined() || (v.isDouble() && v.toDouble() >= minimum &&
                             v.toDouble() <= maximum && (!integer || v.toInt(-1) >= 0));
}

auto valid_troop(const QJsonObject& d) -> bool {
  return troop_base(d.value("base").toString()) &&
         valid_stat(d, "health", 1, 1000000, true) &&
         valid_stat(d, "speed", 0.1, 100, false) &&
         valid_stat(d, "melee_damage", 0, 100000, true) &&
         valid_stat(d, "ranged_damage", 0, 100000, true) &&
         valid_stat(d, "vision_range", 0.1, 500, false);
}

auto may_reference(const Package& pack, const QString& target) -> bool {
  const QString origin = target.section('.', 0, 0);
  return origin == pack.id || pack.dependencies.contains(origin);
}

// Resolve only names declared by this package and its direct dependencies.
// Also bound explicit spawn counts before the regular readers allocate squads.
auto valid_references(const QJsonValue& value,
                      const Package& p,
                      const Content& out,
                      int& remaining_units,
                      int depth = 0) -> bool {
  if (depth > 48) {
    return false;
  }
  if (value.isArray()) {
    const auto list = value.toArray();
    for (const auto& entry : list) {
      if (!valid_references(entry, p, out, remaining_units, depth + 1)) {
        return false;
      }
    }
  } else if (value.isObject()) {
    const auto obj = value.toObject();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
      if (it.key() == "nation" || it.key() == "type") {
        const auto id = it.value().toString().trimmed();
        if (id.contains('.') &&
            (!may_reference(p, id) ||
             !(it.key() == "nation" ? out.nations : out.troops).contains(id))) {
          return false;
        }
      }
      if (!valid_references(it.value(), p, out, remaining_units, depth + 1)) {
        return false;
      }
    }
    if (obj.contains("type") && obj.contains("count")) {
      const auto count = obj.value("count").toInt(-1);
      if (count < 0 || count > 1000 || count > remaining_units) {
        return false;
      }
      remaining_units -= count;
    }
  }
  return !value.isString() || !value.toString().contains('<');
}

auto known_audio_tracks() -> QSet<QString> {
  const auto path =
      Utils::Resources::resolve_resource_path(":/assets/audio/audio_manifest.json");
  const auto doc = QJsonDocument::fromJson(read(path, 8 * k_mib));
  const auto tracks =
      doc.isArray() ? doc.array() : doc.object().value("tracks").toArray();
  QSet<QString> ids;
  for (const auto& track : tracks) {
    ids.insert(track.toObject().value("id").toString());
  }
  return ids;
}

auto valid_nation(const QJsonObject& d, const Package& p, const Content& out) -> bool {
  Systems::NationID nation{};
  if (!Systems::try_parse_nation_id(d.value("base").toString(), nation) ||
      (d.contains("troops") && !d.value("troops").isObject())) {
    return false;
  }
  const auto replacements = d.value("troops").toObject();
  for (auto it = replacements.begin(); it != replacements.end(); ++it) {
    const auto target = it.value().toString();
    if (!troop_base(it.key()) || !may_reference(p, target) ||
        out.troops.value(target).value("base").toString() != it.key()) {
      return false;
    }
  }
  return true;
}

auto owns(const Package& pack, const QString& id) -> bool {
  return id.startsWith(pack.id + '.') && valid_id(id.mid(pack.id.size() + 1));
}

auto definitions(const Package& pack, Content& out) -> QString {
  for (const auto& key : {QStringLiteral("troops"), QStringLiteral("nations")}) {
    const bool troop = key == "troops";
    const auto rows = pack.manifest.value(key).toArray();
    for (const auto& row : rows) {
      const auto d = row.toObject();
      const auto id = d.value("id").toString();
      if (!owns(pack, id) || out.troops.contains(id) || out.nations.contains(id) ||
          d.value("name").toString().trimmed().isEmpty() ||
          d.value("name").toString().contains('<') ||
          (troop ? !valid_troop(d) : !valid_nation(d, pack, out))) {
        return "Invalid or duplicate " + key + " entry " + id;
      }
      (troop ? out.troops : out.nations).insert(id, d);
    }
  }
  return {};
}

auto order_packages(const QList<Package>& packages,
                    const QStringList& ids,
                    QStringList& order) -> QString {
  if (ids.size() > k_limit) {
    return QStringLiteral("Too many selected mods.");
  }
  QMap<QString, QStringList> pending;
  for (const auto& id : ids) {
    const auto it = std::find_if(packages.cbegin(),
                                 packages.cend(),
                                 [&](const Package& p) { return p.id == id; });
    if (it == packages.cend()) {
      return "Missing mod " + id;
    }
    if (!it->error.isEmpty()) {
      return id + ": " + it->error;
    }
    for (const auto& required : it->dependencies) {
      if (!ids.contains(required)) {
        return id + " requires " + required + ". Enable the dependency first.";
      }
    }
    auto before = it->dependencies;
    for (const auto& other : it->load_after) {
      if (ids.contains(other)) {
        before.append(other);
      }
    }
    pending.insert(id, before);
  }
  while (!pending.isEmpty()) {
    auto ready = pending.begin();
    while (ready != pending.end() && !ready.value().isEmpty()) {
      ++ready;
    }
    if (ready == pending.end()) {
      return "Circular mod order: " + pending.keys().join(", ");
    }
    const auto id = ready.key();
    order.append(id);
    pending.erase(ready);
    for (auto& deps : pending) {
      deps.removeAll(id);
    }
  }
  return {};
}

struct Reader {
  const Package& pack;
  Content& out;
  QCryptographicHash& hash;
  qint64& remaining;
  QSet<QString>& ids;
  QSet<QString> terrain;

  auto fetch(const QString& relative,
             QByteArray& data,
             qint64 limit,
             bool gameplay = true) -> QString {
    const auto path = local_file(pack.root, relative);
    data = read(path, std::min(limit, remaining));
    if (data.isEmpty()) {
      return {};
    }
    remaining -= data.size();
    if (gameplay) {
      hash.addData(QCryptographicHash::hash(data, QCryptographicHash::Sha256));
    }
    return path;
  }

  auto maps(bool skirmish) -> QString {
    const auto entries =
        pack.manifest.value(skirmish ? "maps" : "battlefields").toArray();
    for (const auto& item : entries) {
      const auto name = item.toString();
      QByteArray bytes;
      const auto path = fetch(name, bytes, 16 * k_mib);
      const auto root = QJsonDocument::fromJson(bytes).object();
      const auto grid = root.value("grid").toObject();
      const int width = grid.value("width").toInt();
      const int height = grid.value("height").toInt();
      if (path.isEmpty() || !name.endsWith(".json") || terrain.contains(path) ||
          width < 10 || width > 1000 || height < 10 || height > 1000) {
        return "Invalid or duplicate map " + name;
      }
      int remaining_units = 10000;
      if (!valid_references(root, pack, out, remaining_units)) {
        return "Invalid content or undeclared reference in " + name;
      }
      QString problem;
      if (skirmish) {
        problem = Map::PlayerMaps::validation_error(root, bytes);
      } else {
        Map::MapDefinition map;
        if (!Map::MapLoader::load_from_json_bytes(bytes, map, &problem) &&
            problem.isEmpty()) {
          problem = "Invalid mission terrain";
        }
      }
      if (!problem.isEmpty()) {
        return name + ": " + problem;
      }
      if (skirmish) {
        out.maps.append(path);
      }
      terrain.insert(path);
    }
    return {};
  }

  auto missions() -> QString {
    const auto entries = pack.manifest.value("missions").toArray();
    for (const auto& item : entries) {
      const auto name = item.toString();
      QByteArray bytes;
      const auto path = fetch(name, bytes, 4 * k_mib);
      const auto root = QJsonDocument::fromJson(bytes).object();
      const auto id = root.value("id").toString();
      if (path.isEmpty() || !name.endsWith(".json") || !owns(pack, id) ||
          ids.contains(id) || out.troops.contains(id) || out.nations.contains(id) ||
          root.value("title").toString().trimmed().isEmpty() ||
          root.value("victory_conditions").toArray().isEmpty()) {
        return "Invalid or duplicate mission " + name + " (" + id + ")";
      }
      int remaining_units = 10000;
      if (!valid_references(root, pack, out, remaining_units)) {
        return "Invalid content or undeclared reference in " + name;
      }
      ids.insert(id);
      const auto ref = root.value("map_path").toString();
      QString map;
      static const QRegularExpression builtin(
          QStringLiteral("^:/assets/maps/[A-Za-z0-9_-]+[.]json\\z"));
      if (builtin.match(ref).hasMatch()) {
        const auto resolved = Utils::Resources::resolve_resource_path(ref);
        if (QFileInfo(resolved).isFile()) {
          map = ref;
        }
      } else {
        const auto file = local_file(QFileInfo(path).absolutePath(), ref);
        if (terrain.contains(file)) {
          map = file;
        }
      }
      if (map.isEmpty()) {
        return "Missing or undeclared terrain in " + name;
      }
      out.mission_maps.insert(path, map);
      Mission::MissionDefinition definition;
      QString reason;
      if (!Mission::MissionLoader::load_from_json_file(path, definition, &reason) ||
          (definition.victory_mode != "all" && definition.victory_mode != "any")) {
        return name + ": invalid mission. " + reason;
      }
      out.missions.append(path);
    }
    return {};
  }

  auto assets(const QString& key) -> QString;
};

auto Reader::assets(const QString& key) -> QString {
  const auto entries = pack.manifest.value(key).toObject();
  const bool language = key == "translations";
  const auto tracks =
      key == "audio" && !entries.isEmpty() ? known_audio_tracks() : QSet<QString>{};
  for (auto it = entries.begin(); it != entries.end(); ++it) {
    const auto target = it.key();
    const auto file = it.value().toString();
    QByteArray bytes;
    const auto path = fetch(file, bytes, language ? 2 * k_mib : 64 * k_mib, !language);
    if (path.isEmpty() || target.isEmpty()) {
      return "Missing or invalid " + key + " file " + file;
    }
    if (language) {
      const auto doc = QJsonDocument::fromJson(bytes);
      if (!file.endsWith(".json") || !doc.isObject() || !valid_id(target)) {
        return "Invalid translation table " + file;
      }
      const auto items = doc.object();
      auto& table = out.translations[target];
      for (auto text = items.begin(); text != items.end(); ++text) {
        if (text.key().isEmpty() || !text.value().isString() ||
            text.value().toString().contains('<') ||
            text.value().toString().isEmpty() || table.contains(text.key())) {
          return "Invalid or duplicate " + target + " translation " +
                 text.key().left(80);
        }
        table.insert(text.key(), text.value());
      }
    } else if (key == "audio") {
      const bool ogg = file.endsWith(".ogg") && bytes.startsWith("OggS");
      const bool wav = file.endsWith(".wav") && bytes.startsWith("RIFF") &&
                       bytes.mid(8, 4) == "WAVE";
      if ((!ogg && !wav) || !tracks.contains(target) || out.audio.contains(target)) {
        return "Invalid or duplicate audio track " + target;
      }
      out.audio.insert(target, path);
    } else {
      namespace Bpat = Render::Creature::Bpat;
      if (!file.endsWith(".bpat") || !bytes.startsWith("BPAT") ||
          out.animations.contains(target)) {
        return "Invalid or duplicate animation " + target;
      }
      const auto blob = Bpat::BpatBlob::from_bytes(
          std::vector<std::uint8_t>(bytes.cbegin(), bytes.cend()));
      if (!blob.loaded() ||
          Bpat::BpatRegistry::asset_name(blob.species_id()) != target.toStdString()) {
        return "Invalid BPAT data or species mismatch for " + target;
      }
      out.animations.insert(target, path);
    }
  }
  return {};
}

} // namespace

auto discover(const QString& directory) -> QList<Package> {
  QList<Package> packages;
  if (directory.isEmpty() || QFileInfo(directory).isSymLink()) {
    return packages;
  }
  const QDir root(directory);
  const auto entries = root.entryInfoList(
      QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
  QMap<QString, int> counts;
  for (const auto& entry : entries) {
    const auto path = entry.canonicalFilePath();
    if (path.isEmpty() || !QFileInfo::exists(QDir(path).filePath("manifest.json"))) {
      continue;
    }
    Package p = describe(path);
    ++counts[p.id];
    packages.append(std::move(p));
  }
  for (auto& package : packages) {
    if (!package.id.isEmpty() && counts.value(package.id) > 1) {
      package.error = "Duplicate package ID " + package.id;
    }
  }
  return packages;
}

auto read_ids(const QJsonValue& value, QStringList& ids) -> bool {
  if (!value.isArray() || value.toArray().size() > k_limit) {
    return false;
  }
  const auto items = value.toArray();
  for (const auto& item : items) {
    const auto id = item.toString();
    if (!valid_id(id) || ids.contains(id)) {
      return false;
    }
    ids.append(id);
  }
  return true;
}

auto resolve(const QList<Package>& packages,
             const QStringList& selection,
             Content& out,
             QString& error) -> bool {
  if (selection.isEmpty()) {
    return true;
  }
  error = order_packages(packages, selection, out.order);
  if (!error.isEmpty()) {
    return false;
  }
  QCryptographicHash hash(QCryptographicHash::Sha256);
  qint64 remaining = 512 * k_mib;
  QSet<QString> ids;
  for (const auto& id : std::as_const(out.order)) {
    const auto pack = std::find_if(packages.cbegin(),
                                   packages.cend(),
                                   [&](const Package& p) { return p.id == id; });
    auto manifest = pack->manifest;
    manifest.remove("translations");
    hash.addData(
        QCryptographicHash::hash(QJsonDocument(manifest).toJson(QJsonDocument::Compact),
                                 QCryptographicHash::Sha256));
    Reader loader{*pack, out, hash, remaining, ids, {}};
    error = definitions(*pack, out);
    if (error.isEmpty()) {
      error = loader.maps(true);
    }
    if (error.isEmpty()) {
      error = loader.maps(false);
    }
    if (error.isEmpty()) {
      error = loader.missions();
    }
    for (const auto& key : {"audio", "animations", "translations"}) {
      if (error.isEmpty()) {
        error = loader.assets(key);
      }
    }
    if (!error.isEmpty()) {
      error = id + ": " + error;
      return false;
    }
  }
  out.profile = QString::fromLatin1(hash.result().toHex());
  return true;
}

} // namespace Game::Mods::Detail
