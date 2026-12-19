#pragma once

#include <QWidget>

#include <functional>

#include "object_index.h"

class QComboBox;
class QShowEvent;
class QLabel;
class QLineEdit;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace MapEditor {

class MapData;

// The Battlefield Objects explorer (#1651): search and filter every element
// of the map, grouped by category, and pick one or many to select on the
// canvas. The list follows the map through edits, undo, reroll and loads; it
// rebuilds a moment after a change, and only while it is shown.
class ObjectsPanel : public QWidget {
  Q_OBJECT

public:
  explicit ObjectsPanel(MapData* map, QWidget* parent = nullptr);

  // Elements the Problems check names, for the "With problems" filter.
  void set_problem_source(std::function<QSet<ElementRef>()> source);
  // Greys out elements on layers the canvas hides (they cannot be selected).
  void set_layer_visibility(std::function<bool(int)> visible);

  void rebuild();
  void schedule_rebuild();
  void refresh_layers();
  void focus_search();
  [[nodiscard]] auto shown_count() const -> int { return m_shown; }

signals:
  // `frame` when the designer activated a single row (double click, Enter).
  void selection_requested(const QVector<MapEditor::ElementRef>& refs, bool frame);

protected:
  void showEvent(QShowEvent* event) override;

private:
  void refill_owner_choices();
  [[nodiscard]] auto current_filter() -> ObjectFilter;
  void build_rows();
  void populate();
  void emit_selection(bool frame);

  MapData* m_map = nullptr;
  QVector<ObjectEntry> m_entries;
  struct Row {
    QTreeWidgetItem* item;
    QString search_text;
  };
  QVector<Row> m_rows;
  std::optional<QSet<ElementRef>> m_problem_refs;
  std::function<QSet<ElementRef>()> m_problem_source;
  std::function<bool(int)> m_layer_visible;
  QLineEdit* m_search = nullptr;
  QComboBox* m_kind = nullptr;
  QComboBox* m_owner = nullptr;
  QComboBox* m_nation = nullptr;
  QComboBox* m_provenance = nullptr;
  QLabel* m_count = nullptr;
  QTreeWidget* m_tree = nullptr;
  QTimer* m_rebuild_timer = nullptr;
  bool m_dirty = true;
  bool m_populating = false;
  int m_shown = 0;
};

} // namespace MapEditor
