// EditorWindow's Battlefield Objects explorer (#1651): the dock and its link
// to the canvas selection. The search model is object_index.

#include <QAction>
#include <QDockWidget>

#include "battlefield_problems.h"
#include "editor_window.h"
#include "objects_panel.h"

namespace MapEditor {

void EditorWindow::setup_objects() {
  m_objects_panel = new ObjectsPanel(m_map_data, this);
  m_objects_dock = new QDockWidget(QStringLiteral("Objects"), this);
  m_objects_dock->setObjectName(QStringLiteral("battlefield_objects"));
  m_objects_dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
  m_objects_dock->setWidget(m_objects_panel);
  addDockWidget(Qt::LeftDockWidgetArea, m_objects_dock);
  m_objects_dock->hide();

  m_objects_action = m_objects_dock->toggleViewAction();
  m_objects_action->setText(QStringLiteral("Objects"));
  m_objects_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
  m_objects_action->setToolTip(
      QStringLiteral("Search every element of the map by type, owner, nation or "
                     "generator stage, and select what you find (Ctrl+Shift+O)"));

  m_objects_panel->set_layer_visibility(
      [this](int kind) { return m_canvas->layer_visible(kind); });
  m_objects_panel->set_problem_source([this]() {
    QSet<ElementRef> refs;
    for (const BattlefieldProblem& problem : collect_battlefield_problems(
             *m_map_data, m_mission_mode ? m_mission_data : nullptr)) {
      if (problem.element.is_valid()) {
        refs.insert(problem.element);
      }
    }
    return refs;
  });
  connect(m_canvas, &MapCanvas::layers_changed, m_objects_panel, &ObjectsPanel::schedule_rebuild);
  connect(m_objects_panel,
          &ObjectsPanel::selection_requested,
          this,
          [this](const QVector<ElementRef>& refs, bool frame) {
            const int selected = m_canvas->select_elements(refs, frame);
            if (selected < refs.size()) {
              show_action_feedback(
                  QStringLiteral("%1 of %2 picked objects are on hidden layers and were "
                                 "not selected.")
                      .arg(refs.size() - selected)
                      .arg(refs.size()),
                  false);
            }
          });
}

void EditorWindow::show_objects() {
  if (m_workspace == Workspace::Campaign) {
    set_workspace(m_mission_mode ? Workspace::Mission : Workspace::Battlefield);
  }
  m_objects_dock->show();
  m_objects_dock->raise();
  m_objects_panel->focus_search();
}

} // namespace MapEditor
