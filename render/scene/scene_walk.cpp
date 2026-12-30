#include <QDebug>
#include <QQuaternion>
#include <qglobal.h>
#include <qvectornd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <mutex>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "animation/bpat/bpat_registry.h"
#include "game/accessibility/team_identity.h"
#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/render_visibility_rules.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_catalog.h"
#include "game/units/troop_config.h"
#include "game/visuals/team_colors.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/creature/elephant/dimensions.h"
#include "render/creature/elephant/elephant_renderer_base.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/horse/horse_renderer_base.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/runtime/frame_control.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/instance_state.h"
#include "render/creature/humanoid/runtime/runtime_stats.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/pose_intent.h"
#include "render/creature/quadruped/render_stats.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/creature/species/animation_state_components.h"
#include "render/creature/wildlife/bird_flock_renderer.h"
#include "render/entity/building_collapse.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_worksite.h"
#include "render/entity/carried_load_renderer.h"
#include "render/entity/registry.h"
#include "render/entity/rider_seats.h"
#include "render/entity/selection_ring_layout.h"
#include "render/entity/structure_foundation.h"
#include "render/equipment/equipment_registry.h"
#include "render/equipment/render_archetype_registry.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/draw_queue.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/graphics_settings.h"
#include "render/frame/pass/frame_context.h"
#include "render/frame/pipeline/lod_selector.h"
#include "render/frame/pipeline/screen_metrics.h"
#include "render/frame/primitive_batch.h"
#include "render/frame/submitter.h"
#include "render/frame/unseen_submitter.h"
#include "render/frame/visibility_budget.h"
#include "render/frame/world_chunk.h"
#include "render/geom/mode_indicator.h"
#include "render/geom/primitives.h"
#include "render/profiling/frame_profile.h"
#include "render/scene/battle_render_optimizer.h"
#include "render/scene/construction_preview_pass.h"
#include "render/scene/primitive_flush_pass.h"
#include "render/scene/scene_renderer.h"
#include "render/scene/scene_walk_internal.h"
#include "render/scene/template_prewarm_catalog.h"
#include "render/scene/template_recorder.h"
#include "scene/camera.h"

