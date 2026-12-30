#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariant>

#include <optional>
#include <utility>
#include <vector>

#include "save_sql.h"
#include "save_storage.h"

namespace Game::Systems {

namespace {

using SaveSql::difficulty_rank_sql;
using SaveSql::fail;
using SaveSql::TransactionGuard;

struct TableShape {
  const char* table;
  std::vector<const char*> columns;
  int since_version = 1;
};

auto required_shape() -> const std::vector<TableShape>& {
  static const std::vector<TableShape> shape = {
      {"saves",
       {"slot_name",
        "title",
        "map_name",
        "map_path",
        "mode",
        "campaign_id",
        "mission_id",
        "difficulty",
        "kind",
        "play_time_seconds",
        "created_at",
        "updated_at",
        "format_version",
        "compression",
        "world_raw_size",
        "world_raw_checksum",
        "world_blob_checksum",
        "metadata",
        "world_state",
        "screenshot"}},
      {"campaign_progress", {"campaign_id", "completed", "unlocked", "completed_at"}},
      {"campaign_missions",
       {"campaign_id",
        "mission_id",
        "order_index",
        "unlocked",
        "completed",
        "completed_at"}},
      {"mission_results",
       {"mission_id",
        "mode",
        "campaign_id",
        "completed",
        "completion_time",
        "difficulty",
        "result",
        "completed_at",
        "created_at",
        "updated_at"}},
      {"saves", {"snapshot_version"}, 3},
      {"campaign_missions", {"best_difficulty_rank"}, 4},
      {"campaign_armoury",
       {"campaign_id",
        "item_key",
        "item_id",
        "mission_id",
        "equipped_slot",
        "acquired_order"},
       5},
      {"mission_results", {"best_difficulty_rank"}, 6},
      {"campaign_training", {"campaign_id", "experience", "learned_mask"}, 7}};
  return shape;
}
// The weapons a campaign has won, one row per weapon. The key names where a
// weapon came from, so winning the same mission again cannot bank it twice.
auto armoury_table_statement() -> QString {
  return QStringLiteral("CREATE TABLE campaign_armoury ("
                        "campaign_id TEXT NOT NULL, "
                        "item_key TEXT NOT NULL, "
                        "item_id TEXT NOT NULL, "
                        "mission_id TEXT NOT NULL, "
                        "equipped_slot TEXT NOT NULL DEFAULT '', "
                        "acquired_order INTEGER NOT NULL, "
                        "PRIMARY KEY (campaign_id, item_key))");
}

auto training_table_statement() -> QString {
  return QStringLiteral("CREATE TABLE campaign_training ("
                        "campaign_id TEXT PRIMARY KEY NOT NULL, "
                        "experience INTEGER NOT NULL, "
                        "learned_mask INTEGER NOT NULL)");
}

auto schema_statements() -> QStringList {
  return {
      QStringLiteral("CREATE TABLE saves ("
                     "slot_name TEXT PRIMARY KEY NOT NULL, "
                     "title TEXT NOT NULL, "
                     "map_name TEXT NOT NULL, "
                     "map_path TEXT NOT NULL, "
                     "mode TEXT NOT NULL, "
                     "campaign_id TEXT NOT NULL, "
                     "mission_id TEXT NOT NULL, "
                     "difficulty TEXT NOT NULL, "
                     "kind TEXT NOT NULL, "
                     "play_time_seconds REAL NOT NULL, "
                     "created_at TEXT NOT NULL, "
                     "updated_at TEXT NOT NULL, "
                     "format_version INTEGER NOT NULL, "
                     "snapshot_version INTEGER NOT NULL, "
                     "compression TEXT NOT NULL, "
                     "world_raw_size INTEGER NOT NULL, "
                     "world_raw_checksum TEXT NOT NULL, "
                     "world_blob_checksum TEXT NOT NULL, "
                     "metadata BLOB NOT NULL, "
                     "world_state BLOB NOT NULL, "
                     "screenshot BLOB)"),
      QStringLiteral("CREATE INDEX idx_saves_updated_at ON saves (updated_at DESC)"),
      QStringLiteral("CREATE INDEX idx_saves_kind ON saves (kind, updated_at)"),
      QStringLiteral("CREATE TABLE campaign_progress ("
                     "campaign_id TEXT PRIMARY KEY NOT NULL, "
                     "completed INTEGER NOT NULL DEFAULT 0, "
                     "unlocked INTEGER NOT NULL DEFAULT 0, "
                     "completed_at TEXT)"),
      QStringLiteral("CREATE TABLE campaign_missions ("
                     "campaign_id TEXT NOT NULL, "
                     "mission_id TEXT NOT NULL, "
                     "order_index INTEGER NOT NULL, "
                     "unlocked INTEGER NOT NULL DEFAULT 0, "
                     "completed INTEGER NOT NULL DEFAULT 0, "
                     "completed_at TEXT, "
                     "best_difficulty_rank INTEGER, "
                     "PRIMARY KEY (campaign_id, mission_id))"),
      QStringLiteral("CREATE TABLE mission_results ("
                     "mission_id TEXT NOT NULL, "
                     "mode TEXT NOT NULL, "
                     "campaign_id TEXT NOT NULL, "
                     "completed INTEGER NOT NULL DEFAULT 0, "
                     "completion_time REAL, "
                     "difficulty TEXT, "
                     "result TEXT, "
                     "completed_at TEXT, "
                     "created_at TEXT NOT NULL, "
                     "updated_at TEXT NOT NULL, "
                     "best_difficulty_rank INTEGER, "
                     "PRIMARY KEY (mission_id, mode, campaign_id))"),
      armoury_table_statement(),
      training_table_statement()};
}

} // namespace

auto SaveStorage::passes_integrity_check(QString* out_reason) const
    -> std::optional<bool> {
  QSqlQuery check(m_database);
  if (!check.exec(QStringLiteral("PRAGMA quick_check(4)")) || !check.next()) {
    const QSqlError error = check.lastError();
    fail(out_reason,
         QCoreApplication::translate("SaveStorage", "Failed to check save database"),
         error);
    // Only SQLITE_CORRUPT or SQLITE_NOTADB justify moving an unreadable file.
    // The low byte holds the primary result code even for extended errors.
    constexpr int k_sqlite_corrupt = 11;
    constexpr int k_sqlite_notadb = 26;
    const int code = error.nativeErrorCode().toInt() & 0xff;
    if (code == k_sqlite_corrupt || code == k_sqlite_notadb) {
      return false;
    }
    return std::nullopt;
  }

  const QString result = check.value(0).toString();
  if (result.compare(QStringLiteral("ok"), Qt::CaseInsensitive) == 0) {
    return true;
  }
  if (out_reason != nullptr) {
    *out_reason = result;
  }
  return false;
}

auto SaveStorage::database_is_empty(QString* out_error) const -> std::optional<bool> {
  QSqlQuery query(m_database);
  if (!query.exec(QStringLiteral(
          "SELECT COUNT(*) FROM sqlite_master WHERE type IN ('table', 'view') "
          "AND name NOT LIKE 'sqlite_%'")) ||
      !query.next()) {
    fail(out_error,
         QCoreApplication::translate("SaveStorage", "Failed to inspect save database"),
         query.lastError());
    return std::nullopt;
  }
  return query.value(0).toInt() == 0;
}

auto SaveStorage::schema_shape_matches(int version, QString* out_error) const
    -> std::optional<bool> {
  for (const auto& [table, columns, since_version] : required_shape()) {
    if (version < since_version) {
      continue;
    }
    // A missing table returns no columns. SQL errors are handled separately.
    QSqlQuery query(m_database);
    QStringList names;
    const bool executed =
        query.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table));
    while (executed && query.next()) {
      names.append(query.value(1).toString());
    }
    if (!executed || query.lastError().isValid()) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage", "Failed to inspect save schema"),
           query.lastError());
      return std::nullopt;
    }
    for (const auto* column : columns) {
      if (!names.contains(QLatin1String(column), Qt::CaseInsensitive)) {
        return false;
      }
    }
  }
  return true;
}

