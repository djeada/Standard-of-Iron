#pragma once

#include <QElapsedTimer>
#include <QOpenGLWidget>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "app/commander/commander_finishing_blow.h"
#include "arena_casting.h"
#include "arena_feedback.h"
#include "arena_presentation_clock.h"
#include "arena_scenario.h"
#include "arena_weather.h"
#include "game/core/component_combat.h"
#include "game/map/bridge_geometry.h"
#include "game/map/ground_type.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_features.h"
#include "game/systems/attack_range.h"
#include "game/systems/nation_id.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "promo_camera_export.h"
#include "promo_spec.h"
#include "render/frame/mist_volume.h"

class QOpenGLShaderProgram;
class QOpenGLVertexArrayObject;

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Session {
class SelectionService;
class SessionContext;
} // namespace Game::Session

namespace Game::Systems {
class CameraService;
class PickingService;
class UndeadAwakeningSystem;
} // namespace Game::Systems

namespace Game::Units {
class Unit;
class UnitFactoryRegistry;
} // namespace Game::Units

namespace Arena {
class ArenaScenarioRunner;
struct ArenaScenarioReport;
} // namespace Arena

namespace Render::Profiling {
class FrameContinuityAnalyzer;
}

namespace Render::GL {
class Renderer;
class DrawResources;
class Camera;
class TerrainSceneProxy;
class TerrainSurfaceManager;
class TerrainFeatureManager;
class TerrainScatterManager;
class FogRenderer;
class MapBoundaryFogRenderer;
class AmbientFogRenderer;
class RainRenderer;
} // namespace Render::GL

class QMouseEvent;
class QKeyEvent;
class QWheelEvent;
class QPainter;
class QPointF;
class QFocusEvent;
class QImage;
class QOpenGLFramebufferObject;
class CommanderControlController;

class ArenaViewport : public QOpenGLWidget {
  Q_OBJECT

public:
  explicit ArenaViewport(Game::Session::SessionContext& session,
                         QWidget* parent = nullptr);
  ~ArenaViewport() override;

public:
  void set_scenario_distance_scale(float scale) { m_scenario_distance_scale = scale; }

  void set_scenario_tilt_override(std::optional<float> degrees) {
    m_scenario_tilt_override = degrees;
  }
  void set_scenario_yaw_offset(float degrees) { m_scenario_yaw_offset = degrees; }
  void set_graphics_quality_override(Render::GraphicsQuality quality) {
    m_graphics_quality_override = quality;
  }
  [[nodiscard]] auto
  graphics_quality_override() const -> std::optional<Render::GraphicsQuality> {
    return m_graphics_quality_override;
  }
  [[nodiscard]] auto has_graphics_quality_override() const -> bool {
    return m_graphics_quality_override.has_value();
  }

public slots:
  void toggle_controls_overlay() {
    m_controls_overlay_visible = !m_controls_overlay_visible;
    update();
  }
  void regenerate_terrain();
  void set_sandbox_quality(Render::GraphicsQuality quality);
  void set_terrain_seed(int seed);
  void set_terrain_height_scale(float value);
  void set_terrain_octaves(int value);
  void set_terrain_frequency(float value);
  void set_wireframe_enabled(bool enabled);
  void set_normals_overlay_enabled(bool enabled);
  void set_ground_type(const QString& ground_type);
  void set_rain_enabled(bool enabled);
  void set_rain_intensity(float intensity);
  void set_time_of_day(Game::Map::TimeOfDay time_of_day);
  void set_environment_time(float hour);

  void set_environment_hour_override(float hour);
  void set_lighting_profile(const QString& profile);
  void set_time_mode(const QString& mode);
  void set_day_length(float seconds);

  [[nodiscard]] auto time_of_day() const noexcept -> Game::Map::TimeOfDay {
    return m_time_of_day;
  }
  [[nodiscard]] auto lighting_readout() const -> QString;
  [[nodiscard]] auto lighting_summary() const -> QString;
  [[nodiscard]] auto active_lighting() const -> Game::Map::EnvironmentLightingState;

