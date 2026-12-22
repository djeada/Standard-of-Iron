#pragma once

#include <QString>
#include <QStringList>
#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "game/commander/commander_presentation_trace.h"
#include "game/formation/army_formation_types.h"
#include "game/map/bridge_geometry.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_features.h"
#include "game/systems/nation_id.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "game/wildlife/wildlife_config.h"
#include "render/frame/graphics_settings.h"

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Units {
class Unit;
}

namespace Game::Map {
class TerrainService;
}

namespace Game::Systems {
class BuildingCollisionRegistry;
}

namespace Arena {

inline constexpr char k_wildlife_group[] = "wildlife";

enum class ScenarioTriggerKind : std::uint8_t {
  AtTime,
  GroupDestroyed,
  FirstContact,
  GroupsWithinDistance,
  GroupEnteredArea,
  PreviousStepComplete,

  GroupStrengthBelow,

  StepExecuted,
};

struct ScenarioTrigger {
  ScenarioTriggerKind kind{ScenarioTriggerKind::AtTime};
  float time_seconds{0.0F};
  QString group;
  QString target_group;
  float distance{0.0F};
  QVector3D position;

  float threshold{0.0F};

  QString step;

  QString after_step;

  float fallback_seconds{-1.0F};
};

enum class ScenarioCommandKind : std::uint8_t {
  Stand,
  Move,
  FormationMove,
  Run,
  FormArmy,
  Charge,
  Attack,
  AttackMove,
  Hold,
  Guard,
  Stop,
  SpawnAmbush,
  ReleaseReserve,
  SetCamera,
  SetHealth,
  ApplyDamage,
  MeleeLock,
  SetFullCreatureLod,
  TriggerCommanderAura,

  TriggerFlagRally,
  RpgPrimaryAttack,
  RpgHeavyAttack,
  RpgAttackHold,
  RpgAim,
  RpgGuard,
  RpgDodge,
  RpgJump,
  RpgSpecial,
  RpgWeaponSwitch,
  RpgMove,
  RpgCycleLockOn,

  RepairStructure,
  DismantleStructure,
  StartConstruction,
  DeliverToStructure,
  HarvestResource,
  AbandonWork,
  SetFarmGrowth,

  ReloadUndeadZoneState,

  TriggerRockfall,

  RollStones,

  CrossByRaft,

  Marker,

  ShapeMove,

  Wheel,

  SetWeather,
};

struct ArenaScenarioGroup {
  QString name;
  Game::Units::TroopType troop_type{Game::Units::TroopType::Swordsman};
  Game::Systems::NationID nation_id{Game::Systems::NationID::RomanRepublic};
  int owner_id{1};
  int count{1};

  int individuals_per_unit{0};
  QVector3D origin;
  QVector3D spacing{2.4F, 0.0F, 0.0F};
  float facing_degrees{0.0F};
  bool ai_controlled{false};
  bool spawn_at_start{true};
  bool render_rider{true};
  bool settlement_resident{false};
  float settlement_roam_radius{16.0F};
  int health_override{0};
  int max_health_override{0};
  int rank{0};

  int max_population{0};

  float stamina_override{0.0F};
  float max_stamina_override{0.0F};

  float attack_range_override{0.0F};
  float attack_min_range_override{0.0F};
  bool attacks_disabled{false};

  std::optional<Game::Units::SpawnType> spawn_type;

  QString renderer_override;

  QString visual_style;

  QString commander_id;
  QStringList showcase_routine;
  float showcase_start_delay{0.0F};
  bool showcase_loop{true};

  int showcase_loop_from{0};
  std::optional<QVector3D> showcase_throw_target;
  float render_scale_override{0.0F};
  QString showcase_released_renderer;

  std::vector<QVector3D> positions;

  bool keep_troop_speed{false};
};

struct ArenaScenarioResourcePatch {
  QString prop_type;
  int count{1};
  QVector3D origin;
  QVector3D spacing{2.5F, 0.0F, 0.0F};
  float scale{1.0F};

  bool exact{false};

  float jitter{0.0F};
  float yaw_spread{0.0F};
  float scale_spread{0.0F};
};

struct ArenaScenarioAIProfile {
  int owner_id{0};

