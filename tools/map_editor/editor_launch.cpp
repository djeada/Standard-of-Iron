// EditorWindow's mission validation and the launches that need a saved
// mission: the game (Validate & Launch Game) and Arena. Playtest, which
// needs nothing saved, is editor_playtest.cpp.

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>

#include "editor_window.h"

namespace MapEditor {

QString EditorWindow::tool_executable(const QString& name) const {
#ifdef Q_OS_WIN
  const QString executable_name = name + QStringLiteral(".exe");
#else
  const QString& executable_name = name;
#endif
  const QString alongside =
      QDir(QCoreApplication::applicationDirPath()).filePath(executable_name);
  if (QFileInfo::exists(alongside)) {
    return alongside;
  }
  const QString root = repository_root();
  const QStringList build_dirs = {QStringLiteral("build-debug/bin"),
                                  QStringLiteral("build/bin"),
                                  QStringLiteral("build-release/bin")};
  for (const QString& build_dir : build_dirs) {
    const QString candidate =
        QDir(root).filePath(build_dir + QLatin1Char('/') + executable_name);
    if (QFileInfo::exists(candidate)) {
      return candidate;
    }
  }
  return {};
}

bool EditorWindow::validate_current_mission(bool show_success) {
  if (!m_mission_mode) {
    show_action_feedback(QStringLiteral("Open or create a mission first."), false);
    return false;
  }
  QStringList errors = m_mission_data->validate();
  const QString resolved_map = resolve_authored_path(m_mission_data->map_path());
  if (!QFileInfo::exists(resolved_map)) {
    errors.append(QStringLiteral("Linked battlefield map does not exist: %1")
                      .arg(m_mission_data->map_path()));
  }
  if (!errors.isEmpty()) {
    show_action_feedback(QStringLiteral("Mission validation failed with %1 issue(s).")
                             .arg(errors.size()),
                         false);
    QMessageBox::critical(
        this,
        QStringLiteral("Mission Validation Failed"),
        errors.join(QStringLiteral("\n• ")).prepend(QStringLiteral("• ")));
    return false;
  }

  if (!m_current_file_path.isEmpty()) {
    const QString validator = tool_executable(QStringLiteral("content_validator"));
    if (!validator.isEmpty()) {
      QProcess process;
      process.setWorkingDirectory(repository_root());
      process.start(validator, {QStringLiteral("--mission"), m_current_file_path});
      if (!process.waitForFinished(30000) ||
          process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString output = QString::fromUtf8(process.readAllStandardError()) +
                               QString::fromUtf8(process.readAllStandardOutput());
        show_action_feedback(QStringLiteral("content_validator rejected the mission."),
                             false);
        QMessageBox::critical(
            this, QStringLiteral("Content Validation Failed"), output.trimmed());
        return false;
      }
    }
  }

  if (show_success) {
    show_action_feedback(QStringLiteral("Mission and linked battlefield are valid."));
    QMessageBox::information(
        this,
        QStringLiteral("Mission Valid"),
        QStringLiteral(
            "The mission uses supported runtime options and passed validation."));
  }
  return true;
}

void EditorWindow::validate_mission() {
  validate_current_mission(true);
}

void EditorWindow::launch_mission_game() {
  if (!m_mission_mode || !save_battlefield_or_mission() ||
      !validate_current_mission(false)) {
    return;
  }
  const QString game = tool_executable(QStringLiteral("standard_of_iron"));
  if (game.isEmpty()) {
    QMessageBox::warning(
        this,
        QStringLiteral("Game Not Found"),
        QStringLiteral(
            "Verify your game installation before launching a mission preview."));
    return;
  }
  if (!QProcess::startDetached(game,
                               {QStringLiteral("--mission-file"), m_current_file_path},
                               repository_root())) {
    show_action_feedback(QStringLiteral("Could not launch the game."), false);
    return;
  }
  show_action_feedback(QStringLiteral("Mission launched in the game."));
}

void EditorWindow::launch_mission_arena() {
  if (!m_mission_mode || !save_battlefield_or_mission() ||
      !validate_current_mission(false)) {
    return;
  }
  const QString arena = tool_executable(QStringLiteral("arena_app"));
  if (arena.isEmpty()) {
    QMessageBox::warning(
        this,
        QStringLiteral("Arena Not Built"),
        QStringLiteral("Build arena_app before launching a battlefield preview."));
    return;
  }
  const QString map_path = resolve_authored_path(m_mission_data->map_path());
  if (!QProcess::startDetached(
          arena, {QStringLiteral("--terrain-map"), map_path}, repository_root())) {
    show_action_feedback(QStringLiteral("Could not launch Arena."), false);
    return;
  }
  show_action_feedback(QStringLiteral("Linked battlefield launched in Arena."));
}

} // namespace MapEditor
