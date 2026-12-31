#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>

#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

#include "app/commander/commander_control_controller.h"
#include "app/commander/commander_finale.h"
#include "app/commander/commander_finishing_blow.h"
#include "app/commander/commander_hud.h"
#include "app/commander/commander_mode_coordinator.h"
#include "app/commander/rally_placement.h"
#include "app/commander/rts_camera_bookmark.h"
#include "app/core/presentation_frame.h"
#include "game/command/commander_input.h"

namespace Engine::Core {
class Entity;
class CombatHitEvent;
} // namespace Engine::Core

namespace App::Core {
struct ClientContext;
class ClientHost;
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
  [[nodiscard]] auto active() const -> bool { return m_mode.is_active(); }
  [[nodiscard]] auto rpg_mode() const -> bool { return active(); }

  [[nodiscard]] auto finale() const -> QString;
  [[nodiscard]] auto finale_active() const -> bool { return m_finale.active(); }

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
  // From here on a film places the camera; the one behind the commander stays away.
  void leave_camera_to_film() { m_film_has_camera = true; }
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

  // The commander led in person, or nobody while the player looks down on his army.
  [[nodiscard]] auto led_commander_id() const -> Engine::Core::EntityID {
    return active() ? m_controlled_commander_id : Engine::Core::NULL_ENTITY;
  }
  [[nodiscard]] auto controlled_commander_id() const -> Engine::Core::EntityID {
    return m_controlled_commander_id;
  }
  [[nodiscard]] auto is_placing_rally() const -> bool;
  [[nodiscard]] auto rally_preview_position() const -> const std::optional<QVector3D>& {
    return m_rally.preview();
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
  void emit_mode_signal_changes(App::Core::CommanderModeState before);
  void enter_mission_view(const QJsonObject& saved);
  void enter_view(const QJsonObject& saved, bool animate_entry);
  void restore_preferences(const QJsonObject& saved, float initial_yaw);
  void center_army_camera_on_commander();

  enum class InputPolicy : std::uint8_t {
    Press,
    Release,
    Movement,
    Ability
  };
  template <typename Apply>
  void dispatch_input(InputPolicy policy, Apply apply);

  template <typename Apply>
  void dispatch_view_action(Game::Command::CommanderAction action, Apply apply);
  void release_held_actions();
  void queue_world_action(Game::Command::CommanderAction action);

  auto begin_finale(App::Core::CommanderFinale::Kind kind) -> bool;
  void clear_finale();
  void announce_finale_change();
  void bookmark_rts_camera();
  void restore_rts_camera();

  [[nodiscard]] auto controlled_commander_entity() const -> Engine::Core::Entity*;
  void store_rts_selection();
  void select_controlled_commander();
  void restore_rts_selection();
  void enter_rts_runtime_mode();
  void cancel_active_placement();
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
  App::Core::CommanderModeCoordinator m_mode;
  App::Core::RallyPlacement m_rally;
  Engine::Core::EntityID m_controlled_commander_id = 0;
  std::vector<Engine::Core::EntityID> m_saved_rts_selection_ids;
  std::optional<bool> m_rts_follow_selection_snapshot;
  App::Core::RtsCameraBookmark m_rts_camera_bookmark;

  App::Core::CommanderHud m_hud;
  bool m_applying_logged_action = false;

  App::Core::CommanderFinale m_finale;
  std::atomic<bool> m_equipment_bag_open{false};
  // The requested centre survives a temporary hand-off to the equipment panel.
  std::optional<QPointF> m_pointer_center;

  // The only writer of m_equipment_bag_open: every way into or out of the
  // panel passes through here, so its side effects cannot be skipped.
  void set_equipment_bag_open(bool open);
  void reconcile_pointer();
  bool m_finale_body_live = false;
  bool m_film_has_camera = false;
  App::Core::CommanderEntryDive m_entry_dive;
  App::Core::CommanderFinishingBlow m_finishing_blow;

  void advance_finishing_blow(float dt);
  void show_entry_dive();
  void update_finale_camera(float dt);
};

} // namespace App::ViewModels
