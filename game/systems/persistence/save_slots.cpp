#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <utility>
#include <vector>

#include "save_sql.h"
#include "save_storage.h"

namespace Game::Systems {

namespace {

using SaveSql::fail;
using SaveSql::now_iso;
using SaveSql::text;
using SaveSql::TransactionGuard;

auto prepare_upsert(QSqlQuery& query, QString* out_error) -> bool {
  if (!query.prepare(QStringLiteral(
          "INSERT INTO saves (slot_name, title, map_name, map_path, mode, "
          "campaign_id, mission_id, difficulty, kind, play_time_seconds, "
          "created_at, updated_at, format_version, snapshot_version, compression, "
          "world_raw_size, world_raw_checksum, world_blob_checksum, metadata, "
          "world_state, screenshot) "
          "VALUES (:slot_name, :title, :map_name, :map_path, :mode, :campaign_id, "
          ":mission_id, :difficulty, :kind, :play_time_seconds, :created_at, "
          ":updated_at, :format_version, :snapshot_version, :compression, "
          ":world_raw_size, :world_raw_checksum, :world_blob_checksum, :metadata, "
          ":world_state, :screenshot) "
          "ON CONFLICT(slot_name) DO UPDATE SET "
          "title = excluded.title, "
          "map_name = excluded.map_name, "
          "map_path = excluded.map_path, "
          "mode = excluded.mode, "
          "campaign_id = excluded.campaign_id, "
          "mission_id = excluded.mission_id, "
          "difficulty = excluded.difficulty, "
          "kind = excluded.kind, "
          "play_time_seconds = excluded.play_time_seconds, "
          "updated_at = excluded.updated_at, "
          "format_version = excluded.format_version, "
          "snapshot_version = excluded.snapshot_version, "
          "compression = excluded.compression, "
          "world_raw_size = excluded.world_raw_size, "
          "world_raw_checksum = excluded.world_raw_checksum, "
          "world_blob_checksum = excluded.world_blob_checksum, "
          "metadata = excluded.metadata, "
          "world_state = excluded.world_state, "
          "screenshot = excluded.screenshot"))) {
    return fail(
        out_error,
        QCoreApplication::translate("SaveStorage", "Failed to prepare save query"),
        query.lastError());
  }
  return true;
}

void bind_record(QSqlQuery& query, const Save::Record& record) {
  query.bindValue(QStringLiteral(":slot_name"), record.slot_name);
  query.bindValue(QStringLiteral(":title"), text(record.title));
  query.bindValue(QStringLiteral(":map_name"), text(record.map_name));
  query.bindValue(QStringLiteral(":map_path"), text(record.map_path));
  query.bindValue(QStringLiteral(":mode"), text(record.mode));
  query.bindValue(QStringLiteral(":campaign_id"), text(record.campaign_id));
  query.bindValue(QStringLiteral(":mission_id"), text(record.mission_id));
  query.bindValue(QStringLiteral(":difficulty"), text(record.difficulty));
  query.bindValue(QStringLiteral(":kind"), Save::slot_kind_to_string(record.kind));
  query.bindValue(QStringLiteral(":play_time_seconds"), record.play_time_seconds);
  query.bindValue(QStringLiteral(":created_at"), record.created_at);
  query.bindValue(QStringLiteral(":updated_at"), record.updated_at);
  query.bindValue(QStringLiteral(":format_version"), Save::k_format_version);
  query.bindValue(QStringLiteral(":snapshot_version"), record.snapshot_version);
  query.bindValue(QStringLiteral(":compression"),
                  Save::compression_to_string(record.world.compression));
  query.bindValue(QStringLiteral(":world_raw_size"),
                  static_cast<qint64>(record.world.raw_size));
  query.bindValue(QStringLiteral(":world_raw_checksum"),
                  text(record.world.raw_checksum));
  query.bindValue(QStringLiteral(":world_blob_checksum"),
                  text(record.world.blob_checksum));
  query.bindValue(QStringLiteral(":metadata"),
                  QJsonDocument(record.metadata).toJson(QJsonDocument::Compact));
  query.bindValue(QStringLiteral(":world_state"), record.world.blob);
  query.bindValue(QStringLiteral(":screenshot"), record.screenshot);
}

auto upsert_slot(const QSqlDatabase& database,
                 const Save::Record& record,
                 QString* out_error) -> bool {
  QSqlQuery query(database);
  if (!prepare_upsert(query, out_error)) {
    return false;
  }
  bind_record(query, record);

  if (!query.exec()) {
    return fail(
        out_error,
        QCoreApplication::translate("SaveStorage", "Failed to persist save slot"),
        query.lastError());
  }
  return true;
}

auto select_slot_row(QSqlQuery& query,
                     const QString& slot_name,
                     QString* out_error) -> bool {
  query.prepare(QStringLiteral(
      "SELECT title, map_name, map_path, mode, campaign_id, mission_id, "
      "difficulty, kind, play_time_seconds, created_at, updated_at, "
      "compression, world_raw_size, world_raw_checksum, world_blob_checksum, "
      "metadata, world_state, screenshot, format_version, snapshot_version "
      "FROM saves WHERE slot_name = :slot_name"));
  query.bindValue(QStringLiteral(":slot_name"), slot_name);

  if (!query.exec()) {
    return fail(out_error,
                QCoreApplication::translate("SaveStorage", "Failed to read save slot"),
                query.lastError());
  }

  if (!query.next()) {
    if (out_error != nullptr) {
      *out_error =
          QCoreApplication::translate("SaveStorage", "Save slot '%1' not found")
              .arg(slot_name);
    }
    return false;
  }
  return true;
}

auto check_row_versions(const QSqlQuery& query,
                        const QString& slot_name,
                        QString* out_error) -> bool {
  const int format_version = query.value(18).toInt();
  if (format_version != Save::k_format_version) {
    if (out_error != nullptr) {
      *out_error =
          QCoreApplication::translate(
              "SaveStorage", "Save slot '%1' uses unsupported format version %2")
              .arg(slot_name)
              .arg(format_version);
    }
    return false;
  }

  const int snapshot_version = query.value(19).toInt();
  if (snapshot_version != Save::k_snapshot_version) {
    if (out_error != nullptr) {
      *out_error = QCoreApplication::translate(
                       "SaveStorage",
                       "'%1' was saved by a different version of Standard of Iron "
                       "and cannot be loaded by this one. It has been left alone.")
                       .arg(slot_name);
    }
    return false;
  }
  return true;
}

auto decode_record(const QSqlQuery& query,
                   const QString& slot_name,
                   Save::Record& out_record,
                   QString* out_error) -> bool {
  const int snapshot_version = query.value(19).toInt();
  Save::Record record;
  record.snapshot_version = snapshot_version;
  record.slot_name = slot_name;
  record.title = query.value(0).toString();
  record.map_name = query.value(1).toString();
  record.map_path = query.value(2).toString();
  record.mode = query.value(3).toString();
  record.campaign_id = query.value(4).toString();
  record.mission_id = query.value(5).toString();
  record.difficulty = query.value(6).toString();
  if (!Save::slot_kind_from_string(query.value(7).toString(), record.kind)) {
    record.kind = Save::SlotKind::Manual;
  }
  record.play_time_seconds = query.value(8).toDouble();
  record.created_at = query.value(9).toString();
  record.updated_at = query.value(10).toString();

  if (!Save::compression_from_string(query.value(11).toString(),
                                     record.world.compression)) {
    if (out_error != nullptr) {
      *out_error =
          QCoreApplication::translate(
              "SaveStorage", "Save slot '%1' uses an unknown compression format")
              .arg(slot_name);
    }
    return false;
  }

  record.world.raw_size = query.value(12).toLongLong();
  record.world.raw_checksum = query.value(13).toString();
  record.world.blob_checksum = query.value(14).toString();
  const auto metadata = QJsonDocument::fromJson(query.value(15).toByteArray());
  if (!metadata.isObject()) {
    if (out_error != nullptr) {
      *out_error = QCoreApplication::translate(
                       "SaveStorage", "Save '%1' has unreadable metadata.")
                       .arg(slot_name);
    }
    return false;
  }
  record.metadata = metadata.object();
  record.world.blob = query.value(16).toByteArray();
  record.screenshot = query.value(17).toByteArray();

  out_record = record;
  return true;
}

auto slot_summary(const QSqlQuery& query) -> QVariantMap {
  QVariantMap slot;
  slot.insert(QStringLiteral("slot_name"), query.value(0).toString());
  slot.insert(QStringLiteral("title"), query.value(1).toString());
  slot.insert(QStringLiteral("map_name"), query.value(2).toString());
  slot.insert(QStringLiteral("mode"), query.value(3).toString());
  slot.insert(QStringLiteral("campaign_id"), query.value(4).toString());
  slot.insert(QStringLiteral("mission_id"), query.value(5).toString());
  slot.insert(QStringLiteral("difficulty"), query.value(6).toString());
  slot.insert(QStringLiteral("kind"), query.value(7).toString());
  slot.insert(QStringLiteral("play_time_seconds"), query.value(8).toDouble());
  slot.insert(QStringLiteral("timestamp"), query.value(9).toString());
  slot.insert(QStringLiteral("uncompressed_size"), query.value(10).toLongLong());
  slot.insert(QStringLiteral("stored_size"), query.value(11).toLongLong());
  slot.insert(
      QStringLiteral("metadata"),
      QJsonDocument::fromJson(query.value(12).toByteArray()).object().toVariantMap());

  const QByteArray screenshot = query.value(13).toByteArray();
  slot.insert(QStringLiteral("thumbnail"),
              screenshot.isEmpty() ? QString()
                                   : QString::fromLatin1(screenshot.toBase64()));

  const int snapshot_version = query.value(14).toInt();
  slot.insert(QStringLiteral("snapshot_version"), snapshot_version);

  slot.insert(QStringLiteral("loadable"), snapshot_version == Save::k_snapshot_version);
  slot.insert(QStringLiteral("mission_id"), query.value(15).toString());
  slot.insert(QStringLiteral("created_at"), query.value(16).toString());
  return slot;
}

} // namespace

auto SaveStorage::prepare_slot_write(Save::Record& record,
                                     QString* out_error) const -> bool {
  if (const QString rejection = Save::slot_name_rejection(record.slot_name);
      !rejection.isEmpty() && record.kind == Save::SlotKind::Manual) {
    if (out_error != nullptr) {
      *out_error = rejection;
    }
    return false;
  }
  if (record.slot_name.trimmed().isEmpty()) {
    if (out_error != nullptr) {
      *out_error = QCoreApplication::translate(
          "SaveStorage", "Refusing to write a save with an empty slot name");
    }
    return false;
  }

  if (record.updated_at.isEmpty()) {
    record.updated_at = now_iso();
  }
  QSqlQuery current(m_database);
  current.prepare(QStringLiteral(
      "SELECT kind, created_at FROM saves WHERE slot_name = :slot_name"));
  current.bindValue(QStringLiteral(":slot_name"), record.slot_name);
  if (!current.exec() || (!current.next() && current.lastError().isValid())) {
    return fail(
        out_error,
        QCoreApplication::translate("SaveStorage", "Cannot check the save slot"),
        current.lastError());
  }
  if (!current.isValid()) {
    if (record.created_at.isEmpty()) {
      record.created_at = record.updated_at;
    }
    return true;
  }

  if (record.kind != Save::SlotKind::Manual &&
      current.value(0).toString() != Save::slot_kind_to_string(record.kind)) {
    if (out_error != nullptr) {
      *out_error = QCoreApplication::translate(
                       "SaveStorage",
                       "'%1' holds a save that was not written by this "
                       "rotation, so it will not be overwritten automatically. "
                       "Delete it from the Load menu to free the slot.")
                       .arg(record.slot_name);
    }
    return false;
  }
  record.created_at = current.value(1).toString();
  return true;
}

auto SaveStorage::write_slot(const Save::Record& record, QString* out_error) -> bool {
  if (!initialize(out_error)) {
    return false;
  }

  // Check ownership and verify the replacement in the same transaction. An
  // error at any point must leave the previous save and its preview intact.
  TransactionGuard transaction(m_database);
  Save::Record pending = record;
  if (!transaction.begin(out_error) || !prepare_slot_write(pending, out_error) ||
      !upsert_slot(m_database, pending, out_error) ||
      !read_back_matches(pending, out_error)) {
    return false;
  }
  return transaction.commit(out_error);
}

auto SaveStorage::read_back_matches(const Save::Record& record,
                                    QString* out_error) const -> bool {
  // Compare the exact values bound for the write. IS also matches a NULL
  // screenshot while a preview is still being captured.
  QSqlQuery query(m_database);
  query.prepare(QStringLiteral(
      "SELECT 1 FROM saves WHERE slot_name = :slot_name AND title = :title "
      "AND map_name = :map_name AND map_path = :map_path AND mode = :mode "
      "AND campaign_id = :campaign_id AND mission_id = :mission_id "
      "AND difficulty = :difficulty AND kind = :kind "
      "AND play_time_seconds = :play_time_seconds AND created_at = :created_at "
      "AND updated_at = :updated_at AND format_version = :format_version "
      "AND snapshot_version = :snapshot_version AND compression = :compression "
      "AND world_raw_size = :world_raw_size "
      "AND world_raw_checksum = :world_raw_checksum "
      "AND world_blob_checksum = :world_blob_checksum AND metadata = :metadata "
      "AND world_state = :world_state AND screenshot IS :screenshot"));
  bind_record(query, record);
  if (!query.exec() || (!query.next() && query.lastError().isValid())) {
    return fail(
        out_error,
        QCoreApplication::translate("SaveStorage", "Cannot verify the new save"),
        query.lastError());
  }
  if (!query.isValid()) {
    if (out_error != nullptr) {
      *out_error = QCoreApplication::translate(
          "SaveStorage",
          "The new save failed verification. The previous save was kept.");
    }
    return false;
  }
  return true;
}

auto SaveStorage::read_slot(const QString& slot_name,
                            Save::Record& out_record,
                            QString* out_error) const -> bool {
  if (!initialize(out_error)) {
    return false;
  }

  QSqlQuery query(m_database);
  if (!select_slot_row(query, slot_name, out_error)) {
    return false;
  }
  if (!check_row_versions(query, slot_name, out_error)) {
    return false;
  }
  return decode_record(query, slot_name, out_record, out_error);
}

auto SaveStorage::verify_slot(const QString& slot_name,
                              QString* out_error) const -> bool {
  Save::Record record;
  if (!read_slot(slot_name, record, out_error)) {
    return false;
  }

  QJsonDocument document;
  return Save::decode_world(record, document, out_error);
}

auto SaveStorage::slot_kind(const QString& slot_name,
                            Save::SlotKind& out_kind,
                            QString* out_error) const -> bool {
  if (!initialize(out_error)) {
    return false;
  }

  QSqlQuery query(m_database);
  query.prepare(
      QStringLiteral("SELECT kind FROM saves WHERE slot_name = :slot_name LIMIT 1"));
  query.bindValue(QStringLiteral(":slot_name"), slot_name);

  if (!query.exec() || !query.next()) {
    return false;
  }
  if (!Save::slot_kind_from_string(query.value(0).toString(), out_kind)) {
    out_kind = Save::SlotKind::Manual;
  }
  return true;
}

auto SaveStorage::list_slots(QString* out_error) const -> QVariantList {
  QVariantList result;
  if (!initialize(out_error)) {
    return result;
  }

  QSqlQuery query(m_database);
  if (!query.exec(QStringLiteral(
          "SELECT slot_name, title, map_name, mode, campaign_id, mission_id, "
          "difficulty, kind, play_time_seconds, updated_at, world_raw_size, "
          "length(world_state), metadata, screenshot, snapshot_version, "
          "mission_id, created_at "
          "FROM saves ORDER BY updated_at DESC, rowid DESC"))) {
    fail(out_error,
         QCoreApplication::translate("SaveStorage", "Failed to enumerate save slots"),
         query.lastError());
    return result;
  }

  while (query.next()) {
    result.append(slot_summary(query));
  }

  return result;
}

auto SaveStorage::slot_names_by_kind(Save::SlotKind kind,
                                     QString* out_error) const -> QStringList {
  QStringList result;
  if (!initialize(out_error)) {
    return result;
  }

  QSqlQuery query(m_database);
  query.prepare(QStringLiteral("SELECT slot_name FROM saves WHERE kind = :kind "
                               "ORDER BY updated_at ASC, rowid ASC"));
  query.bindValue(QStringLiteral(":kind"), Save::slot_kind_to_string(kind));

  if (!query.exec()) {
    fail(out_error,
         QCoreApplication::translate("SaveStorage", "Failed to enumerate save slots"),
         query.lastError());
    return result;
  }

  while (query.next()) {
    result.append(query.value(0).toString());
  }
  return result;
}

auto SaveStorage::slot_exists(const QString& slot_name,
                              QString* out_error) const -> bool {
  if (!initialize(out_error)) {
    return false;
  }

  QSqlQuery query(m_database);
  query.prepare(
      QStringLiteral("SELECT 1 FROM saves WHERE slot_name = :slot_name LIMIT 1"));
  query.bindValue(QStringLiteral(":slot_name"), slot_name);

  if (!query.exec()) {
    return fail(
        out_error,
        QCoreApplication::translate("SaveStorage", "Failed to look up save slot"),
        query.lastError());
  }
  return query.next();
}

auto SaveStorage::update_screenshot(const QString& slot_name,
                                    const QByteArray& screenshot,
                                    QString* out_error) -> bool {
  if (!initialize(out_error)) {
    return false;
  }

  TransactionGuard transaction(m_database);
  if (!transaction.begin(out_error)) {
    return false;
  }

  QSqlQuery query(m_database);
  query.prepare(QStringLiteral(
      "UPDATE saves SET screenshot = :screenshot WHERE slot_name = :slot_name"));
  query.bindValue(QStringLiteral(":screenshot"), screenshot);
  query.bindValue(QStringLiteral(":slot_name"), slot_name);

  if (!query.exec()) {
    fail(out_error,
         QCoreApplication::translate("SaveStorage", "Failed to store save preview"),
         query.lastError());
    transaction.rollback();
    return false;
  }

  if (query.numRowsAffected() == 0) {
    if (out_error != nullptr) {
      *out_error =
          QCoreApplication::translate("SaveStorage", "Save slot '%1' not found")
              .arg(slot_name);
    }
    transaction.rollback();
    return false;
  }

  return transaction.commit(out_error);
}

auto SaveStorage::delete_slot(const QString& slot_name, QString* out_error) -> bool {
  if (!initialize(out_error)) {
    return false;
  }

  TransactionGuard transaction(m_database);
  if (!transaction.begin(out_error)) {
    return false;
  }

  QSqlQuery query(m_database);
  query.prepare(QStringLiteral("DELETE FROM saves WHERE slot_name = :slot_name"));
  query.bindValue(QStringLiteral(":slot_name"), slot_name);

  if (!query.exec()) {
    fail(out_error,
         QCoreApplication::translate("SaveStorage", "Failed to delete save slot"),
         query.lastError());
    transaction.rollback();
    return false;
  }

  if (query.numRowsAffected() == 0) {
    if (out_error != nullptr) {
      *out_error =
          QCoreApplication::translate("SaveStorage", "Save slot '%1' not found")
              .arg(slot_name);
    }
    transaction.rollback();
    return false;
  }

  return transaction.commit(out_error);
}

} // namespace Game::Systems
