#pragma once

#include <QWidget>

#include "battlefield_problems.h"

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;
class QPushButton;

namespace MapEditor {

// The Battlefield Problems list (#1646). It shows what it is given and says
// which problem was picked; EditorWindow runs the checks and moves the canvas.
class ProblemsPanel : public QWidget {
  Q_OBJECT

public:
  explicit ProblemsPanel(QWidget* parent = nullptr);

  void set_problems(const QVector<BattlefieldProblem>& problems);
  // Shown while a recheck is pending after an edit.
  void set_stale(bool stale);
  [[nodiscard]] auto problems() const -> const QVector<BattlefieldProblem>& {
    return m_problems;
  }
  [[nodiscard]] auto summary() const -> QString;
  // Greys the placement button while its audit is running.
  void set_placement_running(bool running);
  void set_placement_available(bool available);

signals:
  void problem_activated(const MapEditor::BattlefieldProblem& problem);
  void recheck_requested();
  void placement_requested();

private:
  void on_item_activated(QTreeWidgetItem* item);

  QVector<BattlefieldProblem> m_problems;
  QLabel* m_summary = nullptr;
  QTreeWidget* m_tree = nullptr;
  QPushButton* m_recheck = nullptr;
  QPushButton* m_placement = nullptr;
  bool m_stale = false;
};

} // namespace MapEditor