  void set_spawn_owner(int owner_id);
  void set_spawn_nation(const QString& nation_id);
  void set_spawn_unit_type(const QString& unit_type);
  void set_spawn_individuals_per_unit(int count);
  void set_spawn_rider_visible(bool visible);
  void spawn_unit();
  void spawn_units(int count);
  void spawn_opposing_batch(int count);
  void spawn_mirror_match(int count);
  void clear_units();

  void set_spawn_building_owner(int owner_id);
  void set_spawn_building_nation(const QString& nation_id);
  void set_spawn_building_type(const QString& building_type);
  void spawn_buildings(int count);
  void clear_buildings();
  void set_spawn_world_prop_type(const QString& prop_type);
  void set_spawn_world_prop_scale(float value);
  void set_spawn_world_prop_rotation_degrees(float value);
  void set_spawn_fire_camp_intensity(float value);
  void set_spawn_fire_camp_radius(float value);
  void spawn_world_prop();
  void clear_world_props();
  void clear_world_props_of_type();
  void reset_arena();
  void load_scenario(const QString& scenario_id);

  void
  apply_environment_definition(const Game::Map::EnvironmentDefinition& environment);

  [[nodiscard]] auto environment_snapshot() const -> Arena::ArenaEnvironmentSnapshot;

  void set_terrain_review_content_enabled(bool enabled);

  void set_terrain_review_live(bool live);

  void set_clean_capture(bool enabled) { m_clean_capture = enabled; }

  void set_prewarm_unit_templates(bool enabled) { m_prewarm_unit_templates = enabled; }
  void set_force_animation_diagnostics(bool enabled) {
    m_force_animation_diagnostics = enabled;
  }

  void set_capture_orbit_speed(float degrees_per_second) {
    m_capture_orbit_speed = degrees_per_second;
  }
  [[nodiscard]] auto load_terrain_review_map(const QString& map_path,
                                             QString* error = nullptr) -> bool;
  void set_terrain_review_overview_camera();
  void set_terrain_review_gameplay_camera();

  void arm_terrain_review_orbit(float distance_scale = 1.0F, float tilt_deg = 0.0F);
  [[nodiscard]] auto
  terrain_review_definition() const -> const Game::Map::MapDefinition*;
  void apply_visual_overrides_to_selection();
  void set_animation_name(const QString& animation_name);
  void play_selected_animation();
  void play_idle_animation();
  void play_walk_animation();
  void play_attack_animation();
  void play_death_animation();
  void move_selected_unit_forward();
  void set_movement_speed(float speed);
  void set_skeleton_debug_enabled(bool enabled);
  void set_combat_debug_enabled(bool enabled);
  void set_attack_scrub_enabled(bool enabled);
  void set_attack_scrub_phase(float phase);

  void pause_simulation(bool paused);
  void reset_camera();
  void apply_scenario_camera_projection(float distance);

  [[nodiscard]] auto rpg_interactive_active() const -> bool {
    return m_rpg_interactive;
  }
  auto enter_rpg_interactive_control(Engine::Core::EntityID entity_id = 0) -> bool;
  void exit_rpg_interactive_control();

  void set_fog_of_war_enabled(bool enabled);
  [[nodiscard]] auto fog_of_war_enabled() const -> bool { return m_fog_of_war_enabled; }

  void set_batch_fixed_step(float seconds);
  void set_batch_presentation_fps(int fps);

  void set_frozen_animation_time(std::optional<float> seconds) {
    m_frozen_animation_time = seconds;
  }
  void set_scenario_duration_override(float seconds);

public:
  void set_promo_mode(bool enabled);
  void set_capture_gameplay_ui(bool enabled, bool all_owners = false);
  void paint_capture_gameplay_ui(QImage& frame) const;
  void set_capture_resolution(int width, int height);
  void set_capture_sink(std::function<void(const QImage&)> sink);
  void set_capture_active(bool active);
  void set_batch_render_suppressed(bool suppressed);
  [[nodiscard]] auto ai_activity_summary() const -> QString;

  [[nodiscard]] auto casting_snapshot() const -> Arena::ArenaCastingSnapshot;
  [[nodiscard]] auto world() const -> Engine::Core::World* { return m_world.get(); }

