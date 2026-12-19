#pragma once

#include <QPointF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVector>

#include <cstdint>
#include <optional>

#include "element_ops.h"

namespace MapEditor {

class MapData;

// The Battlefield Objects explorer's model (#1651): one row per element of
// the map, with the few fields worth searching on. Rows are rebuilt from the
// map, never edited; acting on one goes through the canvas selection, so
// clipboard, delete and undo stay the canvas's own.
struct ObjectEntry {
  ElementRef ref;
  QString category;
  QString type;
  QString name;
  // The element's id when it has one ("id" in the document), else empty.
  QString id;
  // -1 for elements that have no owner (terrain, props, forests...).
  int player_id = -1;
  QString nation;
  bool generated = false;
  // Which generator stage made it ("settlement", "landmark", "dressing" or
  // "generated"), and the value it recorded there; empty when authored.
  QString stage;
  // The generator stage id recorded in "generated", empty when authored.
  QString generated_stage;
  std::optional<QPointF> at;
  [[nodiscard]] auto search_text() const -> QString;
};

enum class Provenance : std::uint8_t {
  Any,
  Generated,
  Authored,
};

struct ObjectFilter {
  // Every word must appear in the row's category, type, name, id, nation,
  // stage or "player N".
  QString text;
  // An ElementKind, or -1 for any.
  int kind = -1;
  // A player id, 0 for neutral, or nullopt for any owner.
  std::optional<int> player;
  QString nation;
  Provenance provenance = Provenance::Any;
  // When set, only these elements (e.g. those the Problems check names).
  std::optional<QSet<ElementRef>> only;
};

// Parse the query once per filter change. The explorer can retain each
// entry's search text alongside its tree row until the next document edit.
class ObjectMatcher {
public:
  explicit ObjectMatcher(const ObjectFilter& filter);
  [[nodiscard]] auto matches(const ObjectEntry& entry,
                             QStringView search_text = {}) const -> bool;

private:
  ObjectFilter m_filter;
  QStringList m_words;
};

[[nodiscard]] auto index_objects(const MapData& map) -> QVector<ObjectEntry>;
[[nodiscard]] auto matches(const ObjectEntry& entry,
                           const ObjectFilter& filter) -> bool;
[[nodiscard]] auto filter_objects(const QVector<ObjectEntry>& entries,
                                  const ObjectFilter& filter) -> QVector<ObjectEntry>;

} // namespace MapEditor
