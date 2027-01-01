#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <map>

#include "app/world/tactical_feedback.h"
#include "app/world/world_feedback.h"

namespace Engine::Core {
class CombatHitEvent;
class WorldFeedbackEvent;
} // namespace Engine::Core

namespace App::Core {
struct ClientContext;
class ClientHost;
} // namespace App::Core

namespace App::ViewModels {

class ActivityViewModel : public QObject {
  Q_OBJECT

  Q_PROPERTY(QVariantMap attack_target_hint READ attack_target_hint NOTIFY
                 attack_target_hint_changed)
  Q_PROPERTY(QVariantMap interaction_target_hint READ interaction_target_hint NOTIFY
                 interaction_target_hint_changed)
  Q_PROPERTY(
      QVariantMap inspect_target READ inspect_target NOTIFY focus_targets_changed)
  Q_PROPERTY(
      QVariantMap selection_target READ selection_target NOTIFY focus_targets_changed)
  // Whom the player is up against, see app/world/great_foe.h. Empty for nobody.
  Q_PROPERTY(QVariantMap great_foe READ great_foe NOTIFY great_foe_changed)

public:
  ActivityViewModel(const App::Core::ClientContext& context,
                    App::Core::ClientHost& host,
                    QObject* parent = nullptr);

  Q_INVOKABLE [[nodiscard]] QVariantMap unit(qulonglong unit_id) const;
  Q_INVOKABLE [[nodiscard]] QVariantMap selection_summary() const;
  Q_INVOKABLE [[nodiscard]] QVariantMap unit_profile(const QString& unit_type,
                                                     const QString& nation_id) const;

  Q_INVOKABLE void begin_repair_order();
  Q_INVOKABLE void confirm_repair_at(qreal sx, qreal sy);
  Q_INVOKABLE void begin_dismantle_order();
  Q_INVOKABLE void confirm_dismantle_at(qreal sx, qreal sy);

  Q_INVOKABLE void divide_selected_squads();
  Q_INVOKABLE void merge_selected_squads();

  Q_INVOKABLE void toggle_auto_gather(const QString& priority_product_type = {});
  Q_INVOKABLE void set_auto_gather(bool active,
                                   const QString& priority_product_type = {});

  Q_INVOKABLE void clear_inspect_target();
  Q_INVOKABLE [[nodiscard]] QVariantList pop_feedback_ticks();
  Q_INVOKABLE [[nodiscard]] QVariantMap tactical_frame() const;
  Q_INVOKABLE [[nodiscard]] QVariantList pop_player_feedback_events();

  [[nodiscard]] auto inspect_target() const -> QVariantMap { return m_inspect_target; }
  [[nodiscard]] auto selection_target() const -> QVariantMap {
    return m_selection_target;
  }
  void set_focus_targets(const QVariantMap& inspect, const QVariantMap& target);
  [[nodiscard]] auto great_foe() const -> QVariantMap { return m_great_foe; }
  void set_great_foe(const QVariantMap& foe);

  [[nodiscard]] auto attack_target_hint() const -> QVariantMap {
    return m_attack_target_hint;
  }
  void set_attack_target_hint(const QVariantMap& hint);
  [[nodiscard]] auto interaction_target_hint() const -> QVariantMap {
    return m_interaction_target_hint;
  }
  void set_interaction_target_hint(const QVariantMap& hint);

  void record_hit(const Engine::Core::CombatHitEvent& event,
                  App::Core::FeedbackStyle style);
  void record_world_feedback(const Engine::Core::WorldFeedbackEvent& event);
  void advance_feedback(float dt) { m_feedback.update(dt); }
  void clear_feedback();
  [[nodiscard]] auto advance_tactics(float dt,
                                     bool commander_mode) -> App::Core::Tactics::Notice;
  [[nodiscard]] auto death_time_scale() const -> float;

signals:
  void attack_target_hint_changed();
  void interaction_target_hint_changed();
  void focus_targets_changed();
  void great_foe_changed();

  void inspect_target_cleared();

private:
  const App::Core::ClientContext& m_context;
  App::Core::ClientHost& m_host;

  App::Core::WorldFeedbackStore m_feedback;

  struct RecentStrike {
    float hit = 0.0F;
    float flank = 0.0F;
  };
  std::map<Engine::Core::EntityID, RecentStrike> m_strikes;
  App::Core::Tactics::Announcer m_announcer;
  QVariantList m_marks;
  QString m_notice;
  float m_notice_left = 0.0F;
  float m_sample_time = 0.0F;
  float m_death_time_left = 0.0F;
  QVariantMap m_attack_target_hint;
  QVariantMap m_interaction_target_hint;
  QVariantMap m_inspect_target;
  QVariantMap m_selection_target;
  QVariantMap m_great_foe;
};

} // namespace App::ViewModels