namespace Render::GL {

namespace {

// The renderer keeps what it knows about each figure (its animation, its last
// footfall) in the world it drew last. A new world takes that over; the old one is
// never drawn again, so the two trade places and nothing is copied.
template <typename ComponentType>
void hand_over_render_component(Engine::Core::Entity& previous,
                                Engine::Core::Entity& current) {
  auto* const state = previous.get_component<ComponentType>();
  if (state == nullptr) {
    return;
  }
  if (auto* const current_state = current.get_component<ComponentType>()) {
    std::swap(*current_state, *state);
  } else {
    current.add_component<ComponentType>(std::move(*state));
  }
}

void hand_over_render_state(Engine::Core::World& previous,
                            Engine::Core::World& current) {
  for (Engine::Core::EntityID const id : current.render_unit_ids()) {
    auto* previous_entity = previous.get_entity(id);
    auto* current_entity = current.get_entity(id);
    if (previous_entity == nullptr || current_entity == nullptr) {
      continue;
    }
    hand_over_render_component<Render::Creature::HumanoidAnimationStateComponent>(
        *previous_entity, *current_entity);
    hand_over_render_component<Render::Creature::HorseAnimationStateComponent>(
        *previous_entity, *current_entity);
    hand_over_render_component<Render::Creature::HorseCompanyAnimationStateComponent>(
        *previous_entity, *current_entity);
    hand_over_render_component<Render::Creature::ElephantAnimationStateComponent>(
        *previous_entity, *current_entity);
    hand_over_render_component<Render::Creature::HorseAnatomyComponent>(
        *previous_entity, *current_entity);
    hand_over_render_component<Render::Creature::ElephantAnatomyComponent>(
        *previous_entity, *current_entity);
    hand_over_render_component<Render::Humanoid::HumanoidInstanceStateComponent>(
        *previous_entity, *current_entity);
  }
  // A saddle horse is an animal and no unit.
  for (Engine::Core::EntityID const id :
       current.registry().entities_with<Engine::Core::SaddleHorseComponent>()) {
    auto* previous_entity = previous.get_entity(id);
    if (previous_entity == nullptr) {
      continue;
    }
    auto& current_entity = *current.get_entity(id);
    hand_over_render_component<Render::Creature::HorseAnimationStateComponent>(
        *previous_entity, current_entity);
    hand_over_render_component<Render::Creature::HorseAnatomyComponent>(
        *previous_entity, current_entity);
  }
}

// The snapshot holds him where a tick left him. This is where he is by now.
void show_presented_commander(Engine::Core::World& world,
                              const Engine::Core::PresentedCommanderPose& shown) {
  if (auto* commander = world.get_entity(shown.entity_id)) {
    if (auto* sample = Engine::Core::get_or_add_component<
            Engine::Core::CommanderPresentationSampleComponent>(commander)) {
      sample->presented_position = {
          shown.position.x(), shown.position.y(), shown.position.z()};
      sample->presented_yaw = shown.yaw;
      sample->presented_mount_yaw = shown.mount_yaw;
      sample->presented_valid = true;
      sample->valid = true;
    }
  }
  if (auto* pose =
          world.try_get<Engine::Core::CreaturePresentationComponent>(shown.entity_id)) {
    pose->jump_height_offset = shown.lift;
  }
}

} // namespace

void Renderer::refresh_billboard_basis() {
  if (m_camera == nullptr) {
    return;
  }
  const QMatrix4x4 view = m_camera->get_view_matrix();
  m_billboard_right = QVector3D(view(0, 0), view(0, 1), view(0, 2));
  m_billboard_up = QVector3D(view(1, 0), view(1, 1), view(1, 2));
  QVector3D const view_forward =
      QVector3D::crossProduct(m_billboard_right, m_billboard_up).normalized();

  float const tilt_sin = std::sin(Render::Geom::k_indicator_tilt_radians);
  float const tilt_cos = std::cos(Render::Geom::k_indicator_tilt_radians);
  m_billboard_up = (m_billboard_up * tilt_cos - view_forward * tilt_sin).normalized();
  m_billboard_forward =
      QVector3D::crossProduct(m_billboard_right, m_billboard_up).normalized();
}

auto Renderer::compute_rpg_lens_gap(Engine::Core::World& world) const
    -> LensGapExclusion {
  constexpr float k_rpg_lens_gap_slack = 0.35F;
  constexpr float k_rpg_lens_gap_focus_radius = 0.45F;

  LensGapExclusion rpg_lens_gap;
  if (!m_view.rpg_lens_gap_applies() || m_camera == nullptr) {
    return rpg_lens_gap;
  }

  auto const focus = m_view.rpg_camera_focus();
  auto const* focus_transform = world.try_get<Engine::Core::TransformComponent>(focus);
  if (focus_transform == nullptr) {
    return rpg_lens_gap;
  }

  const QVector3D eye = m_camera->get_position();
  const float to_focus_x = focus_transform->position.x - eye.x();
  const float to_focus_z = focus_transform->position.z - eye.z();
  const float focus_distance = std::hypot(to_focus_x, to_focus_z);
  const float gap_length = focus_distance - k_rpg_lens_gap_slack;
  if (gap_length <= 0.0F || focus_distance <= 0.0001F) {
    return rpg_lens_gap;
  }

  rpg_lens_gap.enabled = true;
  rpg_lens_gap.focus_entity_id = focus;
  rpg_lens_gap.eye_x = eye.x();
  rpg_lens_gap.eye_z = eye.z();
  rpg_lens_gap.axis_x = to_focus_x / focus_distance;
  rpg_lens_gap.axis_z = to_focus_z / focus_distance;
  rpg_lens_gap.length = gap_length;
  rpg_lens_gap.focus_radius = k_rpg_lens_gap_focus_radius;
  rpg_lens_gap.focus_x = focus_transform->position.x;
  rpg_lens_gap.focus_y = focus_transform->position.y;
  if (auto const* pose =
          world.try_get<Engine::Core::CreaturePresentationComponent>(focus)) {
    rpg_lens_gap.focus_y += pose->jump_height_offset;
  }
  rpg_lens_gap.focus_z = focus_transform->position.z;
  return rpg_lens_gap;
}

auto Renderer::frame_screen_metrics() const -> Render::Pipeline::ScreenMetrics {
  if (m_camera == nullptr || m_viewport_height <= 0) {
    return {};
  }
  return Render::Pipeline::ScreenMetrics::from_viewport(m_camera->get_fov(),
                                                        m_viewport_height);
}

namespace {

struct GroundUse {
  Game::Units::SpawnType type;
  float settled{1.0F};
};

// What takes the ground at an entity: a building that stands or one that goes up.
auto ground_use(const Engine::Core::World& world,
                Engine::Core::EntityID id) -> std::optional<GroundUse> {
  if (auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
      unit != nullptr) {
    return GroundUse{.type = unit->spawn_type};
  }
  auto const* site = world.try_get<Engine::Core::ConstructionPreviewComponent>(id);
  auto const type = site != nullptr
                        ? Game::Units::spawn_typeFromString(site->product_type)
                        : std::nullopt;
  if (!type) {
    return std::nullopt;
  }
  // The ground is painted anew at every step, so there are not many of them.
  constexpr float k_steps = 16.0F;
  return GroundUse{.type = *type,
                   .settled = std::round(site->progress * k_steps) / k_steps};
}

template <typename Visit>
void for_each_ground_use(Engine::Core::World& world, Visit&& visit) {
  for (auto [id, building, at] :
       world
           .view<Engine::Core::BuildingComponent, Engine::Core::TransformComponent>()) {
    (void)building;
    if (auto const use = ground_use(world, id); use && use->settled > 0.0F) {
      visit(*use, at);
    }
  }
}

auto ground_footprint(const GroundUse& use, const Engine::Core::TransformComponent& at)
    -> Render::Ground::BuildingGroundFootprint {
  using Registry = Game::Systems::BuildingCollisionRegistry;
  auto const body = Registry::rotate_body_offset(
      Registry::get_building_body(std::string(Game::Units::spawn_type_name(use.type))),
      at.rotation.y);
  return {.x = at.position.x + body.offset_x,
          .z = at.position.z + body.offset_z,
          .half_width = std::max(body.width * 0.5F, 0.75F),
          .half_depth = std::max(body.depth * 0.5F, 0.75F),
          .yaw_degrees = at.rotation.y,
          .settled = use.settled,
          .dwelling = !Game::Units::is_field_defence(use.type)};
}

} // namespace

void Renderer::refresh_building_ground_from(Engine::Core::World& world) {
  std::uint64_t signature = 1469598103934665603ULL;
  std::size_t count = 0U;
  for_each_ground_use(
      world, [&](const GroundUse& use, const Engine::Core::TransformComponent& at) {
        for (float const value :
             {at.position.x, at.position.z, at.rotation.y, 2.0F * use.settled}) {
          signature ^= static_cast<std::uint64_t>(std::llround(value * 8.0F));
          signature *= 1099511628211ULL;
        }
        signature ^= static_cast<std::uint64_t>(use.type) + 1U;
        signature *= 1099511628211ULL;
        ++count;
      });
  if (signature != m_building_ground_signature || m_building_ground.revision == 0U) {
    m_building_ground_signature = signature;
    m_building_ground.revision = Render::Ground::next_building_ground_revision();
    m_building_ground.footprints.clear();
    m_building_ground.footprints.reserve(count);
    for_each_ground_use(
        world, [&](const GroundUse& use, const Engine::Core::TransformComponent& at) {
          m_building_ground.footprints.push_back(ground_footprint(use, at));
        });
  }

  const auto& fx = world.render_effects_frame();
  std::vector<Render::Ground::ShrineCorruptionCircle> circles;
  circles.reserve(fx.shrine_corruptions.size());
  for (const auto& c : fx.shrine_corruptions) {
    circles.push_back(
        {.x = c.position.x(), .z = c.position.z(), .radius = c.radius, .seed = c.seed});
  }
  if (circles.empty() && fx.shrine_pulses.empty() && !fx.has_sepulcher_shrines) {
    for (auto [id, building, unit, tr] :
         world.view<const Engine::Core::BuildingComponent,
                    const Engine::Core::UnitComponent,
                    const Engine::Core::TransformComponent>()) {
      (void)building;
      if (unit.health > 0 && unit.spawn_type == Game::Units::SpawnType::Barracks &&
          unit.nation_id == Game::Systems::NationID::IronSepulcher &&
          unit.owner_id > 0) {
        circles.push_back({.x = tr.position.x,
                           .z = tr.position.z,
                           .radius = 16.0F,
                           .seed = static_cast<std::uint32_t>(id * 2654435761ULL)});
      }
    }
  }
  const bool has_sepulcher_shrines = fx.has_sepulcher_shrines || !circles.empty();

  std::vector<Render::Ground::ShrinePulseWave> pulses;
  pulses.reserve(fx.shrine_pulses.size());
  for (const auto& p : fx.shrine_pulses) {
    pulses.push_back({.x = p.position.x(),
                      .y = p.position.y(),
                      .z = p.position.z(),
                      .radius = p.radius,
                      .progress = p.progress,
                      .purifying = p.purifying,
                      .seed = p.seed});
  }

  std::uint64_t chash = 1469598103934665603ULL;
  auto mix = [&chash](std::int64_t v) {
    chash ^= static_cast<std::uint64_t>(v);
    chash *= 1099511628211ULL;
  };
  for (const auto& c : circles) {
    mix(static_cast<std::int64_t>(std::lround(c.x * 16.0F)));
    mix(static_cast<std::int64_t>(std::lround(c.z * 16.0F)));
    mix(static_cast<std::int64_t>(std::lround(c.radius * 16.0F)));
    mix(static_cast<std::int64_t>(c.seed));
  }
  for (const auto& p : pulses) {
    mix(static_cast<std::int64_t>(std::lround(p.x * 16.0F)));
    mix(static_cast<std::int64_t>(std::lround(p.z * 16.0F)));
    mix(static_cast<std::int64_t>(std::lround(p.progress * 512.0F)));
    mix(p.purifying ? 1 : 0);
  }
  mix(static_cast<std::int64_t>(circles.size()));
  mix(static_cast<std::int64_t>(pulses.size()));
  mix(has_sepulcher_shrines ? 1 : 0);

  if (chash != m_building_ground.corruption_revision) {
    m_building_ground.shrine_corruptions = std::move(circles);
    m_building_ground.shrine_pulses = std::move(pulses);
    m_building_ground.corruption_revision = chash;
    m_building_ground.has_sepulcher_shrines = has_sepulcher_shrines;
  }
}

// The first frames of a match are drawn before the simulation has published a
// snapshot, so the terrain baked its town ground for no buildings and baked it
// again, for all of them, once the loading screen had gone: 90 ms in a city.
// Called while the match loads, when nothing else reads the world.
void Renderer::prime_building_ground(Engine::Core::World& world) {
  refresh_building_ground_from(world);
}

void Renderer::render_world(Engine::Core::World* world) {
  if (m_paused.load()) {
    return;
  }
  if (world == nullptr) {
    return;
  }

  auto& profile = Render::Profiling::global_profile();
  Render::Profiling::PhaseScope const submit_scope(&profile,
                                                   Render::Profiling::Phase::Submit);

  Engine::Core::World* const simulation_world = world;
  if (m_cached_world != nullptr && m_cached_world != simulation_world) {
    m_render_world_snapshot.reset();
  }
  std::shared_ptr<Engine::Core::World> render_snapshot;
  {
    Render::Profiling::PhaseScope const snapshot_scope(
        &profile, Render::Profiling::Phase::Snapshot);
    simulation_world->ensure_render_snapshot();
    render_snapshot = simulation_world->acquire_render_snapshot();
    if (render_snapshot == nullptr) {
      return;
    }
    if (m_render_world_snapshot != nullptr &&
        m_render_world_snapshot.get() != render_snapshot.get()) {
      hand_over_render_state(*m_render_world_snapshot, *render_snapshot);
    }

    m_render_world_snapshot = render_snapshot;
    world = render_snapshot.get();
  }

  std::lock_guard<std::recursive_mutex> const guard(world->get_entity_mutex());

  if (m_presented_commander.has_value()) {
    show_presented_commander(*world, *m_presented_commander);
  }
  seat_riders(*world, world_view(), m_accumulated_time);

  m_farm_activity.begin_frame(world, m_accumulated_time, simulation_world);

  {
    const auto& lighting = environment_lighting();
    const auto& key = lighting.primary_color;
    const float key_luma = ((key.x() * 0.30F) + (key.y() * 0.59F) + (key.z() * 0.11F)) *
                           lighting.primary_intensity;
    m_home_activity.set_night(std::clamp((0.46F - key_luma) / 0.28F, 0.0F, 1.0F));
  }
  m_home_activity.begin_frame(world, m_accumulated_time, simulation_world);
  const auto* owners = world_view().owners();
  const bool games = owners && world_view().terrain_or_empty().arena_games() &&
                     m_home_activity.spectators_per_bay > 0;
  m_home_activity.mood.begin_frame(m_home_activity.actors_allowed || games ? world
                                                                           : nullptr,
                                   owners,
                                   {.world = games ? simulation_world : nullptr,
                                    .player = games ? owners->get_local_player_id() : 0,
                                    .time = m_accumulated_time});

  m_cached_world = simulation_world;

  refresh_building_ground_from(*world);

  const bool visibility_enabled = world_view().has_visibility();
  std::span<const Engine::Core::EntityID> const unit_ids = world->render_unit_ids();
  std::span<const Engine::Core::EntityID> const building_ids =
      world->render_building_ids();
  std::span<const Engine::Core::EntityID> const other_ids = world->render_other_ids();

  const auto& gfx_settings = Render::GraphicsSettings::instance();
  const auto& batch_config = gfx_settings.batching_config();
  const bool full_creature_detail =
      m_view.force_full_creature_lod() || !gfx_settings.creature_lod_enabled();

  float camera_height = 0.0F;
  if (m_camera != nullptr) {
    camera_height = m_camera->get_position().y();
  }

  m_submission_visibility.set_lens_gap(compute_rpg_lens_gap(*world));

  ++m_frame_counter;

  int visible_unit_count = 0;
  static thread_local std::vector<UnitRenderEntry> unit_entries;
  static thread_local std::vector<RenderEntry> building_entries;
  static thread_local std::vector<RenderEntry> other_entries;
  unit_entries.clear();
  building_entries.clear();
  other_entries.clear();
  unit_entries.reserve(unit_ids.size());
  building_entries.reserve(building_ids.size());
  other_entries.reserve(other_ids.size());

  collect_unit_entries(
      *world, unit_ids, visibility_enabled, unit_entries, visible_unit_count);

  std::stable_sort(unit_entries.begin(),
                   unit_entries.end(),
                   [](const UnitRenderEntry& lhs, const UnitRenderEntry& rhs) {
                     if (lhs.distance_sq != rhs.distance_sq) {
                       return lhs.distance_sq < rhs.distance_sq;
                     }
                     return lhs.entity_id < rhs.entity_id;
                   });

  collect_non_unit_entries(
      *world, building_ids, 8.0F, visibility_enabled, building_entries);
  // The longest of them is a galley at its quay.
  collect_non_unit_entries(*world, other_ids, 6.0F, visibility_enabled, other_entries);

  m_unit_render_cache.prune(m_frame_counter);
  m_model_matrix_cache.prune(m_frame_counter);
  m_battle_optimizer.set_visible_unit_count(visible_unit_count);
  const auto& optimizer_frame_snapshot = m_battle_optimizer.frame();
  Render::BattleRenderOptimizer::FrameStats optimizer_stats;
  auto& frame_profile = Render::Profiling::global_profile();
  uint32_t const optimizer_frame = optimizer_frame_snapshot.frame;

  float batching_ratio =
      gfx_settings.calculate_batching_ratio(visible_unit_count, camera_height);

  float const batching_boost = optimizer_frame_snapshot.batching_boost();
  batching_ratio = std::min(1.0F, batching_ratio * batching_boost);

  static thread_local PrimitiveBatcher batcher;
  batcher.clear();
  if (batching_ratio > 0.0F) {
    batcher.reserve(2000, 4000, 500);
  }

  float const full_shader_max_distance_sq =
      Render::Pipeline::compute_full_detail_max_distance_sq(
          batching_ratio, batch_config.force_batching);

  BatchingSubmitter batch_submitter(this, &batcher);

  const DrawResources* res = resources();

  const UnitSubmitContext submit_ctx{
      .world = world,
      .resources = res,
      .batch_submitter = &batch_submitter,
      .optimizer = &optimizer_frame_snapshot,
      .optimizer_stats = &optimizer_stats,
      .screen_metrics = frame_screen_metrics(),
      .batching_ratio = batching_ratio,
      .full_shader_max_distance_sq = full_shader_max_distance_sq,
      .optimizer_frame = optimizer_frame,
      .visible_unit_count = visible_unit_count,
      .force_batching = batch_config.force_batching,
      .never_batch = batch_config.never_batch,
      .full_creature_detail = full_creature_detail,
      .low_detail = gfx_settings.quality() == Render::GraphicsQuality::Low,
      .visibility_enabled = visibility_enabled};

  static thread_local std::vector<UnitDrawPlan> unit_plans;
  unit_plans.resize(unit_entries.size());
  for (std::size_t i = 0; i < unit_entries.size(); ++i) {
    unit_plans[i] = plan_unit_entry(unit_entries[i], submit_ctx);
  }

  prepare_unit_plans(unit_entries, unit_plans, frame_profile);

  m_deferred_poses.begin_frame(m_accumulated_time);
  m_creature_submission.set_deferred_poses(&m_deferred_poses);
  Render::Creature::Pipeline::SubmitStats submitted;
  for (std::size_t i = 0; i < unit_entries.size(); ++i) {
    auto& plan = unit_plans[i];
    submitted +=
        submit_unit_entry(unit_entries[i],
                          plan,
                          submit_ctx,
                          (plan.preparer != nullptr && i < m_unit_preparations.size())
                              ? &m_unit_preparations[i]
                              : nullptr);
  }

  m_battle_optimizer.commit_frame_stats(optimizer_stats);

  frame_profile.visible_soldiers = submitted.lod_full + submitted.lod_minimal;
  frame_profile.soldiers_lod_full = submitted.lod_full;
  frame_profile.soldiers_lod_minimal = submitted.lod_minimal;

  for (const auto& entry : building_entries) {
    submit_non_unit_entry(entry, world, res);
  }

  for (const auto& entry : other_entries) {
    submit_non_unit_entry(entry, world, res);
  }

  m_creature_submission.set_deferred_poses(nullptr);
  // end_frame() waits for them.
  m_prepare_pool.start(m_deferred_poses.batch_count(), [this](std::size_t batch) {
    m_deferred_poses.compose_batch(batch);
  });

  Render::GL::submit_carried_loads(
      world, batch_submitter, &m_submission_visibility, m_camera);

  Render::GL::Wildlife::submit_bird_flocks(
      world_view(), batch_submitter, &m_submission_visibility, m_camera);

  {
    Render::Pass::FrameContext pass_ctx;
    pass_ctx.renderer = this;
    pass_ctx.world = world;
    pass_ctx.queue = m_active_queue;
    pass_ctx.frame_counter = m_frame_counter;
    pass_ctx.view_proj = m_view_proj;
    pass_ctx.primitive_batcher = &batcher;
    pass_ctx.visibility = world_view().visibility();
    pass_ctx.visibility_enabled = visibility_enabled;
    pass_ctx.light_direction = m_light_dir;
    pass_ctx.ambient_strength = m_ambient_strength;

    m_world_passes.execute(pass_ctx);
  }
}

} // namespace Render::GL
