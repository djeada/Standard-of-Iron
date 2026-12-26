#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QVariant>

#include <map>
#include <optional>
#include <utility>

#include "strategic_world.h"

namespace Game::Strategic::Json {

// Fields are read into freshly constructed records. Missing scalars keep their
// model defaults. Optional numbers must distinguish zero from an absent key.
struct Reader {
  QJsonObject object;
  QVector<LoadIssue>* issues;

  void issue(const QString& entity, const QString& message) const {
    if (issues != nullptr) {
      issues->append({entity, message});
    }
  }

  void field(const char* key, QString& value) const {
    value = object.value(QLatin1String(key)).toString();
  }
  void field(const char* key, int& value) const {
    value = object.value(QLatin1String(key)).toInt(value);
  }
  void field(const char* key, double& value) const {
    value = object.value(QLatin1String(key)).toDouble(value);
  }
  void field(const char* key, bool& value) const {
    value = object.value(QLatin1String(key)).toBool(value);
  }

  template <typename T>
  void optional(const char* key, std::optional<T>& value) const {
    if (object.contains(QLatin1String(key))) {
      field(key, value.emplace());
    }
  }

  template <typename T>
  void optional(const char* key, T& value, bool = true) const {
    field(key, value);
  }

  void strings(const char* key, QStringList& values) const {
    for (const auto entry : object.value(QLatin1String(key)).toArray()) {
      const QString text = entry.toString().trimmed();
      if (!text.isEmpty()) {
        values.append(text);
      }
    }
  }

  template <typename Enum>
  void named(const char* key,
             Enum& value,
             std::optional<Enum> (*parse)(const QString&),
             const QString& entity,
             bool = true) const {
    const auto raw = object.value(QLatin1String(key));
    if (raw.isUndefined()) {
      return;
    }
    const QString text = raw.toString();
    if (const auto parsed = parse(text)) {
      value = *parsed;
    } else {
      issue(entity, QStringLiteral("unknown %1 '%2'").arg(QLatin1String(key), text));
    }
  }

  template <typename T, typename Visit>
  void child(const char* key, T& value, Visit visit, bool = true) const {
    visit(Reader{object.value(QLatin1String(key)).toObject(), issues}, value);
  }

  template <typename T, typename Visit>
  void rows(const char* key, QVector<T>& values, Visit visit, bool = true) const {
    const auto rows = object.value(QLatin1String(key)).toArray();
    values.reserve(rows.size());
    for (const auto row : rows) {
      T value{};
      visit(Reader{row.toObject(), issues}, value);
      values.append(std::move(value));
    }
  }

  template <typename T, typename Visit>
  void overrides(const char* key,
                 std::map<QString, T>& values,
                 Visit visit,
                 bool = false) const {
    const auto entries = object.value(QLatin1String(key)).toObject();
    for (auto it = entries.begin(); it != entries.end(); ++it) {
      visit(Reader{it.value().toObject(), issues}, values[it.key()], it.key());
    }
  }
};

struct Writer {
  QJsonObject& object;

  void field(const char* key, const QJsonValue& value) const {
    object.insert(QLatin1String(key), value);
  }

  template <typename T>
  void optional(const char* key, const std::optional<T>& value) const {
    if (value) {
      field(key, *value);
    }
  }

  void optional(const char* key, const QString& text) const {
    optional(key, text, !text.isEmpty());
  }

  void optional(const char* key, const QJsonValue& value, bool include) const {
    if (include) {
      field(key, value);
    }
  }

  void strings(const char* key, const QStringList& values) const {
    if (!values.isEmpty()) {
      field(key, QJsonArray::fromStringList(values));
    }
  }

  template <typename Enum>
  void named(const char* key,
             Enum value,
             std::optional<Enum> (*)(const QString&),
             const QString&,
             bool include = true) const {
    optional(key, to_string(value), include);
  }

  template <typename T, typename Visit>
  void child(const char* key,
             const T& value,
             Visit visit,
             bool include = true) const {
    if (include) {
      QJsonObject child;
      visit(Writer{child}, value);
      field(key, child);
    }
  }

  template <typename T, typename Visit>
  void rows(const char* key,
            const QVector<T>& values,
            Visit visit,
            bool include = true) const {
    if (!include) {
      return;
    }
    QJsonArray rows;
    for (const auto& value : values) {
      QJsonObject row;
      visit(Writer{row}, value);
      rows.append(row);
    }
    field(key, rows);
  }

  // Empty region records are significant. Other state maps are sparse and
  // only contain entries that override the underlying world definition.
  template <typename T, typename Visit>
  void overrides(const char* key,
                 const std::map<QString, T>& values,
                 Visit visit,
                 bool keep_empty = false) const {
    QJsonObject entries;
    for (const auto& [id, value] : values) {
      QJsonObject entry;
      visit(Writer{entry}, value, id);
      if (keep_empty || !entry.isEmpty()) {
        entries.insert(id, entry);
      }
    }
    optional(key, entries, keep_empty || !entries.isEmpty());
  }
};

} // namespace Game::Strategic::Json
