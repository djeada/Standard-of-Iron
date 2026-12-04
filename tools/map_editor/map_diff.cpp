#include "map_diff.h"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "element_edit_json.h"
#include "map_data.h"
#include "object_index.h"

namespace MapEditor {

namespace {

// Keys that say where an element is, not what it is.
constexpr std::array<const char*, 6> k_position_keys = {
    "x", "z", "position", "start", "end", "waypoints"};

struct Side {
  ObjectEntry entry;
  QByteArray full;
  QByteArray shape;
  bool taken = false;
};

auto signature(QJsonObject json, bool without_position) -> QByteArray {
  if (without_position) {
    for (const char* key : k_position_keys) {
      json.remove(QLatin1String(key));
    }
  }
  return QJsonDocument(json).toJson(QJsonDocument::Compact);
}

auto sides_of(const MapData& map,
              int category,
              const QVector<ObjectEntry>& entries) -> QVector<Side> {
  QVector<Side> sides;
  for (const ObjectEntry& entry : entries) {
    if (entry.ref.kind != category) {
      continue;
    }
    const auto document =
        ElementEditJson::to_document(ElementOps::snapshot(map, entry.ref));
    const QJsonObject json = document.has_value() ? document->json : QJsonObject{};
    sides.append({entry, signature(json, false), signature(json, true), false});
  }
  return sides;
}

auto distance(const std::optional<QPointF>& a,
              const std::optional<QPointF>& b) -> double {
  if (!a.has_value() || !b.has_value()) {
    return std::numeric_limits<double>::max();
  }
  return std::hypot(a->x() - b->x(), a->y() - b->y());
}

auto change_between(ChangeKind kind,
                    const Side* before,
                    const Side* after,
                    bool by_id) -> ElementChange {
  const Side& any = before != nullptr ? *before : *after;
  ElementChange change;
  change.kind = kind;
  change.category = any.entry.ref.kind;
  change.label = any.entry.id.isEmpty() || any.entry.id == any.entry.name
                     ? any.entry.name
                     : QStringLiteral("%1 (%2)").arg(any.entry.name, any.entry.id);
  change.stage = any.entry.generated_stage;
  change.authored = !any.entry.generated;
  if (before != nullptr) {
    change.before = before->entry.ref;
    change.before_at = before->entry.at;
  }
  if (after != nullptr) {
    change.after = after->entry.ref;
    change.after_at = after->entry.at;
  }
  change.paired_by_id = by_id;
  return change;
}

// Pairs the untaken sides whose `key` matches, nearest first.
template <typename Key, typename OnPair>
void pair_by(QVector<Side>& before, QVector<Side>& after, Key key, OnPair on_pair) {
  QHash<QByteArray, QVector<int>> waiting;
  for (int i = 0; i < after.size(); ++i) {
    if (!after[i].taken) {
      const QByteArray k = key(after[i]);
      if (!k.isEmpty()) {
        waiting[k].append(i);
      }
    }
  }
  for (Side& left : before) {
    if (left.taken) {
      continue;
    }
    const QByteArray k = key(left);
    auto found = waiting.find(k);
    if (k.isEmpty() || found == waiting.end() || found->isEmpty()) {
      continue;
    }
    auto& candidates = *found;
    const auto nearest =
        std::min_element(candidates.begin(), candidates.end(), [&](int a, int b) {
          return distance(left.entry.at, after[a].entry.at) <
                 distance(left.entry.at, after[b].entry.at);
        });
    Side& right = after[*nearest];
    candidates.erase(nearest);
    left.taken = true;
    right.taken = true;
    on_pair(left, right);
  }
}

auto unique_ids(const QVector<Side>& sides) -> QHash<QString, int> {
  QHash<QString, int> counts;
  for (const Side& side : sides) {
    if (!side.entry.id.isEmpty()) {
      ++counts[side.entry.id];
    }
  }
  return counts;
}

} // namespace

auto change_kind_name(ChangeKind kind) -> QString {
  switch (kind) {
  case ChangeKind::Removed:
    return QStringLiteral("Removed");
  case ChangeKind::Moved:
    return QStringLiteral("Moved");
  case ChangeKind::Changed:
    return QStringLiteral("Changed");
  case ChangeKind::Added:
    break;
  }
  return QStringLiteral("Added");
}

auto MapDiff::count(ChangeKind kind) const -> int {
  return static_cast<int>(
      std::count_if(changes.begin(), changes.end(), [kind](const ElementChange& c) {
        return c.kind == kind;
      }));
}

auto diff_maps(const MapData& before,
               const MapData& after,
               const QStringList& locked_stages) -> MapDiff {
  MapDiff diff;
  const QVector<ObjectEntry> before_entries = index_objects(before);
  const QVector<ObjectEntry> after_entries = index_objects(after);
  int unpaired_without_id = 0;

  for (int category = 0; category < k_element_kind_count; ++category) {
    QVector<Side> left = sides_of(before, category, before_entries);
    QVector<Side> right = sides_of(after, category, after_entries);
    CategoryCounts counts;
    counts.category = category;
    counts.before = static_cast<int>(left.size());
    counts.after = static_cast<int>(right.size());

    QVector<ElementChange> changes;
    // 1. Unchanged.
    pair_by(left, right, [](const Side& s) { return s.full; }, [](Side&, Side&) {});
    // 2. Same unique id.
    const auto left_ids = unique_ids(left);
    const auto right_ids = unique_ids(right);
    pair_by(
        left,
        right,
        [&](const Side& s) {
          const QString& id = s.entry.id;
          return !id.isEmpty() && left_ids.value(id) == 1 && right_ids.value(id) == 1
                     ? id.toUtf8()
                     : QByteArray();
        },
        [&](Side& l, Side& r) {
          changes.append(change_between(l.shape == r.shape ? ChangeKind::Moved
                                                           : ChangeKind::Changed,
                                        &l,
                                        &r,
                                        true));
        });
    // 3. Same content apart from where it is.
    pair_by(
        left,
        right,
        [](const Side& s) { return s.shape; },
        [&](Side& l, Side& r) {
          changes.append(change_between(ChangeKind::Moved, &l, &r, false));
        });
    for (const Side& l : left) {
      if (!l.taken) {
        changes.append(change_between(ChangeKind::Removed, &l, nullptr, false));
        unpaired_without_id += l.entry.id.isEmpty() ? 1 : 0;
      }
    }
    for (const Side& r : right) {
      if (!r.taken) {
        changes.append(change_between(ChangeKind::Added, nullptr, &r, false));
      }
    }

    for (const ElementChange& change : changes) {
      switch (change.kind) {
      case ChangeKind::Added:
        ++counts.added;
        break;
      case ChangeKind::Removed:
        ++counts.removed;
        break;
      case ChangeKind::Moved:
        ++counts.moved;
        break;
      case ChangeKind::Changed:
        ++counts.changed;
        break;
      }
      if (change.kind == ChangeKind::Added) {
        continue;
      }
      if (change.authored) {
        diff.warnings.append(QStringLiteral("%1 authored %2 \"%3\" — the generator "
                                            "should leave authored work alone")
                                 .arg(change_kind_name(change.kind),
                                      ElementOps::category_label(category).toLower(),
                                      change.label));
      } else if (locked_stages.contains(change.stage)) {
        diff.warnings.append(QStringLiteral("%1 %2 \"%3\" of the locked %4 stage")
                                 .arg(change_kind_name(change.kind),
                                      ElementOps::category_label(category).toLower(),
                                      change.label,
                                      change.stage));
      }
    }
    diff.changes += changes;
    diff.categories.append(counts);
  }

  if (unpaired_without_id > 0) {
    diff.limitations.append(
        QStringLiteral("%1 removed element(s) have no id. An element both moved and "
                       "edited cannot be told from a removal and an addition, so it "
                       "is listed as both.")
            .arg(unpaired_without_id));
  }
  return diff;
}

} // namespace MapEditor
