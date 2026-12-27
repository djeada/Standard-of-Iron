#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVariant>

#include <algorithm>
#include <array>
#include <string>
#include <type_traits>
#include <utility>

#include "../core/entity.h"

namespace Engine::Core::EntityCodec {

// Named save fields are tolerant of missing or ill-typed values. Replay tuples
// use the separate, strict CheckpointValues format. A two-argument field keeps
// the component's initial value on load. An explicit third argument freezes a
// legacy fallback even if the gameplay default changes.
struct FieldWriter {
  static constexpr bool reading = false;
  QJsonObject& json;

  template <typename T, typename Default = T>
  void operator()(const char* key, T value, Default = {}) const {
    if constexpr (std::is_enum_v<T>) {
      json[QLatin1String(key)] = static_cast<int>(value);
    } else {
      static_assert(std::is_arithmetic_v<T>);
      json[QLatin1String(key)] = value;
    }
  }

  void text(const char* key, const std::string& value) const {
    json[QLatin1String(key)] = QString::fromStdString(value);
  }

  void legacy_id(const char* key, EntityID value) const {
    json[QLatin1String(key)] = static_cast<qint64>(value);
  }

  void integer_id(const char* key, EntityID value) const { legacy_id(key, value); }

  template <typename T, std::size_t N>
  void named(const char* key,
             T value,
             const std::array<std::pair<T, const char*>, N>& names) const {
    for (const auto& [id, name] : names) {
      if (value == id) {
        json[QLatin1String(key)] = QLatin1String(name);
        return;
      }
    }
    json[QLatin1String(key)] = QLatin1String(names.front().second);
  }

  template <typename T>
  void bounded(const char* key, T value, int) const {
    json[QLatin1String(key)] = static_cast<int>(value);
  }

  template <typename Visit>
  void object(const char* key, Visit visit) const {
    QJsonObject nested;
    visit(FieldWriter{nested});
    json[QLatin1String(key)] = nested;
  }

  template <typename Rows, typename Visit>
  void rows(const char* key, const Rows& values, Visit visit) const {
    if (values.empty()) {
      return;
    }
    QJsonArray rows;
    for (const auto& value : values) {
      QJsonObject row;
      visit(FieldWriter{row}, value);
      rows.append(row);
    }
    json[QLatin1String(key)] = rows;
  }
};

struct FieldReader {
  static constexpr bool reading = true;
  const QJsonObject& json;

  template <typename T, typename Default>
  void operator()(const char* key, T& value, Default fallback) const {
    const auto saved = json.value(QLatin1String(key));
    if constexpr (std::is_same_v<T, bool>) {
      value = saved.toBool(fallback);
    } else if constexpr (std::is_floating_point_v<T>) {
      value = static_cast<T>(saved.toDouble(static_cast<double>(fallback)));
    } else {
      static_assert(std::is_enum_v<T> || (std::is_integral_v<T> && sizeof(T) <= 4));
      value = static_cast<T>(saved.toInt(static_cast<int>(fallback)));
    }
  }

  template <typename T>
  void operator()(const char* key, T& value) const {
    (*this)(key, value, value);
  }

  void text(const char* key, std::string& value) const {
    value = json.value(QLatin1String(key)).toString().toStdString();
  }

  // Older saves also accepted numeric strings for these IDs and RNG seeds.
  template <typename T>
  void legacy_id(const char* key, T& value) const {
    value = static_cast<T>(json.value(QLatin1String(key)).toVariant().toULongLong());
  }

  void integer_id(const char* key, EntityID& value) const {
    value = static_cast<EntityID>(json.value(QLatin1String(key)).toInteger());
  }

  template <typename T, std::size_t N>
  void named(const char* key,
             T& value,
             const std::array<std::pair<T, const char*>, N>& names) const {
    const auto saved = json.value(QLatin1String(key)).toString();
    value = names.front().first;
    for (const auto& [id, name] : names) {
      if (saved == QLatin1String(name)) {
        value = id;
        return;
      }
    }
  }

  template <typename T>
  void bounded(const char* key, T& value, int maximum) const {
    const int saved = json.value(QLatin1String(key)).toInt();
    value = static_cast<T>(std::clamp(saved, 0, maximum));
  }

  template <typename Visit>
  void object(const char* key, Visit visit) const {
    const auto nested = json.value(QLatin1String(key)).toObject();
    visit(FieldReader{nested});
  }

  template <typename Rows, typename Visit>
  void rows(const char* key, Rows& values, Visit visit) const {
    for (const auto saved : json.value(QLatin1String(key)).toArray()) {
      const auto row = saved.toObject();
      visit(FieldReader{row}, values.emplace_back());
    }
  }
};

struct ComponentWriter {
  const Entity& entity;
  QJsonObject& json;
};

struct ComponentReader {
  Entity& entity;
  const QJsonObject& json;
};

template <typename T, typename Visit>
void component(ComponentWriter out, const char* key, Visit visit) {
  const auto* registry = out.entity.registry();
  if (registry == nullptr) {
    return;
  }
  if (const auto* value = registry->try_get<const T>(out.entity.get_id())) {
    FieldWriter{out.json}.object(key, [&](auto fields) { visit(fields, *value); });
  }
}

template <typename T, typename Visit>
void component(ComponentReader in, const char* key, Visit visit) {
  auto* registry = in.entity.registry();
  if (registry == nullptr || !in.json.contains(QLatin1String(key))) {
    return;
  }
  if (auto* value = registry->emplace<T>(in.entity.get_id())) {
    FieldReader{in.json}.object(key, [&](auto fields) { visit(fields, *value); });
  }
}

} // namespace Engine::Core::EntityCodec
