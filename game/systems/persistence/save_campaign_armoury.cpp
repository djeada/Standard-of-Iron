#include <QCoreApplication>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

#include <bit>
#include <optional>
#include <vector>

#include "save_sql.h"
#include "save_storage.h"

namespace Game::Systems {

namespace {

using SaveSql::fail;
using SaveSql::TransactionGuard;

// Two saves can spend the same point differently. Keep one valid build intact.
auto improves(CampaignTraining next, CampaignTraining banked) -> bool {
  if (next.experience != banked.experience) {
    return next.experience > banked.experience;
  }
  return std::popcount(static_cast<unsigned>(next.learned_mask)) >
         std::popcount(static_cast<unsigned>(banked.learned_mask));
}

} // namespace

auto SaveStorage::load_campaign_training(const QString& campaign_id, QString* out_error)
    const -> std::optional<CampaignTraining> {
  if (campaign_id.isEmpty() || !initialize(out_error)) {
    return std::nullopt;
  }
  QSqlQuery query(m_database);
  query.prepare(QStringLiteral("SELECT experience, learned_mask FROM campaign_training "
                               "WHERE campaign_id = :campaign_id"));
  query.bindValue(QStringLiteral(":campaign_id"), campaign_id);
  if (!query.exec()) {
    fail(
        out_error,
        QCoreApplication::translate("SaveStorage", "Failed to read commander training"),
        query.lastError());
    return std::nullopt;
  }
  if (!query.next()) {
    return CampaignTraining{};
  }
  return CampaignTraining{.experience = query.value(0).toInt(),
                          .learned_mask = query.value(1).toInt()};
}

auto SaveStorage::load_campaign_armoury(const QString& campaign_id, QString* out_error)
    const -> std::vector<CampaignWeapon> {
  std::vector<CampaignWeapon> weapons;
  if (campaign_id.isEmpty() || !initialize(out_error)) {
    return weapons;
  }
  QSqlQuery query(m_database);
  query.prepare(QStringLiteral(
      "SELECT item_key, item_id, mission_id, equipped_slot FROM campaign_armoury "
      "WHERE campaign_id = :campaign_id ORDER BY acquired_order ASC, item_key ASC"));
  query.bindValue(QStringLiteral(":campaign_id"), campaign_id);
  if (!query.exec()) {
    fail(out_error,
         QCoreApplication::translate("SaveStorage",
                                     "Failed to read the campaign armoury"),
         query.lastError());
    return weapons;
  }
  while (query.next()) {
    weapons.push_back({.key = query.value(0).toString(),
                       .item = query.value(1).toString(),
                       .mission_id = query.value(2).toString(),
                       .equipped_slot = query.value(3).toString()});
  }
  return weapons;
}

auto SaveStorage::bank_campaign_weapons(const QString& campaign_id,
                                        const std::vector<CampaignWeapon>& won,
                                        const std::vector<CampaignWeapon>& held,
                                        QString* out_error,
                                        const QStringList& dropped,
                                        CampaignTraining training) -> bool {
  if (campaign_id.isEmpty()) {
    return false;
  }
  if (!initialize(out_error)) {
    return false;
  }
  TransactionGuard transaction(m_database);
  if (!transaction.begin(out_error)) {
    return false;
  }

  if (training.experience > 0) {
    const auto banked = load_campaign_training(campaign_id, out_error);
    if (!banked) {
      return false;
    }
    if (improves(training, *banked)) {
      QSqlQuery update(m_database);
      update.prepare(QStringLiteral(
          "INSERT INTO campaign_training (campaign_id, experience, learned_mask) "
          "VALUES (:campaign_id, :experience, :learned_mask) "
          "ON CONFLICT(campaign_id) DO UPDATE SET "
          "experience = excluded.experience, learned_mask = excluded.learned_mask"));
      update.bindValue(QStringLiteral(":campaign_id"), campaign_id);
      update.bindValue(QStringLiteral(":experience"), training.experience);
      update.bindValue(QStringLiteral(":learned_mask"), training.learned_mask);
      if (!update.exec()) {
        return fail(out_error,
                    QCoreApplication::translate("SaveStorage",
                                                "Failed to bank commander training"),
                    update.lastError());
      }
    }
  }

  int next_order = 0;
  {
    QSqlQuery highest(m_database);
    highest.prepare(
        QStringLiteral("SELECT COALESCE(MAX(acquired_order), 0) FROM campaign_armoury "
                       "WHERE campaign_id = :campaign_id"));
    highest.bindValue(QStringLiteral(":campaign_id"), campaign_id);
    if (!highest.exec() || !highest.next()) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage",
                                       "Failed to read the campaign armoury"),
           highest.lastError());
      transaction.rollback();
      return false;
    }
    next_order = highest.value(0).toInt() + 1;
  }

  for (const auto& weapon : won) {
    if (weapon.key.isEmpty() || weapon.item.isEmpty()) {
      continue;
    }
    // A key already banked is left exactly as it is: the first win of a weapon
    // is the one that counts.
    QSqlQuery insert(m_database);
    insert.prepare(QStringLiteral(
        "INSERT INTO campaign_armoury (campaign_id, item_key, item_id, mission_id, "
        "equipped_slot, acquired_order) VALUES (:campaign_id, :item_key, :item_id, "
        ":mission_id, '', :acquired_order) "
        "ON CONFLICT(campaign_id, item_key) DO NOTHING"));
    insert.bindValue(QStringLiteral(":campaign_id"), campaign_id);
    insert.bindValue(QStringLiteral(":item_key"), weapon.key);
    insert.bindValue(QStringLiteral(":item_id"), weapon.item);
    insert.bindValue(QStringLiteral(":mission_id"), weapon.mission_id);
    insert.bindValue(QStringLiteral(":acquired_order"), next_order);
    if (!insert.exec()) {
      fail(out_error,
           QCoreApplication::translate(
               "SaveStorage", "Failed to bank a weapon in the campaign armoury"),
           insert.lastError());
      transaction.rollback();
      return false;
    }
    if (insert.numRowsAffected() > 0) {
      ++next_order;
    }
  }

  for (const auto& weapon : held) {
    QSqlQuery update(m_database);
    update.prepare(
        QStringLiteral("UPDATE campaign_armoury SET equipped_slot = :equipped_slot "
                       "WHERE campaign_id = :campaign_id AND item_key = :item_key"));
    update.bindValue(QStringLiteral(":equipped_slot"), weapon.equipped_slot);
    update.bindValue(QStringLiteral(":campaign_id"), campaign_id);
    update.bindValue(QStringLiteral(":item_key"), weapon.key);
    if (!update.exec()) {
      fail(out_error,
           QCoreApplication::translate("SaveStorage",
                                       "Failed to record the commander's loadout"),
           update.lastError());
      transaction.rollback();
      return false;
    }
  }

  for (const auto& key : dropped) {
    QSqlQuery forget(m_database);
    forget.prepare(QStringLiteral("DELETE FROM campaign_armoury WHERE campaign_id = "
                                  ":campaign_id AND item_key = :item_key"));
    forget.bindValue(QStringLiteral(":campaign_id"), campaign_id);
    forget.bindValue(QStringLiteral(":item_key"), key);
    if (!forget.exec()) {
      fail(out_error,
           QCoreApplication::translate(
               "SaveStorage", "Failed to remove a weapon from the campaign armoury"),
           forget.lastError());
      transaction.rollback();
      return false;
    }
  }

  return transaction.commit(out_error);
}

} // namespace Game::Systems
