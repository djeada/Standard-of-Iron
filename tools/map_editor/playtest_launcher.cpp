#include "playtest_launcher.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <set>
#include <utility>

namespace MapEditor::Playtest {

namespace {

constexpr int k_start_timeout_ms = 10000;
constexpr int k_close_timeout_ms = 3000;

auto write_file(const QString& path,
                const QByteArray& bytes,
                QString* out_error) -> bool {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
      !file.commit()) {
    if (out_error != nullptr) {
      *out_error =
          QStringLiteral("Could not write %1: %2").arg(path, file.errorString());
    }
    return false;
  }
  return true;
}

auto swap_player_ids(QJsonArray entries, int first, int chosen) -> QJsonArray {
  for (auto&& value : entries) {
    if (!value.isObject()) {
      continue;
    }
    QJsonObject entry = value.toObject();
    const int player_id = entry.value(QStringLiteral("player_id")).toInt(0);
    if (player_id == first) {
      entry.insert(QStringLiteral("player_id"), chosen);
    } else if (player_id == chosen) {
      entry.insert(QStringLiteral("player_id"), first);
    } else {
      continue;
    }
    value = entry;
  }
  return entries;
}

auto unique_directory(const QString& root) -> QString {
  static int launches = 0;
  const QString stamp =
      QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
  return QDir(root).filePath(QStringLiteral("%1-%2-%3")
                                 .arg(stamp)
                                 .arg(QCoreApplication::applicationPid())
                                 .arg(++launches));
}

// Even an overridden playtest root can contain unrelated player files.
// Remove just our two snapshot files and the directory only if now empty.
void remove_snapshot(const QString& path) {
  static const QRegularExpression generated(
      QStringLiteral(R"(^[0-9]{8}-[0-9]{6}-[0-9]{3}-[0-9]+-[0-9]+\z)"));
  const QFileInfo info(path);
  if (info.isSymLink() || !generated.match(info.fileName()).hasMatch()) {
    return;
  }
  const QDir folder(path);
  QFile::remove(folder.filePath(QStringLiteral("map.json")));
  QFile::remove(folder.filePath(QStringLiteral("mission.json")));
  QDir().rmdir(path);
}

auto executable_name(const QString& name) -> QString {
#ifdef Q_OS_WIN
  return name + QStringLiteral(".exe");
#else
  return name;
#endif
}

} // namespace

auto player_slots(const QJsonObject& map) -> QList<int> {
  std::set<int> ids;
  for (const char* collection : {"spawns", "structures"}) {
    const QJsonArray entries = map.value(QLatin1String(collection)).toArray();
    for (const auto entry : entries) {
      const int player_id =
          entry.toObject().value(QStringLiteral("player_id")).toInt(0);
      if (player_id > 0) {
        ids.insert(player_id);
      }
    }
  }
  return {ids.begin(), ids.end()};
}

auto seat_player_first(const QJsonObject& map, int player_id) -> QJsonObject {
  const QList<int> seats = player_slots(map);
  if (seats.isEmpty() || player_id == seats.first() || !seats.contains(player_id)) {
    return map;
  }
  QJsonObject seated = map;
  for (const char* collection : {"spawns", "structures"}) {
    const QString key = QLatin1String(collection);
    if (seated.contains(key)) {
      seated.insert(
          key, swap_player_ids(seated.value(key).toArray(), seats.first(), player_id));
    }
  }
  return seated;
}

auto preview_root() -> QString {
  QString overridden = QProcessEnvironment::systemEnvironment().value(
      QStringLiteral("SOI_EDITOR_PLAYTEST_DIR"));
  if (!overridden.isEmpty()) {
    return overridden;
  }
  QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
  if (base.isEmpty()) {
    base = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
               .filePath(QStringLiteral("soi_map_editor"));
  }
  return QDir(base).filePath(QStringLiteral("playtest"));
}

auto write_snapshot(const Request& request, const QString& root) -> Snapshot {
  Snapshot snapshot;
  QJsonParseError parse_error{};
  const QJsonDocument document =
      QJsonDocument::fromJson(request.map_json, &parse_error);
  if (parse_error.error != QJsonParseError::NoError || !document.isObject()) {
    snapshot.error = QStringLiteral("The map could not be written out for the game: %1")
                         .arg(parse_error.errorString());
    return snapshot;
  }
  QJsonObject map = document.object();

  if (!request.mission.has_value()) {
    const QList<int> seats = player_slots(map);
    if (seats.size() < 2) {
      snapshot.error =
          QStringLiteral(
              "The game seats a side for every player who owns troops or "
              "buildings on the map, and this map has %1. Place troops or a "
              "building for at least two players (Troops in the tool panel).")
              .arg(seats.size());
      return snapshot;
    }
    if (request.player_id != 0 && !seats.contains(request.player_id)) {
      snapshot.error = QStringLiteral("Player %1 has nothing on this map to command.")
                           .arg(request.player_id);
      return snapshot;
    }
    if (request.player_id != 0) {
      map = seat_player_first(map, request.player_id);
    }
  }

  snapshot.directory = unique_directory(root);
  if (root.isEmpty() || !QDir().mkpath(root) || !QDir().mkdir(snapshot.directory)) {
    snapshot.error = QStringLiteral("Could not create the playtest folder %1.")
                         .arg(snapshot.directory);
    return snapshot;
  }
  snapshot.map_path = QDir(snapshot.directory).filePath(QStringLiteral("map.json"));
  if (!write_file(snapshot.map_path,
                  QJsonDocument(map).toJson(QJsonDocument::Indented),
                  &snapshot.error)) {
    remove_snapshot(snapshot.directory);
    return snapshot;
  }

  if (request.mission.has_value()) {
    QJsonObject mission = *request.mission;
    // Relative to the mission file, as the mission loader resolves it.
    mission.insert(QStringLiteral("map_path"), QStringLiteral("map.json"));
    snapshot.mission_path =
        QDir(snapshot.directory).filePath(QStringLiteral("mission.json"));
    if (!write_file(snapshot.mission_path,
                    QJsonDocument(mission).toJson(QJsonDocument::Indented),
                    &snapshot.error)) {
      remove_snapshot(snapshot.directory);
      return snapshot;
    }
    snapshot.arguments = {QStringLiteral("--mission-file"), snapshot.mission_path};
  } else {
    snapshot.arguments = {QStringLiteral("--play-skirmish"), snapshot.map_path};
  }
  return snapshot;
}

