#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "app/commander/commander_control_controller.h"
#include "app/commander/commander_finale.h"
#include "app/commander/commander_finishing_blow.h"
#include "app/commander/commander_mode_coordinator.h"
#include "app/commander/rts_camera_bookmark.h"
#include "app/core/frame_snapshot.h"
#include "app/core/presentation_frame.h"
#include "game/command/commander_input.h"

namespace Engine::Core {
class Entity;
class CombatHitEvent;
} // namespace Engine::Core

namespace App::Core {
struct ClientContext;
class ClientHost;
class CommanderModeCoordinator;
} // namespace App::Core

namespace App::ViewModels {

class CameraViewModel;
class PlacementViewModel;

class CommanderViewModel : public QObject {
  Q_OBJECT

  Q_PROPERTY(QString control_mode READ control_mode NOTIFY control_mode_changed)
  Q_PROPERTY(QString game_mode READ game_mode NOTIFY game_mode_changed)
  Q_PROPERTY(bool available READ available NOTIFY available_changed)
  Q_PROPERTY(QString mode_state READ mode_state NOTIFY mode_state_changed)
  Q_PROPERTY(QString finale READ finale NOTIFY finale_changed)
  // True while the equipment panel owns the keyboard and the cursor. QML binds
  // to this rather than keeping its own copy, so the view can never disagree
  // with the commander about who has the input.
  Q_PROPERTY(bool equipment_open READ equipment_bag_open NOTIFY equipment_open_changed)

public:
  CommanderViewModel(const App::Core::ClientContext& context,
                     App::Core::ClientHost& host,
                     CameraViewModel& camera,
                     PlacementViewModel& placement,
                     QObject* parent = nullptr);
  ~CommanderViewModel() override;

  Q_INVOKABLE void toggle_mode();
  Q_INVOKABLE void enter_mode();
  void enter_mission_mode();
  [[nodiscard]] auto capture_view_state() const -> QJsonObject;
  void restore_view_state(const QJsonObject& state);
  Q_INVOKABLE void exit_mode();
  [[nodiscard]] auto control_mode() const -> QString;
  [[nodiscard]] auto game_mode() const -> QString;
  [[nodiscard]] auto mode_state() const -> QString;
  [[nodiscard]] auto available() const -> bool;
  [[nodiscard]] auto active() const -> bool {
    return m_control_mode == PlayerControlMode::Commander;
  }
  [[nodiscard]] auto rpg_mode() const -> bool { return m_game_mode == GameMode::Rpg; }

  [[nodiscard]] auto finale() const -> QString;
  [[nodiscard]] auto finale_active() const -> bool {
    return m_finale_kind.load(std::memory_order_acquire) != 0;
  }

  void conclude_for_outcome(const QString& victory_state);

  void controlled_commander_fell();

  void finish_finale();

  Q_INVOKABLE void key_down(int key, int modifiers = 0);
  Q_INVOKABLE void key_up(int key, int modifiers = 0);
  Q_INVOKABLE void release_input();
  Q_INVOKABLE void primary_action_down();
  Q_INVOKABLE void primary_action_up();
  Q_INVOKABLE void heavy_action();
  Q_INVOKABLE void secondary_action_down();
  Q_INVOKABLE void secondary_action_up();
  Q_INVOKABLE void mouse_move(qreal dx, qreal dy);
  Q_INVOKABLE void mouse_look_at(qreal sx, qreal sy, qreal center_sx, qreal center_sy);
  Q_INVOKABLE void center_mouse(qreal center_sx, qreal center_sy);
  Q_INVOKABLE void release_pointer();

  void aim_view_at_world(float x, float z);
  auto aim_view_at_nearest_enemy(float max_range, bool commanders_only) -> bool;

