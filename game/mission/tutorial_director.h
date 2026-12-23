#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include <cstddef>
#include <mutex>
#include <vector>

namespace Game::Mission {

struct TutorialObservation {
  bool mission_running = false;
  bool victory = false;
  bool defeat = false;

  int selected_troop_count = 0;
  int selected_builder_count = 0;
  int selected_barracks_count = 0;
  int selected_building_count = 0;
  int selected_home_count = 0;
  int selected_civilian_count = 0;
  bool commander_selected = false;

  bool move_order_accepted = false;
  bool attack_order_accepted = false;
  bool hold_order_accepted = false;
  bool guard_order_accepted = false;
  bool patrol_order_accepted = false;
  bool gather_order_accepted = false;
  bool build_order_accepted = false;
  QString last_rejection_reason;

  int enemy_units_defeated = 0;
  // Living enemy squads near the camp; negative when there is no camp to measure from.
  int scouts_remaining = -1;
  int harvested_wood = 0;
  int harvested_stone = 0;
  int harvested_iron = 0;
  int wood = 0;
  int stone = 0;
  int iron = 0;

  int home_count = 0;
  int soldier_count = 0;
  int barracks_manpower = 0;
  bool production_in_progress = false;
  bool construction_preview_active = false;
  bool construction_preview_valid = true;

  bool aura_ready = false;
  bool aura_active = false;
  bool speed_changed = false;
  bool camera_used = false;
  bool objectives_opened = false;

  int waves_cleared = 0;
  bool wave_live = false;
  bool wave_pending = false;
  int enemy_commanders_alive = 0;
};

enum class TutorialFocusTarget {
  None,
  OwnTroops,
  Builders,
  EnemyScouts,
  Timber,
  StoneAndIron,
  Barracks,
  Commander,
  WaveEntry,
  EnemyCamp,
};

struct TutorialFocus {
  QStringList actions;
  QString region;
  TutorialFocusTarget target = TutorialFocusTarget::None;

  [[nodiscard]] auto operator==(const TutorialFocus& other) const -> bool {
    return actions == other.actions && region == other.region && target == other.target;
  }
};

enum class TutorialStepId {
  SelectTroops,
  MoveTroops,
  AttackScouts,
  GatherWood,
  GatherStoneAndIron,
  BuildHome,
  RecruitSoldier,
  AssembleArmy,
  DefendCamp,
  Stances,
  Commander,
  Camera,
  GameSpeed,
  Objectives,
  Assault,
};

inline constexpr int k_tutorial_scout_count = 2;
inline constexpr int k_tutorial_wood_target = 40;
inline constexpr int k_tutorial_stone_target = 35;
inline constexpr int k_tutorial_iron_target = 30;
inline constexpr int k_tutorial_army_size = 8;

class TutorialDirector : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool active READ active NOTIFY state_changed)
  Q_PROPERTY(bool finished READ finished NOTIFY state_changed)
  Q_PROPERTY(bool visible READ visible WRITE set_visible NOTIFY state_changed)
  Q_PROPERTY(int step_index READ step_index NOTIFY step_changed)
  Q_PROPERTY(int step_count READ step_count CONSTANT)
  Q_PROPERTY(QString step_id READ step_id NOTIFY step_changed)
  Q_PROPERTY(QString title READ title NOTIFY step_changed)
  Q_PROPERTY(QString body READ body NOTIFY step_changed)
  Q_PROPERTY(QString objective READ objective NOTIFY step_changed)
  Q_PROPERTY(QString objective_state READ objective_state NOTIFY state_changed)
  Q_PROPERTY(qreal progress READ progress NOTIFY state_changed)
  Q_PROPERTY(QString progress_text READ progress_text NOTIFY state_changed)
  Q_PROPERTY(QString hint READ hint NOTIFY state_changed)
  Q_PROPERTY(bool step_complete READ step_complete NOTIFY state_changed)
  Q_PROPERTY(QString completion_note READ completion_note NOTIFY state_changed)
  Q_PROPERTY(bool holds_mission_clock READ holds_mission_clock NOTIFY state_changed)
  Q_PROPERTY(QVariantList steps READ steps NOTIFY state_changed)
  Q_PROPERTY(QStringList focus_actions READ focus_actions NOTIFY state_changed)
  Q_PROPERTY(QString focus_region READ focus_region NOTIFY state_changed)
  Q_PROPERTY(QString focus_target READ focus_target NOTIFY state_changed)
  Q_PROPERTY(QVariantList focus_points READ focus_points NOTIFY focus_points_changed)
  Q_PROPERTY(bool has_focus_point READ has_focus_point NOTIFY focus_points_changed)