  QString strategy;

  QString posture;

  float aggression{-1.0F};
  float defense{-1.0F};
  float harassment{-1.0F};
  QString difficulty;
};

struct ArenaScenarioStartingResources {
  int gold{150};
  int food{150};
  int wood{200};
  int stone{180};
  int iron{30};
};

struct ArenaScenarioBattleSide {
  int owner_id{0};

  QString label;

  QVector3D home;

  float home_radius{16.0F};
};

struct ArenaScenarioOwnerTeam {
  int owner_id{0};
  int team_id{0};
  // Without an AI its troops only do what the scenario tells them.
  bool led_by_ai{true};
};

struct ArenaScenarioElevationPatch {
  QVector3D center;
  float radius{8.0F};
  float height{3.0F};

  float plateau{0.0F};
};

struct ArenaScenarioFormationOrder {

  QStringList groups;
  Game::Formation::ArmyFormationIntent intent{
      Game::Formation::ArmyFormationIntent::FactionDefault};

  QString doctrine;
  Game::Formation::ArmyFormationOptions options;

  QVector3D anchor;
  float facing_degrees{0.0F};
  float frontage{0.0F};
  float spacing{0.0F};
};

struct ArenaScenarioStep {
  QString name;
  ScenarioTrigger trigger;
  ScenarioCommandKind command{ScenarioCommandKind::Stand};
  QString group;
  QString target_group;

  QString zone_id;
  QVector3D destination;
  bool chase{true};
  bool enabled{true};
  int value{0};

  QString resource_kind;

  QString construction_type;
  float construction_rotation_degrees{0.0F};
  float camera_distance{14.0F};
  float camera_angle{45.0F};
  float camera_yaw{30.0F};

  std::optional<float> rpg_view_yaw_degrees;
  std::optional<float> rpg_view_pitch_degrees;

  std::optional<QVector3D> rpg_heading_target;
  ArenaScenarioFormationOrder formation;

  QString event;

  float angle_degrees{0.0F};

  QString pivot_side;

  bool destination_is_offset{false};

  int weather_change{-1};

