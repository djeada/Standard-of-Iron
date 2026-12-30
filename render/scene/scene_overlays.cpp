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
#include "game/core/component.h"
#include "game/core/height_over_ground.h"
#include "game/core/world.h"
#include "game/formation/unit_layout.h"
#include "game/map/render_visibility_rules.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_catalog.h"
#include "game/units/troop_config.h"
#include "game/visuals/tactical_palette.h"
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

constexpr float k_selection_marker_thickness = 0.078F;
constexpr float k_selection_marker_min_thickness = 0.036F;
constexpr float k_selected_marker_alpha = 0.64F;
constexpr float k_hovered_marker_alpha = 0.55F;
const QVector3D k_selected_marker_color(1.0F, 0.80F, 0.42F);
const QVector3D k_hovered_marker_color(0.96F, 0.93F, 0.80F);
constexpr QVector3D k_lime = Game::Visuals::overlay_color(Game::Visuals::k_lime);
constexpr float k_lime_alpha = 0.95F;
constexpr float k_hovered_lime_alpha = 0.50F;
// The friendly "hidden in the woods" ring: leaf green and dotted, so it reads
// apart from the warm selection ring by pattern as well as by colour.
constexpr float k_sheltered_marker_alpha = 0.50F;
const QVector3D k_sheltered_marker_color(0.46F, 0.86F, 0.38F);
constexpr float k_commander_marker_radius = 1.15F;
constexpr float k_commander_marker_thickness = 0.045F;
constexpr float k_commander_marker_alpha = 0.95F;
const QVector3D k_commander_marker_color(0.86F, 0.55F, 0.13F);

auto formed_layout_indicator(const Engine::Core::Entity& entity,
                             const Game::Formation::UnitLayoutLibrary& layouts)
    -> std::optional<Render::Geom::LayoutIndicator> {
  using Indicator = Render::Geom::LayoutIndicator;
  using Shape = Game::Formation::UnitLayoutShape;
  const auto* registry = entity.registry();
  if (registry == nullptr) {
    return std::nullopt;
  }
  const auto* layout =
      registry->try_get<Engine::Core::UnitLayoutStateComponent>(entity.get_id());
  if (layout == nullptr || !layout->is_formed()) {
    return std::nullopt;
  }
  if (const auto* traversal =
          registry->try_get<Engine::Core::UnitTraversalLayoutStateComponent>(
              entity.get_id());
      traversal != nullptr && traversal->active) {
    return std::nullopt;
  }
  const auto shape = layouts.style(layout->layout_id).shape;
  // A command retinue can also stand in an arc. Only locked defensive
  // layouts warrant a shield symbol.
  if (layout->state ==
      static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Defensive)) {
    if (shape == Shape::Shell) {
      return Indicator::Testudo;
    }
    if (shape == Shape::Arc) {
      return Indicator::ShieldWall;
    }
  }
  if (shape == Shape::Wedge) {
    return Indicator::Wedge;
  }
  if (shape == Shape::LooseOrder) {
    return Indicator::LooseOrder;
  }
  return std::nullopt;
}

auto resolved_individuals_per_unit(const Engine::Core::UnitComponent& unit_comp)
    -> int {
  return Game::Systems::FormationCombat::resolve_definition(unit_comp).total_count;
}

[[nodiscard]] auto preview_structure_spawn_type(const Engine::Core::World& world,
                                                Engine::Core::EntityID id)
    -> std::optional<Game::Units::SpawnType> {
  if (const auto* site = world.try_get<Engine::Core::WallConstructionSiteComponent>(id);
      site != nullptr) {
    return site->product_type;
  }
  if (const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
      unit != nullptr) {
    return unit->spawn_type;
  }
  if (const auto* preview =
          world.try_get<Engine::Core::ConstructionPreviewComponent>(id);
      preview != nullptr && !preview->product_type.empty()) {
    Game::Units::SpawnType type{};
    if (Game::Units::try_parse_spawn_type(QString::fromStdString(preview->product_type),
                                          type) &&
        Game::Units::is_building_spawn(type)) {
      return type;
    }
  }
  return std::nullopt;
}

} // namespace