void prune_snapshots(const QString& root,
                     const QStringList& keep,
                     qint64 max_age_seconds) {
  const QDir directory(root);
  if (root.isEmpty() || !directory.exists()) {
    return;
  }
  const QDateTime now = QDateTime::currentDateTimeUtc();
  for (const QFileInfo& entry :
       directory.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
    const QString path = entry.absoluteFilePath();
    const bool kept =
        std::any_of(keep.begin(), keep.end(), [&](const QString& running) {
          return QFileInfo(running).absoluteFilePath() == path;
        });
    if (kept || entry.lastModified().toUTC().secsTo(now) < max_age_seconds) {
      continue;
    }
    remove_snapshot(path);
  }
}

auto find_game_executable(const QString& application_dir,
                          const QString& repository_root) -> QString {
  const QString name = executable_name(QStringLiteral("standard_of_iron"));
  QStringList candidates = {QDir(application_dir).filePath(name)};
#ifdef Q_OS_MACOS
  // map_editor.app/Contents/MacOS beside standard_of_iron.app, or both
  // binaries inside the one bundle.
  candidates.append(
      QDir(application_dir)
          .filePath(QStringLiteral(
              "../../../standard_of_iron.app/Contents/MacOS/standard_of_iron")));
#endif
  if (!repository_root.isEmpty()) {
    for (const char* build_dir :
         {"build-debug/bin", "build/bin", "build-release/bin"}) {
      candidates.append(
          QDir(repository_root)
              .filePath(QLatin1String(build_dir) + QLatin1Char('/') + name));
    }
  }
  for (const QString& candidate : candidates) {
    const QFileInfo info(candidate);
    if (info.exists() && info.isFile() && info.isExecutable()) {
      return info.absoluteFilePath();
    }
  }
  return {};
}

auto game_working_directory(const QString& game_executable,
                            const QString& repository_root) -> QString {
  QString game_dir = QFileInfo(game_executable).absolutePath();
  if (!repository_root.isEmpty()) {
    const QString root = QDir(repository_root).absolutePath();
    if (game_dir.startsWith(root + QLatin1Char('/'))) {
      return root;
    }
  }
  return game_dir;
}

Launcher::Launcher(QObject* parent)
    : QObject(parent) {
}

Launcher::~Launcher() {
  for (const Running& running : std::as_const(m_running)) {
    running.process->disconnect(this);
    running.process->terminate();
    if (!running.process->waitForFinished(k_close_timeout_ms)) {
      running.process->kill();
      running.process->waitForFinished(k_close_timeout_ms);
    }
    remove_snapshot(running.directory);
  }
}

auto Launcher::launch(const Snapshot& snapshot,
                      const QString& game_executable,
                      const QString& working_directory,
                      QString* out_error) -> bool {
  auto* process = new QProcess(this);
  process->setProgram(game_executable);
  process->setArguments(snapshot.arguments);
  process->setWorkingDirectory(working_directory);
  process->setProcessChannelMode(QProcess::ForwardedChannels);
  process->start();
  if (!process->waitForStarted(k_start_timeout_ms)) {
    if (out_error != nullptr) {
      *out_error =
          QStringLiteral("Could not start %1: %2")
              .arg(QDir::toNativeSeparators(game_executable), process->errorString());
    }
    delete process;
    remove_snapshot(snapshot.directory);
    return false;
  }

  m_running.append({process, snapshot.directory});
  const QString directory = snapshot.directory;
  connect(process,
          &QProcess::finished,
          this,
          [this, process, directory](int exit_code, QProcess::ExitStatus status) {
            m_running.erase(std::remove_if(m_running.begin(),
                                           m_running.end(),
                                           [process](const Running& running) {
                                             return running.process == process;
                                           }),
                            m_running.end());
            remove_snapshot(directory);
            process->deleteLater();
            emit game_finished(directory, exit_code, status == QProcess::CrashExit);
          });
  emit game_started(directory);
  return true;
}

auto Launcher::running_count() const -> int {
  return static_cast<int>(m_running.size());
}

auto Launcher::running_directories() const -> QStringList {
  QStringList directories;
  directories.reserve(m_running.size());
  for (const Running& running : m_running) {
    directories.append(running.directory);
  }
  return directories;
}

} // namespace MapEditor::Playtest