  std::optional<float> corpse_hold_seconds;
};

enum class ArenaExpectationKind : std::uint8_t {
  AllGroupsRespondWithin,
  NoEligibleTroopIdleDuringCombat,
  NoPoseOscillation,
  NoRootTeleport,
  NoUnexpectedFallPose,
  NoLimbOverextension,
  NoPlantedFootSliding,
  NoWeaponTeleport,
  // The hand a blow is traced from is the hand that is drawn holding the
  // weapon, every frame of every swing.
  WeaponIsWhereItIsDrawn,
  NoPelvisSnap,
  NoLocomotionRestart,
  NoAttackRestart,
  NoBodyPoseSnap,
  EntityMotionIsSmooth,
  AttackHasTorsoRotation,
  NoRenderVisibilityChurn,
  UnitsClearOfBuildings,
  FullCreatureDetailOnly,
  NoFullscreenFlash,
  MovementIsContinuous,
  FormationOrderPreserved,
  NarrowLayoutEngaged,
  NarrowLayoutStaysWide,
  NarrowLayoutKeepsFiles,
  NarrowLayoutModeSettles,
  NarrowLayoutRestores,
  FormationEngagementIsStable,
  DefensiveUnitLayoutLocked,
  FormationBodyOverlapObserved,
  CombatIndicatorIsContinuous,
  AllLivingSoldiersFight,
  MovementAnimationObserved,
  AttackAnimationObserved,
  HoldPoseMaintained,
  RepeatedAttackAnimationObserved,
  AttackHasVisibleContact,
  ProjectileFlightObserved,
  ProjectileImpactObserved,
  ProjectileImpactSynchronized,
  GroupHealthUnchanged,
  GroupHealthReduced,
  StructureDamageCueObserved,
  StructureFacadeContactObserved,
  StructureFireObserved,
  NoStructureFireObserved,
  StructureCollapseObserved,
  StructureRepairObserved,
  StructureDismantleObserved,
  FlamingProjectileObserved,
  NoFlamingProjectileObserved,
  AttackRecoveryObserved,
  NoActiveCombatAtEnd,
  HitReactionObserved,
  DeathAnimationObserved,
  LaunchedCasualtyObserved,
  NoLaunchedCasualtyObserved,
  ChargeImpactPrecedesMeleeLock,
  TargetRetakenAfterDeath,
  BotIssuesUsefulCommand,
  FrameBudget,
  GroupIsRendered,
  GroupExists,
  GroupDestroyed,
  GroupReachedDestination,
  GroupHeldOutsideDestination,
  // Every living man of `group` is hidden in a wood from the owner of
  // `target_group` when the scenario ends.
  GroupConcealedFrom,
  GateOpenedObserved,
  GateRemainedClosed,
  SiegeTowerDocked,
  WallWalkerObserved,
  RaftFerryObserved,
  FordWadedObserved,
  BridgeTraversalObserved,
  BridgeCenterlineAligned,
  ElevationGainObserved,
  ElevationClimbIsMonotonic,
  ElevationDescentIsMonotonic,
  ElevationHeldAbove,
  UnitsStayOnWalkableGround,
  SoldiersStayOnWalkableGround,
  OwnerCompletesConstruction,
  OwnerHarvestsResource,
  CommanderAuraActivated,
  CommanderAuraBuffObserved,
  CommanderAuraExpired,
  NoCommanderAuraBuffObserved,
  ExactRpgTargetObserved,
  RpgDamageContactObserved,
  RpgBlockContactObserved,
  RpgDodgeContactObserved,
  RpgDodgeWindowObserved,
  RpgHealthReduced,
  RpgHealthUnchanged,
  RpgWalkObserved,
  RpgRunObserved,
  RpgLocomotionAnimationMatched,
  RpgStrikeAnimationMatched,
  RpgMovingStrikeFootwork,
  RpgSwingCadenceWithin,
  RpgSwingCarriesBody,
  RpgTravelObserved,
  RpgFormationSurvivesLensGap,
  RpgApproachWithin,
  GroupPairKeepsApart,
  UndeadZoneDormantBefore,
  UndeadZoneAwakened,
  UndeadZoneCleared,
  UndeadZoneShrineStands,
  UndeadZoneShrineDestroyed,
  WildlifeGrazingObserved,
  WildlifeFleeObserved,
  WildlifeHuntObserved,
  WildlifeBirdsScattered,
  WildlifeBirdFlyoverObserved,
  WildlifePopulationHeld,
  WildlifeCasualtyObserved,
  RangeIndicatorObserved,
  RangeIndicatorCountAtMost,
  CommanderBoomIsContinuous,
  CommanderCameraClearanceAtLeast,
  CommanderCameraKeepsCommanderInSight,
  CommanderPresentedPoseAgrees,
  NoUncommandedViewRotation,
  CommanderMotorCorrectionWithin,
  CommanderSpeedIsContinuous,
  CommanderJumpLandsClean,
  CommanderInputEdgesAllConsumed,
  CommanderContactCountAtMost,
  CommanderActionObserved,
  CommanderCombatCounterWithin,
  CommanderLockStateWithin,
  BattleReachesDecision,
  SideAdvanceAtLeast,
  SideAdvanceAtMost,
  SideProducesReinforcements,
  SideSurvives,
  SideDoctrineIs,
  SideCommitsToAttack,
  SideHoldsPosition,
  SideBuildsAtLeast,
  SideKeepsGarrison,
  SideFieldsArmy,

  NoPermanentStall,

  StallRecoveryObserved,

  AutoEngagementObserved,

  NoAutoEngagementObserved,

  EngagementReleasedByOrder,

  BattleOrderManoeuvreObserved,
};

struct ArenaExpectation {
  ArenaExpectationKind kind{ArenaExpectationKind::MovementIsContinuous};
  QString group;

  QString side;
  QString target_group;
  QString zone_id;