void Renderer::enqueue_commander_marker(Engine::Core::Entity* entity,
                                        Engine::Core::TransformComponent* transform,
                                        int owner_id) {
  if (entity == nullptr || entity->registry() == nullptr || transform == nullptr ||
      m_view.world_render_mode() == WorldRenderMode::Rpg ||
      owner_id != m_view.local_owner_id() || !command_marks_visible()) {
    return;
  }
  auto const& registry = *entity->registry();
  auto const* unit = registry.try_get<Engine::Core::UnitComponent>(entity->get_id());
  if (unit == nullptr || unit->health <= 0 ||
      registry.try_get<Engine::Core::CommanderComponent>(entity->get_id()) == nullptr) {
    return;
  }
  auto const root = Render::Entity::resolve_formation_root(entity, *transform);
  QVector3D const center =
      world_view().terrain_or_empty().resolve_surface_world_position(
          root.position.x(), root.position.z(), 0.0F, root.position.y());
  GroundMarkerCmd ring;
  ring.center = center + QVector3D(0.0F, 0.07F, 0.0F);
  ring.outer_radius = k_commander_marker_radius;
  ring.thickness = k_commander_marker_thickness;
  ring.pattern = Game::Accessibility::TeamPattern::DoubleRing;
  ring.color = k_commander_marker_color;
  ring.alpha = k_commander_marker_alpha;
  ground_marker(ring);
}

namespace {

// Lime poured around the ground a building takes.
auto plot_outline(const Game::Systems::TurnedBox& plot,
                  const Engine::Core::TransformComponent& transform)
    -> GroundMarkerCmd {
  constexpr float k_margin = 0.35F;
  constexpr float k_lift = 0.06F;
  GroundMarkerCmd outline;
  outline.center = {plot.center_x, transform.position.y + k_lift, plot.center_z};
  outline.outer_radius = plot.half_x + k_margin;
  outline.half_depth = plot.half_z + k_margin;
  outline.facing_degrees = transform.rotation.y;
  outline.shape = GroundMarkerShape::Plot;
  outline.color = k_lime;
  outline.alpha = k_lime_alpha;
  return outline;
}

// A shrine and the pit of a gold vein are held like a barracks but have no hall. They
// are round places in the open and get a ring.
auto building_outline(const Engine::Core::Entity& entity,
                      const Engine::Core::UnitComponent& unit,
                      const Engine::Core::TransformComponent& transform)
    -> GroundMarkerCmd {
  const auto& registry = *entity.registry();
  const auto id = entity.get_id();
  GroundMarkerCmd outline =
      plot_outline(building_plot(unit.spawn_type,
                                 transform,
                                 registry.try_get<Engine::Core::BuildingComponent>(id)),
                   transform);
  const auto* look = registry.try_get<Engine::Core::RenderableComponent>(id);
  if (unit.spawn_type == Game::Units::SpawnType::Barracks && look != nullptr &&
      !look->structure_foundation_visible) {
    constexpr float k_open_place_radius = 2.4F;
    outline.shape = GroundMarkerShape::Ring;
    outline.center.setX(transform.position.x);
    outline.center.setZ(transform.position.z);
    outline.outer_radius = k_open_place_radius;
  }
  return outline;
}

} // namespace

