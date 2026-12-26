#include "strategic_json.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace Game::Strategic {
namespace {

// Stable ordering keeps hand-authored campaign diffs readable. Unlisted keys
// sort lexicographically after the preferred fields.
auto key_rank(const QString& key) -> qsizetype {
  static const auto ranks = [] {
    const QStringList order = {
        QStringLiteral("format"),
        QStringLiteral("version"),
        QStringLiteral("schema_version"),
        QStringLiteral("world"),
        QStringLiteral("fingerprint"),
        QStringLiteral("_comment"),
        QStringLiteral("id"),
        QStringLiteral("op"),
        QStringLiteral("target"),
        QStringLiteral("name"),
        QStringLiteral("latin"),
        QStringLiteral("historical_name"),
        QStringLiteral("title"),
        QStringLiteral("campaign"),
        QStringLiteral("start_label"),
        QStringLiteral("player_faction"),
        QStringLiteral("geometry"),
        QStringLiteral("projection"),
        QStringLiteral("year"),
        QStringLiteral("season"),
        QStringLiteral("kind"),
        QStringLiteral("faction"),
        QStringLiteral("region"),
        QStringLiteral("district"),
        QStringLiteral("from"),
        QStringLiteral("to"),
        QStringLiteral("lonlat"),
        QStringLiteral("population"),
        QStringLiteral("fortification"),
        QStringLiteral("port"),
        QStringLiteral("terrain"),
        QStringLiteral("resources"),
        QStringLiteral("length_km"),
        QStringLiteral("throughput"),
        QStringLiteral("chokepoint"),
        QStringLiteral("waypoints"),
        QStringLiteral("commander"),
        QStringLiteral("location"),
        QStringLiteral("objective"),
        QStringLiteral("infantry"),
        QStringLiteral("cavalry"),
        QStringLiteral("elephants"),
        QStringLiteral("mission"),
        QStringLiteral("site"),
        QStringLiteral("summary"),
        QStringLiteral("battlefield"),
        QStringLiteral("tags"),
        QStringLiteral("factions"),
        QStringLiteral("regions"),
        QStringLiteral("sites"),
        QStringLiteral("routes"),
        QStringLiteral("commanders"),
        QStringLiteral("initial_state"),
        QStringLiteral("events"),
        QStringLiteral("effects"),
    };
    QHash<QString, qsizetype> result;
    for (const auto& name : order) {
      if (!result.contains(name)) {
        result.insert(name, result.size());
      }
    }
    return result;
  }();
  return ranks.value(key, ranks.size());
}

auto ordered_keys(const QJsonObject& obj) -> QStringList {
  QStringList keys = obj.keys();
  std::sort(keys.begin(), keys.end(), [](const QString& a, const QString& b) {
    const auto left = key_rank(a);
    const auto right = key_rank(b);
    return left == right ? a < b : left < right;
  });
  return keys;
}

// Let Qt handle escaping and number formatting, including negative zero.
auto scalar(const QJsonValue& value) -> QByteArray {
  const auto bytes = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
  return bytes.mid(1, bytes.size() - 2);
}

auto compact(const QJsonValue& value) -> QByteArray {
  if (value.isArray()) {
    QByteArray out = "[";
    for (const auto item : value.toArray()) {
      if (out.size() > 1) {
        out += ", ";
      }
      out += compact(item);
    }
    return out + "]";
  }
  if (!value.isObject()) {
    return value.isDouble() ? scalar(value.toDouble()) : scalar(value);
  }
  const auto obj = value.toObject();
  QByteArray out = "{";
  for (const auto& key : ordered_keys(obj)) {
    if (out.size() > 1) {
      out += ", ";
    }
    out += scalar(key) + ": " + compact(obj.value(key));
  }
  return out + "}";
}

auto coordinate_list(const QJsonArray& rows) -> bool {
  return !rows.isEmpty() && std::all_of(rows.begin(), rows.end(), [](auto row) {
    const auto pair = row.toArray();
    return pair.size() == 2 && pair.at(0).isDouble();
  });
}

void write_coordinates(QByteArray& out,
                       const QJsonArray& rows,
                       const QByteArray& pad,
                       int width) {
  out += pad;
  auto column = pad.size();
  for (qsizetype i = 0; i < rows.size(); ++i) {
    const auto item = compact(rows.at(i));
    if (i > 0 && column + 2 + item.size() > width) {
      out += ",\n" + pad;
      column = pad.size();
    } else if (i > 0) {
      out += ", ";
      column += 2;
    }
    out += item;
    column += item.size();
  }
  out += '\n';
}

void pretty_into(QByteArray& out, const QJsonValue& value, int indent, int width) {
  const QByteArray flat = compact(value);
  if ((!value.isObject() && !value.isArray()) || indent + flat.size() <= width) {
    out += flat;
    return;
  }
  const QByteArray pad(indent + 2, ' ');
  const QByteArray closing(indent, ' ');
  if (value.isArray()) {
    const auto rows = value.toArray();
    out += "[\n";
    if (coordinate_list(rows)) {
      write_coordinates(out, rows, pad, width);
    } else {
      for (qsizetype i = 0; i < rows.size(); ++i) {
        out += pad;
        pretty_into(out, rows.at(i), indent + 2, width);
        out += i + 1 < rows.size() ? ",\n" : "\n";
      }
    }
    out += closing + "]";
    return;
  }
  const auto obj = value.toObject();
  const auto keys = ordered_keys(obj);
  out += "{\n";
  for (qsizetype i = 0; i < keys.size(); ++i) {
    out += pad + scalar(keys[i]) + ": ";
    pretty_into(out, obj.value(keys[i]), indent + 2, width);
    out += i + 1 < keys.size() ? ",\n" : "\n";
  }
  out += closing + "}";
}

} // namespace

auto pretty_json(const QJsonValue& value, int wrap_width) -> QByteArray {
  QByteArray out;
  pretty_into(out, value, 0, wrap_width);
  return out;
}

} // namespace Game::Strategic
