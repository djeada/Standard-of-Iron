#pragma once

#include <QImage>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <optional>

#include "app/core/client_context.h"
#include "game/map/map_catalog.h"

namespace App::ViewModels {

class MatchSetupViewModel : public QObject {
  Q_OBJECT

  Q_PROPERTY(QVariantList player_maps READ player_maps NOTIFY player_maps_changed)
  Q_PROPERTY(
      bool player_maps_loading READ player_maps_loading NOTIFY player_maps_changed)
  Q_PROPERTY(QVariantList maps READ maps NOTIFY maps_changed)
  Q_PROPERTY(QVariantList nations READ nations CONSTANT)
  Q_PROPERTY(QVariantList campaigns READ campaigns NOTIFY campaigns_changed)
  Q_PROPERTY(QVariantList missions READ missions NOTIFY missions_changed)
  Q_PROPERTY(bool campaign_completed READ campaign_completed NOTIFY campaigns_changed)
  Q_PROPERTY(bool is_mission_match READ is_mission_match NOTIFY current_mission_changed)
  Q_PROPERTY(bool can_restart READ can_restart NOTIFY can_restart_changed)
  Q_PROPERTY(bool battle_skirmish READ battle_skirmish NOTIFY skirmish_rules_changed)
  Q_PROPERTY(QString skirmish_mode READ skirmish_mode NOTIFY skirmish_rules_changed)
  Q_PROPERTY(
      bool checkpoint_income READ checkpoint_income NOTIFY skirmish_rules_changed)
  Q_PROPERTY(bool can_swap_bases READ can_swap_bases NOTIFY skirmish_rules_changed)
  Q_PROPERTY(int starting_gold READ starting_gold WRITE set_starting_gold NOTIFY
                 starting_gold_changed)
  Q_PROPERTY(QVariantList difficulty_presets READ difficulty_presets CONSTANT)
  Q_PROPERTY(QString preferred_difficulty READ preferred_difficulty WRITE
                 set_preferred_difficulty NOTIFY preferred_difficulty_changed)
  Q_PROPERTY(
      QString active_difficulty READ active_difficulty NOTIFY current_mission_changed)
  Q_PROPERTY(QObject* replay READ replay CONSTANT)
  Q_PROPERTY(QObject* multiplayer READ multiplayer CONSTANT)

public:
  MatchSetupViewModel(const App::Core::ClientContext& context,
                      App::Core::ClientHost& host,
                      QObject* parent = nullptr);

  // Watching a recording is one more way to start a match.
  [[nodiscard]] auto replay() const -> QObject* { return m_replay; }
  void set_replay(QObject* replay) { m_replay = replay; }
  [[nodiscard]] auto multiplayer() const -> QObject* { return m_multiplayer; }
  void set_multiplayer(QObject* multiplayer) { m_multiplayer = multiplayer; }

  Q_INVOKABLE void refresh_maps();
  Q_INVOKABLE void refresh_player_maps();
  [[nodiscard]] auto player_maps() const -> QVariantList {
    return m_player_catalog.maps();
  }
  [[nodiscard]] auto player_maps_loading() const -> bool {
    return m_player_catalog.isLoading();
  }
  Q_INVOKABLE bool open_map_editor();
  Q_INVOKABLE [[nodiscard]] QVariantMap save_generated_map(const QVariantMap& map);
  Q_INVOKABLE [[nodiscard]] QVariantList maps() const { return m_maps; }
  [[nodiscard]] auto nations() const -> QVariantList;
  Q_INVOKABLE [[nodiscard]] QVariantList
  commanders_for_nation(const QString& nation_id) const;
  Q_INVOKABLE [[nodiscard]] QImage
  map_preview(const QString& map_path, const QVariantList& player_configs) const;

  Q_INVOKABLE [[nodiscard]] QVariantList map_bases(const QString& map_path) const;

  [[nodiscard]] auto starting_gold() const -> int;
  void set_starting_gold(int gold);

  [[nodiscard]] auto difficulty_presets() const -> QVariantList;
  [[nodiscard]] auto preferred_difficulty() const -> QString;
  void set_preferred_difficulty(const QString& difficulty);
  [[nodiscard]] auto active_difficulty() const -> QString;
  Q_INVOKABLE [[nodiscard]] QString
  normalize_difficulty(const QString& difficulty) const;
  Q_INVOKABLE [[nodiscard]] QVariantMap
  difficulty_preset(const QString& difficulty) const;

