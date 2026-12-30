#pragma once

#include <QLabel>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QTimer>
#include <QWidget>

#include <memory>

#include "battlefield_problems.h"
#include "command_palette.h"
#include "map_canvas.h"
#include "map_data.h"
#include "mission_data.h"
#include "mission_panel.h"
#include "recovery_store.h"
#include "tool_panel.h"

class QComboBox;
class QDockWidget;
class QProcess;
class QProgressBar;
class QScrollArea;
class QStackedWidget;
class QTabWidget;
class QTemporaryDir;
class QTextBrowser;
class QToolBar;
class QToolButton;

namespace MapEditor {

class GeneratorPanel;
class CampaignWorkspace;
class ProblemsPanel;
class ObjectsPanel;
class WalkabilityPanel;
struct BattlefieldProblem;
namespace Playtest {
class Launcher;
}
class CommandPalette;

class EditorWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit EditorWindow(QWidget* parent = nullptr);
  ~EditorWindow() override;

  enum class Workspace {
    Campaign,
    Battlefield,
    Mission
  };

  bool load_file(const QString& file_path);
  auto open_campaign(const QString& path = {}) -> CampaignWorkspace*;
  void set_workspace(Workspace workspace);
  [[nodiscard]] auto workspace() const -> Workspace { return m_workspace; }
  void open_command_palette();
  void select_sidebar_tab(const QString& title);
  void show_painted_preview() { m_canvas->set_world_view(true); }
  // Crash recovery (#1649): keep a copy of unsaved work in the per-user
  // recovery folder. main() switches it on; tests and screenshots leave it off.
  void enable_recovery();
  // Offers back work an editor that died left behind; true if any was restored.
  auto offer_recovery() -> bool;
  // Opens the Battlefield Problems dock and checks the map now (#1646).
  void show_problems();
  // Opens the Battlefield Objects explorer with the search focused (#1651).
  void show_objects();

private slots:
  void new_map();
  void new_mission();
  void open_map();
  void save_map();
  void save_map_as();
  void export_player_map();
  void show_player_guide();
  void resize_map();
  void edit_biome();
  void undo();
  void redo();
  void on_tool_selected(ToolType tool);
  void on_tool_cleared();
  void on_element_double_clicked(int element_type, int index);
  void on_modified_changed(bool modified);
  void on_undo_redo_changed();
  void update_dimensions_label();
  void on_selection_changed(int element_type, int index);
  void update_selection_info();
  void refresh_json_preview();
  void on_mission_map_path_changed(const QString& map_path);
  void validate_mission();
  void check_road_network();
  void launch_mission_game();
  void launch_mission_arena();
  void playtest();
  void playtest_as();

private:
  void setup_ui();
  void setup_playtest();
  void setup_problems();
  void run_placement_audit();
  void finish_placement_audit(int document_revision);
  void setup_objects();
  auto build_walkability_panel(QWidget* parent) -> QWidget*;
  void check_route_between_selection();
  void run_problem_checks();
  void go_to_problem(const BattlefieldProblem& problem);
  void watch_campaign_for_recovery();
  void write_recovery_snapshot();
  void retire_recovery_snapshot();
  auto restore_recovery_snapshot(const Recovery::Snapshot& snapshot,
                                 QString* out_error) -> bool;
  void start_playtest(bool choose_side);
  auto build_viewport(QWidget* parent) -> QWidget*;
  auto build_inspector(QWidget* parent) -> QWidget*;
  auto build_workspace_bar() -> QWidget*;
  void refresh_workspace_bar();
  void refresh_campaign_context();
  void ensure_campaign();
  void ensure_campaign_context_world();
  void open_battlefield_from_campaign(const QString& map_path,
                                      const QString& mission_id,
                                      const QString& site_id);
  [[nodiscard]] auto palette_entries() -> QVector<PaletteEntry>;
  void setup_menus();
  void reset_to_new_map();
  void update_window_title();
  void show_action_feedback(const QString& message, bool success = true);
  void show_load_failure(const QString& file_path, const QString& error_message);
  void show_save_failure(const QString& file_path, const QString& error_message);
  [[nodiscard]] QString default_map_dialog_path(const QString& fallback_name) const;
  [[nodiscard]] static QString load_last_dialog_directory();
  static void remember_dialog_directory(const QString& file_path);
  bool save_map_to_path(const QString& file_path, bool update_current_path);
  bool save_mission_to_path(const QString& file_path, bool update_current_path);
  bool save_battlefield_or_mission(bool save_as = false);
  bool load_linked_map(const QString& authored_path, QString* out_error = nullptr);
  [[nodiscard]] QString resolve_authored_path(const QString& authored_path) const;
  [[nodiscard]] QString repository_root() const;
  [[nodiscard]] QString tool_executable(const QString& name) const;
  bool validate_current_mission(bool show_success);
  void set_mission_mode(bool enabled);
  bool maybe_save();
  void closeEvent(QCloseEvent* event) override;
  void refresh_status_label();
  void refresh_preview_state();
  void schedule_json_preview();
  [[nodiscard]] bool json_preview_active() const;

