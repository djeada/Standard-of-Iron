#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

#include <optional>

#include "game/map/mission_context.h"
#include "game/map/mission_definition.h"

namespace Game::Mission {
struct MissionDefinition;
}

namespace Game::Systems {
class VictoryService;
class SaveLoadService;
} // namespace Game::Systems

class CampaignManager : public QObject {
  Q_OBJECT

public:
  explicit CampaignManager(QObject* parent = nullptr);

  void load_campaigns();
  void set_available_campaigns(const QVariantList& campaigns);
  void start_campaign_mission(const QString& mission_path,
                              int& selected_player_id,
                              const QString& difficulty = QString());

  [[nodiscard]] static auto resolve_mission_file(const QString& mission_id) -> QString;
  bool start_mission_file(const QString& file_path,
                          int& selected_player_id,
                          QString* out_error = nullptr,
                          const QString& difficulty = QString());
  [[nodiscard]] auto current_mission_completed() const -> bool;
  [[nodiscard]] auto best_endless_run() const -> int;
  void record_endless_run(int waves_held);
  void mark_current_mission_completed();
  void set_skirmish_context(const QString& map_path);

  void set_current_difficulty(const QString& difficulty);

  [[nodiscard]] QVariantList available_campaigns() const {
    return m_available_campaigns;
  }
  [[nodiscard]] QString current_campaign_id() const { return m_current_campaign_id; }
  [[nodiscard]] QString current_mission_id() const { return m_current_mission_id; }

  [[nodiscard]] bool campaign_completed() const { return m_campaign_completed; }
  [[nodiscard]] const std::optional<Game::Mission::MissionDefinition>&
  current_mission_definition() const {
    return m_current_mission_definition;
  }

  void
  configure_mission_victory_conditions(Game::Systems::VictoryService* victory_service,
                                       int local_owner_id);

  [[nodiscard]] const Game::Mission::MissionContext& current_mission_context() const {
    return m_current_mission_context;
  }

  void set_mission_context(const Game::Mission::MissionContext& context) {
    m_current_mission_context = context;
  }

  void restore_mission_context(const Game::Mission::MissionContext& context);

  void set_save_service(Game::Systems::SaveLoadService* service) {
    m_save_service = service;
  }

signals:
  void available_campaigns_changed();
  void current_campaign_changed();
  void current_mission_changed();

private:
  [[nodiscard]] auto save_service() const -> Game::Systems::SaveLoadService*;

  Game::Systems::SaveLoadService* m_save_service = nullptr;
  QVariantList m_available_campaigns;
  QString m_current_campaign_id;
  QString m_current_mission_id;
  bool m_campaign_completed = false;
  std::optional<Game::Mission::MissionDefinition> m_current_mission_definition;
  Game::Mission::MissionContext m_current_mission_context;
};