auto SaveStorage::backup_before_migration(int from_version,
                                          QString* out_error) const -> bool {
  if (is_memory_database()) {
    return true;
  }

  const QString base =
      m_database_path + QStringLiteral(".v%1-backup").arg(from_version);
  QString backup_path = base;
  for (int attempt = 2; QFile::exists(backup_path); ++attempt) {
    backup_path = base + QStringLiteral("-%1").arg(attempt);
  }

  // Snapshot through SQLite so committed rows still in the WAL are included.
  // Publish only the finished snapshot, without overwriting an earlier backup.
  const QString context = QCoreApplication::translate(
      "SaveStorage", "Failed to back up saves before upgrade");
  QTemporaryDir staging(m_database_path + QStringLiteral(".backup-XXXXXX"));
  if (!staging.isValid()) {
    if (out_error != nullptr) {
      *out_error = QStringLiteral("%1: %2").arg(context, staging.errorString());
    }
    return false;
  }
  QFile snapshot(staging.filePath(QStringLiteral("saves.sqlite")));
  QSqlQuery backup(m_database);
  if (!backup.prepare(QStringLiteral("VACUUM INTO :path"))) {
    return fail(out_error, context, backup.lastError());
  }
  backup.bindValue(QStringLiteral(":path"), snapshot.fileName());
  if (!backup.exec()) {
    return fail(out_error, context, backup.lastError());
  }
  backup.finish();
  if (!snapshot.rename(backup_path)) {
    if (out_error != nullptr) {
      *out_error = QStringLiteral("%1: %2").arg(context, snapshot.errorString());
    }
    return false;
  }
  qInfo() << "SaveStorage: backed up the pre-migration database to" << backup_path;
  return true;
}

