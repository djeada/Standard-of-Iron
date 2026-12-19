#include "object_index.h"

#include <QJsonObject>
#include <QStringList>

#include <algorithm>
#include <type_traits>
#include <variant>

#include "map_data.h"

namespace MapEditor {

namespace {

template <typename Element>
auto extra_fields(const Element& element) -> const QJsonObject* {
  if constexpr (requires { element.extra_fields; }) {
    return &element.extra_fields;
  } else {
    return nullptr;
  }
}

auto read_stage(const QJsonObject* fields) -> QString {
  if (fields == nullptr) {
    return {};
  }
  for (const char* key : ElementOps::k_generation_ownership_keys) {
    const QJsonValue value = fields->value(QLatin1String(key));
    if (value.isUndefined() || value.isNull()) {
      continue;
    }
    const QString recorded =
        value.isString()   ? value.toString()
        : value.isObject() ? value.toObject().value(QStringLiteral("id")).toString()
                           : QString();
    return recorded.isEmpty()
               ? QLatin1String(key)
               : QStringLiteral("%1: %2").arg(QLatin1String(key), recorded);
  }
  return {};
}

auto fill_from(const ElementSnapshot& snap, ObjectEntry& entry) {
  std::visit(
      [&entry](const auto& element) {
        using Element = std::decay_t<decltype(element)>;
        if constexpr (!std::is_same_v<Element, std::monostate>) {
          const QJsonObject* fields = extra_fields(element);
          if constexpr (requires { element.id; }) {
            entry.id = element.id;
          } else if (fields != nullptr) {
            entry.id = fields->value(QStringLiteral("id")).toString();
          }
          if constexpr (requires { element.nation; }) {
            entry.nation = element.nation;
          }
          entry.stage = read_stage(fields);
          if (fields != nullptr) {
            entry.generated_stage =
                fields->value(QStringLiteral("generated")).toString();
          }
        }
      },
      snap);
}

} // namespace

auto ObjectEntry::search_text() const -> QString {
  QStringList parts = {category, type, name, id, nation, stage};
  if (player_id > 0) {
    parts.append(QStringLiteral("player %1 p%1").arg(player_id));
  } else if (player_id == 0) {
    parts.append(QStringLiteral("neutral"));
  }
  parts.append(generated ? QStringLiteral("generated") : QStringLiteral("authored"));
  return parts.join(QLatin1Char(' '));
}

auto index_objects(const MapData& map) -> QVector<ObjectEntry> {
  QVector<ObjectEntry> entries;
  for (int kind = 0; kind < k_element_kind_count; ++kind) {
    const int count = ElementOps::count(map, kind);
    const QString category = ElementOps::category_label(kind);
    for (int index = 0; index < count; ++index) {
      const ElementSnapshot snap = ElementOps::snapshot(map, kind, index);
      ObjectEntry entry;
      entry.ref = {kind, index};
      entry.category = category;
      entry.type = ElementOps::type_name(snap);
      entry.name = ElementOps::display_name(snap);
      entry.player_id =
          ElementOps::supports_player_id(snap) ? ElementOps::player_id(snap) : -1;
      entry.generated = ElementOps::is_generated(snap);
      entry.at = ElementOps::position(snap);
      fill_from(snap, entry);
      entries.append(std::move(entry));
    }
  }
  return entries;
}

ObjectMatcher::ObjectMatcher(const ObjectFilter& filter)
    : m_filter(filter)
    , m_words(filter.text.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
}

auto ObjectMatcher::matches(const ObjectEntry& entry,
                            QStringView search_text) const -> bool {
  const auto& filter = m_filter;
  if (filter.kind >= 0 && entry.ref.kind != filter.kind) {
    return false;
  }
  if (filter.player.has_value()) {
    const int owner = std::max(entry.player_id, 0);
    if (entry.player_id < 0 || owner != *filter.player) {
      return false;
    }
  }
  if (!filter.nation.isEmpty() &&
      entry.nation.compare(filter.nation, Qt::CaseInsensitive) != 0) {
    return false;
  }
  if (filter.provenance == Provenance::Generated && !entry.generated) {
    return false;
  }
  if (filter.provenance == Provenance::Authored && entry.generated) {
    return false;
  }
  if (filter.only.has_value() && !filter.only->contains(entry.ref)) {
    return false;
  }
  if (m_words.isEmpty()) {
    return true;
  }
  QString local;
  if (search_text.isNull()) {
    local = entry.search_text();
    search_text = local;
  }
  return std::all_of(
      m_words.cbegin(), m_words.cend(), [search_text](const QString& word) {
        return search_text.contains(word, Qt::CaseInsensitive);
      });
}

auto matches(const ObjectEntry& entry, const ObjectFilter& filter) -> bool {
  return ObjectMatcher(filter).matches(entry);
}

auto filter_objects(const QVector<ObjectEntry>& entries,
                    const ObjectFilter& filter) -> QVector<ObjectEntry> {
  const ObjectMatcher matcher(filter);
  QVector<ObjectEntry> kept;
  for (const ObjectEntry& entry : entries) {
    if (matcher.matches(entry)) {
      kept.append(entry);
    }
  }
  return kept;
}

} // namespace MapEditor
