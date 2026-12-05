#include "app/session/replay_library.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPromise>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUuid>
#include <QVariantMap>

#include <algorithm>
#include <memory>
#include <utility>

#include "app/session/replay_coordinator.h"
#include "app/session/replay_view_track.h"
#include "game/command/replay.h"

namespace App::Session {
namespace {

const QString k_extension = QStringLiteral(".soireplay");

auto is_version_directory(const QString& name) -> bool {
  bool ok = false;
  const int version = name.mid(1).toInt(&ok);
  return ok && version > 0 && name == QStringLiteral("v%1").arg(version);
}

auto sidecar_exists(const QString& path) -> bool {
  const QFileInfo info(ReplayViewTrack::sidecar_path(path));
  return info.isFile() && !info.isSymLink();
}

auto copy_replay(const QString& source, const QString& destination) -> bool {
  const auto source_track = ReplayViewTrack::sidecar_path(source);
  const auto destination_track = ReplayViewTrack::sidecar_path(destination);
  if (QFileInfo::exists(destination) || QFileInfo::exists(destination_track) ||
      QFileInfo(destination).isSymLink() || QFileInfo(destination_track).isSymLink()) {
    return false;
  }
  const bool copy_track = sidecar_exists(source);
  if (copy_track && !QFile::copy(source_track, destination_track)) {
    return false;
  }
  if (QFile::copy(source, destination)) {
    return true;
  }
  if (copy_track) {
    QFile::remove(destination_track);
  }
  return false;
}

} // namespace

ReplayLibrary::ReplayLibrary(QObject* parent)
    : ReplayLibrary(
          QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
              .filePath(QStringLiteral("replays")),
          parent) {
}

ReplayLibrary::ReplayLibrary(QString directory, QObject* parent)
    : QObject(parent)
    , m_directory(QDir(directory).absolutePath()) {
  connect(&m_scan, &QFutureWatcher<QVariantList>::finished, this, [this] {
    m_entries = m_scan.result();
    emit entries_changed();
    m_scanning = false;
    if (std::exchange(m_refresh_pending, false)) {
      refresh();
    } else {
      emit scanning_changed();
    }
  });
}

auto ReplayLibrary::new_recording_path() const -> QString {
  const QString version =
      QStringLiteral("v%1").arg(Game::Command::k_replay_format_version);
  QDir root(m_directory);
  if (QFileInfo(m_directory).isSymLink() ||
      QFileInfo(root.filePath(version)).isSymLink() || !root.mkpath(version)) {
    return {};
  }
  const QString stamp =
      QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss"));
  const QString id = QUuid::createUuid().toString(QUuid::Id128);
  return root.filePath(
      QStringLiteral("%1/%2-%3%4").arg(version, stamp, id, k_extension));
}

auto ReplayLibrary::contains(const QString& path) const -> bool {
  const QFileInfo file(path);
  const QFileInfo version_dir(file.absolutePath());
  return file.isFile() && !file.isSymLink() && file.fileName().endsWith(k_extension) &&
         !version_dir.isSymLink() && is_version_directory(version_dir.fileName()) &&
         version_dir.absolutePath() == m_directory &&
         !QFileInfo(m_directory).isSymLink();
}

void ReplayLibrary::refresh() {
  if (m_scanning) {
    m_refresh_pending = true;
    return;
  }
  m_scanning = true;
  emit scanning_changed();
  const auto promise = std::make_shared<QPromise<QVariantList>>();
  promise->start();
  m_scan.setFuture(promise->future());
  QThreadPool::globalInstance()->start([directory = m_directory, promise] {
    promise->addResult(scan(directory));
    promise->finish();
  });
}

auto ReplayLibrary::scan(const QString& directory) -> QVariantList {
  QVariantList entries;
  if (QFileInfo(directory).isSymLink()) {
    return entries;
  }
  const QDir root(directory);
  for (const auto& version :
       root.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
    if (!is_version_directory(version)) {
      continue;
    }
    const QDir folder(root.filePath(version));
    for (const auto& file : folder.entryInfoList({QStringLiteral("*.soireplay")},
                                                 QDir::Files | QDir::NoSymLinks)) {
      const auto path = file.absoluteFilePath();
      const auto info = Game::Command::ReplayFile::inspect(path);
      auto date = file.lastModified();
      QString title = file.completeBaseName();
      QString faction;
      QString build;
      QString game_version;
      QString error;
      int format = 0;
      double seconds = 0.0;
      if (info.header) {
        const auto& header = *info.header;
        const auto launch = header.launch;
        const auto recorded = QDateTime::fromString(
            launch.value(QLatin1String("recorded_utc")).toString(), Qt::ISODate);
        if (recorded.isValid()) {
          date = recorded;
        }
        title = launch.value(QLatin1String("title"))
                    .toString(QFileInfo(header.reference).completeBaseName());
        faction = launch.value(QLatin1String("faction")).toString();
        game_version = launch.value(QLatin1String("game_version")).toString();
        build = header.build_id;
        format = header.format_version;
        seconds = static_cast<double>(info.completed_tick) * header.tick_seconds;
        if (!ReplayCoordinator::supports_kind(header.kind)) {
          error =
              tr("This recording cannot be opened in the game (%1).").arg(header.kind);
        }
      }
      if (info.incompatible) {
        error = tr("Open with the original build and content. %1.").arg(info.error);
      } else if (!info.error.isEmpty()) {
        error = tr("Cannot read this replay. Try importing another copy. %1.")
                    .arg(info.error);
      } else if (info.completed_tick == 0 && error.isEmpty()) {
        error = tr("No complete simulation ticks were recorded.");
      }
      entries.append(QVariantMap{
          {QStringLiteral("path"), path},
          {QStringLiteral("title"), title.isEmpty() ? file.completeBaseName() : title},
          {QStringLiteral("date"), date},
          {QStringLiteral("faction"), faction},
          {QStringLiteral("build"), build},
          {QStringLiteral("game_version"), game_version},
          {QStringLiteral("format"), format},
          {QStringLiteral("ticks"),
           QVariant::fromValue(static_cast<qulonglong>(info.completed_tick))},
          {QStringLiteral("seconds"), seconds},
          {QStringLiteral("has_view"), sidecar_exists(path)},
          {QStringLiteral("recovered"), info.recovered_tail},
          {QStringLiteral("error"), error}});
    }
  }
  std::stable_sort(
      entries.begin(), entries.end(), [](const QVariant& left, const QVariant& right) {
        return left.toMap().value(QStringLiteral("date")).toDateTime() >
               right.toMap().value(QStringLiteral("date")).toDateTime();
      });
  return entries;
}

QString ReplayLibrary::import_replay(const QUrl& source) {
  const QString path = source.toLocalFile();
  if (!QFileInfo(path).isFile()) {
    return tr("Choose a local replay file to import.");
  }
  const auto destination = new_recording_path();
  if (destination.isEmpty() || !copy_replay(path, destination)) {
    return tr("Could not copy the replay. Check the file and available storage.");
  }
  refresh();
  return {};
}

QString ReplayLibrary::export_replay(const QString& path,
                                     const QUrl& destination) const {
  QString target = destination.toLocalFile();
  if (!contains(path) || target.isEmpty()) {
    return tr("Choose a local destination and an existing replay.");
  }
  if (!target.endsWith(k_extension, Qt::CaseInsensitive)) {
    target += k_extension;
  }
  if (!copy_replay(path, target)) {
    return tr(
        "Could not export the replay. Choose a new filename in a writable folder.");
  }
  return {};
}

QString ReplayLibrary::remove_replay(const QString& path) {
  if (!contains(path) || !QFile::remove(path)) {
    return tr("Could not remove the replay from the library.");
  }
  refresh();
  if (sidecar_exists(path) && !QFile::remove(ReplayViewTrack::sidecar_path(path))) {
    return tr("The replay was removed, but its camera track could not be deleted.");
  }
  return {};
}

} // namespace App::Session
