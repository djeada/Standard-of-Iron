// EditorWindow's Battlefield Problems (#1646): the dock, its debounced
// recheck, the canvas markers and jumping to a problem. The checks themselves
// are collect_battlefield_problems, shared with the tests.

#include <QAction>
#include <QDockWidget>
#include <QTimer>

#include "editor_window.h"
#include "problems_panel.h"

namespace MapEditor {

namespace {

// Edits are gathered for this long before the checks run again; the terrain
// audit loads the whole map, too slow to repeat on every drag step.
constexpr int k_recheck_delay_ms = 700;

} // namespace

void EditorWindow::setup_problems() {
  m_problems_panel = new ProblemsPanel(this);
  m_problems_dock = new QDockWidget(QStringLiteral("Problems"), this);
  m_problems_dock->setObjectName(QStringLiteral("battlefield_problems"));
  m_problems_dock->setAllowedAreas(Qt::BottomDockWidgetArea | Qt::RightDockWidgetArea);
  m_problems_dock->setWidget(m_problems_panel);
  addDockWidget(Qt::BottomDockWidgetArea, m_problems_dock);
  m_problems_dock->hide();

  m_problems_action = m_problems_dock->toggleViewAction();
  m_problems_action->setText(QStringLiteral("Problems"));
  m_problems_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+M")));
  m_problems_action->setToolTip(
      QStringLiteral("Everything the game, the map audit and the mission checks find "
                     "wrong with the map as it is now (Ctrl+Shift+M). Click a problem "
                     "to go to it."));

  m_problems_timer = new QTimer(this);
  m_problems_timer->setSingleShot(true);
  m_problems_timer->setInterval(k_recheck_delay_ms);
  connect(m_problems_timer, &QTimer::timeout, this, &EditorWindow::run_problem_checks);

  const auto schedule = [this]() {
    if (m_problems_dock->isVisible()) {
      m_problems_panel->set_stale(true);
      m_problems_timer->start();
    }
  };
  connect(m_map_data, &MapData::data_changed, this, schedule);
  connect(m_mission_data, &MissionData::data_changed, this, schedule);
  connect(m_problems_dock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
    if (visible) {
      run_problem_checks();
    } else if (!m_problems_dock->isVisible()) {
      m_problems_timer->stop();
      m_canvas->set_problem_markers({});
    }
  });
  connect(m_problems_panel,
          &ProblemsPanel::recheck_requested,
          this,
          &EditorWindow::run_problem_checks);
  connect(m_problems_panel,
          &ProblemsPanel::problem_activated,
          this,
          &EditorWindow::go_to_problem);
}

void EditorWindow::show_problems() {
  if (m_workspace == Workspace::Campaign) {
    set_workspace(m_mission_mode ? Workspace::Mission : Workspace::Battlefield);
  }
  m_problems_dock->show();
  m_problems_dock->raise();
  run_problem_checks();
}

void EditorWindow::run_problem_checks() {
  m_problems_timer->stop();
  const QVector<BattlefieldProblem> problems =
      collect_battlefield_problems(*m_map_data, m_mission_mode ? m_mission_data : nullptr);
  m_problems_panel->set_problems(problems);

  QVector<MapCanvas::ProblemMarker> markers;
  int errors = 0;
  int warnings = 0;
  for (const BattlefieldProblem& problem : problems) {
    errors += problem.severity == ProblemSeverity::Error ? 1 : 0;
    warnings += problem.severity == ProblemSeverity::Warning ? 1 : 0;
    if (problem.at.has_value()) {
      markers.append({*problem.at, static_cast<int>(problem.severity)});
    }
  }
  m_canvas->set_problem_markers(m_problems_dock->isVisible() ? markers
                                                              : QVector<MapCanvas::ProblemMarker>{});
  m_problems_action->setText(errors + warnings == 0
                                 ? QStringLiteral("Problems")
                                 : QStringLiteral("Problems  ✖ %1  ⚠ %2")
                                       .arg(errors)
                                       .arg(warnings));
}

void EditorWindow::go_to_problem(const BattlefieldProblem& problem) {
  if (m_workspace == Workspace::Campaign) {
    set_workspace(m_mission_mode ? Workspace::Mission : Workspace::Battlefield);
  }
  bool selected = false;
  if (problem.element.is_valid()) {
    selected = m_canvas->select_elements({problem.element}, true) > 0;
  }
  if (!selected && problem.at.has_value()) {
    m_canvas->clear_selection();
    m_canvas->center_on(*problem.at);
  }
  show_action_feedback(problem.message, problem.severity != ProblemSeverity::Error);
}

} // namespace MapEditor