  MapData* m_map_data = nullptr;
  MissionData* m_mission_data = nullptr;
  MapCanvas* m_canvas = nullptr;
  ToolPanel* m_tool_panel = nullptr;
  MissionPanel* m_mission_panel = nullptr;
  GeneratorPanel* m_generator_panel = nullptr;
  CampaignWorkspace* m_campaign = nullptr;
  CommandPalette* m_palette = nullptr;
  Playtest::Launcher* m_playtest = nullptr;
  int m_playtest_player = 0;
  std::unique_ptr<Recovery::Session> m_recovery;
  QTimer* m_recovery_timer = nullptr;
  bool m_campaign_recovery_watched = false;
  bool m_recovery_warned = false;
  ProblemsPanel* m_problems_panel = nullptr;
  QDockWidget* m_problems_dock = nullptr;
  QAction* m_problems_action = nullptr;
  QTimer* m_problems_timer = nullptr;
  QProcess* m_placement_process = nullptr;
  std::unique_ptr<QTemporaryDir> m_placement_dir;
  QVector<BattlefieldProblem> m_placement_problems;
  int m_document_revision = 0;
  bool m_problems_open_before_campaign = false;
  ObjectsPanel* m_objects_panel = nullptr;
  QDockWidget* m_objects_dock = nullptr;
  QAction* m_objects_action = nullptr;
  bool m_objects_open_before_campaign = false;
  QAction* m_walkability_action = nullptr;
  QAction* m_inspect_path_action = nullptr;
  WalkabilityPanel* m_walkability_panel = nullptr;
  QStackedWidget* m_stack = nullptr;
  QWidget* m_battlefield_page = nullptr;
  QToolBar* m_main_toolbar = nullptr;
  QToolButton* m_campaign_tab = nullptr;
  QToolButton* m_battlefield_tab = nullptr;
  QToolButton* m_mission_tab = nullptr;
  QLabel* m_breadcrumb = nullptr;
  QToolButton* m_problem_badge = nullptr;
  QTextBrowser* m_campaign_context = nullptr;
  QString m_context_site;
  bool m_context_dirty = true;
  QAction* m_save_action = nullptr;
  QString m_anchor_site;
  Workspace m_workspace = Workspace::Battlefield;
  QTabWidget* m_sidebar_tabs = nullptr;
  QScrollArea* m_mission_scroll = nullptr;
  QScrollArea* m_environment_scroll = nullptr;
  QStackedWidget* m_details_stack = nullptr;
  QComboBox* m_details_picker = nullptr;
  QLabel* m_feedback_label = nullptr;
  QLabel* m_view_hint = nullptr;
  QLabel* m_preview_label = nullptr;
  QProgressBar* m_preview_progress = nullptr;
  QToolButton* m_painted_button = nullptr;
  QToolButton* m_blueprint_button = nullptr;
  QToolButton* m_layers_button = nullptr;
  QLabel* m_inspector_title = nullptr;
  QLabel* m_inspector_detail = nullptr;
  QToolButton* m_edit_properties_button = nullptr;
  QToolButton* m_frame_button = nullptr;
  QLabel* m_inspector_hint = nullptr;
  QLabel* m_dimensions_label = nullptr;
  QLabel* m_zoom_label = nullptr;
  QLabel* m_cursor_label = nullptr;
  QPlainTextEdit* m_json_preview = nullptr;
  QTimer m_json_preview_timer;
  bool m_json_preview_dirty = true;
  QString m_current_file_path;
  QString m_linked_map_file_path;
  QString m_canvas_hint;
  bool m_mission_mode = false;

  QAction* m_undo_action = nullptr;
  QAction* m_redo_action = nullptr;
  QList<QAction*> m_battlefield_edit_actions;
  QList<QAction*> m_battlefield_view_actions;
};

} // namespace MapEditor