  Q_INVOKABLE void load_campaigns();
  Q_INVOKABLE void load_missions();
  [[nodiscard]] auto missions() const -> QVariantList;
  [[nodiscard]] auto campaigns() const -> QVariantList;
  [[nodiscard]] auto campaign_completed() const -> bool;

  [[nodiscard]] auto is_mission_match() const -> bool;
  Q_INVOKABLE [[nodiscard]] double elapsed_match_seconds() const;
  Q_INVOKABLE void mark_current_mission_completed();
  Q_INVOKABLE [[nodiscard]] QVariantMap current_mission_objectives() const;
  Q_INVOKABLE [[nodiscard]] QVariantMap
  mission_definition(const QString& mission_id) const;

  Q_INVOKABLE void start_skirmish(const QString& map_path,
                                  const QVariantList& player_configs = QVariantList(),
                                  const QVariantMap& options = {});
  Q_INVOKABLE bool start_observed_skirmish(const QString& map_path,
                                           bool record_replay = false,
                                           bool record_view = false);
  // The command-line way to play a skirmish: the first slot is the human, every other
  // slot is a computer, and the two sides are split the way an observed match splits
  // them.
  Q_INVOKABLE bool start_quick_skirmish(const QString& map_path);
  [[nodiscard]] auto
  build_observer_player_configs(const QString& map_path,
                                bool seat_human = false) const -> QVariantList;

  Q_INVOKABLE void start_campaign_mission(const QString& mission_path,
                                          const QString& difficulty = QString(),
                                          bool remember_preference = true,
                                          bool record_replay = false,
                                          bool record_view = false);
  Q_INVOKABLE void start_mission_file(const QString& file_path,
                                      const QString& difficulty = QString(),
                                      bool remember_preference = true,
                                      bool record_replay = false,
                                      bool record_view = false);
  void start_tutorial();

  // The launch of the battle being fought, which a restart repeats. A battle shared
  // with others has none.
  [[nodiscard]] auto
  current_launch() const -> const std::optional<App::Core::MatchLaunch>& {
    return m_current_launch;
  }
  void set_current_launch(std::optional<App::Core::MatchLaunch> launch);
  [[nodiscard]] auto can_restart() const -> bool {
    return m_current_launch.has_value();
  }
  [[nodiscard]] auto battle_skirmish() const -> bool {
    return m_current_launch && m_current_launch->kind == QStringLiteral("skirmish") &&
           !m_current_launch->economy_only;
  }
  [[nodiscard]] auto skirmish_mode() const -> QString;
  [[nodiscard]] auto checkpoint_income() const -> bool;
  Q_INVOKABLE [[nodiscard]] QVariantMap checkpoint_status() const;
  [[nodiscard]] auto can_swap_bases() const -> bool;
  Q_INVOKABLE bool prepare_swapped_rematch();
  Q_INVOKABLE bool restart_current_match();
  Q_INVOKABLE void abandon_current_match() { emit abandon_requested(); }

  void notify_current_mission_changed() { emit current_mission_changed(); }
  void notify_campaigns_changed() { emit campaigns_changed(); }

signals:
  void maps_changed();
  void player_maps_changed();
  void campaigns_changed();
  void missions_changed();
  void current_mission_changed();
  void starting_gold_changed();
  void can_restart_changed();
  void skirmish_rules_changed();
  void preferred_difficulty_changed();

  void launch_requested(const App::Core::MatchLaunch& launch);
  void abandon_requested();

  void failed(const QString& message);

private:
  void launch_current_mission(const QString& kind,
                              const QString& reference,
                              bool record_replay,
                              bool record_view);

  const App::Core::ClientContext& m_context;
  App::Core::ClientHost& m_host;
  QObject* m_replay = nullptr;
  QObject* m_multiplayer = nullptr;
  QVariantList m_maps;
  Game::Map::MapCatalog m_player_catalog;
  QVariantList m_missions;
  std::optional<App::Core::MatchLaunch> m_current_launch;
};

} // namespace App::ViewModels
