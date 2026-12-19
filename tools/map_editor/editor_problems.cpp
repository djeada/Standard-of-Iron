// EditorWindow's Battlefield Problems (#1646): the dock, its debounced
// recheck, the canvas markers and jumping to a problem. The checks themselves
// are collect_battlefield_problems, shared with the tests.

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>

#include "editor_window.h"
#include "generator_client.h"
#include "placement_audit.h"
#include "problems_panel.h"
#include "road_network.h"

namespace MapEditor {

namespace {

// Edits are gathered for this long before the checks run again; the terrain
// audit loads the whole map, too slow to repeat on every drag step.
constexpr int k_recheck_delay_ms = 700;

} // namespace

void EditorWindow::setup_problems() {
  m_problems_panel = new ProblemsPanel(this);
  m_problems_panel->set_placement_available(
      !PlacementAudit::script_path(repository_root()).isEmpty());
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
    // Findings belong to the document they were measured on.
    ++m_document_revision;
    m_placement_problems.clear();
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
          &ProblemsPanel::placement_requested,
          this,
          &EditorWindow::run_placement_audit);
  connect(m_problems_panel,
          &ProblemsPanel::problem_activated,
          this,
          &EditorWindow::go_to_problem);
}

void EditorWindow::show_problems() {
  if (m_workspace == Workspace::Campaign) {
    set_workspace(m_mission_mode ? Workspace::Mission : Workspace::Battlefield);
  }
  // Showing the dock runs the check through visibilityChanged. Only an
  // already visible dock needs an explicit refresh.
  const bool was_visible = m_problems_dock->isVisible();
  m_problems_dock->show();
  m_problems_dock->raise();
  if (was_visible) {
    run_problem_checks();
  }
}

void EditorWindow::run_problem_checks() {
  m_problems_timer->stop();
  QVector<BattlefieldProblem> problems = collect_battlefield_problems(
      *m_map_data, m_mission_mode ? m_mission_data : nullptr);
  problems += m_placement_problems;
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
  m_canvas->set_problem_markers(
      m_problems_dock->isVisible() ? markers : QVector<MapCanvas::ProblemMarker>{});
  m_problems_action->setText(
      errors + warnings == 0
          ? QStringLiteral("Problems")
          : QStringLiteral("Problems  ✖ %1  ⚠ %2").arg(errors).arg(warnings));
}

void EditorWindow::run_placement_audit() {
  if (m_placement_process != nullptr) {
    return;
  }
  const QString root = repository_root();
  const QString script = PlacementAudit::script_path(root);
  const auto python = Generator::find_python();
  if (script.isEmpty() || !python.has_value()) {
    show_action_feedback(
        QStringLiteral("The placement audit needs Python and the repository's "
                       "scripts directory."),
        false);
    return;
  }

  m_placement_dir = std::make_unique<QTemporaryDir>();
  PlacementAudit::Invocation invocation;
  invocation.script = script;
  invocation.map_path = m_placement_dir->filePath(QStringLiteral("map.json"));
  invocation.findings_path = m_placement_dir->filePath(QStringLiteral("findings.json"));
  invocation.cache_dir = m_placement_dir->filePath(QStringLiteral("probe"));
  const QString probe = QDir(QCoreApplication::applicationDirPath())
                            .filePath(QStringLiteral("terrain_probe"));
  if (QFileInfo(probe).isExecutable()) {
    invocation.terrain_probe = probe;
  }

  QString error;
  if (!m_placement_dir->isValid() ||
      !m_map_data->save_to_json(invocation.map_path, &error)) {
    show_action_feedback(
        QStringLiteral("Could not write the map for the placement audit: %1")
            .arg(error),
        false);
    return;
  }

  m_placement_process = new QProcess(this);
  m_placement_process->setWorkingDirectory(root);
  const int revision = m_document_revision;
  connect(m_placement_process, &QProcess::finished, this, [this, revision]() {
    finish_placement_audit(revision);
  });
  connect(m_placement_process,
          &QProcess::errorOccurred,
          this,
          [this, revision](QProcess::ProcessError failure) {
            if (failure == QProcess::FailedToStart) {
              finish_placement_audit(revision);
            }
          });
  m_problems_panel->set_placement_running(true);
  m_placement_process->start(python->program,
                             python->prefix_arguments +
                                 PlacementAudit::build_arguments(invocation));
}