  QString counter_key;
  int combat_action_id{0};
  float maximum{-1.0F};
  float start_seconds{0.0F};
  float end_seconds{0.0F};
  float threshold{0.0F};
  float distance{0.0F};
  QVector3D position;
};

struct ArenaPresentationHitch {
  float at_seconds{0.0F};
  float frame_ms{33.0F};
};

struct ArenaCameraView {
  float distance{14.0F};
  float angle{45.0F};
  float yaw{30.0F};
};

struct ArenaFogBankKey {
  float time_seconds{0.0F};
  std::optional<float> density;
  std::optional<float> radius;
  std::optional<float> ceiling;
  std::optional<QVector3D> start;
  std::optional<QVector3D> end;
};

struct ArenaFogBank {
  QString id;

  QVector3D start;
  QVector3D end;
  float radius{20.0F};
  float ceiling{4.0F};
  float density{0.6F};
  std::vector<ArenaFogBankKey> keys;
};

struct ArenaFogBankChange {
  QString id;
  std::optional<float> density;
  std::optional<float> radius;
  std::optional<float> ceiling;
  std::optional<QVector3D> start;
  std::optional<QVector3D> end;
};

struct ArenaWeatherChange {
  QString name;
  float duration_seconds{0.0F};
  std::optional<float> fog_density;
  std::optional<float> exposure;
  std::optional<float> rain;
  std::optional<float> storm;
  std::optional<float> snow;
  std::optional<float> wind_strength;
  std::optional<float> wind_direction_deg;
  std::optional<float> hour;
  std::vector<ArenaFogBankChange> fog_banks;
};

struct ArenaTimedWeatherChange {
  float at_seconds{0.0F};
  int change{-1};
};

struct ArenaWeatherScript {

  bool water_mist{true};
  std::vector<ArenaFogBank> fog_banks;

  std::vector<ArenaWeatherChange> changes;

  std::vector<ArenaTimedWeatherChange> timeline;
};

struct ArenaScenarioEvent {
  QString name;
  float time_seconds{0.0F};
};

struct ArenaScenarioDefinition {
  QString id;
  QString label;
  QString description;
  float duration_seconds{12.0F};

  float arena_floor_half_extent{18.0F};

  int terrain_grid_extent{0};

  float terrain_height_scale_override{0.0F};

  bool terrain_snowbound{false};

  QString ground_type;

  int terrain_seed_override{0};

  bool suppress_boundary_mountains{false};

  QString campaign_map_path;

  bool suppress_procedural_props{false};

  bool gates_held_open{false};

  bool suppress_combat_dust{false};
  ArenaCameraView camera;
  std::optional<QVector3D> camera_focus;
  bool suppress_terrain_scatter{false};
  bool suppress_terrain_features{false};
  bool select_spawned_units{true};
  bool suppress_spawn_anchor{false};
  bool suppress_ui_overlays{false};

  bool capture_ui_overlays{false};
  bool force_full_creature_lod{true};
  bool require_rigged_instancing{false};
  bool collect_animation_diagnostics{true};
  bool rpg_mode{false};
  QString rpg_commander_group;
  std::vector<ArenaPresentationHitch> presentation_hitches;
  Render::GraphicsQuality graphics_quality{Render::GraphicsQuality::High};
  Game::Map::EnvironmentDefinition environment{
      .start_time = 13.0F,
      .time_mode = Game::Map::TimeMode::Locked,
      .day_length_seconds = 1800.0F,
      .lighting_profile = QStringLiteral("arena_neutral"),
  };
  Game::Map::WeatherLightingInput weather{};
  Game::Map::RainSettings precipitation{};
  ArenaWeatherScript weather_script;
  Game::Wildlife::WildlifeSettings wildlife{};
  std::vector<Game::Map::RiverSegment> rivers;
  std::vector<Game::Map::Lake> lakes;
  std::vector<Game::Map::Bridge> bridges;
  std::vector<Game::Map::RoadSegment> roads;
  // Authored woods, in world space like the roads: forest ground that hides
  // the men in it and that only light troops may enter. They draw no trees;
  // dress them with resource_patches.
  std::vector<Game::Map::Forest> forests;
  std::vector<ArenaScenarioElevationPatch> elevation_patches;

  std::vector<Game::Map::TerrainFeature> terrain_features;

  std::vector<Game::Map::UndeadZone> undead_zones;

  std::vector<Game::Map::RockfallTrap> rockfall_traps;
  std::vector<Game::Map::RaftCrossing> rafts;