void Renderer::enqueue_selection_ring(Engine::Core::Entity* entity,
                                      Engine::Core::TransformComponent* transform,
                                      Engine::Core::UnitComponent* unit_comp,
                                      bool selected,
                                      bool hovered,
                                      bool sheltered,
                                      int individual_limit) {
  if ((!selected && !hovered && !sheltered) || (transform == nullptr) ||
      !command_marks_visible()) {
    return;
  }

  if (m_view.world_render_mode() == WorldRenderMode::Rpg && entity != nullptr &&
      entity->get_id() == m_view.rpg_camera_focus()) {

    return;
  }

  if (entity != nullptr && unit_comp != nullptr &&
      Game::Units::is_building_spawn(unit_comp->spawn_type)) {
    GroundMarkerCmd outline = building_outline(*entity, *unit_comp, *transform);
    if (!selected) {
      outline.alpha = k_hovered_lime_alpha;
    }
    ground_marker(outline);
    return;
  }

  float ring_size = 0.5F;
  float const ring_offset = 0.05F;
  float ground_offset = 0.0F;
  float scale_y = 1.0F;
  std::vector<SelectionRingPlacement> placements;

  if (unit_comp != nullptr) {
    auto troop_type_opt = Game::Units::spawn_typeToTroopType(unit_comp->spawn_type);
    const auto& config = *world_view().troop_config();

    const auto* profile_ptr =
        troop_type_opt
            ? world_view().find_troop_profile(unit_comp->nation_id, *troop_type_opt)
            : nullptr;
    if (profile_ptr != nullptr) {
      const auto& profile = *profile_ptr;
      auto const formation =
          Game::Systems::FormationCombat::resolve_definition(*unit_comp);
      int const individuals_per_unit = resolved_individuals_per_unit(*unit_comp);

      ring_size =
          Detail::selection_ring_visual_size(config,
                                             unit_comp->spawn_type,
                                             individuals_per_unit,
                                             profile.visuals.selection_ring_size,
                                             formation.spacing);
      ground_offset = profile.visuals.selection_ring_ground_offset;

      auto const* formation_presentation =
          entity != nullptr
              ? entity->get_component<Engine::Core::FormationPresentationComponent>()
              : nullptr;
      std::span<const Engine::Core::FormationSoldierPresentation> soldiers;
      if (formation_presentation != nullptr) {
        soldiers = formation_presentation->soldiers;
      }

      std::span<const Render::Entity::FormationInstance> body_slots;
      float elevation = 0.0F;
      if (entity != nullptr && entity->registry() != nullptr) {
        auto const& registry = *entity->registry();
        elevation = Engine::Core::height_over_ground(registry, entity->get_id());
        auto const* creature =
            registry.try_get<Engine::Core::CreaturePresentationComponent>(
                entity->get_id());
        auto const* instance_state =
            registry.try_get<Render::Humanoid::HumanoidInstanceStateComponent>(
                entity->get_id());
        body_slots = selection_ring_body_slots(
            creature != nullptr && creature->is_constructing &&
                unit_comp->spawn_type == Game::Units::SpawnType::Builder,
            instance_state != nullptr ? &instance_state->layout : nullptr,
            soldiers.size());
      }

      auto const root = Render::Entity::resolve_formation_root(entity, *transform);
      placements = build_selection_ring_layout({.soldiers = soldiers,
                                                .ring_size = ring_size,
                                                .position = root.position,
                                                .yaw_degrees = root.yaw,
                                                .elevation = elevation,
                                                .body_slots = body_slots});
    } else {

      ring_size = config.get_selection_ring_size(unit_comp->spawn_type);
      ground_offset = config.get_selection_ring_ground_offset(unit_comp->spawn_type);
    }
  }
  if (transform != nullptr) {
    scale_y = transform->scale.y;
  }

  if (placements.empty()) {
    placements.push_back({transform->position.x, transform->position.z, ring_size});
  }

  const auto ring_pattern =
      Game::Accessibility::TeamIdentity::patterns_enabled() && unit_comp != nullptr
          ? Game::Accessibility::TeamIdentity::pattern_for_slot(unit_comp->owner_id)
          : Game::Accessibility::TeamPattern::Solid;

  // A company is shown when its centre is in sight, but its men spread wider
  // than that: a ring under one standing in the fog would give him away.
  const bool hide_in_fog = unit_comp != nullptr &&
                           unit_comp->owner_id != m_view.local_owner_id() &&
                           non_local_unit_visibility_filter_enabled();
  const auto& terrain_service = world_view().terrain_or_empty();
  const auto count =
      individual_limit > 0
          ? std::min(placements.size(), static_cast<std::size_t>(individual_limit))
          : placements.size();
  for (std::size_t sample = 0; sample < count; ++sample) {
    const auto& placement = placements[Render::Pipeline::representative_slot(
        sample, count, placements.size())];
    QVector3D const under_his_feet = terrain_service.resolve_surface_world_position(
        placement.world_x,
        placement.world_z,
        placement.elevation,
        transform->position.y - ground_offset * scale_y);

    if (!selected && !hovered && !sheltered) {
      continue;
    }
    if (hide_in_fog && !m_submission_visibility
                            .evaluate_sphere(under_his_feet,
                                             placement.ring_size,
                                             SubmissionFogMode::VisibleOnly,
                                             FogExtent::Anchor)
                            .fog_visible) {
      continue;
    }

    GroundMarkerCmd marker;
    marker.center = under_his_feet + QVector3D(0.0F, ring_offset, 0.0F);
    marker.outer_radius = placement.ring_size;
    marker.thickness = std::max(k_selection_marker_min_thickness,
                                placement.ring_size * k_selection_marker_thickness);
    marker.pattern = ring_pattern;
    marker.color = selected ? k_selected_marker_color : k_hovered_marker_color;
    marker.alpha = selected ? k_selected_marker_alpha : k_hovered_marker_alpha;
    if (!selected && !hovered) {
      marker.pattern = Game::Accessibility::TeamPattern::Dotted;
      marker.color = k_sheltered_marker_color;
      marker.alpha = k_sheltered_marker_alpha;
    }
    marker.focused = hovered;
    ground_marker(marker);
  }
}

