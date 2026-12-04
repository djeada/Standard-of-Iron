#pragma once

#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <cstdint>
#include <optional>

#include "element_ops.h"

namespace MapEditor {

class MapData;

// What a generated candidate changes in the open document (#1648), element by
// element, so the preview can show it before Accept replaces the document.
//
// Elements are paired in three passes per category, most certain first:
//  1. identical content (unchanged, wherever it is in the list);
//  2. the same id on both sides, when the id is unique on each side
//     (moved when only the position differs, else changed);
//  3. identical content apart from the position (moved).
// Anything left is removed or added. Elements without ids that were both moved
// and edited cannot be told from a removal plus an addition; the diff says so
// rather than guessing a pairing.
enum class ChangeKind : std::uint8_t {
  Added,
  Removed,
  Moved,
  Changed,
};

[[nodiscard]] auto change_kind_name(ChangeKind kind) -> QString;

struct ElementChange {
  ChangeKind kind = ChangeKind::Added;
  int category = -1;
  QString label;
  // The generator stage that owns the element ("generated"), before the
  // change when there is a before, else after. Empty for authored elements.
  QString stage;
  bool authored = false;
  ElementRef before;
  ElementRef after;
  std::optional<QPointF> before_at;
  std::optional<QPointF> after_at;
  bool paired_by_id = false;
};

struct CategoryCounts {
  int category = -1;
  int before = 0;
  int after = 0;
  int added = 0;
  int removed = 0;
  int moved = 0;
  int changed = 0;
};

struct MapDiff {
  QVector<ElementChange> changes;
  QVector<CategoryCounts> categories;
  // High-visibility: authored elements or elements of locked stages that the
  // candidate removes, moves or changes.
  QStringList warnings;
  // How far the pairing can be trusted.
  QStringList limitations;

  [[nodiscard]] auto unchanged() const -> bool { return changes.isEmpty(); }
  [[nodiscard]] auto count(ChangeKind kind) const -> int;
};

[[nodiscard]] auto diff_maps(const MapData& before,
                             const MapData& after,
                             const QStringList& locked_stages = {}) -> MapDiff;

} // namespace MapEditor