  std::vector<Game::Map::FordCrossing> fords;
  std::vector<ArenaScenarioOwnerTeam> owner_teams;
  std::vector<ArenaScenarioAIProfile> ai_profiles;
  ArenaScenarioStartingResources ai_starting_resources;
  std::vector<ArenaScenarioBattleSide> battle_sides;
  std::vector<ArenaScenarioGroup> groups;
  std::vector<ArenaScenarioResourcePatch> resource_patches;
  std::vector<ArenaScenarioStep> steps;
  std::vector<ArenaExpectation> expectations;
};

struct ArenaScenarioValidationError {
  QString field;
  QString message;
};

[[nodiscard]] auto validate_scenario(const ArenaScenarioDefinition& definition)
    -> std::vector<ArenaScenarioValidationError>;

auto destroy_remaining_gameplay_entities(Engine::Core::World& world) -> std::size_t;

[[nodiscard]] auto
expectation_reads_soldier_samples(ArenaExpectationKind kind) noexcept -> bool;

[[nodiscard]] auto
scenario_needs_animation_diagnostics(const ArenaScenarioDefinition& definition) -> bool;

struct ArenaBattleSideResult {
  int owner_id{0};
  QString label;
  int living_units{0};

  int living_soldiers{0};
  int peak_soldiers{0};
  int living_buildings{0};
  int peak_units{0};
  int units_produced{0};
  float peak_advance{0.0F};
  float final_advance{0.0F};
  float eliminated_at{-1.0F};
  QString strategy;
  QString posture;
  float seconds_attacking{0.0F};
  float seconds_observed{0.0F};

  int buildings_constructed{0};
  int peak_buildings{0};

  QString building_census;

  int peak_home_units{0};
  int peak_forward_units{0};

  float mean_home_share{0.0F};

  QString ai_state;
  bool wave_committed{false};
  int wave_size{0};
};

struct ArenaBattleOutcome {
  bool tracked{false};
  bool decided{false};
  int victor_owner_id{0};
  QString victor_label;
  float decided_at_seconds{-1.0F};
  std::vector<ArenaBattleSideResult> sides;
};

struct ArenaGroupMovementDiagnostics {
  QString group;
  float worst_stalled_seconds{0.0F};
  float worst_stalled_at{0.0F};
  std::uint32_t recovery_attempts{0};
  std::uint32_t repaths{0};
  std::uint32_t abandons{0};
  int units_holding_a_stalled_objective{0};
  QString worst_state;
  bool has_objective{false};
  float objective_x{0.0F};
  float objective_z{0.0F};
};

struct ArenaScenarioIssue {
  QString code;
  QString message;
  float time_seconds{0.0F};
  Engine::Core::EntityID entity_id{0};
  int soldier_index{-1};
};

inline constexpr float k_arena_prewarm_seconds = 0.75F;

struct ArenaNarrowLayoutOutcome {
  QString group;
  bool engaged{false};
  float formation_half_width{0.0F};
  float narrowest_corridor_half_width{0.0F};
  std::uint32_t normal_files{0};
  std::uint32_t narrowest_files{0};
  float tightest_file_spacing{0.0F};
  float narrowest_frontage{0.0F};
  float deepest_column{0.0F};
  QString narrowest_mode;
  std::uint32_t mode_changes{0};
  float worst_reform_error{0.0F};
};

struct ArenaScenarioReport {
  QString scenario_id;
  bool cancelled{false};
  float elapsed_seconds{0.0F};
  std::uint64_t simulation_ticks{0};
  std::uint64_t rendered_frames{0};
  std::uint64_t rendered_soldier_samples{0};
  std::uint64_t frame_time_samples{0};
  double frame_budget_ms{0.0};
  double frame_time_p50_ms{0.0};
  double frame_time_p95_ms{0.0};
  double frame_time_p99_ms{0.0};
  double frame_time_max_ms{0.0};

  std::uint64_t prewarm_frames{0};
  double prewarm_max_ms{0.0};
  double prewarm_seconds{k_arena_prewarm_seconds};
  std::uint64_t gpu_timed_frames{0};