auto SaveStorage::quarantine_and_recreate(const QString& reason,
                                          QString* out_error) const -> bool {
  qWarning() << "SaveStorage: the save database at" << m_database_path
             << "cannot be used:" << reason;

  if (is_memory_database()) {

    close_connection();
    return open(out_error) && create_fresh_schema(out_error);
  }

  if (!move_database_aside(reason, out_error)) {
    return false;
  }

  return open(out_error) && create_fresh_schema(out_error);
}

auto SaveStorage::move_database_aside(const QString& reason,
                                      QString* out_error) const -> bool {
  close_connection();

  const QString stamp =
      QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss"));
  QString quarantine = QStringLiteral("%1.unreadable-%2").arg(m_database_path, stamp);
  for (int attempt = 2; QFile::exists(quarantine) && attempt < 100; ++attempt) {
    quarantine =
        QStringLiteral("%1.unreadable-%2-%3").arg(m_database_path, stamp).arg(attempt);
  }

  // Move the main file last. Keep every sidecar, including an uncheckpointed WAL,
  // and undo earlier moves if any part of the quarantine fails.
  QStringList moved;
  for (const QString& suffix : {QStringLiteral("-wal"),
                                QStringLiteral("-shm"),
                                QStringLiteral("-journal"),
                                QString()}) {
    const QString source = m_database_path + suffix;
    if (!suffix.isEmpty() && !QFile::exists(source)) {
      continue;
    }
    if (QFile::rename(source, quarantine + suffix)) {
      moved.append(suffix);
      continue;
    }
    while (!moved.isEmpty()) {
      const QString previous = moved.takeLast();
      if (!QFile::rename(quarantine + previous, m_database_path + previous)) {
        qWarning() << "SaveStorage: could not restore" << quarantine + previous;
      }
    }
    if (out_error != nullptr) {
      *out_error = QCoreApplication::translate(
                       "SaveStorage",
                       "The save database is unreadable and could not be moved "
                       "aside: %1")
                       .arg(reason);
    }
    return false;
  }

  m_quarantined_path = quarantine;
  qWarning() << "SaveStorage: moved it to" << quarantine << "and started a fresh one";

  return true;
}

