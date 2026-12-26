#include "package_loader.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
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

auto read_object(const QString& name,
                 const QByteArray& bytes,
                 QJsonObject& out) -> QString {
  if (bytes.isEmpty()) {
    return name + " is empty, unreadable or too large.";
  }
  QJsonParseError error;
  const auto doc = QJsonDocument::fromJson(bytes, &error);
  if (error.error != QJsonParseError::NoError) {
    // Qt reports a UTF-8 byte offset. Editors count from line and column one.
    const auto prefix = QString::fromUtf8(bytes.left(error.offset));
    const auto line = prefix.count('\n') + 1;
    const auto column = prefix.size() - prefix.lastIndexOf('\n');
    return name + QStringLiteral(" (line %1, column %2): ").arg(line).arg(column) +
           error.errorString();
  }
  if (!doc.isObject()) {
    return name + " must contain a JSON object.";
  }
  out = doc.object();
  return {};
}

auto describe(const QString& root) -> Package {
  Package p;
  p.root = root;
  const auto bytes = read(local_file(root, "manifest.json"), k_mib);
  p.error = read_object("manifest.json", bytes, p.manifest);
  if (!p.error.isEmpty()) {
    p.name = QFileInfo(root).fileName();
    return p;
  }
  const auto& manifest = p.manifest;
  p.id = manifest.value("id").toString();
  p.name = manifest.value("name").toString().trimmed();
  p.description = manifest.value("description").toString().left(500);
  p.version = manifest.value("version").toString();
  static const QRegularExpression version(
      QStringLiteral("^[0-9]+[.][0-9]+[.][0-9]+\\z"));
  if (!valid_id(p.id)) {
    p.error = "Use an ID of 1–48 lowercase letters, digits, underscores or hyphens, "
              "starting with a letter.";
  } else if (p.name.isEmpty() || p.name.size() > 100) {
    p.error = "Set name to 1–100 characters.";
  } else if (!version.match(p.version).hasMatch()) {
    p.error = "Set version to three numbers, for example 1.0.0.";
  } else if (manifest.value("schema").toInt() != 1) {
    const auto schema = manifest.value("schema");
    p.error = schema.isDouble() ? "This build requires schema 1. This mod targets " +
                                      QString::number(schema.toDouble()) + "."
                                : QStringLiteral("Set schema to the number 1.");
  } else if (manifest.value("engine").toString() != QStringLiteral(SOI_MOD_ENGINE)) {
    const auto engine = manifest.value("engine").toString();
    p.error = QStringLiteral("This build requires engine " SOI_MOD_ENGINE ". ") +
              (engine.isEmpty() ? QStringLiteral("Use a quoted major.minor version.")
                                : "This mod targets " + engine.left(40) + ".");
  } else if (manifest.contains("dependencies") &&
             !read_ids(manifest.value("dependencies"), p.dependencies)) {
    p.error = "Use an array of unique package IDs for dependencies.";
  } else if (manifest.contains("load_after") &&
             !read_ids(manifest.value("load_after"), p.load_after)) {
    p.error = "Use an array of unique package IDs for load_after.";
  }
  if (p.name.isEmpty() || p.name.size() > 100) {
    p.name = QFileInfo(root).fileName();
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
  if (!p.error.isEmpty()) {
    p.error = "manifest.json: " + p.error;
  }
  return p;
}

auto troop_base(const QString& base) -> bool {
  Units::SpawnType type{};
  return Units::try_parse_spawn_type(base, type) && Units::is_troop_spawn(type);
}

auto troop_error(const QJsonObject& d) -> QString {
  if (!troop_base(d.value("base").toString())) {
    return "Set base to a stock troop ID such as spearman.";
  }
  struct Stat {
    double minimum;
    double maximum;
    bool integer;
  };
  static const QMap<QString, Stat> limits{{"health", {1, 1000000, true}},
                                          {"speed", {0.1, 100, false}},
                                          {"melee_damage", {0, 100000, true}},
                                          {"ranged_damage", {0, 100000, true}},
                                          {"vision_range", {0.1, 500, false}}};
  for (auto it = d.begin(); it != d.end(); ++it) {
    if (it.key() == "id" || it.key() == "name" || it.key() == "base") {
      continue;
    }
    const auto stat = limits.constFind(it.key());
    if (stat == limits.cend()) {
      return "Unknown troop field " + it.key().left(80) + ".";
    }
    const auto value = it.value();
    if (!value.isDouble() || value.toDouble() < stat->minimum ||
        value.toDouble() > stat->maximum || (stat->integer && value.toInt(-1) < 0)) {
      return it.key() +
             (stat->integer ? " must be an integer from " : " must be a number from ") +
             QString::number(stat->minimum, 'g', 8) + " to " +
             QString::number(stat->maximum, 'g', 8) + ".";
    }
  }
  return {};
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

auto nation_error(const QJsonObject& d,
                  const Package& p,
                  const Content& out) -> QString {
  Systems::NationID nation{};
  if (!Systems::try_parse_nation_id(d.value("base").toString(), nation)) {
    return "Set base to a stock nation ID such as roman_republic.";
  }
  for (const auto& key : d.keys()) {
    if (key != "id" && key != "name" && key != "base" && key != "troops") {
      return "Unknown nation field " + key.left(80) + ".";
    }
  }
  if (d.contains("troops") && !d.value("troops").isObject()) {
    return "Set troops to an object mapping stock troop IDs to variants.";
  }
  const auto replacements = d.value("troops").toObject();
  for (auto it = replacements.begin(); it != replacements.end(); ++it) {
    const auto target = it.value().toString();
    if (!troop_base(it.key())) {
      return "Unknown stock troop " + it.key().left(80) + ".";
    }
    if (!may_reference(p, target) || !out.troops.contains(target)) {
      return "Unknown variant " + target.left(100) + " for " + it.key() +
             ". Check its ID and dependencies.";
    }
    if (out.troops.value(target).value("base").toString() != it.key()) {
      return target + " must use base " + it.key() + " to replace that troop.";
    }
  }
  return {};
}

auto owns(const Package& pack, const QString& id) -> bool {
  return id.startsWith(pack.id + '.') && valid_id(id.mid(pack.id.size() + 1));
}

auto definitions(const Package& pack, Content& out) -> QString {
  for (const auto& key : {QStringLiteral("troops"), QStringLiteral("nations")}) {
    const bool troop = key == "troops";
    const auto rows = pack.manifest.value(key).toArray();
    for (qsizetype i = 0; i < rows.size(); ++i) {
      const auto d = rows.at(i).toObject();
      const auto id = d.value("id").toString();
      const auto field = "manifest.json " + key + "[" + QString::number(i) + "]";
      if (!owns(pack, id)) {
        return field + " needs an ID of the form " + pack.id + ".local_id.";
      }
      if (out.troops.contains(id) || out.nations.contains(id)) {
        return field + ": duplicate " + key + " ID " + id + ".";
      }
      if (d.value("name").toString().trimmed().isEmpty() ||
          d.value("name").toString().contains('<')) {
        return field + " (" + id + ") needs a plain text name.";
      }
      const auto problem = troop ? troop_error(d) : nation_error(d, pack, out);
      if (!problem.isEmpty()) {
        return field + " (" + id + "): " + problem;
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
        const bool installed =
            std::any_of(packages.cbegin(), packages.cend(), [&](const Package& other) {
              return other.id == required;
            });
        const QString action = installed ? QStringLiteral("Enable ")
                                         : QStringLiteral("Install and enable ");
        return id + " requires " + required + ". " + action + required +
               " first, or disable " + id + ".";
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
      if (path.isEmpty() || !name.endsWith(".json") || terrain.contains(path)) {
        return "Invalid or duplicate map " + name;
      }
      QJsonObject root;
      auto problem = read_object(name, bytes, root);
      if (!problem.isEmpty()) {
        return problem;
      }
      const auto grid = root.value("grid").toObject();
      const int width = grid.value("width").toInt();
      const int height = grid.value("height").toInt();
      if (width < 10 || width > 1000 || height < 10 || height > 1000) {
        return name + ": grid width and height must each be 10–1000 cells.";
      }
      int remaining_units = 10000;
      if (!valid_references(root, pack, out, remaining_units)) {
        return "Invalid content or undeclared reference in " + name;
      }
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
      if (path.isEmpty() || !name.endsWith(".json")) {
        return "Missing or invalid mission file " + name;
      }
      QJsonObject root;
      if (const auto problem = read_object(name, bytes, root); !problem.isEmpty()) {
        return problem;
      }
      const auto id = root.value("id").toString();
      if (!owns(pack, id)) {
        return name + ": use an ID of the form " + pack.id + ".local_id.";
      }
      if (out.mission_files.contains(id) || out.troops.contains(id) ||
          out.nations.contains(id)) {
        return name + ": duplicate mission ID " + id;
      }
      if (root.value("title").toString().trimmed().isEmpty() ||
          root.value("victory_conditions").toArray().isEmpty()) {
        return name + " needs a title and at least one victory condition.";
      }
      int remaining_units = 10000;
      if (!valid_references(root, pack, out, remaining_units)) {
        return "Invalid content or undeclared reference in " + name;
      }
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
      out.mission_files.insert(id, path);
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
      if (!file.endsWith(".json") || !valid_id(target)) {
        return "Invalid translation table " + file;
      }
      QJsonObject items;
      if (const auto problem = read_object(file, bytes, items); !problem.isEmpty()) {
        return problem;
      }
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
  QMap<QString, QStringList> folders;
  for (const auto& entry : entries) {
    const auto path = entry.canonicalFilePath();
    if (path.isEmpty() || !QFileInfo::exists(QDir(path).filePath("manifest.json"))) {
      continue;
    }
    Package p = describe(path);
    folders[p.id].append(entry.fileName());
    packages.append(std::move(p));
  }
  for (auto& package : packages) {
    const auto copies = folders.value(package.id);
    if (copies.size() > 1 && valid_id(package.id)) {
      package.error = "Duplicate package ID " + package.id + " in folders " +
                      copies.at(0) + " and " + copies.at(1) +
                      (copies.size() > 2 ? " and others." : ".") +
                      " Keep only one copy.";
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
  for (const auto& id : std::as_const(out.order)) {
    const auto pack = std::find_if(packages.cbegin(),
                                   packages.cend(),
                                   [&](const Package& p) { return p.id == id; });
    auto manifest = pack->manifest;
    manifest.remove("translations");
    hash.addData(
        QCryptographicHash::hash(QJsonDocument(manifest).toJson(QJsonDocument::Compact),
                                 QCryptographicHash::Sha256));
    Reader loader{*pack, out, hash, remaining, {}};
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
