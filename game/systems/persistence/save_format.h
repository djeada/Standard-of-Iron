#pragma once

#include <QByteArray>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include "save/snapshot_contract.h"

namespace Game::Systems::Save {

inline constexpr int k_format_version = 1;
inline constexpr qint64 k_max_package_blob = 512LL * 1024LL * 1024LL;
inline constexpr qint64 k_max_package_size = 16 + 3 * k_max_package_blob;

inline constexpr int k_database_schema_version = 7;

inline constexpr int k_snapshot_version = Game::Save::k_snapshot_version;

enum class Compression {
  None,
  Zlib
};

enum class SlotKind {
  Manual,
  Quicksave,
  Autosave,
  Checkpoint
};

auto compression_to_string(Compression compression) -> QString;
auto compression_from_string(const QString& value, Compression& out) -> bool;

auto slot_kind_to_string(SlotKind kind) -> QString;
auto slot_kind_from_string(const QString& value, SlotKind& out) -> bool;

auto checksum_of(const QByteArray& bytes) -> QString;

inline constexpr const char* k_quicksave_slot_name = "quicksave";
inline constexpr const char* k_autosave_slot_prefix = "autosave_";
inline constexpr const char* k_barrow_checkpoint_slot = "Barrow Field (checkpoint)";

auto is_reserved_slot_name(const QString& slot_name) -> bool;

auto slot_name_rejection(const QString& slot_name) -> QString;

inline constexpr int k_max_slot_name_length = 64;

struct Payload {
  QByteArray blob;
  Compression compression = Compression::Zlib;
  qint64 raw_size = 0;
  QString raw_checksum;
  QString blob_checksum;

  [[nodiscard]] auto is_empty() const -> bool { return blob.isEmpty(); }
};

auto pack(const QByteArray& raw,
          Compression compression = Compression::Zlib) -> Payload;

auto unpack(const Payload& payload, QByteArray& out_raw, QString* out_error) -> bool;

auto verify_blob(const Payload& payload, QString* out_error) -> bool;

struct Record {
  QString slot_name;
  int snapshot_version = k_snapshot_version;
  QString title;
  QString map_name;
  QString map_path;
  QString mode;
  QString campaign_id;
  QString mission_id;
  QString difficulty;
  SlotKind kind = SlotKind::Manual;
  double play_time_seconds = 0.0;
  QString created_at;
  QString updated_at;
  QJsonObject metadata;
  Payload world;
  QByteArray screenshot;
};

// Use the same checks before storing a capture, importing, verifying or
// restoring a slot. Only the loader may replace a running match.
auto validate_world(const QJsonDocument& document,
                    const QJsonObject& metadata,
                    QString* out_error) -> bool;
auto decode_world(const Record& record,
                  QJsonDocument& document,
                  QString* out_error) -> bool;

auto encode_package(const Record& record) -> QByteArray;
auto decode_package(const QByteArray& bytes, Record& out, QString* out_error) -> bool;

auto package_file_suffix() -> QString;

inline constexpr int k_preview_width = 320;

auto encode_preview(const QImage& frame, int width = k_preview_width) -> QByteArray;

auto sanitize_file_stem(const QString& name) -> QString;

} // namespace Game::Systems::Save
