#include "arena_window.h"

#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWidget>

#include "arena_scenario.h"
#include "arena_viewport.h"
#include "building_panel.h"
#include "game/session/session_context.h"
#include "prop_panel.h"
#include "terrain_panel.h"
#include "unit_panel.h"

ArenaWindow::ArenaWindow(Game::Session::SessionContext& session, QWidget* parent)
    : QMainWindow(parent)
    , m_terrain_panel(new TerrainPanel())
    , m_unit_panel(new UnitPanel(session.nations()))
    , m_building_panel(new BuildingPanel(session.nations()))
    , m_prop_panel(new PropPanel()) {
  setWindowTitle("Standard of Iron Arena");

  auto* toolbar = addToolBar("Arena");
  toolbar->setMovable(false);
  toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
  auto* regenerate_action = toolbar->addAction(tr("Regenerate"));
  regenerate_action->setAutoRepeat(false);
  regenerate_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+R")));
  regenerate_action->setToolTip("Regenerate terrain (Ctrl+R)");
  toolbar->addSeparator();
  auto* pause_action = toolbar->addAction(tr("Pause"));
  pause_action->setAutoRepeat(false);
  pause_action->setCheckable(true);
  pause_action->setShortcut(QKeySequence(QStringLiteral("Space")));
  pause_action->setToolTip("Pause / resume simulation (Space)");
  toolbar->addSeparator();
  auto* reset_camera_action = toolbar->addAction(tr("Reset Camera"));
  reset_camera_action->setAutoRepeat(false);
  reset_camera_action->setShortcut(QKeySequence(QStringLiteral("Home")));
  reset_camera_action->setToolTip("Reset camera to default position (Home)");

  auto* quality = new QComboBox(toolbar);
  quality->setAccessibleName(tr("Graphics quality"));
  quality->addItems(
      {tr("Low"), tr("Medium"), tr("High · Full detail"), tr("Ultra · Full detail")});
  toolbar->addSeparator();
  toolbar->addWidget(quality);

  auto* central = new QWidget(this);
  auto* main_layout = new QHBoxLayout(central);
  main_layout->setContentsMargins(0, 0, 0, 0);
  main_layout->setSpacing(0);

  auto* splitter = new QSplitter(Qt::Horizontal, central);
  splitter->setChildrenCollapsible(false);

  m_viewport = new ArenaViewport(session, splitter);
  m_viewport->setMinimumSize(480, 400);
  splitter->addWidget(m_viewport);
  auto* controls = toolbar->addAction(tr("Controls · F1"));
  controls->setShortcut(QKeySequence(Qt::Key_F1));
  controls->setAutoRepeat(false);
  controls->setToolTip(tr("Show or hide keyboard and mouse controls"));
  connect(controls,
          &QAction::triggered,
          m_viewport,
          &ArenaViewport::toggle_controls_overlay);
  connect(quality, &QComboBox::currentIndexChanged, this, [this](int index) {
    m_viewport->set_sandbox_quality(static_cast<Render::GraphicsQuality>(index));
  });
  connect(m_viewport,
          &ArenaViewport::quality_changed,
          quality,
          [quality](Render::GraphicsQuality preset, bool scenario) {
            const QSignalBlocker guard(quality);
            quality->setCurrentIndex(static_cast<int>(preset));
            quality->setEnabled(!scenario);
            quality->setToolTip(scenario
                                    ? tr("This scenario controls graphics quality. "
                                         "Reset the arena to return to the sandbox.")
                                    : tr("Low and Medium simplify distant troops. Use "
                                         "High or Ultra to inspect full detail."));
          });
  m_viewport->set_sandbox_quality(Render::k_default_graphics_quality);
  auto* tab_widget = new QTabWidget(splitter);
  tab_widget->setMinimumWidth(340);
  tab_widget->setMaximumWidth(640);

  auto* terrain_scroll = new QScrollArea();
  terrain_scroll->setWidget(m_terrain_panel);
  terrain_scroll->setWidgetResizable(true);
  terrain_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  tab_widget->addTab(terrain_scroll, "Terrain");

  auto* unit_scroll = new QScrollArea();
  unit_scroll->setWidget(m_unit_panel);
  unit_scroll->setWidgetResizable(true);
  unit_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  tab_widget->addTab(unit_scroll, "Units");

  auto* building_scroll = new QScrollArea();
  building_scroll->setWidget(m_building_panel);
  building_scroll->setWidgetResizable(true);
  building_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  tab_widget->addTab(building_scroll, "Buildings");

  auto* prop_scroll = new QScrollArea();
  prop_scroll->setWidget(m_prop_panel);
  prop_scroll->setWidgetResizable(true);
  prop_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  tab_widget->addTab(prop_scroll, "Props");

  splitter->addWidget(tab_widget);
  splitter->setStretchFactor(0, 1);
  splitter->setStretchFactor(1, 0);
  splitter->setSizes({1160, 420});

  main_layout->addWidget(splitter);
  setCentralWidget(central);

  m_status_label = new QLabel(tr("Sandbox"), this);
  m_status_label->setTextFormat(Qt::PlainText);
  m_status_label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  statusBar()->addWidget(m_status_label, 1);
  auto* lighting = new QLabel(this);
  lighting->setTextFormat(Qt::PlainText);
  lighting->setProperty("status", "muted");
  statusBar()->addPermanentWidget(lighting);
  auto* playback = new QLabel(tr("Running"), this);
  statusBar()->addPermanentWidget(playback);

  // The clock also advances during scripted and continuous lighting. Keep the
  // full diagnostics available without making them the window's minimum width.
  const auto refresh_lighting = [this, lighting]() {
    lighting->setText(m_viewport->lighting_readout());
    lighting->setToolTip(m_viewport->lighting_summary());
  };
  refresh_lighting();
  connect(m_viewport, &ArenaViewport::lighting_changed, this, refresh_lighting);
  auto* clock = new QTimer(this);
  connect(clock, &QTimer::timeout, this, refresh_lighting);
  clock->start(500);

  connect(regenerate_action,
          &QAction::triggered,
          m_viewport,
          &ArenaViewport::regenerate_terrain);
  connect(reset_camera_action,
          &QAction::triggered,
          m_viewport,
          &ArenaViewport::reset_camera);
  connect(
      pause_action, &QAction::toggled, m_viewport, &ArenaViewport::pause_simulation);
  connect(
      m_viewport, &ArenaViewport::paused_changed, pause_action, &QAction::setChecked);
  connect(m_viewport,
          &ArenaViewport::paused_changed,
          m_unit_panel,
          &UnitPanel::set_animation_paused);
  connect(m_viewport,
          &ArenaViewport::paused_changed,
          this,
          [pause_action, playback, clock, refresh_lighting](bool paused) {
            pause_action->setText(paused ? tr("Resume") : tr("Pause"));
            playback->setText(paused ? tr("Paused") : tr("Running"));
            if (paused) {
              clock->stop();
              refresh_lighting();
            } else {
              clock->start();
            }
          });

  connect(m_terrain_panel,
          &TerrainPanel::seed_changed,
          m_viewport,
          &ArenaViewport::set_terrain_seed);
  connect(m_terrain_panel,
          &TerrainPanel::height_scale_changed,
          m_viewport,
          &ArenaViewport::set_terrain_height_scale);
  connect(m_terrain_panel,
          &TerrainPanel::octaves_changed,
          m_viewport,
          &ArenaViewport::set_terrain_octaves);
  connect(m_terrain_panel,
          &TerrainPanel::frequency_changed,
          m_viewport,
          &ArenaViewport::set_terrain_frequency);
  connect(m_terrain_panel,
          &TerrainPanel::regenerate_requested,
          m_viewport,
          &ArenaViewport::regenerate_terrain);
  connect(m_terrain_panel,
          &TerrainPanel::wireframe_toggled,
          m_viewport,
          &ArenaViewport::set_wireframe_enabled);
  connect(m_terrain_panel,
          &TerrainPanel::normals_toggled,
          m_viewport,
          &ArenaViewport::set_normals_overlay_enabled);
  connect(m_terrain_panel,
          &TerrainPanel::ground_type_changed,
          m_viewport,
          &ArenaViewport::set_ground_type);
  connect(m_terrain_panel,
          &TerrainPanel::rain_toggled,
          m_viewport,
          &ArenaViewport::set_rain_enabled);
  connect(m_terrain_panel,
          &TerrainPanel::rain_intensity_changed,
          m_viewport,
          &ArenaViewport::set_rain_intensity);
  connect(m_terrain_panel,
          &TerrainPanel::environment_time_changed,
          m_viewport,
          &ArenaViewport::set_environment_time);
  connect(m_terrain_panel,
          &TerrainPanel::lighting_profile_changed,
          m_viewport,
          &ArenaViewport::set_lighting_profile);
  connect(m_terrain_panel,
          &TerrainPanel::time_mode_changed,
          m_viewport,
          &ArenaViewport::set_time_mode);
  connect(m_terrain_panel,
          &TerrainPanel::day_length_changed,
          m_viewport,
          &ArenaViewport::set_day_length);

  connect(m_unit_panel,
          &UnitPanel::spawn_units_requested,
          m_viewport,
          &ArenaViewport::spawn_units);
  connect(m_unit_panel,
          &UnitPanel::clear_units_requested,
          m_viewport,
          &ArenaViewport::clear_units);
  connect(m_unit_panel,
          &UnitPanel::spawn_owner_selected,
          m_viewport,
          &ArenaViewport::set_spawn_owner);
  connect(m_unit_panel,
          &UnitPanel::nation_selected,
          m_viewport,
          &ArenaViewport::set_spawn_nation);
  connect(m_unit_panel,
          &UnitPanel::unit_type_selected,
          m_viewport,
          &ArenaViewport::set_spawn_unit_type);
  connect(m_unit_panel,
          &UnitPanel::spawn_individuals_per_unit_changed,
          m_viewport,
          &ArenaViewport::set_spawn_individuals_per_unit);
  connect(m_unit_panel,
          &UnitPanel::spawn_rider_visibility_changed,
          m_viewport,
          &ArenaViewport::set_spawn_rider_visible);
  connect(m_unit_panel,
          &UnitPanel::apply_visual_overrides_requested,
          m_viewport,
          &ArenaViewport::apply_visual_overrides_to_selection);
  connect(m_unit_panel,
          &UnitPanel::spawn_opposing_batch_requested,
          m_viewport,
          &ArenaViewport::spawn_opposing_batch);
  connect(m_unit_panel,
          &UnitPanel::spawn_mirror_match_requested,
          m_viewport,
          &ArenaViewport::spawn_mirror_match);
  connect(m_unit_panel,
          &UnitPanel::reset_arena_requested,
          m_viewport,
          &ArenaViewport::reset_arena);
  // Both the command line and the panel enter scenario mode through the
  // viewport. Keep the status in sync with its switch back to sandbox mode.
  connect(m_viewport,
          &ArenaViewport::quality_changed,
          this,
          [this](Render::GraphicsQuality, bool scenario) {
            if (!scenario) {
              set_status(tr("Sandbox"));
            } else if (const auto* report = m_viewport->active_scenario_report()) {
              set_status(tr("Scenario: %1").arg(report->scenario_id));
            }
          });
  connect(m_unit_panel,
          &UnitPanel::load_scenario_requested,
          this,
          [this](const QString& scenario_id) {
            m_viewport->load_scenario(scenario_id);
            const auto* report = m_viewport->active_scenario_report();
            if (report == nullptr || report->scenario_id != scenario_id) {
              set_status(tr("Could not start %1").arg(scenario_id), "error");
            }
          });
  connect(m_viewport,
          &ArenaViewport::scenario_issue_detected,
          this,
          [this](const QString& scenario_id, const QString& issue) {
            set_status(tr("FAIL %1: %2").arg(scenario_id, issue), "error");
          });
  connect(m_viewport,
          &ArenaViewport::scenario_finished,
          this,
          [this](const QString&, bool passed, const QString& summary) {
            set_status(summary, passed ? "success" : "error");
          });
  connect(m_unit_panel,
          &UnitPanel::animation_selected,
          m_viewport,
          &ArenaViewport::set_animation_name);
  connect(m_unit_panel,
          &UnitPanel::play_animation_requested,
          m_viewport,
          &ArenaViewport::play_selected_animation);
  connect(m_unit_panel,
          &UnitPanel::animation_paused_toggled,
          m_viewport,
          &ArenaViewport::pause_simulation);
  connect(m_unit_panel,
          &UnitPanel::move_selected_unit_requested,
          m_viewport,
          &ArenaViewport::move_selected_unit_forward);
  connect(m_unit_panel,
          &UnitPanel::movement_speed_changed,
          m_viewport,
          &ArenaViewport::set_movement_speed);
  connect(m_unit_panel,
          &UnitPanel::skeleton_debug_toggled,
          m_viewport,
          &ArenaViewport::set_skeleton_debug_enabled);
  connect(m_unit_panel,
          &UnitPanel::combat_debug_toggled,
          m_viewport,
          &ArenaViewport::set_combat_debug_enabled);
  connect(m_unit_panel,
          &UnitPanel::attack_scrub_toggled,
          m_viewport,
          &ArenaViewport::set_attack_scrub_enabled);
  connect(m_unit_panel,
          &UnitPanel::attack_scrub_phase_changed,
          m_viewport,
          &ArenaViewport::set_attack_scrub_phase);
  connect(m_viewport,
          &ArenaViewport::selection_summary_changed,
          m_unit_panel,
          &UnitPanel::set_selection_summary);

  connect(m_building_panel,
          &BuildingPanel::spawn_buildings_requested,
          m_viewport,
          &ArenaViewport::spawn_buildings);
  connect(m_building_panel,
          &BuildingPanel::clear_buildings_requested,
          m_viewport,
          &ArenaViewport::clear_buildings);
  connect(m_building_panel,
          &BuildingPanel::building_owner_selected,
          m_viewport,
          &ArenaViewport::set_spawn_building_owner);
  connect(m_building_panel,
          &BuildingPanel::building_nation_selected,
          m_viewport,
          &ArenaViewport::set_spawn_building_nation);
  connect(m_building_panel,
          &BuildingPanel::building_type_selected,
          m_viewport,
          &ArenaViewport::set_spawn_building_type);
  connect(m_viewport,
          &ArenaViewport::selection_summary_changed,
          m_building_panel,
          &BuildingPanel::set_selection_summary);

  connect(m_prop_panel,
          &PropPanel::world_prop_type_selected,
          m_viewport,
          &ArenaViewport::set_spawn_world_prop_type);
  connect(m_prop_panel,
          &PropPanel::world_prop_scale_changed,
          m_viewport,
          &ArenaViewport::set_spawn_world_prop_scale);
  connect(m_prop_panel,
          &PropPanel::world_prop_rotation_degrees_changed,
          m_viewport,
          &ArenaViewport::set_spawn_world_prop_rotation_degrees);
  connect(m_prop_panel,
          &PropPanel::fire_camp_intensity_changed,
          m_viewport,
          &ArenaViewport::set_spawn_fire_camp_intensity);
  connect(m_prop_panel,
          &PropPanel::fire_camp_radius_changed,
          m_viewport,
          &ArenaViewport::set_spawn_fire_camp_radius);
  connect(m_prop_panel,
          &PropPanel::spawn_world_prop_requested,
          m_viewport,
          &ArenaViewport::spawn_world_prop);
  connect(m_prop_panel,
          &PropPanel::clear_world_props_requested,
          m_viewport,
          &ArenaViewport::clear_world_props);
  connect(m_prop_panel,
          &PropPanel::clear_world_props_of_type_requested,
          m_viewport,
          &ArenaViewport::clear_world_props_of_type);

  m_viewport->set_spawn_owner(m_unit_panel->selected_owner_id());
  m_viewport->set_spawn_nation(m_unit_panel->selected_nation_id());
  m_viewport->set_spawn_unit_type(m_unit_panel->selected_unit_type_id());

  m_viewport->set_spawn_building_owner(m_building_panel->selected_owner_id());
  m_viewport->set_spawn_building_nation(m_building_panel->selected_nation_id());
  m_viewport->set_spawn_building_type(m_building_panel->selected_building_type_id());
  m_viewport->set_spawn_world_prop_type(m_prop_panel->selected_prop_type_id());
  m_viewport->set_spawn_world_prop_scale(m_prop_panel->selected_scale());
  m_viewport->set_spawn_world_prop_rotation_degrees(
      m_prop_panel->selected_rotation_degrees());
  m_viewport->set_spawn_fire_camp_intensity(
      m_prop_panel->selected_fire_camp_intensity());
  m_viewport->set_spawn_fire_camp_radius(m_prop_panel->selected_fire_camp_radius());
}

void ArenaWindow::set_status(const QString& text, const QString& status) {
  m_status_label->setText(text);
  m_status_label->setToolTip(text);
  m_status_label->setProperty("status", status);
  m_status_label->style()->unpolish(m_status_label);
  m_status_label->style()->polish(m_status_label);
}