  double rpg_cost_p95_motor_ms{0.0};
  double rpg_cost_p95_targeting_ms{0.0};
  double rpg_cost_p95_weapon_trace_ms{0.0};
  double rpg_cost_p95_engagement_ms{0.0};
  double rpg_cost_p95_camera_ms{0.0};
  double rpg_cost_p95_total_ms{0.0};
  double simulation_p95_ms{0.0};
  std::uint64_t peak_visible_soldiers{0};
  std::uint64_t peak_draw_commands{0};
  std::uint64_t peak_rigged_commands{0};
  std::uint64_t peak_rigged_instanced_instances{0};
  std::uint64_t peak_rigged_single_draws{0};
  std::uint64_t peak_shadow_rigged_instanced_instances{0};
  std::uint64_t peak_shadow_rigged_single_draws{0};
  ArenaBattleOutcome battle;
  std::vector<ArenaGroupMovementDiagnostics> movement;
  std::vector<ArenaNarrowLayoutOutcome> narrow_layout;
  std::vector<ArenaScenarioEvent> events;

  std::uint64_t world_digest{0};
  std::vector<ArenaScenarioIssue> issues;

  [[nodiscard]] auto passed() const noexcept -> bool {
    return !cancelled && issues.empty();
  }
  [[nodiscard]] auto summary() const -> QString;
};

struct ArenaEnvironmentSnapshot {
  bool valid{false};
  int terrain_builds{0};
  int terrain_render_configurations{0};
  float hour{0.0F};
  QString time_of_day;
  QString time_mode;
  QString lighting_profile;
  QString shadow_quality;
  bool directional_shadows_enabled{false};
  int shadow_resolution{0};
  int shadow_cascades{0};
  float shadow_distance{0.0F};
  int contact_shadow_casters{0};
  QVector3D primary_direction;
  QVector3D primary_color;
  QVector3D sky_color;
  float primary_intensity{0.0F};
  float ambient_intensity{0.0F};
  float exposure{1.0F};
  float fog_density{0.0F};
  float cloud_cover{0.0F};
  float wetness{0.0F};
};

struct ArenaAIDoctrineSample {
  bool valid{false};

  QString strategy;

  QString posture;

  QString state;

  bool wave_committed{false};
  int wave_size{0};
};

struct ArenaScenarioHost {
  std::function<Engine::Core::EntityID(const ArenaScenarioGroup&, const QVector3D&)>
      spawn_unit;
  std::function<Game::Units::Unit*(Engine::Core::EntityID)> find_unit;
  std::function<void(const std::vector<Engine::Core::EntityID>&,
                     const ArenaCameraView&)>
      set_camera;
  std::function<void(bool)> set_force_full_creature_lod;
  std::function<void(Engine::Core::EntityID)> configure_rpg_commander;
  std::function<bool(Engine::Core::EntityID)> rpg_primary_attack;
  std::function<bool(Engine::Core::EntityID)> rpg_heavy_attack;
  std::function<void(Engine::Core::EntityID, bool)> set_rpg_attack_held;
  std::function<void(Engine::Core::EntityID, bool)> set_rpg_guard;
  std::function<void(Engine::Core::EntityID, const QVector3D&)> request_rpg_dodge;
  std::function<void(Engine::Core::EntityID)> request_rpg_jump;
  std::function<void(Engine::Core::EntityID)> request_rpg_special;
  std::function<void(Engine::Core::EntityID)> request_rpg_weapon_switch;
  std::function<void(Engine::Core::EntityID)> cycle_rpg_lock_on;
  std::function<auto(Engine::Core::EntityID)->Engine::Core::EntityID> rpg_locked_target;

  std::function<void(Engine::Core::EntityID, const QVector3D&, bool)>
      set_rpg_move_input;
  std::function<void(Engine::Core::EntityID, float)> set_rpg_view_yaw;
  std::function<void(Engine::Core::EntityID, float)> set_rpg_view_pitch;

  std::function<void(Engine::Core::EntityID, const QVector3D&)> aim_rpg_view_at;

  std::function<ArenaAIDoctrineSample(int)> sample_ai_doctrine;

  std::function<bool(int)> order_markers_visible_for_owner;