  [[nodiscard]] auto rpg_commander_id() const -> Engine::Core::EntityID {
    return m_rpg_commander_id;
  }
  [[nodiscard]] auto session() -> Game::Session::SessionContext& { return m_session; }
  void set_frame_hook(std::function<void(float)> hook);

  void set_flame_card(bool enabled, float speed = 1.0F, float intensity = 1.0F);
  void set_cinematic_view(const QVector3D& target,
                          float distance,
                          float pitch_degrees,
                          float yaw_degrees,
                          float fov_degrees,
                          float roll_degrees);
  void clear_cinematic_view();
  void set_cinematic_eye(const QVector3D& eye,
                         const QVector3D& target,
                         float fov_degrees,
                         float roll_degrees);
  void set_cinematic_lens(float near_plane,
                          float ground_clearance,
                          bool street_level = false);
  void set_promo_lighting(const Arena::Promo::LightingOverride& lighting);
  [[nodiscard]] auto terrain_height_at(float x, float z) const -> float;

  void set_capture_stabilization(float seconds);

  [[nodiscard]] auto scenario_elapsed_seconds() const -> float;
  [[nodiscard]] auto
  scenario_group_center(const QString& group) const -> std::optional<QVector3D>;
  [[nodiscard]] auto scenario_center_of_mass() const -> std::optional<QVector3D>;
  [[nodiscard]] auto
  scenario_battle_center(int owner_filter,
                         float engagement_radius) const -> std::optional<QVector3D>;
  [[nodiscard]] auto
  scenario_army_center(int owner, float home_radius) const -> std::optional<QVector3D>;

  [[nodiscard]] auto rpg_commander_status() const -> QVariantMap;
  // The driven commander's blows and the health on both sides, or empty.
  [[nodiscard]] auto duel_sample() const -> QJsonObject;

  [[nodiscard]] auto project_to_capture(const QVector3D& world,
                                        const QSize& frame_size,
                                        QPointF& out) const -> bool;

  struct CinematicState {
    bool view_valid{false};
    bool eye_valid{false};
    QVector3D target;
    QVector3D eye;
    float distance{16.0F};
    float pitch{18.0F};
    float yaw{40.0F};
    float fov{40.0F};
    float roll{0.0F};
    float near_plane{0.0F};
    float ground_clearance{-1.0F};
    bool street_level{false};
  };
  [[nodiscard]] auto cinematic_state() const -> CinematicState;
  void set_cinematic_state(const CinematicState& state);

  struct CaptureVariant {
    int width{0};
    int height{0};
    CinematicState lens;
    std::function<void(const QImage&)> sink;
  };
  void set_capture_variants(std::vector<CaptureVariant> variants);
  void set_capture_variant_lens(std::size_t index, const CinematicState& lens);

  [[nodiscard]] auto capture_camera() const -> const Arena::Promo::CameraSample& {
    return m_capture_camera;
  }
  [[nodiscard]] auto scenario_group_samples(const Arena::Promo::GroupExport& selection)
      const -> std::vector<Arena::Promo::GroupSample>;
  [[nodiscard]] auto terrain_half_extent() const -> float;

public:
  [[nodiscard]] auto
  attack_range_rings() const -> const std::vector<Game::Systems::AttackRangeRing>& {
    return m_attack_range_rings;
  }

  [[nodiscard]] auto active_scenario_finished() const -> bool;

  [[nodiscard]] auto scenario_map_path() const -> const QString& {
    return m_scenario_map_path;
  }
  [[nodiscard]] auto
  active_scenario_report() const -> const Arena::ArenaScenarioReport*;

  [[nodiscard]] auto
  active_scenario_events() const -> std::vector<Arena::ArenaScenarioEvent>;