  Q_INVOKABLE void trigger_aura();
  Q_INVOKABLE void trigger_rally();
  Q_INVOKABLE void dodge();
  Q_INVOKABLE void jump();
  Q_INVOKABLE void cycle_lock_on();
  Q_INVOKABLE void toggle_lock_on();
  Q_INVOKABLE void switch_lock_target(int direction);
  Q_INVOKABLE [[nodiscard]] bool lock_active() const;
  Q_INVOKABLE void special_action();
  Q_INVOKABLE void vanguard_rush();
  Q_INVOKABLE void second_wind();
  // Shouted order to the squads around the commander: "follow", "charge",
  // "hold" or "advance". Returns how many squads heard it.
  Q_INVOKABLE int battle_order(const QString& order);
  // Calls a pace to the convoy: "walk", "halt" or "hurry". False if none hears.
  Q_INVOKABLE bool hail_wagons(const QString& pace);
  Q_INVOKABLE void toggle_camera_mode();
  Q_INVOKABLE void toggle_weapon_stance();
  // The equipment bag: opened and closed by the player, it lists the weapon he
  // carries for long range and the one for short range, and puts in his hand
  // the one he picks. Nothing else ever changes his weapon.
  Q_INVOKABLE void toggle_equipment_bag();
  Q_INVOKABLE void close_equipment_bag();
  [[nodiscard]] auto equipment_bag_open() const -> bool;
  Q_INVOKABLE void select_weapon(bool long_range);
  // Puts a weapon from the pack in the hand its family uses; what was there
  // goes into the pack in its place. Throws one down on the ground.
  Q_INVOKABLE void equip_item(const QString& key);
  Q_INVOKABLE void drop_item(const QString& key);
  Q_INVOKABLE void learn_skill(const QString& id);
  Q_INVOKABLE void buy_weapon(const QString& id);
  // Takes up the weapon lying nearest, within reach.
  Q_INVOKABLE void take_weapon();
  // Gets on the horse or the elephant beside him, or off the one he rides.
  Q_INVOKABLE void ride();

  Q_INVOKABLE void start_flag_rally();
  Q_INVOKABLE void confirm_flag_rally(qreal sx, qreal sy);
  Q_INVOKABLE void cancel_flag_rally();
  Q_INVOKABLE void begin_barracks_rally();
  Q_INVOKABLE void confirm_barracks_rally(qreal sx, qreal sy);
  Q_INVOKABLE void cancel_barracks_rally();

  Q_INVOKABLE [[nodiscard]] QVariantMap status() const;
  Q_INVOKABLE [[nodiscard]] QVariantList battle_marks() const;

  void publish_frame();

  [[nodiscard]] auto controlled_commander_id() const -> Engine::Core::EntityID {
    return m_controlled_commander_id;
  }
  [[nodiscard]] auto is_placing_rally() const -> bool;
  [[nodiscard]] auto rally_preview_position() const -> const std::optional<QVector3D>& {
    return m_rally_preview;
  }

  void update_rally_preview_at(qreal sx, qreal sy);
  void seed_barracks_rally_preview_from_selection();

  [[nodiscard]] auto find_local_commander() const -> Engine::Core::Entity*;
  [[nodiscard]] auto
  should_render_selected_entity(Engine::Core::EntityID id) const -> bool;

  void update_control_mode(float dt);
  void publish_commander_tick(float dt);
  void enable_film_trace() { m_control.set_presentation_trace_enabled(true); }
  [[nodiscard]] auto film_trace_sample() const -> QJsonObject;
  void sample_frame_intent();
  void update_camera_presentation(float dt);
  [[nodiscard]] auto frame_intent() const -> const CommanderFrameIntent& {
    return m_control.frame_intent();
  }
  [[nodiscard]] auto input_edges() const -> Game::Commander::CommanderInputTrace {
    return m_control.input_edges();
  }

  void restore_direct_control_if_ready();
  void apply_logged_actions();
  void leave_commander_mode();
  [[nodiscard]] auto follows_replay() const -> bool;
  [[nodiscard]] auto
  presented_pose() const -> std::optional<App::Core::PresentedCommanderPose>;
  // How fast the field runs in his hands, of its set speed.
  [[nodiscard]] auto time_effect_scale() const -> float;

  enum class HitRouting : std::uint8_t {
    Rts,
    Commander,
    Suppressed,
  };
  static constexpr float k_hit_tick_radius = 30.0F;
  [[nodiscard]] auto
  classify_hit(const Engine::Core::CombatHitEvent& event) const -> HitRouting;
  void reset_for_new_match();
  void notify_availability_changed() { emit available_changed(); }

signals:
  void control_mode_changed();

