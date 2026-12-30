#pragma once

#include <QByteArray>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <optional>
#include <vector>

#include "save_format.h"

namespace Game::Campaign {
struct CampaignDefinition;
}

namespace Game::Systems {

struct CampaignTraining {
  int experience = 0;
  int learned_mask = 0;
};

// A weapon a campaign has won and keeps between missions.
struct CampaignWeapon {
  // Where it came from; unique within the campaign.
  QString key;
  // The weapon catalogue id.
  QString item;
  // The mission it was won in.
  QString mission_id;
  // "melee" or "ranged" when the commander ended his last mission holding it,
  // otherwise empty.
  QString equipped_slot;
};

struct CampaignAdvance {

  QString unlocked_mission_id;

  bool campaign_completed = false;

  bool newly_completed = false;

  // The highest difficulty this mission has been won on, as an index into the
  // difficulty presets (0 easy .. 3 very hard). Empty when no win ever recorded one.
  std::optional<int> best_difficulty_rank;

  // True when this win raised best_difficulty_rank.
  bool difficulty_improved = false;
};

class SaveStorage {
public:
  explicit SaveStorage(QString database_path);
  ~SaveStorage();

  SaveStorage(const SaveStorage&) = delete;
  auto operator=(const SaveStorage&) -> SaveStorage& = delete;

  auto initialize(QString* out_error = nullptr) const -> bool;

  auto write_slot(const Save::Record& record, QString* out_error = nullptr) -> bool;

  auto read_slot(const QString& slot_name,
                 Save::Record& out_record,
                 QString* out_error = nullptr) const -> bool;

  auto verify_slot(const QString& slot_name,
                   QString* out_error = nullptr) const -> bool;

  auto slot_kind(const QString& slot_name,
                 Save::SlotKind& out_kind,
                 QString* out_error = nullptr) const -> bool;

  auto list_slots(QString* out_error = nullptr) const -> QVariantList;

  auto slot_names_by_kind(Save::SlotKind kind,
                          QString* out_error = nullptr) const -> QStringList;

  auto slot_exists(const QString& slot_name,
                   QString* out_error = nullptr) const -> bool;

  auto update_screenshot(const QString& slot_name,
                         const QByteArray& screenshot,
                         QString* out_error = nullptr) -> bool;

  auto delete_slot(const QString& slot_name, QString* out_error = nullptr) -> bool;

  auto list_campaigns(QString* out_error = nullptr) -> QVariantList;
  auto get_campaign_progress(const QString& campaign_id,
                             QString* out_error = nullptr) const -> QVariantMap;

  auto mark_campaign_completed(const QString& campaign_id,
                               QString* out_error = nullptr) -> bool;

  auto save_mission_result(const QString& mission_id,
                           const QString& mode,
                           const QString& campaign_id,
                           bool completed,
                           const QString& result,
                           const QString& difficulty,
                           float completion_time,
                           QString* out_error = nullptr) -> bool;

  auto get_mission_progress(const QString& mission_id,
                            QString* out_error = nullptr) const -> QVariantMap;

  // The most waves held in one endless run of a mission. A shorter run changes nothing.
  auto record_endless_run(const QString& mission_id,
                          int waves_held,
                          QString* out_error = nullptr) -> bool;
  [[nodiscard]] auto best_endless_run(const QString& mission_id) const -> int;

  auto
  get_campaign_mission_progress(const QString& campaign_id,
                                QString* out_error = nullptr) const -> QVariantList;

  // difficulty_rank is the preset index the mission was won on; leave it empty when it
  // is not known. A win never lowers a rank that was already recorded.
  auto complete_campaign_mission(const QString& campaign_id,
                                 const QString& mission_id,
                                 QString* out_error = nullptr,
                                 std::optional<int> difficulty_rank = std::nullopt)
      -> std::optional<CampaignAdvance>;

  // The campaign's weapons, oldest first.
  auto load_campaign_armoury(const QString& campaign_id, QString* out_error = nullptr)
      const -> std::vector<CampaignWeapon>;

  // An unplayed campaign starts with no training. Only a read error returns nullopt.
  auto load_campaign_training(const QString& campaign_id, QString* out_error = nullptr)
      const -> std::optional<CampaignTraining>;

  // Adds weapons to the campaign's armoury and records which ones the
  // commander is holding. A key the armoury already has keeps the weapon it
  // was first banked with, so a mission won twice adds nothing and changes
  // nothing. `held` lists every armoury key whose slot should change; an empty
  // slot puts the weapon back in the pack. `dropped` lists keys the player
  // threw away, which the armoury forgets. Training is banked with the weapons,
  // keeping whichever victory earned more experience, then more skills.
  auto bank_campaign_weapons(const QString& campaign_id,
                             const std::vector<CampaignWeapon>& won,
                             const std::vector<CampaignWeapon>& held,
                             QString* out_error = nullptr,
                             const QStringList& dropped = {},
                             CampaignTraining training = {}) -> bool;

  auto
  ensure_campaign_missions_in_db(const Game::Campaign::CampaignDefinition& campaign,
                                 QString* out_error = nullptr) -> bool;

  [[nodiscard]] auto health_error() const -> QString { return m_health_error; }

  [[nodiscard]] auto quarantined_path() const -> QString { return m_quarantined_path; }

private:
  auto open(QString* out_error) const -> bool;
  auto ensure_schema(QString* out_error) const -> bool;
  auto create_schema(QString* out_error) const -> bool;
  auto create_fresh_schema(QString* out_error) const -> bool;
  auto stamp_schema_version(QString* out_error) const -> bool;
  auto migrate_schema(int from_version, QString* out_error) const -> bool;
  // An unavailable check (nullopt) must never be treated as evidence of corruption.
  [[nodiscard]] auto schema_shape_matches(int version, QString* out_error) const
      -> std::optional<bool>;
  [[nodiscard]] auto database_is_empty(QString* out_error) const -> std::optional<bool>;
  [[nodiscard]] auto passes_integrity_check(QString* out_reason) const
      -> std::optional<bool>;
  [[nodiscard]] auto is_memory_database() const -> bool;
  auto quarantine_and_recreate(const QString& reason, QString* out_error) const -> bool;
  auto backup_before_migration(int from_version, QString* out_error) const -> bool;
  auto read_back_matches(const Save::Record& record, QString* out_error) const -> bool;
  auto prepare_slot_write(Save::Record& record, QString* out_error) const -> bool;
  auto read_schema_version(int& version, QString* out_error) const -> bool;
  auto move_database_aside(const QString& reason, QString* out_error) const -> bool;
  void close_connection() const;

  QString m_database_path;
  QString m_connection_name;
  mutable bool m_initialized = false;
  mutable QSqlDatabase m_database;
  mutable QString m_health_error;
  mutable QString m_quarantined_path;
};

} // namespace Game::Systems