  [[nodiscard]] auto scenario_weather_state() const -> const Arena::ArenaWeatherState& {
    return m_weather_state;
  }
  [[nodiscard]] auto
  applied_mist_volumes() const -> const std::vector<Render::MistVolume>& {
    return m_applied_mist;
  }
  [[nodiscard]] auto write_scenario_artifacts(const QString& directory,
                                              QString* error = nullptr) const -> bool;

signals:
  void paused_changed(bool paused);
  void quality_changed(Render::GraphicsQuality quality, bool scenario);
  void selection_summary_changed(const QString& summary);
  void scenario_issue_detected(const QString& scenario_id,
                               const QString& issue_summary);
  void
  scenario_finished(const QString& scenario_id, bool passed, const QString& summary);
  void frame_rendered();
  void lighting_changed(const QString& summary);

protected:
  void initializeGL() override;
  void resizeGL(int width, int height) override;
  void paintGL() override;

  auto focusNextPrevChild(bool next) -> bool override;
  bool event(QEvent* event) override;

  void keyPressEvent(QKeyEvent* event) override;
  void keyReleaseEvent(QKeyEvent* event) override;
  void focusOutEvent(QFocusEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void leaveEvent(QEvent* event) override;

private:
  struct TerrainSettings {
    int seed = 1337;
    float height_scale = 6.0F;
    int octaves = 4;
    float frequency = 0.07F;
  };

  void configure_runtime();
  void configure_rendering_from_terrain();
  void setup_default_players();
  void align_units_to_terrain();
  void place_scenario_resource_patches(const Arena::ArenaScenarioDefinition& definition,
                                       const QVector3D& scenario_origin);
  void configure_scenario_rafts(const Arena::ArenaScenarioDefinition& definition);
  void
  configure_scenario_rockfall_traps(const Arena::ArenaScenarioDefinition& definition,
                                    const QVector3D& scenario_origin);
  void configure_scenario_undead_zones(const Arena::ArenaScenarioDefinition& definition,
                                       const QVector3D& scenario_origin);
  void configure_scenario_wildlife(const Arena::ArenaScenarioDefinition& definition,
                                   const QVector3D& scenario_origin);
  void clear_wildlife();
  void
  retain_zone_shrine_props(const Game::Systems::UndeadAwakeningSystem& undead_system);
  void clear_undead_zones();
  void sanitize_selection();
  void sync_selection();
  auto build_selection_summary() const -> QString;
  void update_hover(const QPoint& pos);
  void drag_pan_ground(const QPoint& from, const QPoint& to);
  void select_entity(Engine::Core::EntityID entity_id, bool additive = false);
  void select_entities_in_rect(const QRect& selection_rect, bool additive);
  void select_all_local_units();
  void issue_move_order(const QPointF& screen_pos);
  void update_spawn_anchor_from_click(const QPointF& screen_pos);
  [[nodiscard]] auto resolve_spawn_anchor_world() const -> QVector3D;
  [[nodiscard]] auto find_available_spawn_position(const QVector3D& anchor,
                                                   float clearance) const -> QVector3D;
  [[nodiscard]] auto is_spawn_position_available(const QVector3D& position,
                                                 float clearance) const -> bool;
  void apply_keyboard_camera_controls(float real_dt);
  void clear_camera_key_state();
  [[nodiscard]] auto terrain_review_max_camera_distance() const -> float;
  void update_active_scenario(float simulation_dt);
  void configure_rpg_scenario_commander(Engine::Core::EntityID entity_id);
  [[nodiscard]] auto activate_rpg_commander(Engine::Core::EntityID entity_id) -> bool;
  [[nodiscard]] auto take_due_presentation_hitch() -> float;
  void publish_animation_clock();
  void publish_commander_presentation_trace();
  void report_rpg_interactive_state(float simulation_dt);
  void update_rpg_scenario_controller(float simulation_dt);
  void clear_rpg_scenario_state();
  [[nodiscard]] auto rpg_interactive_key_press(QKeyEvent* event) -> bool;
  [[nodiscard]] auto rpg_interactive_key_release(QKeyEvent* event) -> bool;
  void recenter_rpg_mouse();
  void draw_rpg_hud(QPainter& painter);
  void select_spawned_entities(const std::vector<Engine::Core::EntityID>& ids);
  auto spawn_single_unit() -> Engine::Core::EntityID;
  auto spawn_single_unit(int owner_id,
                         Game::Systems::NationID nation_id,
                         Game::Units::TroopType unit_type) -> Engine::Core::EntityID;
  auto spawn_single_unit(int owner_id,
                         Game::Systems::NationID nation_id,
                         Game::Units::TroopType unit_type,
                         const QVector3D& spawn_position,
                         bool ai_controlled,
                         const QString& commander_id = {},
                         bool keep_troop_speed = false) -> Engine::Core::EntityID;
  auto resolve_spawn_unit_type(Game::Systems::NationID nation_id,
                               Game::Units::TroopType preferred) const
      -> Game::Units::TroopType;
  auto find_unit_handle(Engine::Core::EntityID entity_id) const -> Game::Units::Unit*;
  void clear_arena_state();
  void prepare_procedural_terrain();
  void finish_terrain_refresh();
  void apply_initial_visibility();
  void update_fog_of_war(float dt);
  auto
  spawn_single_building(int owner_id,
                        Game::Systems::NationID nation_id,
                        Game::Units::SpawnType building_type,
                        std::optional<QVector3D> requested_position = std::nullopt,
                        bool ai_controlled = false,
                        int max_population = 0,
                        float rotation_y = 0.0F,
                        const QString& visual_style = {}) -> Engine::Core::EntityID;
  auto owner_display_name(int owner_id) const -> QString;
  auto nation_display_name(Game::Systems::NationID nation_id) const -> QString;
  auto troop_display_name(Game::Systems::NationID nation_id,
                          Game::Units::SpawnType spawn_type) const -> QString;
  void render_attack_range_rings(const Render::GL::DrawResources* resources);
  void render_target_focus_rings(const Render::GL::DrawResources* resources);
  auto selection_system() const -> Game::Session::SelectionService*;
  auto selected_unit_ids_or_fallback() -> std::vector<Engine::Core::EntityID>;
  void sync_spawn_selection_defaults();
  void clear_forced_animation_state(const std::vector<Engine::Core::EntityID>& ids);
  void spawn_terrain_review_structures();
  auto initialize_terrain_from_map(const QString& map_path) -> bool;
  QString m_scenario_map_path;
  void apply_map_terrain();
  void draw_debug_overlay(QPainter& painter);
  void draw_floating_numbers(QPainter& painter);
  void draw_spawn_anchor_marker(QPainter& painter);
  void draw_selection_marquee(QPainter& painter);
  void draw_terrain_normals(QPainter& painter);
  void draw_pose_overlay(QPainter& painter);
  void draw_combat_animation_overlay(QPainter& painter);
  void draw_stats_overlay(QPainter& painter);
  void draw_controls_overlay(QPainter& painter);
  void capture_attack_scrub_anchor();
  void apply_attack_scrub_override();
  void set_force_full_creature_lod(bool enabled);
  void stamp_capture_alpha_opaque();
  void sample_frame_continuity();
  [[nodiscard]] auto ensure_capture_target() -> bool;
  void apply_cinematic_view();
  void apply_capture_stabilization(float dt);
  void present_capture_preview();
  [[nodiscard]] auto ensure_flame_card_program() -> bool;
  void render_flame_card(int width, int height);

  void step_world(float simulation_dt, Arena::ArenaRenderedFrameTimings& timings);
  void submit_terrain_layers();
  void submit_world_effects(const Render::GL::DrawResources* res);
  void record_render_profile(Arena::ArenaRenderedFrameTimings& timings) const;
  void paint_ui_overlays(bool show_debug_overlays);
  [[nodiscard]] auto hide_gameplay_overlays() const -> bool;
  void deliver_capture_frame();
  void render_capture_variants(bool flame_card);
  [[nodiscard]] auto
  sample_capture_camera(int width, int height) const -> Arena::Promo::CameraSample;
  void publish_scenario_frame(const Arena::ArenaRenderedFrameTimings& timings);

  void apply_scenario_environment(const Arena::ArenaScenarioDefinition& scenario);
  void rebuild_static_mist(const Arena::ArenaScenarioDefinition& scenario);
  void apply_scenario_weather();
  [[nodiscard]] auto
  apply_scenario_terrain(const Arena::ArenaScenarioDefinition& scenario) -> bool;
  [[nodiscard]] auto
  register_scenario_owners(const Arena::ArenaScenarioDefinition& scenario) -> bool;
  auto spawn_scenario_group_entity(const Arena::ArenaScenarioGroup& group,
                                   const QVector3D& requested_position)
      -> Engine::Core::EntityID;
  void bind_rpg_scenario_controls(Arena::ArenaScenarioHost& host);
  void configure_scenario_ai_profiles(const Arena::ArenaScenarioDefinition& scenario);

  QTimer m_frame_timer;
  QElapsedTimer m_frame_clock;
  TerrainSettings m_terrain_settings;
  Game::Map::GroundType m_ground_type = Game::Map::GroundType::SoilRocky;
  bool m_terrain_snowbound = false;
  Game::Map::GroundType m_ground_type_baseline = Game::Map::GroundType::SoilRocky;
  int m_terrain_seed_baseline = 1337;
  Game::Map::TimeOfDay m_time_of_day = Game::Map::TimeOfDay::Day;
  float m_environment_hour = 13.0F;
  std::optional<float> m_environment_hour_override;
  std::optional<Render::GraphicsQuality> m_graphics_quality_override;
  QString m_lighting_profile = QStringLiteral("arena_neutral");
  Game::Map::EnvironmentDefinition m_environment_definition{
      .start_time = 13.0F,
      .time_mode = Game::Map::TimeMode::Locked,
      .day_length_seconds = 1800.0F,
      .lighting_profile = QStringLiteral("arena_neutral"),
  };
  Game::Map::EnvironmentClock m_environment_clock;
  bool m_rain_enabled = false;
  float m_rain_intensity = 0.5F;
  Game::Map::WeatherType m_weather_type = Game::Map::WeatherType::Rain;
  Game::Map::WeatherLightingInput m_weather_lighting{};
  Arena::ArenaWeatherBase m_weather_base{};
  Arena::ArenaWeatherState m_weather_state{};
  std::optional<float> m_scripted_fog_density;
  std::optional<float> m_scripted_exposure;
  std::vector<Render::MistVolume> m_static_mist;
  std::vector<Arena::ArenaFogBankState> m_applied_fog_banks;
  std::vector<Render::MistVolume> m_applied_mist;
  bool m_mist_dirty{true};
  QVector3D m_scenario_origin;
  QString m_animation_name = QStringLiteral("Idle");

  Game::Session::SessionContext& m_session;
  std::unique_ptr<Engine::Core::World> m_world;
  std::unique_ptr<Render::GL::Renderer> m_renderer;
  bool m_prewarm_unit_templates{false};
  std::unique_ptr<Render::GL::Camera> m_camera;
  ArenaFeedback m_feedback;
  std::unique_ptr<Render::GL::TerrainSceneProxy> m_terrain_scene;
  std::unique_ptr<Render::GL::TerrainSurfaceManager> m_surface;
  std::unique_ptr<Render::GL::TerrainFeatureManager> m_features;
  std::unique_ptr<Render::GL::TerrainScatterManager> m_scatter;
  std::unique_ptr<Render::GL::FogRenderer> m_fog;
  std::unique_ptr<Render::GL::MapBoundaryFogRenderer> m_boundary_fog;
  std::unique_ptr<Render::GL::AmbientFogRenderer> m_ambient_fog;
  std::unique_ptr<Render::GL::RainRenderer> m_rain;
  std::unique_ptr<Game::Systems::CameraService> m_camera_service;
  std::unique_ptr<Game::Systems::PickingService> m_picking_service;
  std::unique_ptr<CommanderControlController> m_rpg_commander_controller;
  Engine::Core::EntityID m_rpg_commander_id{0};
  App::Core::CommanderFinishingBlow m_finishing_blow;
  bool m_rpg_interactive{false};
  float m_rpg_trace_accumulator{0.0F};
  bool m_rpg_mouse_captured{false};
  QPoint m_rpg_mouse_center;
  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_unit_factory;
  std::vector<std::unique_ptr<Game::Units::Unit>> m_units;
  int m_spawn_owner_id = 1;
  Game::Systems::NationID m_spawn_nation_id;
  Game::Units::TroopType m_spawn_unit_type;
  int m_spawn_individuals_per_unit_override = 0;
  bool m_spawn_rider_visible = true;

  int m_spawn_building_owner_id = 1;
  Game::Systems::NationID m_spawn_building_nation_id;
  Game::Units::SpawnType m_spawn_building_type = Game::Units::SpawnType::Barracks;
  std::vector<Game::Map::WorldProp> m_world_props;
  std::vector<Game::Map::RiverSegment> m_arena_rivers;
  std::vector<Game::Map::FordCrossing> m_arena_fords;
  std::vector<Game::Map::Lake> m_arena_lakes;
  std::vector<Game::Map::Bridge> m_arena_bridges;
  std::vector<Game::Map::RoadSegment> m_arena_roads;
  std::vector<Game::Map::Forest> m_arena_forests;
  std::vector<Arena::ArenaScenarioElevationPatch> m_arena_elevation_patches;
  std::vector<Game::Map::TerrainFeature> m_arena_terrain_features;
  float m_arena_floor_half_extent = 18.0F;
  int m_terrain_grid_extent = 128;
  int m_terrain_builds = 0;
  int m_terrain_render_configurations = 0;
  bool m_suppress_boundary_mountains = false;
  bool m_suppress_procedural_props = false;
  std::vector<Game::Map::UndeadZone> m_arena_undead_zones;
  Game::Map::WorldProp::Type m_spawn_world_prop_type =
      Game::Map::WorldProp::Type::FireCamp;
  float m_spawn_world_prop_scale = 1.0F;
  float m_spawn_world_prop_rotation = 0.0F;
  float m_spawn_fire_camp_intensity = 1.0F;
  float m_spawn_fire_camp_radius = 3.0F;

  // Coalesce mouse motion and entity removals until the next paint.
  std::optional<QPoint> m_pending_hover;
  std::uint64_t m_removal_observer = 0;
  bool m_prune_units = false;
  QPoint m_last_mouse_pos;
  bool m_last_mouse_pos_valid = false;
  QVector3D m_spawn_anchor_world;
  bool m_spawn_anchor_world_valid = false;
  QPoint m_selection_anchor;
  QPoint m_selection_current;
  Engine::Core::EntityID m_hovered_entity_id = 0;
  std::vector<Game::Systems::AttackRangeRing> m_attack_range_rings;
  bool m_selection_drag_active = false;
  bool m_paused = false;
  bool m_wireframe_enabled = false;
  bool m_normals_overlay_enabled = false;
  bool m_pose_overlay_enabled = false;
  bool m_combat_debug_overlay_enabled = false;
  bool m_attack_scrub_enabled = false;
  bool m_gl_initialized = false;
  bool m_controls_overlay_visible = false;
  QImage m_controls_overlay_image;
  QString m_controls_overlay_key;
  QImage m_stats_overlay_image;
  QElapsedTimer m_stats_overlay_clock;
  bool m_stats_overlay_paused = false;

  Render::GraphicsQuality m_sandbox_quality = Render::k_default_graphics_quality;
  bool m_force_animation_diagnostics = false;
  bool m_fog_of_war_enabled = false;
  float m_visibility_accumulator = 0.0F;
  std::uint64_t m_fog_version = 0;
  bool m_terrain_review_mode = false;
  bool m_terrain_review_content_enabled = false;
  bool m_terrain_review_live = false;
  bool m_terrain_from_map = false;
  float m_scenario_distance_scale = 1.0F;
  std::optional<float> m_scenario_tilt_override;
  float m_scenario_yaw_offset = 0.0F;
  bool m_clean_capture = false;
  bool m_promo_mode = false;
  bool m_capture_gameplay_ui = false;
  bool m_capture_gameplay_ui_all_owners = false;
  std::unique_ptr<QOpenGLFramebufferObject> m_capture_target;
  std::unique_ptr<QOpenGLFramebufferObject> m_capture_preview_resolve;
  std::function<void(const QImage&)> m_capture_sink;
  std::vector<CaptureVariant> m_capture_variants;
  std::vector<std::unique_ptr<QOpenGLFramebufferObject>> m_variant_targets;
  Arena::Promo::CameraSample m_capture_camera;
  std::function<void(float)> m_frame_hook;
  int m_capture_width = 0;
  int m_capture_height = 0;
  bool m_capture_active = false;
  bool m_cinematic_view_valid = false;
  float m_capture_stabilize_seconds = 0.0F;
  bool m_stabilized_lens_valid = false;
  QVector3D m_stabilized_eye;
  QVector3D m_stabilized_target;
  float m_stabilized_fov = 0.0F;
  QVector3D m_cinematic_target;
  float m_cinematic_distance = 16.0F;
  float m_cinematic_pitch = 18.0F;
  float m_cinematic_yaw = 40.0F;
  float m_cinematic_fov = 40.0F;
  float m_cinematic_roll = 0.0F;
  bool m_cinematic_eye_valid = false;
  QVector3D m_cinematic_eye;
  float m_cinematic_near = 0.0F;
  float m_saved_near = 0.0F;
  float m_cinematic_ground_clearance = -1.0F;
  bool m_cinematic_street_level = false;
  Arena::Promo::LightingOverride m_promo_lighting;
  bool m_flame_card_active = false;
  float m_flame_card_speed = 1.0F;
  float m_flame_card_intensity = 1.0F;
  int m_flame_card_frame = 0;
  std::unique_ptr<QOpenGLShaderProgram> m_flame_card_program;
  std::unique_ptr<QOpenGLVertexArrayObject> m_flame_card_vao;
  float m_capture_orbit_speed = 0.0F;
  float m_capture_orbit_yaw = 0.0F;
  bool m_capture_orbit_ready = false;
  QVector3D m_capture_orbit_center;
  Arena::ArenaCameraView m_capture_orbit_view;
  bool m_batch_frame_in_progress = false;
  bool m_batch_render_suppressed = false;
  bool m_pan_up_pressed = false;
  bool m_pan_down_pressed = false;
  bool m_pan_left_pressed = false;
  bool m_pan_right_pressed = false;
  bool m_yaw_left_pressed = false;
  bool m_yaw_right_pressed = false;
  bool m_tilt_up_pressed = false;
  bool m_tilt_down_pressed = false;
  QString m_last_selection_summary;
  std::vector<Engine::Core::EntityID> m_last_selection_ids;
  QElapsedTimer m_selection_summary_clock;
  float m_default_unit_speed = 2.2F;
  float m_fps = 0.0F;
  float m_attack_scrub_phase = 0.5F;
  Engine::Core::EntityID m_attack_scrub_entity_id = 0;
  QVector3D m_attack_scrub_position{0.0F, 0.0F, 0.0F};
  QVector3D m_attack_scrub_rotation{0.0F, 0.0F, 0.0F};
  QVector3D m_attack_scrub_scale{1.0F, 1.0F, 1.0F};
  Engine::Core::CombatAttackFamily m_attack_scrub_family{
      Engine::Core::CombatAttackFamily::Sword};
  std::uint8_t m_attack_scrub_variant = 0U;
  float m_attack_scrub_offset = 0.0F;
  bool m_attack_scrub_finisher = false;
  std::unique_ptr<Arena::ArenaScenarioRunner> m_scenario_runner;
  std::unique_ptr<Render::Profiling::FrameContinuityAnalyzer>
      m_frame_continuity_analyzer;
  float m_batch_fixed_step = 0.0F;
  std::optional<Arena::Batch::PresentationClock> m_batch_clock;
  std::optional<float> m_frozen_animation_time;
  float m_scenario_duration_override = 0.0F;
  std::size_t m_last_scenario_issue_revision = 0U;
  std::vector<bool> m_presentation_hitches_fired;
  int m_rpg_scripted_attack_ticks{0};
  bool m_scenario_finished_emitted = false;
  std::optional<Game::Map::MapDefinition> m_terrain_review_definition;
};