  Game::Map::TerrainService* terrain = nullptr;
  Game::Systems::BuildingCollisionRegistry* building_collision = nullptr;
};

struct ArenaRenderedFrameTimings {
  int presentation_fps{0};
  double presentation_seconds{0.0};
  double presentation_delta{0.0};
  float hitch_ms{0.0F};
  double total_ms{0.0};
  double simulation_ms{0.0};
  double terrain_submit_ms{0.0};
  double world_submit_ms{0.0};
  double effects_submit_ms{0.0};
  double render_execute_ms{0.0};
  double overlays_ms{0.0};
  double humanoid_preparation_ms{0.0};
  double animation_sampling_ms{0.0};
  double bpat_playback_ms{0.0};
  double layout_generation_ms{0.0};
  double gpu_shadow_ms{0.0};
  double gpu_color_ms{0.0};
  double gpu_wait_ms{0.0};
  std::uint64_t visible_soldiers{0};
  std::uint64_t draw_calls{0};
  std::uint64_t prepared_batches{0};
  std::uint64_t rigged_commands{0};
  std::uint64_t rigged_instanced_draws{0};
  std::uint64_t rigged_instanced_instances{0};
  std::uint64_t rigged_single_draws{0};
  std::uint64_t shadow_rigged_instanced_draws{0};
  std::uint64_t shadow_rigged_instanced_instances{0};
  std::uint64_t shadow_rigged_single_draws{0};
};

class ArenaScenarioRunner {
public:
  ArenaScenarioRunner(Engine::Core::World& world,
                      ArenaScenarioHost host,
                      const ArenaScenarioDefinition& definition,
                      QVector3D world_origin = {});
  ~ArenaScenarioRunner();

  ArenaScenarioRunner(const ArenaScenarioRunner&) = delete;
  auto operator=(const ArenaScenarioRunner&) -> ArenaScenarioRunner& = delete;

  [[nodiscard]] auto start() -> bool;

  void cancel();
  void update(float simulation_dt);
  void update_fixed_tick(
      const Game::Commander::CommanderPresentationTrace* commander = nullptr);
  void observe_rendered_frame(double frame_time_ms);
  void observe_rendered_frame(const ArenaRenderedFrameTimings& timings);
  void observe_commander_presentation(
      const Game::Commander::CommanderPresentationTrace& trace);
  void set_animation_time(float seconds);
  void report_external_issue(QString code, QString message);
  void set_duration_limit(float duration_seconds);

  void set_environment_snapshot(const ArenaEnvironmentSnapshot& snapshot);

  [[nodiscard]] auto definition() const noexcept -> const ArenaScenarioDefinition&;
  [[nodiscard]] auto elapsed_seconds() const noexcept -> float;
  [[nodiscard]] auto finished() const noexcept -> bool;
  [[nodiscard]] auto report() const noexcept -> const ArenaScenarioReport&;

  [[nodiscard]] auto live_battle_sides() const -> std::vector<ArenaBattleSideResult>;

  [[nodiscard]] auto events() const noexcept -> const std::vector<ArenaScenarioEvent>&;

  [[nodiscard]] auto
  weather_schedule() const noexcept -> const std::vector<ArenaTimedWeatherChange>&;
  [[nodiscard]] auto battle_decided() const noexcept -> bool;

  [[nodiscard]] auto group_entities(const QString& group) const
      -> const std::vector<Engine::Core::EntityID>&;
  [[nodiscard]] auto all_entities() const -> std::vector<Engine::Core::EntityID>;
  [[nodiscard]] auto issue_revision() const noexcept -> std::size_t;

  [[nodiscard]] auto write_artifacts(const QString& directory,
                                     QString* error = nullptr) const -> bool;

private:
  void update_at(float elapsed);
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

namespace Scenarios {

[[nodiscard]] auto definitions() -> const std::vector<ArenaScenarioDefinition>&;
[[nodiscard]] auto
find_definition(const QString& scenario_id) -> const ArenaScenarioDefinition*;

void register_runtime_definition(ArenaScenarioDefinition definition);

[[nodiscard]] auto select_definition_ids(const QString& selection,
                                         QString* error = nullptr) -> QStringList;

void clear_runtime_definitions();

} // namespace Scenarios

} // namespace Arena
