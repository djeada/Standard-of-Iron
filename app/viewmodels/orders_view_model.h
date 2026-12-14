#pragma once

#include <QObject>
#include <QPointF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <chrono>
#include <cstdint>

#include "app/core/frame_snapshot.h"
#include "game/core/event_manager.h"

namespace App::Core {
struct ClientContext;
class ClientHost;
} // namespace App::Core

namespace App::ViewModels {

class CommanderViewModel;
class PlacementViewModel;

class OrdersViewModel : public QObject {
  Q_OBJECT

  Q_PROPERTY(
      QVariantMap context_intent READ context_intent NOTIFY context_intent_changed)

public:
  OrdersViewModel(const App::Core::ClientContext& context,
                  App::Core::ClientHost& host,
                  PlacementViewModel& placement,
                  CommanderViewModel& commander,
                  QObject* parent = nullptr);

  Q_INVOKABLE void on_click_select(qreal sx, qreal sy, bool additive = false);
  Q_INVOKABLE void
  on_area_selected(qreal x1, qreal y1, qreal x2, qreal y2, bool additive = false);
  Q_INVOKABLE void select_all_troops();
  Q_INVOKABLE int select_idle_builders();
  Q_INVOKABLE void select_unit_by_id(qulonglong unit_id);
  Q_INVOKABLE void select_by_type(const QString& unit_type);
  Q_INVOKABLE int assign_control_group(int group);
  Q_INVOKABLE bool recall_control_group(int group, bool additive = false);
  Q_INVOKABLE [[nodiscard]] QVariantList control_group_sizes() const;
  Q_INVOKABLE [[nodiscard]] int
  owned_building_count(const QString& building_type) const;
  Q_INVOKABLE bool focus_owned_building(const QString& building_type);
  // Selects the next of the player's production buildings (any that recruits,
  // trains or trades; only `building_type` when given) without moving the
  // camera. Returns how many such buildings the player owns.
  Q_INVOKABLE int cycle_production_building(const QString& building_type);
  Q_INVOKABLE bool look_at_army(int owner_id);

  void select_all_of_type(const QString& unit_type);
  Q_INVOKABLE void set_hover_at_screen(qreal sx, qreal sy);

  Q_INVOKABLE void on_map_clicked(qreal sx, qreal sy);
  Q_INVOKABLE void on_right_click(qreal sx, qreal sy);
  Q_INVOKABLE void on_right_double_click(qreal sx, qreal sy);
  Q_INVOKABLE [[nodiscard]] bool on_right_press(qreal sx, qreal sy);
  Q_INVOKABLE void on_right_move(qreal sx, qreal sy);
  Q_INVOKABLE void on_right_release(qreal sx, qreal sy);
  Q_INVOKABLE void on_right_drag_orient(qreal sx, qreal sy);

  Q_INVOKABLE void attack_at(qreal sx, qreal sy);
  Q_INVOKABLE void guard_at(qreal sx, qreal sy);
  Q_INVOKABLE void patrol_at(qreal sx, qreal sy);
  Q_INVOKABLE void deliver_civilians_at(qreal sx, qreal sy);
  Q_INVOKABLE void stop();
  Q_INVOKABLE void hold();
  Q_INVOKABLE void gate();
  Q_INVOKABLE void roll_stones();
  Q_INVOKABLE void cross_raft();
  Q_INVOKABLE void guard();
  Q_INVOKABLE void run();
  Q_INVOKABLE void heal();
  Q_INVOKABLE void build();

  Q_INVOKABLE [[nodiscard]] QVariantMap action_states() const;
  Q_INVOKABLE [[nodiscard]] QString command_mode() const;
  Q_INVOKABLE [[nodiscard]] QString toggle_state(const QString& mode) const;
  Q_INVOKABLE [[nodiscard]] QVariantMap mode_availability() const;
  Q_INVOKABLE [[nodiscard]] bool has_commandable_selection() const;

  void publish_frame();

  [[nodiscard]] auto context_intent() const -> QVariantMap { return m_context_intent; }
  void refresh_context_intent(qreal sx, qreal sy);
  void clear_context_intent();

signals:
  void context_intent_changed();

  void context_actions_changed();

public:
  void reset_gesture() { m_right_mouse.reset(); }

  void detach_from_events() { m_context_actions_subscription.unsubscribe(); }

  struct HoverStats {
    std::uint64_t evaluated = 0;
    std::uint64_t throttled = 0;
    std::uint64_t lock_busy = 0;
  };
  [[nodiscard]] auto hover_stats() const -> const HoverStats& { return m_hover_stats; }

  static constexpr std::chrono::milliseconds k_stationary_hover_refresh{100};

private:
  [[nodiscard]] auto action_enabled(const QString& action_id) const -> bool;

  App::Core::Published<App::Core::OrdersReadout> m_readout;
  Engine::Core::ScopedEventSubscription<Engine::Core::ContextActionsChangedEvent>
      m_context_actions_subscription;
  std::atomic<bool> m_context_actions_pending{false};
  mutable std::atomic<bool> m_action_states_stale{false};

  struct RightMouseGesture {
    QPointF press_position;
    bool active = false;
    bool dragged = false;
    bool suppress_release_click = false;
    bool double_click_handled = false;
    bool placement_was_active_on_press = false;
    bool started_formation_placement = false;

    void reset() { *this = RightMouseGesture{}; }
  };

  const App::Core::ClientContext& m_context;
  App::Core::ClientHost& m_host;
  PlacementViewModel& m_placement;
  CommanderViewModel& m_commander;
  RightMouseGesture m_right_mouse;
  QVariantMap m_context_intent;

  struct HoverEvaluation {
    qreal sx = -1.0;
    qreal sy = -1.0;
    std::chrono::steady_clock::time_point at{};
    bool valid = false;
  };
  HoverEvaluation m_last_hover;
  Engine::Core::EntityID m_last_focused_building{0};
  mutable QVariantMap m_last_action_states;
  mutable bool m_has_action_states = false;
  HoverStats m_hover_stats;
};

} // namespace App::ViewModels
