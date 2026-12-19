#include "player_export.h"

#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSaveFile>

#include "battlefield_problems.h"
#include "editor_window.h"
#include "game/map/player_maps.h"

namespace MapEditor {

namespace PlayerExport {

auto destination(const QString& directory, const QString& name) -> QString {
  // Prefix the filename to avoid device names on Windows. Do not silently
  // substitute characters that could alias another export.
  static const QRegularExpression allowed(
      QStringLiteral(R"(^[\p{L}\p{N}][\p{L}\p{M}\p{N} _'-]{0,59}\z)"));
  if (!QDir::isAbsolutePath(directory) || !allowed.match(name.trimmed()).hasMatch()) {
    return {};
  }
  return QDir(directory).filePath(QStringLiteral("map-%1.json").arg(name.trimmed()));
}

auto write(const MapData& map,
           const QString& name,
           const QString& directory,
           bool replace,
           QString& error) -> bool {
  using namespace Game::Map::PlayerMaps;
  const QString path = destination(directory, name);
  if (path.isEmpty()) {
    error = directory.isEmpty()
                ? QStringLiteral("No writable user data folder was found.")
                : QStringLiteral("Start the name with a letter or number. Use up to "
                                 "60 letters, numbers, spaces, apostrophes, "
                                 "underscores or hyphens.");
    return false;
  }
  auto root = QJsonDocument::fromJson(map.to_json_bytes()).object();
  const QString version = QLatin1String(k_version_key);
  if (!root.contains(version)) {
    root.insert(version, k_version);
  }
  root.insert(QStringLiteral("name"), name.trimmed());
  root.remove(QStringLiteral("thumbnail"));
  root.remove(QStringLiteral("skirmish_hidden"));
  const auto bytes = QJsonDocument(root).toJson();
  error = validation_error(root, bytes);
  if (!error.isEmpty()) {
    return false;
  }
  for (const auto& issue : collect_battlefield_problems(map)) {
    if (issue.severity == ProblemSeverity::Error ||
        issue.check_id == QStringLiteral("players.too_few")) {
      error = issue.message;
      return false;
    }
  }

  const QFileInfo target(path);
  if (QFileInfo(directory).isSymLink() || target.isSymLink() ||
      (target.exists() && !replace)) {
    error = QStringLiteral("Choose another map name or remove the existing link.");
    return false;
  }
  if (!QDir().mkpath(directory)) {
    error = QStringLiteral("Could not create %1. Check folder permissions.")
                .arg(QDir::toNativeSeparators(directory));
    return false;
  }
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
      !file.commit()) {
    error = QStringLiteral("Could not write %1. %2").arg(path, file.errorString());
    return false;
  }
  return true;
}

} // namespace PlayerExport

void EditorWindow::export_player_map() {
  const QString title = tr("Export to My Maps");
  if (m_mission_mode || m_workspace != Workspace::Battlefield) {
    QMessageBox::information(this,
                             title,
                             tr("Open a standalone battlefield to export a skirmish. "
                                "Use Playtest for missions."));
    return;
  }
  bool ok = false;
  const QString name = QInputDialog::getText(this,
                                             title,
                                             tr("Name in Skirmish"),
                                             QLineEdit::Normal,
                                             m_map_data->name(),
                                             &ok)
                           .trimmed();
  if (!ok) {
    return;
  }
  const QString directory = Game::Map::PlayerMaps::directory();
  const QString path = PlayerExport::destination(directory, name);
  const bool replace = !path.isEmpty() && QFileInfo::exists(path);
  if (replace && QMessageBox::question(this,
                                       title,
                                       tr("Replace the exported map “%1”?").arg(name),
                                       QMessageBox::Yes | QMessageBox::Cancel,
                                       QMessageBox::Cancel) != QMessageBox::Yes) {
    return;
  }
  QString error;
  if (!PlayerExport::write(*m_map_data, name, directory, replace, error)) {
    show_problems();
    QMessageBox::warning(this, tr("Export failed"), error);
    return;
  }
  QMessageBox::information(
      this,
      title,
      tr("Open Skirmish → My Maps to play “%1”. Choose Refresh if it is already "
         "open. Save your draft separately to keep editing.\n\n%2")
          .arg(name, QDir::toNativeSeparators(path)));
}

void EditorWindow::show_player_guide() {
  QMessageBox::information(
      this,
      tr("Make a skirmish map"),
      tr("1. Choose File → New or open a battlefield JSON file.\n\n"
         "2. In Tools, set Place for to Player 1 and place troops or a building. "
         "Repeat for Player 2. Add terrain and check Problems.\n\n"
         "3. Save your draft. Press F5 to try it in the game.\n\n"
         "4. Choose File → Export to My Maps. In the game open Skirmish → My Maps. "
         "Export again to update the playable copy.\n\nMy Maps folder\n%1")
          .arg(QDir::toNativeSeparators(Game::Map::PlayerMaps::directory())));
}

} // namespace MapEditor