  void game_mode_changed();
  void mode_state_changed();
  void available_changed();
  void finale_changed();
  void equipment_open_changed();

  void active_camera_requested(Render::GL::Camera* camera);

  void rts_selection_restored();

private:
  enum class PlayerControlMode : std::uint8_t {
    Rts,
    Commander
  };
  enum class GameMode : std::uint8_t {
    Rts,
    Rpg
  };

  struct ModeSignalBatch {
    QString control_mode;
    QString game_mode;
    QString mode_state;
  };
  [[nodiscard]] auto capture_mode_signals() const -> ModeSignalBatch;

  auto begin_finale(App::Core::CommanderFinale::Kind kind) -> bool;
  void clear_finale();
  void announce_finale_change();
  void bookmark_rts_camera();
  void restore_rts_camera();
  void emit_mode_signal_changes(const ModeSignalBatch& before);

  [[nodiscard]] auto controlled_commander_entity() const -> Engine::Core::Entity*;
  void store_rts_selection();
  void select_controlled_commander();
  void restore_rts_selection();
  void reset_input();
  void release_input_for_rally();
  void enter_rts_runtime_mode();
  void enter_commander_runtime_mode();
  void cancel_active_placement();
  void seed_flag_rally_preview_from_view_center();
  [[nodiscard]] auto ignores_player_input() const -> bool;
  auto queue_action(Game::Command::CommanderAction action,
                    const QString& item_key = QString()) -> bool;
  void queue_panel_action(Game::Command::CommanderAction action, const QString& id);
  void apply_logged_action(const Game::Command::CommanderActionRecord& record);
  void release_for_rally();

  const App::Core::ClientContext& m_context;
  App::Core::ClientHost& m_host;
  CameraViewModel& m_camera;
  PlacementViewModel& m_placement;

  CommanderControlController m_control;
  std::unique_ptr<App::Core::CommanderModeCoordinator> m_mode;

  PlayerControlMode m_control_mode = PlayerControlMode::Rts;
  GameMode m_game_mode = GameMode::Rts;
  Engine::Core::EntityID m_controlled_commander_id = 0;
  std::vector<Engine::Core::EntityID> m_saved_rts_selection_ids;
  std::optional<bool> m_rts_follow_selection_snapshot;
  App::Core::RtsCameraBookmark m_rts_camera_bookmark;
  std::optional<QVector3D> m_rally_preview;

  struct CommanderFrame {
    QVariantMap status;
    QVariantList battle_marks;
  };
  App::Core::Published<CommanderFrame> m_frame;
  bool m_applying_logged_action = false;

  App::Core::CommanderFinale m_finale;
  std::atomic<int> m_finale_kind{0};
  std::atomic<bool> m_equipment_bag_open{false};
  // Where the view wants the cursor held, whatever the panel is doing. The
  // cursor is captured exactly when this is set and the panel is shut, and
  // reconcile_pointer() restores that every frame, so no sequence of opens and
  // closes can leave it released. Guarded by the frame lock.
  bool m_pointer_wanted = false;
  qreal m_pointer_center_sx = 0.0;
  qreal m_pointer_center_sy = 0.0;

  // The only writer of m_equipment_bag_open: every way into or out of the
  // panel passes through here, so its side effects cannot be skipped.
  void set_equipment_bag_open(bool open);
  void reconcile_pointer();
  // The newest weapon the player has seen in the open pack; anything taken
  // after it is marked new.
  std::atomic<std::uint32_t> m_seen_weapon_serial{0};
  std::atomic<std::uint32_t> m_newest_weapon_serial{0};
  bool m_finale_body_live = false;
  App::Core::CommanderEntryDive m_entry_dive;
  App::Core::CommanderFinishingBlow m_finishing_blow;
  bool m_skip_entry_dive = false;
  bool m_center_first_army_view = false;
  QJsonObject m_restored_view;

  void advance_finishing_blow(float dt);
  void show_entry_dive();
};

} // namespace App::ViewModels
