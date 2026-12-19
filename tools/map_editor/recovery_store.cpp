#include "recovery_store.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace MapEditor::Recovery {

namespace {

const QString k_manifest = QStringLiteral("manifest.json");
const QString k_lock = QStringLiteral("session.lock");

auto hash_of(const QByteArray& bytes) -> QString {
  return QString::fromLatin1(
      QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

auto file_name(Kind kind) -> QString {
  return kind_name(kind) + QStringLiteral(".json");
}

auto kind_from_name(const QString& name, Kind* out) -> bool {
  for (const Kind kind : {Kind::Map, Kind::Mission, Kind::Campaign}) {
    if (kind_name(kind) == name) {
      *out = kind;
      return true;
    }
  }
  return false;
}

auto write_atomically(const QString& path,
                      const QByteArray& bytes,
                      QString* out_error) -> bool {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
      !file.commit()) {
    if (out_error != nullptr) {
      *out_error = QStringLiteral("%1: %2").arg(path, file.errorString());
    }
    return false;
  }
  return true;
}

auto make_lock(const QString& directory) -> std::unique_ptr<QLockFile> {
  auto lock = std::make_unique<QLockFile>(QDir(directory).filePath(k_lock));
  // A lock is stale only when the process that took it is gone; an editor
  // left open for days still owns its snapshot.
  lock->setStaleLockTime(0);
  return lock;
}

auto read_snapshot(const QString& directory) -> Snapshot {
  Snapshot snapshot;
  snapshot.directory = directory;
  QFile manifest_file(QDir(directory).filePath(k_manifest));
  if (!manifest_file.open(QIODevice::ReadOnly)) {
    snapshot.damage = QStringLiteral("the manifest is missing");
    return snapshot;
  }
  const QJsonObject manifest =
      QJsonDocument::fromJson(manifest_file.readAll()).object();
  if (manifest.value(QStringLiteral("schema")).toInt() != k_schema_version) {
    snapshot.damage = QStringLiteral("the manifest is unreadable or from another "
                                     "editor version");
    return snapshot;
  }
  snapshot.saved_at = QDateTime::fromString(
      manifest.value(QStringLiteral("saved_at")).toString(), Qt::ISODateWithMs);
  snapshot.editor_version = manifest.value(QStringLiteral("editor_version")).toString();
  for (const auto value : manifest.value(QStringLiteral("documents")).toArray()) {
    const QJsonObject entry = value.toObject();
    Document document;
    if (!kind_from_name(entry.value(QStringLiteral("kind")).toString(),
                        &document.kind)) {
      snapshot.damage =
          QStringLiteral("it names a document kind this editor does not know");
      continue;
    }
    document.original_path = entry.value(QStringLiteral("original_path")).toString();
    document.snapshot_path = QDir(directory).filePath(file_name(document.kind));
    if (entry.value(QStringLiteral("file")).toString() != file_name(document.kind) ||
        QFileInfo(document.snapshot_path).isSymLink()) {
      snapshot.damage = QStringLiteral("the document path is invalid");
      continue;
    }
    QFile file(document.snapshot_path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > k_max_snapshot_bytes) {
      snapshot.damage = QStringLiteral("%1 is missing")
                            .arg(QFileInfo(document.snapshot_path).fileName());
      continue;
    }
    document.bytes = file.readAll();
    if (hash_of(document.bytes) != entry.value(QStringLiteral("sha256")).toString()) {
      snapshot.damage = QStringLiteral("%1 is truncated or changed")
                            .arg(QFileInfo(document.snapshot_path).fileName());
    }
    snapshot.documents.append(document);
  }
  if (snapshot.documents.isEmpty() && snapshot.damage.isEmpty()) {
    snapshot.damage = QStringLiteral("it holds no documents");
  }
  return snapshot;
}

} // namespace

auto kind_name(Kind kind) -> QString {
  switch (kind) {
  case Kind::Mission:
    return QStringLiteral("mission");
  case Kind::Campaign:
    return QStringLiteral("campaign");
  case Kind::Map:
    break;
  }
  return QStringLiteral("map");
}

auto Snapshot::document(Kind kind) const -> const Document* {
  const auto found =
      std::find_if(documents.begin(), documents.end(), [kind](const Document& doc) {
        return doc.kind == kind;
      });
  return found != documents.end() ? &*found : nullptr;
}

auto recovery_root() -> QString {
  QString overridden = QProcessEnvironment::systemEnvironment().value(
      QStringLiteral("SOI_EDITOR_RECOVERY_DIR"));
  if (!overridden.isEmpty()) {
    return overridden;
  }
  QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
  if (base.isEmpty()) {
    base = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
               .filePath(QStringLiteral("soi_map_editor"));
  }
  return QDir(base).filePath(QStringLiteral("recovery"));
}

auto disabled_by_environment() -> bool {
  return QProcessEnvironment::systemEnvironment().value(
             QStringLiteral("SOI_EDITOR_NO_RECOVERY")) == QStringLiteral("1");
}

Session::Session(const QString& root, QString editor_version)
    : m_editor_version(std::move(editor_version)) {
  m_directory =
      QDir(root).filePath(QStringLiteral("session-%1")
                              .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
  if (QDir().mkpath(m_directory)) {
    m_lock = make_lock(m_directory);
    if (!m_lock->tryLock(0)) {
      m_lock.reset();
    }
  }
}

Session::~Session() {
  if (m_lock) {
    m_lock->unlock();
  }
  // A session that never held unsaved work leaves nothing behind.
  if (!has_snapshot()) {
    QDir().rmdir(m_directory);
  }
}

auto Session::locked() const -> bool {
  return m_lock != nullptr && m_lock->isLocked();
}

auto Session::save(const QVector<Document>& documents, QString* out_error) -> bool {
  if (!locked()) {
    if (out_error != nullptr) {
      *out_error =
          QStringLiteral("the recovery folder %1 could not be locked").arg(m_directory);
    }
    return false;
  }
  qint64 total = 0;
  for (const Document& document : documents) {
    total += document.bytes.size();
  }
  if (total > k_max_snapshot_bytes) {
    if (out_error != nullptr) {
      *out_error = QStringLiteral("the documents are too large to snapshot");
    }
    return false;
  }

  QJsonArray entries;
  for (const Document& document : documents) {
    const QString name = file_name(document.kind);
    if (!write_atomically(
            QDir(m_directory).filePath(name), document.bytes, out_error)) {
      return false;
    }
    entries.append(
        QJsonObject{{QStringLiteral("kind"), kind_name(document.kind)},
                    {QStringLiteral("original_path"), document.original_path},
                    {QStringLiteral("file"), name},
                    {QStringLiteral("sha256"), hash_of(document.bytes)},
                    {QStringLiteral("size"), document.bytes.size()}});
  }
  const QJsonObject manifest{
      {QStringLiteral("schema"), k_schema_version},
      {QStringLiteral("editor_version"), m_editor_version},
      {QStringLiteral("saved_at"),
       QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
      {QStringLiteral("documents"), entries}};
  // The manifest goes last: a crash part way through leaves the previous
  // manifest, whose hashes then expose any half-replaced file.
  if (!write_atomically(QDir(m_directory).filePath(k_manifest),
                        QJsonDocument(manifest).toJson(QJsonDocument::Indented),
                        out_error)) {
    return false;
  }
  // Files of kinds no longer dirty go.
  for (const Kind kind : {Kind::Map, Kind::Mission, Kind::Campaign}) {
    const bool kept =
        std::any_of(documents.begin(), documents.end(), [kind](const Document& doc) {
          return doc.kind == kind;
        });
    if (!kept) {
      QFile::remove(QDir(m_directory).filePath(file_name(kind)));
    }
  }
  return true;
}

void Session::clear() {
  const QDir directory(m_directory);
  QFile::remove(directory.filePath(k_manifest));
  for (const Kind kind : {Kind::Map, Kind::Mission, Kind::Campaign}) {
    QFile::remove(directory.filePath(file_name(kind)));
  }
}

auto Session::has_snapshot() const -> bool {
  return QFileInfo::exists(QDir(m_directory).filePath(k_manifest));
}

auto find_orphans(const QString& root) -> QVector<Snapshot> {
  QVector<Snapshot> orphans;
  const QDir directory(root);
  const QDateTime now = QDateTime::currentDateTimeUtc();
  for (const QFileInfo& entry :
       directory.entryInfoList({QStringLiteral("session-*")},
                               QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
    if (QUuid::fromString(entry.fileName().mid(8)).isNull()) {
      continue;
    }
    const QString path = entry.absoluteFilePath();
    auto lock = make_lock(path);
    if (!lock->tryLock(0)) {
      continue;
    }
    lock->unlock();
    const QFileInfo manifest(QDir(path).filePath(k_manifest));
    if (!manifest.isFile() || manifest.isSymLink()) {
      QDir().rmdir(path);
      continue;
    }
    Snapshot snapshot = read_snapshot(path);
    const QDateTime stamp =
        snapshot.saved_at.isValid() ? snapshot.saved_at : entry.lastModified().toUTC();
    if (stamp.daysTo(now) > k_orphan_lifetime_days) {
      discard(path);
      continue;
    }
    if (!snapshot.saved_at.isValid()) {
      snapshot.saved_at = stamp;
    }
    orphans.append(std::move(snapshot));
  }
  std::sort(orphans.begin(), orphans.end(), [](const Snapshot& a, const Snapshot& b) {
    return a.saved_at > b.saved_at;
  });
  return orphans;
}

void discard(const QString& directory) {
  const QFileInfo folder(directory);
  if (folder.isSymLink() || !folder.fileName().startsWith(QStringLiteral("session-")) ||
      QUuid::fromString(folder.fileName().mid(8)).isNull()) {
    return;
  }
  const QDir dir(directory);
  QFile::remove(dir.filePath(k_manifest));
  for (const Kind kind : {Kind::Map, Kind::Mission, Kind::Campaign}) {
    QFile::remove(dir.filePath(file_name(kind)));
  }
  QDir().rmdir(directory);
}

} // namespace MapEditor::Recovery