auto SaveStorage::create_fresh_schema(QString* out_error) const -> bool {
  TransactionGuard transaction(m_database);
  if (!transaction.begin(out_error)) {
    return false;
  }
  if (!create_schema(out_error) || !stamp_schema_version(out_error)) {
    transaction.rollback();
    return false;
  }
  return transaction.commit(out_error);
}

auto SaveStorage::stamp_schema_version(QString* out_error) const -> bool {
  QSqlQuery set_version(m_database);
  if (!set_version.exec(QStringLiteral("PRAGMA user_version = %1")
                            .arg(Save::k_database_schema_version))) {
    return fail(
        out_error,
        QCoreApplication::translate("SaveStorage", "Failed to record schema version"),
        set_version.lastError());
  }
  return true;
}

auto SaveStorage::read_schema_version(int& version, QString* out_error) const -> bool {
  QSqlQuery version_query(m_database);
  if (!version_query.exec(QStringLiteral("PRAGMA user_version")) ||
      !version_query.next()) {
    return fail(
        out_error,
        QCoreApplication::translate("SaveStorage", "Failed to read schema version"),
        version_query.lastError());
  }
  version = version_query.value(0).toInt();

  version_query.finish();
  return true;
}

auto SaveStorage::ensure_schema(QString* out_error) const -> bool {
  QString integrity_reason;
  const auto integrity = passes_integrity_check(&integrity_reason);
  if (!integrity.has_value()) {
    if (out_error != nullptr) {
      *out_error = integrity_reason;
    }
    return false;
  }
  if (!*integrity) {
    return quarantine_and_recreate(
        QCoreApplication::translate("SaveStorage", "integrity check failed: %1")
            .arg(integrity_reason),
        out_error);
  }

  int version = 0;
  if (!read_schema_version(version, out_error)) {
    return false;
  }

  if (version == 0) {
    const auto empty = database_is_empty(out_error);
    if (!empty.has_value()) {
      return false;
    }
    if (*empty) {
      return create_fresh_schema(out_error);
    }
  }

  if (version > Save::k_database_schema_version || version <= 0) {
    return quarantine_and_recreate(
        version > Save::k_database_schema_version
            ? QCoreApplication::translate(
                  "SaveStorage",
                  "it was written by a newer version of the game (schema %1)")
                  .arg(version)
            : QCoreApplication::translate("SaveStorage",
                                          "it is not a Standard of Iron save database"),
        out_error);
  }

  const auto matches = schema_shape_matches(version, out_error);
  if (!matches.has_value()) {
    return false;
  }
  if (!*matches) {
    return quarantine_and_recreate(
        QCoreApplication::translate("SaveStorage", "its tables do not match schema %1")
            .arg(version),
        out_error);
  }

  // An upgrade failure leaves the old schema in place for a later retry.
  return version == Save::k_database_schema_version ||
         (backup_before_migration(version, out_error) &&
          migrate_schema(version, out_error));
}

