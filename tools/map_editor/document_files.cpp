#include "document_files.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include "game/map/player_maps.h"

namespace MapEditor::EditorFiles {

auto draft_directory() -> QString {
  const auto maps = Game::Map::PlayerMaps::directory();
  if (!maps.isEmpty()) {
    const auto drafts = QFileInfo(maps).dir().filePath(QStringLiteral("drafts"));
    if (QDir().mkpath(drafts)) {
      return drafts;
    }
  }
  return QDir::homePath();
}

auto protected_target(const QString& path) -> bool {
  if (path.isEmpty()) {
    return false;
  }
  const QFileInfo target(path);
  if (target.isSymLink()) {
    return true;
  }
  const QDir bin(QCoreApplication::applicationDirPath());
  const QStringList roots{bin.filePath(QStringLiteral("assets")),
#ifdef Q_OS_MACOS
                          bin.filePath(QStringLiteral("../Resources/assets")),
#endif
                          Game::Map::PlayerMaps::directory()};
  QDir parent = target.absoluteDir();
  // Walk the resolved parents, including when a draft folder links into assets.
  const auto canonical = parent.canonicalPath();
  if (!canonical.isEmpty()) {
    parent.setPath(canonical);
  }
  do {
    for (const auto& root : roots) {
      if (!root.isEmpty() && QFileInfo(root) == QFileInfo(parent.absolutePath())) {
        return true;
      }
    }
  } while (parent.cdUp());
  return false;
}

auto document_kind(const QString& path, QString& error) -> std::optional<DocumentKind> {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    error = file.errorString();
    return std::nullopt;
  }
  QJsonParseError parse_error;
  const auto document = QJsonDocument::fromJson(file.readAll(), &parse_error);
  if (parse_error.error != QJsonParseError::NoError) {
    error = parse_error.errorString();
    return std::nullopt;
  }
  if (!document.isObject()) {
    error = QStringLiteral("A battlefield or mission must be a JSON object.");
    return std::nullopt;
  }
  const auto object = document.object();
  const auto version =
      object.value(QLatin1String(Game::Map::PlayerMaps::k_version_key));
  if (!version.isUndefined() && version.toInt() != Game::Map::PlayerMaps::k_version) {
    error = QStringLiteral(
        "Unsupported player map version. Open it with a compatible editor.");
    return std::nullopt;
  }
  return object.contains(QStringLiteral("map_path")) &&
                 object.contains(QStringLiteral("player_setup"))
             ? DocumentKind::Mission
             : DocumentKind::Battlefield;
}

auto resolve_authored_path(const QString& authored_path,
                           const QString& root,
                           const QString& mission_path) -> QString {
  const QString trimmed = authored_path.trimmed();
  if (trimmed.isEmpty()) {
    return {};
  }
  if (QFileInfo(trimmed).isAbsolute() && !trimmed.startsWith(":/")) {
    return QFileInfo(trimmed).absoluteFilePath();
  }

  QString relative = trimmed;
  if (relative.startsWith(":/")) {
    relative = relative.mid(2);
  }
  const QString root_candidate = QDir(root).filePath(relative);
  if (QFileInfo::exists(root_candidate)) {
    return QFileInfo(root_candidate).absoluteFilePath();
  }
  if (!mission_path.isEmpty()) {
    const QString mission_relative =
        QDir(QFileInfo(mission_path).absolutePath()).filePath(relative);
    if (QFileInfo::exists(mission_relative)) {
      return QFileInfo(mission_relative).absoluteFilePath();
    }
  }
  return QFileInfo(root_candidate).absoluteFilePath();
}

} // namespace MapEditor::EditorFiles