void Renderer::enqueue_layout_indicator(const UnitRenderEntry& entry,
                                        float focal_length_px) {
  const auto* layouts = world_view().unit_layouts();
  if (m_layout_indicator_count >= k_max_layout_indicators || layouts == nullptr ||
      entry.entity == nullptr || entry.unit == nullptr || entry.unit->health <= 0 ||
      entry.transform == nullptr || !order_markers_visible_for_owner(entry.owner_id)) {
    return;
  }
  const auto indicator = formed_layout_indicator(*entry.entity, *layouts);
  if (!indicator) {
    return;
  }

  // Keep the glyph a fixed size on screen, lifting it clear of the order
  // icon when both are present. Only on-screen anchors consume the budget.
  const auto& position = entry.transform->position;
  QVector3D anchor(position.x, position.y + entry.indicator_height, position.z);
  const auto clip = m_view_proj * QVector4D(anchor, 1.0F);
  if (clip.w() <= 0.0F || std::abs(clip.x()) > clip.w() ||
      std::abs(clip.y()) > clip.w() || std::abs(clip.z()) > clip.w()) {
    return;
  }
  constexpr float k_layout_pixels = 20.0F;
  const float size = focal_length_px > 0.0F
                         ? k_layout_pixels * clip.w() / focal_length_px
                         : Render::Geom::indicator_world_size();
  const float clearance = Game::Systems::activity_is_noteworthy(entry.activity)
                              ? 0.5F * Render::Geom::indicator_world_size()
                              : 0.0F;
  anchor += m_billboard_up * (clearance + 0.6F * size);
  QMatrix4x4 model;
  model.setColumn(0, QVector4D(m_billboard_right * size, 0.0F));
  model.setColumn(1, QVector4D(m_billboard_up * size, 0.0F));
  model.setColumn(2, QVector4D(m_billboard_forward * size, 0.0F));
  model.setColumn(3, QVector4D(anchor, 1.0F));
  mode_indicator(model,
                 static_cast<int>(*indicator),
                 k_selected_marker_color,
                 Render::Geom::k_indicator_alpha);
  ++m_layout_indicator_count;
}

void Renderer::enqueue_activity_indicator(Engine::Core::EntityID entity_id,
                                          Engine::Core::TransformComponent* transform,
                                          const Game::Systems::UnitActivity& activity,
                                          int owner_id,
                                          float anchor_height,
                                          float distance_sq) {
  if (transform == nullptr || !order_markers_visible_for_owner(owner_id)) {
    return;
  }
  if (!Game::Systems::activity_is_noteworthy(activity) ||
      !Render::Geom::indicator_has_glyph(activity.kind)) {
    return;
  }

  float const distance_fade = Render::Geom::indicator_distance_fade(distance_sq);
  if (distance_fade <= 0.02F) {
    return;
  }

  float const height =
      anchor_height > 0.0F ? anchor_height : Render::Geom::k_indicator_height_base;
  float const scale = Render::Geom::indicator_world_size();
  QVector3D const pos(
      transform->position.x, transform->position.y + height, transform->position.z);

  if (m_camera != nullptr) {
    QVector4D const clip_pos = m_view_proj * QVector4D(pos, 1.0F);
    if (clip_pos.w() > 0.0F) {
      float const inv_w = 1.0F / clip_pos.w();
      float const ndc_x = clip_pos.x() * inv_w;
      float const ndc_y = clip_pos.y() * inv_w;
      float const ndc_z = clip_pos.z() * inv_w;

      constexpr float margin = Render::Geom::k_frustum_cull_margin;
      if (ndc_x < -margin || ndc_x > margin || ndc_y < -margin || ndc_y > margin ||
          ndc_z < -1.0F || ndc_z > 1.0F) {
        return;
      }
    }
  }

  QMatrix4x4 indicator_model;
  indicator_model.setColumn(0, QVector4D(m_billboard_right * scale, 0.0F));
  indicator_model.setColumn(1, QVector4D(m_billboard_up * scale, 0.0F));
  indicator_model.setColumn(2, QVector4D(m_billboard_forward * scale, 0.0F));
  indicator_model.setColumn(3, QVector4D(pos, 1.0F));

  mode_indicator(indicator_model,
                 static_cast<int>(activity.kind),
                 Render::Geom::indicator_color(activity.kind, activity.state),
                 Render::Geom::indicator_state_alpha(activity.state) * distance_fade);
  Render::Profiling::CombatAnimationDiagnostics::instance().record_mode_indicator(
      entity_id);
}