auto SaveStorage::migrate_schema(int from_version, QString* out_error) const -> bool {
  qInfo() << "SaveStorage: upgrading the save database from schema" << from_version
          << "to" << Save::k_database_schema_version;

  TransactionGuard transaction(m_database);
  if (!transaction.begin(out_error)) {
    return false;
  }

  int version = from_version;

  if (version < 3) {
    QSqlQuery add_column(m_database);
    if (!add_column.exec(QStringLiteral("ALTER TABLE saves ADD COLUMN "
                                        "snapshot_version INTEGER NOT NULL DEFAULT %1")
                             .arg(version))) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage",
                                       "Failed to add the snapshot version column"),
           add_column.lastError());
      transaction.rollback();
      return false;
    }
    version = 3;
  }

  if (version < 4) {
    // The highest difficulty a campaign mission was won on, as an index into the
    // difficulty presets (0 easy .. 3 very hard); NULL means it was never recorded.
    QSqlQuery add_column(m_database);
    if (!add_column.exec(QStringLiteral(
            "ALTER TABLE campaign_missions ADD COLUMN best_difficulty_rank INTEGER"))) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage",
                                       "Failed to add the best difficulty column"),
           add_column.lastError());
      transaction.rollback();
      return false;
    }

    // A win recorded before this column existed still names the difficulty it was won
    // on in mission_results. That is a true floor, so keep it; anything unreadable
    // stays NULL rather than being guessed at.
    QSqlQuery backfill(m_database);
    if (!backfill.exec(
            QStringLiteral("UPDATE campaign_missions SET best_difficulty_rank = ("
                           "SELECT CASE lower(r.difficulty) "
                           "WHEN 'easy' THEN 0 WHEN 'normal' THEN 1 WHEN 'hard' THEN 2 "
                           "WHEN 'very_hard' THEN 3 END "
                           "FROM mission_results r "
                           "WHERE r.mission_id = campaign_missions.mission_id "
                           "AND r.campaign_id = campaign_missions.campaign_id "
                           "AND r.mode = 'campaign' AND r.completed = 1) "
                           "WHERE completed = 1"))) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage",
                                       "Failed to carry earlier difficulties forward"),
           backfill.lastError());
      transaction.rollback();
      return false;
    }
    version = 4;
  }

  if (version < 5) {
    // Campaigns begun before commanders carried named weapons simply start with
    // an empty armoury; nothing in the older tables needs rewriting.
    QSqlQuery create_table(m_database);
    if (!create_table.exec(armoury_table_statement())) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage",
                                       "Failed to add the campaign armoury table"),
           create_table.lastError());
      transaction.rollback();
      return false;
    }
    version = 5;
  }

  if (version < 6) {
    // The difficulty column holds the latest win; this one holds the hardest.
    QSqlQuery add_column(m_database);
    if (!add_column.exec(QStringLiteral(
            "ALTER TABLE mission_results ADD COLUMN best_difficulty_rank INTEGER"))) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage",
                                       "Failed to add the best difficulty column"),
           add_column.lastError());
      transaction.rollback();
      return false;
    }

    QSqlQuery backfill(m_database);
    if (!backfill.exec(QStringLiteral("UPDATE mission_results SET "
                                      "best_difficulty_rank = %1 WHERE completed = 1")
                           .arg(difficulty_rank_sql(QStringLiteral("difficulty"))))) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage",
                                       "Failed to carry earlier difficulties forward"),
           backfill.lastError());
      transaction.rollback();
      return false;
    }
    version = 6;
  }

  if (version < 7) {
    QSqlQuery create_table(m_database);
    if (!create_table.exec(training_table_statement())) {
      return fail(out_error,
                  QCoreApplication::translate("SaveStorage",
                                              "Failed to add commander training"),
                  create_table.lastError());
    }
    version = 7;
  }

  QSqlQuery set_version(m_database);
  if (!set_version.exec(QStringLiteral("PRAGMA user_version = %1").arg(version))) {
    fail(out_error,
         QCoreApplication::translate("SaveStorage", "Failed to record schema version"),
         set_version.lastError());
    transaction.rollback();
    return false;
  }

  return transaction.commit(out_error);
}

auto SaveStorage::create_schema(QString* out_error) const -> bool {
  const QStringList statements = schema_statements();

  for (const QString& statement : statements) {
    QSqlQuery query(m_database);
    if (!query.exec(statement)) {
      return fail(
          out_error,
          QCoreApplication::translate("SaveStorage", "Failed to create save schema"),
          query.lastError());
    }
  }

  return true;
}

} // namespace Game::Systems