public:
  explicit TutorialDirector(QObject* parent = nullptr);

  void begin();
  void end();
  void advance(const TutorialObservation& observation, float real_dt);

  // The engine advances the tutorial on the simulation thread while it holds
  // the frame lock; the buttons call in from the GUI thread. Handing the
  // director that lock makes a click and the automatic advance take turns:
  // before, a Continue pressed as a finished step moved on by itself advanced
  // twice and skipped the next step unseen.
  void set_command_mutex(std::recursive_mutex* mutex) noexcept {
    m_command_mutex = mutex;
  }

  [[nodiscard]] auto serialize() const -> QJsonObject;
  void restore(const QJsonObject& state, int waves_cleared);

  Q_INVOKABLE void start();
  Q_INVOKABLE void skip_step();
  Q_INVOKABLE void replay_step();
  Q_INVOKABLE void continue_step();
  Q_INVOKABLE void restart();
  Q_INVOKABLE void stop();
  Q_INVOKABLE void set_visible(bool visible);
  Q_INVOKABLE void note_objectives_opened();

  [[nodiscard]] auto active() const -> bool { return m_active; }
  [[nodiscard]] auto finished() const -> bool { return m_finished; }
  [[nodiscard]] auto visible() const -> bool { return m_visible; }
  [[nodiscard]] auto step_index() const -> int { return static_cast<int>(m_index); }
  [[nodiscard]] static auto step_count() -> int;
  [[nodiscard]] auto step() const -> TutorialStepId;
  [[nodiscard]] auto step_id() const -> QString;
  [[nodiscard]] auto title() const -> QString;
  [[nodiscard]] auto body() const -> QString;
  [[nodiscard]] auto objective() const -> QString;
  [[nodiscard]] auto objective_state() const -> QString;
  [[nodiscard]] auto progress() const -> qreal { return m_progress; }
  [[nodiscard]] auto progress_text() const -> QString { return m_progress_text; }
  [[nodiscard]] auto hint() const -> QString { return m_hint; }
  [[nodiscard]] auto step_complete() const -> bool { return m_step_complete; }
  // What the finished step taught when the player got there another way, e.g.
  // scouts shot by troops firing on their own before any Attack order.
  [[nodiscard]] auto completion_note() const -> QString { return m_completion_note; }
  [[nodiscard]] auto holds_mission_clock() const -> bool;
  [[nodiscard]] auto steps() const -> QVariantList;
  [[nodiscard]] auto focus_actions() const -> QStringList { return m_focus.actions; }
  [[nodiscard]] auto focus_region() const -> QString { return m_focus.region; }
  [[nodiscard]] auto focus_target() const -> QString;
  [[nodiscard]] auto focus_target_id() const -> TutorialFocusTarget {
    return m_focus.target;
  }
  [[nodiscard]] auto focus_points() const -> QVariantList { return m_focus_points; }
  [[nodiscard]] auto has_focus_point() const -> bool {
    return !m_focus_points.isEmpty();
  }
  void set_focus_points(const QVariantList& points);

  [[nodiscard]] static auto step_id_name(TutorialStepId id) -> QString;
  [[nodiscard]] static auto step_title(TutorialStepId id) -> QString;
  [[nodiscard]] static auto step_body(TutorialStepId id) -> QString;
  [[nodiscard]] static auto step_objective(TutorialStepId id) -> QString;
  [[nodiscard]] static auto focus_target_name(TutorialFocusTarget target) -> QString;

signals:
  void start_requested();
  void state_changed();
  void step_changed();
  void step_completed(int index);
  void tutorial_finished();
  void focus_points_changed();

private:
  struct Baseline {
    int enemy_units_defeated = 0;
    int harvested_wood = 0;
    int harvested_stone = 0;
    int harvested_iron = 0;
    int home_count = 0;
    int soldier_count = 0;
    int waves_cleared = 0;
    bool aura_seen_ready = false;
    bool captured = false;
  };

  void enter_step(std::size_t index, bool from_replay);
  void mark_step_complete();
  void go_to_next_step();
  void finish_on_victory();
  [[nodiscard]] auto evaluate(const TutorialObservation& observation,
                              qreal& progress,
                              QString& progress_text) const -> bool;
  [[nodiscard]] auto hint_for(const TutorialObservation& observation) const -> QString;
  [[nodiscard]] auto
  focus_for(const TutorialObservation& observation) const -> TutorialFocus;
  void publish(qreal progress,
               const QString& progress_text,
               const QString& hint,
               const TutorialFocus& focus);

  [[nodiscard]] auto command_guard() const -> std::unique_lock<std::recursive_mutex>;

  std::recursive_mutex* m_command_mutex = nullptr;
  bool m_active = false;
  bool m_finished = false;
  bool m_visible = true;
  std::size_t m_index = 0;
  bool m_step_complete = false;
  float m_complete_timer = 0.0F;
  bool m_objectives_opened = false;
  Baseline m_baseline;
  std::vector<bool> m_done;
  qreal m_progress = -1.0;
  QString m_progress_text;
  QString m_hint;
  QString m_completion_note;
  bool m_attack_ordered = false;
  TutorialFocus m_focus;
  QVariantList m_focus_points;
};

} // namespace Game::Mission