// A strip over the site, turned to the camera: lime for what is done.
void Renderer::show_work_done(const QVector3D& at, float progress) {
  constexpr float k_half_length = 0.65F;
  constexpr float k_half_width = 0.05F;
  auto const strip = [&](float from, float to, const QVector3D& color, float alpha) {
    QMatrix4x4 model;
    model.setColumn(0,
                    QVector4D(m_billboard_right * (k_half_length * (to - from)), 0.0F));
    model.setColumn(1, QVector4D(m_billboard_up * k_half_width, 0.0F));
    model.setColumn(2, QVector4D(m_billboard_forward, 0.0F));
    model.setColumn(
        3,
        QVector4D(at + (m_billboard_right * (k_half_length * (from + to - 1.0F))),
                  1.0F));
    mesh(resources()->quad(), model, color, resources()->white(), alpha);
  };
  float const done = std::clamp(progress, 0.0F, 1.0F);
  strip(0.0F, done, k_lime, 0.95F);
  strip(done, 1.0F, k_lime * 0.16F, 0.55F);
}

void Renderer::render_construction_previews(Engine::Core::World* world,
                                            const Game::Map::VisibilityService* vis,
                                            bool visibility_enabled) {
  if (world == nullptr || m_entity_registry == nullptr) {
    return;
  }

  (void)vis;

  auto render_preview_like_entity = [&](Engine::Core::Entity* entity,
                                        float alpha_multiplier,
                                        float progress,
                                        bool under_construction,
                                        bool allowed) {
    if (entity == nullptr) {
      return;
    }

    auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    auto* renderable = entity->get_component<Engine::Core::RenderableComponent>();
    if (transform == nullptr || renderable == nullptr) {
      return;
    }

    const float preview_x = transform->position.x;
    const float preview_z = transform->position.z;

    int preview_owner = m_view.local_owner_id();
    if (const auto* preview =
            entity->get_component<Engine::Core::ConstructionPreviewComponent>()) {
      preview_owner = preview->owner_id;
    } else if (const auto* site =
                   entity
                       ->get_component<Engine::Core::WallConstructionSiteComponent>()) {
      preview_owner = site->owner_id;
    }

    const bool filter_preview =
        preview_owner != m_view.local_owner_id() && visibility_enabled;
    const QVector3D preview_position(preview_x, transform->position.y, preview_z);
    if (!m_submission_visibility.accepts_sphere(
            preview_position,
            5.0F,
            filter_preview ? SubmissionFogMode::VisibleOnly : SubmissionFogMode::Ignore,
            FogExtent::Anchor)) {
      return;
    }

    std::string_view const renderer_key =
        canonicalize_building_renderer_key(renderable->renderer_id);
    const auto renderer_handle = m_entity_registry->get_handle(renderer_key);
    auto const* fn = m_entity_registry->get(renderer_handle);
    if (fn == nullptr) {
      return;
    }

    QMatrix4x4 model_matrix;
    model_matrix.translate(
        transform->position.x, transform->position.y, transform->position.z);
    model_matrix.rotate(transform->rotation.x, 1.0F, 0.0F, 0.0F);
    model_matrix.rotate(transform->rotation.y, 0.0F, 1.0F, 0.0F);
    model_matrix.rotate(transform->rotation.z, 0.0F, 0.0F, 1.0F);
    model_matrix.scale(transform->scale.x, transform->scale.y, transform->scale.z);

    const auto ghost_type = preview_structure_spawn_type(*world, entity->get_id());
    auto const site = Render::GL::building_worksite_for(*world, entity->get_id());
    if (under_construction && ghost_type.has_value() &&
        Render::GL::rises_in_courses(site)) {
      Render::GL::submit_foundation_curb(*this, site);
      Render::GL::submit_scaffolding(
          *this, site, Render::GL::construction_scaffold_fraction(progress));
      model_matrix = Render::GL::building_standing_model(
          model_matrix,
          preview_position,
          Render::GL::construction_built_fraction(progress));
    }

    float preview_distance_sq = 0.0F;
    if (m_camera != nullptr) {
      QVector3D const cam_pos = m_camera->get_position();
      float const dx = transform->position.x - cam_pos.x();
      float const dz = transform->position.z - cam_pos.z();
      preview_distance_sq = dx * dx + dz * dz;
    }

    DrawContext ctx{resources(), entity, world, world_view(), model_matrix};
    ctx.humanoid_runtime = &m_humanoid_runtime;
    ctx.selected = false;
    ctx.hovered = false;
    ctx.animation_time = m_accumulated_time;
    ctx.suppress_animation_state_persistence = true;
    ctx.distance_sq = preview_distance_sq;
    ctx.renderer_id = renderer_key;
    ctx.renderer_handle = renderer_handle;
    ctx.environment_lighting = backend_lighting();
    ctx.camera = m_camera;
    ctx.visibility_budget = &m_visibility_budget;
    ctx.order_markers_visible = order_markers_visible_for_owner(preview_owner);

    m_ghost_coverage = alpha_multiplier;
    (*fn)(ctx, *this);
    if (ghost_type.has_value()) {
      auto const foundation = Render::GL::resolve_structure_foundation(
          world_view().terrain_or_empty(), *ghost_type, model_matrix);
      // Stakes and traps stand on the bare ground.
      if (!Game::Units::is_field_defence(*ghost_type)) {
        Render::GL::submit_structure_foundation(
            foundation,
            model_matrix,
            *this,
            nullptr,
            (resources() != nullptr) ? resources()->white() : nullptr);
      }
      // A run of wall shows its own course, so only the pieces that cannot stand are
      // marked in it.
      if (!under_construction &&
          !(allowed && Game::Units::is_wall_network_spawn(*ghost_type))) {
        GroundMarkerCmd outline =
            plot_outline(building_plot(*ghost_type, *transform, nullptr), *transform);
        if (!allowed) {
          outline.shape = GroundMarkerShape::RefusedPlot;
        }
        ground_marker(outline);
      }
    }
    m_ghost_coverage = 0.0F;

    if (progress > 0.0F && resources() != nullptr) {
      show_work_done(preview_position +
                         QVector3D(0.0F, site.footprint.height + 0.5F, 0.0F),
                     progress);
    }
  };

  auto preview_entities =
      world->collect_entities_with<Engine::Core::ConstructionPreviewComponent>();
  for (auto* entity : preview_entities) {
    auto* preview = entity->get_component<Engine::Core::ConstructionPreviewComponent>();
    if (preview == nullptr) {
      continue;
    }
    for (const auto& center : preview->replacement_centers) {
      GroundMarkerCmd ring;
      ring.center = center + QVector3D(0.0F, 0.06F, 0.0F);
      ring.outer_radius = 1.4F;
      ring.thickness = 0.2F;
      ring.color = QVector3D(1.0F, 0.66F, 0.12F);
      ring.alpha = 0.95F;
      ground_marker(ring);
    }
    if (preview->site_ghost) {

      const float ghost_alpha =
          0.45F + 0.40F * std::clamp(preview->progress, 0.0F, 1.0F);
      render_preview_like_entity(entity, ghost_alpha, preview->progress, true, true);
      continue;
    }
    render_preview_like_entity(
        entity, preview->valid ? 0.62F : 0.34F, 0.0F, false, preview->valid);
  }

  auto site_entities =
      world->collect_entities_with<Engine::Core::WallConstructionSiteComponent>();
  for (auto* entity : site_entities) {
    auto* site = entity->get_component<Engine::Core::WallConstructionSiteComponent>();
    if (site == nullptr ||
        entity->has_component<Engine::Core::PendingRemovalComponent>()) {
      continue;
    }
    render_preview_like_entity(entity, 0.82F, site->progress, true, true);
  }
}

} // namespace Render::GL
