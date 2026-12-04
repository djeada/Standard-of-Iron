#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

#include <cstdint>
#include <memory>

class QLockFile;

// Crash recovery for unsaved editor work (#1649).
//
// Each running editor owns one session folder under recovery_root(), locked
// for as long as it runs. While a document has unsaved changes the editor
// writes it there every few seconds; when the work is saved or deliberately
// discarded, or the editor closes normally, the folder is emptied. A folder
// whose lock is free when an editor starts belongs to an editor that died with
// unsaved work, and is offered back: restore, inspect or discard.
//
// The snapshots never touch the documents' own files, which stay as they were
// last saved; a restored document is marked unsaved until it is saved on
// purpose. The writes are atomic (each file through QSaveFile, the manifest
// last), and a snapshot whose files do not match the hashes in its manifest is
// reported as damaged rather than restored.
namespace MapEditor::Recovery {

inline constexpr int k_schema_version = 1;
// A snapshot larger than this is not written (the cap keeps a runaway
// document from filling the disk every few seconds).
inline constexpr qint64 k_max_snapshot_bytes = qint64{256} * 1024 * 1024;
// Orphaned snapshots older than this are swept without asking.
inline constexpr qint64 k_orphan_lifetime_days = 30;

enum class Kind : std::uint8_t {
  Map,
  Mission,
  Campaign,
};

[[nodiscard]] auto kind_name(Kind kind) -> QString;

struct Document {
  Kind kind = Kind::Map;
  // Where the document lives on disk, empty for one never saved.
  QString original_path;
  QByteArray bytes;
  // Filled in by find_orphans: the snapshot's copy of the document.
  QString snapshot_path;
};

struct Snapshot {
  QString directory;
  QDateTime saved_at;
  QString editor_version;
  QVector<Document> documents;
  // Empty when every file matches its manifest entry.
  QString damage;

  [[nodiscard]] auto intact() const -> bool { return damage.isEmpty(); }
  [[nodiscard]] auto document(Kind kind) const -> const Document*;
};

// The per-user application data folder, never the install or the maps' own
// folders. SOI_EDITOR_RECOVERY_DIR overrides it (tests).
[[nodiscard]] auto recovery_root() -> QString;

// Whether recovery is switched off: SOI_EDITOR_NO_RECOVERY=1.
[[nodiscard]] auto disabled_by_environment() -> bool;

class Session {
public:
  Session(const QString& root, QString editor_version);
  ~Session();
  Session(const Session&) = delete;
  auto operator=(const Session&) -> Session& = delete;

  [[nodiscard]] auto directory() const -> const QString& { return m_directory; }
  [[nodiscard]] auto locked() const -> bool;

  // Replaces this session's snapshot with `documents`.
  auto save(const QVector<Document>& documents, QString* out_error = nullptr) -> bool;
  // Empties this session's snapshot: the work was saved or thrown away.
  void clear();
  [[nodiscard]] auto has_snapshot() const -> bool;

private:
  QString m_directory;
  QString m_editor_version;
  std::unique_ptr<QLockFile> m_lock;
};

// Snapshots left by editors that are no longer running, newest first.
// Sessions of running editors (their lock is held) are skipped, and so are
// empty ones; orphans older than k_orphan_lifetime_days are deleted.
[[nodiscard]] auto find_orphans(const QString& root) -> QVector<Snapshot>;

// Deletes an orphaned snapshot.
void discard(const QString& directory);

} // namespace MapEditor::Recovery