void EditorWindow::finish_placement_audit(int document_revision) {
  QProcess* process = m_placement_process;
  if (process == nullptr) {
    return;
  }
  m_placement_process = nullptr;
  process->deleteLater();
  m_problems_panel->set_placement_running(false);

  if (document_revision != m_document_revision) {
    show_action_feedback(
        QStringLiteral("The map changed while its placement was being checked. "
                       "Run the check again."),
        false);
    return;
  }

  QFile findings(m_placement_dir->filePath(QStringLiteral("findings.json")));
  QString error = QString::fromUtf8(process->readAllStandardError()).trimmed();
  std::optional<QVector<BattlefieldProblem>> parsed;
  if (findings.open(QIODevice::ReadOnly)) {
    parsed = PlacementAudit::parse_findings(findings.readAll(), *m_map_data, &error);
  }
  if (!parsed.has_value()) {
    show_action_feedback(QStringLiteral("The placement audit failed: %1").arg(error),
                         false);
    return;
  }
  m_placement_problems = *parsed;
  run_problem_checks();
  show_action_feedback(m_placement_problems.isEmpty()
                           ? QStringLiteral("Placement audit: no findings.")
                           : QStringLiteral("Placement audit: %1 finding(s).")
                                 .arg(m_placement_problems.size()),
                       true);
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

void EditorWindow::check_road_network() {
  const RoadNetworkReport report = analyse_road_network(m_map_data->linear_elements());
  // The game's own rule on the map as it stands, unsaved edits included: the
  // same check map_cli audit and the map tests run.
  const TerrainCheckReport terrain = check_terrain_topology(*m_map_data);
  const bool sound = report.connected() && terrain.passed();
  QString summary = report.summary();
  if (!terrain.loaded) {
    summary +=
        QStringLiteral(" The game could not read this map: %1").arg(terrain.load_error);
  } else if (!terrain.issues.isEmpty()) {
    summary += QStringLiteral(" %1.").arg(terrain.issues.join(QStringLiteral("; ")));
  } else {
    summary += QStringLiteral(" Every road and river end reaches the edge, the "
                              "network, a building or open water.");
  }
  QString details = report.summary();
  for (int g = 1; g < report.groups.size(); ++g) {
    const auto& group = report.groups[g];
    const auto& first = m_map_data->linear_elements().at(group.first());
    details +=
        QStringLiteral("\n• Separate network %1: %2 element(s), starting near (%3, %4)")
            .arg(g)
            .arg(group.size())
            .arg(first.start.x(), 0, 'f', 0)
            .arg(first.start.y(), 0, 'f', 0);
  }
  for (const auto& miss : report.near_misses) {
    details += QStringLiteral("\n• Road #%1 stops %2 cells short of #%3 at (%4, %5)")
                   .arg(miss.element)
                   .arg(miss.gap, 0, 'f', 1)
                   .arg(miss.target_element)
                   .arg(miss.end.x(), 0, 'f', 0)
                   .arg(miss.end.y(), 0, 'f', 0);
  }
  for (const auto& finding : terrain.findings) {
    details += QStringLiteral("\n• %1 [map (%2, %3)]")
                   .arg(finding.text)
                   .arg(finding.at.x(), 0, 'f', 0)
                   .arg(finding.at.y(), 0, 'f', 0);
  }
  if (!report.near_misses.isEmpty()) {
    m_canvas->center_on(report.near_misses.first().end);
  } else if (report.groups.size() > 1) {
    const auto& stray = m_map_data->linear_elements().at(report.groups[1].first());
    m_canvas->center_on(QPointF(stray.start.x(), stray.start.y()));
  } else if (!terrain.findings.isEmpty()) {
    m_canvas->center_on(terrain.findings.first().at);
  }
  QMessageBox box(this);
  box.setWindowTitle(QStringLiteral("Roads and Rivers"));
  box.setIcon(sound ? QMessageBox::Information : QMessageBox::Warning);
  box.setText(summary);
  box.setDetailedText(details);
  QPushButton* snap = nullptr;
  if (!report.near_misses.isEmpty()) {
    snap = box.addButton(
        QStringLiteral("Snap %1 Near Miss(es)").arg(report.near_misses.size()),
        QMessageBox::AcceptRole);
  }
  box.addButton(QMessageBox::Close);
  box.exec();
  if (snap == nullptr || box.clickedButton() != snap) {
    show_action_feedback(summary, sound);
    return;
  }
  std::vector<std::unique_ptr<Command>> commands;
  for (const auto& miss : report.near_misses) {
    const LinearElement before = m_map_data->linear_elements().at(miss.element);
    commands.push_back(
        std::make_unique<UpdateLinearCmd>(m_map_data,
                                          miss.element,
                                          before,
                                          snapped(before, miss),
                                          QStringLiteral("Snap road end")));
  }
  m_map_data->execute_command(std::make_unique<CompositeCmd>(
      std::move(commands), QStringLiteral("Snap road near misses")));
  const RoadNetworkReport after = analyse_road_network(m_map_data->linear_elements());
  show_action_feedback(QStringLiteral("Snapped %1 road end(s). %2")
                           .arg(report.near_misses.size())
                           .arg(after.summary()),
                       after.connected());
}

} // namespace MapEditor
