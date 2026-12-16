#include "app/core/frame_ui_coordinator.h"

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

#include "app/economy/production_manager.h"
#include "app/input/cursor_manager.h"
#include "app/orders/command_controller.h"
#include "app/orders/order_markers.h"
#include "app/orders/rts_action_model.h"
#include "game/accessibility/motion_settings.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/formation/formation_frame.h"
#include "game/map/terrain_service.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/arrow_system.h"
#include "game/systems/healing_beam_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/projectile_system.h"
#include "game/units/spawn_type.h"
#include "render/entity/combat_dust_renderer.h"
#include "render/entity/commander_aura_renderer.h"
#include "render/entity/healer_aura_renderer.h"
#include "render/entity/healing_beam_renderer.h"
#include "render/entity/healing_waves_renderer.h"
#include "render/entity/production_completion_renderer.h"
#include "render/entity/rpg_telegraph_renderer.h"
#include "render/entity/wading_effects_renderer.h"
#include "render/entity/weapon_magic_status_renderer.h"
#include "render/geom/arrow.h"
#include "render/overlay/arrow_renderer.h"
#include "render/overlay/attack_target_markers.h"
#include "render/overlay/formation_arrow.h"
#include "render/overlay/interaction_target_markers.h"
#include "render/overlay/lantern_renderer.h"
#include "render/overlay/patrol_flags.h"
#include "render/overlay/projectile_renderer.h"
#include "render/overlay/range_rings.h"
#include "render/overlay/shrine_pulse_renderer.h"
#include "render/overlay/target_focus_rings.h"
#include "render/overlay/weapon_drop_renderer.h"
#include "render/scene/scene_renderer.h"

namespace {

auto state_enabled(const QVariantMap& states, const QString& action_id) -> bool {
  return states.value(action_id).toMap().value(QStringLiteral("enabled")).toBool();
}

auto has_selected_local_barracks(Engine::Core::World* world,
                                 int local_owner_id) -> bool {
  if (world == nullptr) {
    return false;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return false;
  }

  for (const auto entity_id : selection_system->get_selected_units()) {
    auto* entity = world->get_entity(entity_id);
    if (entity == nullptr) {
      continue;
    }

    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if ((unit != nullptr) && unit->owner_id == local_owner_id &&
        unit->spawn_type == Game::Units::SpawnType::Barracks) {
      return true;
    }
  }

  return false;
}

void render_attack_targeting(
    Render::GL::Renderer* renderer,
    const Render::GL::DrawResources* resources,
    const Game::Systems::AttackTargetingHighlights& targeting) {
  if (targeting.markers.empty()) {
    return;
  }

  std::vector<Render::GL::AttackTargetMarkerVisual> visuals;
  visuals.reserve(targeting.markers.size());
  for (const auto& marker : targeting.markers) {
    visuals.push_back(
        {.position = QVector3D(marker.world_x, marker.world_y, marker.world_z),
         .radius = marker.radius,
         .hovered = marker.hovered,
         .attackable = marker.attackable});
  }
  Render::GL::render_attack_target_markers(renderer, resources, visuals);
}

auto glyph_for_interaction(const Game::Systems::InteractionTargetMarker& marker)
    -> Game::Systems::ActivityKind {
  using Game::Systems::ActivityKind;
  switch (marker.action) {
  case Game::Systems::InteractionAction::Deliver:
    return ActivityKind::Deliver;
  case Game::Systems::InteractionAction::Repair:
    return ActivityKind::Repair;
  case Game::Systems::InteractionAction::Harvest:
    return ActivityKind::HarvestGrain;
  case Game::Systems::InteractionAction::Slaughter:
    return ActivityKind::SlaughterSheep;
  case Game::Systems::InteractionAction::Gather:
    break;
  case Game::Systems::InteractionAction::None:
    return ActivityKind::Idle;
  }

  if (Game::Map::is_boulder_world_prop_type(marker.prop_type)) {
    return ActivityKind::MineStone;
  }
  if (Game::Map::is_iron_ore_world_prop_type(marker.prop_type)) {
    return ActivityKind::MineIron;
  }
  return ActivityKind::ChopWood;
}

void render_interaction_targeting(
    Render::GL::Renderer* renderer,
    const Render::GL::DrawResources* resources,
    const Game::Systems::InteractionTargetingHighlights& targeting) {
  if (targeting.markers.empty()) {
    return;
  }

  std::vector<Render::GL::InteractionTargetMarkerVisual> visuals;
  visuals.reserve(targeting.markers.size());
  for (const auto& marker : targeting.markers) {
    visuals.push_back(
        {.position = QVector3D(marker.world_x, marker.world_y, marker.world_z),
         .radius = marker.radius,
         .hovered = marker.hovered,
         .action = glyph_for_interaction(marker)});
  }
  Render::GL::render_interaction_target_markers(
      renderer,
      resources,
      visuals,
      Game::Accessibility::MotionSettings::reduced_motion());
}

constexpr float k_order_marker_base_radius = 0.9F;
constexpr float k_order_marker_shrink = 0.35F;
constexpr float k_order_marker_thickness = 0.12F;
constexpr float k_order_marker_lift = 0.04F;
constexpr float k_order_marker_alpha = 0.95F;

constexpr float k_objective_marker_radius = 2.4F;
constexpr float k_objective_marker_thickness = 0.22F;
constexpr float k_objective_marker_lift = 0.05F;
constexpr QVector3D k_objective_marker_color{0.95F, 0.76F, 0.36F};

auto order_marker_pattern(App::Core::OrderKind kind,
                          bool rejected) -> Game::Accessibility::TeamPattern {
  if (rejected) {
    return Game::Accessibility::TeamPattern::Dashed;
  }
  switch (kind) {
  case App::Core::OrderKind::Attack:
    return Game::Accessibility::TeamPattern::DoubleRing;
  case App::Core::OrderKind::Guard:
  case App::Core::OrderKind::Hold:
    return Game::Accessibility::TeamPattern::Notched;
  case App::Core::OrderKind::Patrol:
    return Game::Accessibility::TeamPattern::Dotted;
  default:
    return Game::Accessibility::TeamPattern::Solid;
  }
}

auto focus_visual_role(Game::Systems::TargetFocusRole role)
    -> Render::GL::TargetFocusVisualRole {
  switch (role) {
  case Game::Systems::TargetFocusRole::Inspected:
    return Render::GL::TargetFocusVisualRole::Inspected;
  case Game::Systems::TargetFocusRole::LockedTarget:
    return Render::GL::TargetFocusVisualRole::LockedTarget;
  case Game::Systems::TargetFocusRole::IncomingAttacker:
    return Render::GL::TargetFocusVisualRole::IncomingAttacker;
  }
  return Render::GL::TargetFocusVisualRole::LockedTarget;
}

void render_target_focus(Render::GL::Renderer* renderer,
                         const Render::GL::DrawResources* resources,
                         const std::vector<Game::Systems::TargetFocusMarker>& markers) {
  if (markers.empty()) {
    return;
  }
  std::vector<Render::GL::TargetFocusVisual> visuals;
  visuals.reserve(markers.size());
  for (const auto& marker : markers) {
    visuals.push_back(
        {.position = QVector3D(marker.world_x, marker.world_y, marker.world_z),
         .radius = marker.radius,
         .role = focus_visual_role(marker.role),
         .hostile = marker.hostile,
         .is_building = marker.is_building,
         .weight = marker.weight});
  }
  Render::GL::TargetFocusStyle style;
  style.reduced_motion = Game::Accessibility::MotionSettings::reduced_motion();
  Render::GL::render_target_focus_rings(renderer, resources, visuals, style);
}

void render_objective_marker(Render::GL::Renderer* renderer,
                             const QVector3D& position) {
  if (renderer == nullptr) {
    return;
  }
  const auto& terrain = renderer->world_view().terrain_or_empty();
  const QVector3D grounded =
      terrain.resolve_surface_world_position(position.x(), position.z(), 0.0F, 0.0F);

  Render::GL::GroundMarkerCmd ring;
  ring.center =
      QVector3D(position.x(), grounded.y() + k_objective_marker_lift, position.z());
  ring.outer_radius = k_objective_marker_radius;
  ring.thickness = k_objective_marker_thickness;
  ring.color = k_objective_marker_color;
  ring.alpha = 0.85F;
  ring.focused = true;
  renderer->ground_marker(ring);

  Render::GL::GroundMarkerCmd inner = ring;
  inner.outer_radius = k_objective_marker_radius * 0.45F;
  inner.thickness = k_objective_marker_thickness * 0.7F;
  inner.alpha = 0.6F;
  inner.focused = false;
  renderer->ground_marker(inner);
}

void render_order_markers(Render::GL::Renderer* renderer,
                          const std::vector<App::Core::OrderMarker>& markers) {
  if (renderer == nullptr || markers.empty()) {
    return;
  }
  const auto& terrain = renderer->world_view().terrain_or_empty();
  for (const auto& marker : markers) {
    const float t = std::clamp(marker.progress(), 0.0F, 1.0F);
    const float ease = 1.0F - (1.0F - t) * (1.0F - t);

    Render::GL::GroundMarkerCmd ring;
    const QVector3D grounded = terrain.resolve_surface_world_position(
        marker.position.x(), marker.position.z(), 0.0F, marker.position.y());
    // The ground under a wall-deck order is far below the planks it targets.
    const float floor_y = std::max(grounded.y(), marker.position.y());
    ring.center = QVector3D(
        marker.position.x(), floor_y + k_order_marker_lift, marker.position.z());

    const float base_radius = marker.target != 0 ? k_order_marker_base_radius * 1.15F
                                                 : k_order_marker_base_radius;
    ring.outer_radius = marker.rejected
                            ? base_radius * (1.0F + 0.25F * ease)
                            : base_radius * (1.0F - k_order_marker_shrink * ease);
    ring.thickness = k_order_marker_thickness * (1.0F - 0.4F * ease);
    ring.color =
        App::Core::order_marker_color(marker.kind, marker.rejected, marker.failure);
    ring.alpha = k_order_marker_alpha * (1.0F - ease);
    ring.pattern = order_marker_pattern(marker.kind, marker.rejected);
    ring.focused = !marker.rejected && marker.kind == App::Core::OrderKind::Attack;
    renderer->ground_marker(ring);
  }
}

// Everything a general reads off the field from above it. None of it exists for
// the man standing on the grass, so commander mode draws none of it.
void render_command_marks(
    const App::Core::FrameUiCoordinator::RenderEffectsContext& context,
    const Render::GL::DrawResources* res) {
  Render::GL::render_production_completions(
      context.renderer,
      context.snapshot,
      context.local_owner_id,
      Game::Accessibility::MotionSettings::reduced_motion());
  Render::GL::render_ripe_fields(context.renderer,
                                 context.snapshot,
                                 context.local_owner_id,
                                 Game::Accessibility::MotionSettings::reduced_motion());
  Render::GL::render_healer_auras(context.renderer, res, context.snapshot);
  Render::GL::render_commander_auras(context.renderer, res, context.snapshot);

  if (context.attack_targeting != nullptr) {
    render_attack_targeting(context.renderer, res, *context.attack_targeting);
  }

  if (context.interaction_targeting != nullptr) {
    render_interaction_targeting(context.renderer, res, *context.interaction_targeting);
  }

  if (context.attack_range_rings != nullptr) {
    Render::GL::render_attack_range_rings(
        context.renderer, res, *context.attack_range_rings);
  }

  if (context.target_focus != nullptr) {
    render_target_focus(context.renderer, res, *context.target_focus);
  }

  if (context.order_markers != nullptr) {
    render_order_markers(context.renderer, *context.order_markers);
  }

  if (context.objective_marker.has_value()) {
    render_objective_marker(context.renderer, *context.objective_marker);
  }

  Render::GL::render_patrol_flags(
      context.renderer, res, *context.snapshot, context.patrol_preview_waypoint);

  if (context.selected_ids != nullptr) {
    Render::GL::render_queued_marches(
        context.renderer, res, *context.snapshot, *context.selected_ids);
  }

  Render::GL::render_commander_rally_flags(context.renderer,
                                           res,
                                           context.snapshot,
                                           context.local_owner_id,
                                           context.commander_rally_preview_pos);

  if (context.formation_placement != nullptr) {
    Render::GL::render_formation_slot_preview(
        context.renderer, res, *context.formation_placement);
    Render::GL::render_formation_arrow(
        context.renderer, res, *context.formation_placement);
  }
}

} // namespace

namespace App::Core::FrameUiCoordinator {

void render_effects(const RenderEffectsContext& context) {
  if (context.renderer == nullptr || context.snapshot == nullptr) {
    return;
  }

  auto* res = context.renderer->resources();
  if (res == nullptr) {
    return;
  }

  Render::GL::render_lanterns(
      context.renderer, *context.snapshot, context.local_owner_id);

  if (context.effects != nullptr) {
    Render::GL::render_arrows(context.renderer, res, context.effects->arrows);
  }

  if (context.effects != nullptr) {
    Render::GL::ProjectileViewContext view;
    view.local_owner_id = context.local_owner_id;
    view.reduced_effects = Game::Accessibility::MotionSettings::reduced_motion();
    view.command_marks = context.renderer->command_marks_visible();
    Render::GL::render_projectiles(context.renderer, res, *context.effects, &view);
    Render::GL::render_rockfall(context.renderer, *context.effects, &view);
    Render::GL::render_rafts(context.renderer, *context.effects);
    Render::GL::render_weapon_drops(context.renderer, *context.effects);
    Render::GL::render_shrine_pulses(context.renderer, view.reduced_effects);
  }

  if (context.effects != nullptr) {
    if (auto* resources = context.renderer->resources()) {
      Render::GL::render_healing_beams(
          context.renderer, resources, context.effects->healing_beams);
      Render::GL::render_healing_waves(
          context.renderer, resources, context.effects->healing_beams);
    }
  }

  Render::GL::render_combat_dust(context.renderer, res, context.snapshot);
  Render::GL::render_weapon_magic_statuses(context.renderer, context.snapshot);
  Render::GL::render_wading_effects(context.renderer, res, context.snapshot);
  Render::GL::render_blood_stains(context.renderer, res, context.snapshot);

  if (!context.renderer->command_marks_visible()) {
    Render::GL::render_rpg_telegraphs(
        context.renderer, context.snapshot, context.renderer->rpg_camera_focus());
    return;
  }
  render_command_marks(context, res);
}

namespace {

// Missile troops, horsemen and the command party stand out from the line.
auto role_tint(Game::Formation::ArmyRole role) -> std::optional<QVector3D> {
  using Game::Formation::ArmyRole;
  switch (role) {
  case ArmyRole::Ranged:
  case ArmyRole::Screen:
    return QVector3D(0.45F, 0.95F, 0.45F);
  case ArmyRole::LeftFlank:
  case ArmyRole::RightFlank:
    return QVector3D(0.40F, 0.75F, 1.00F);
  case ArmyRole::Command:
    return QVector3D(1.00F, 1.00F, 1.00F);
  default:
    return std::nullopt;
  }
}

} // namespace

auto capture_formation_placement(
    App::Controllers::CommandController* command_controller,
    Game::Session::SessionContext* session,
    int local_owner_id) -> std::optional<Render::GL::FormationPlacementInfo> {
  if (command_controller == nullptr || session == nullptr ||
      !command_controller->formation().is_placing_formation()) {
    return std::nullopt;
  }
  auto const& formation = command_controller->formation();

  Render::GL::FormationPlacementInfo placement;
  placement.position = formation.get_formation_placement_position();
  placement.position.setY(session->terrain().get_terrain_height(
      placement.position.x(), placement.position.z()));
  placement.angle_degrees = formation.get_formation_facing_degrees();
  placement.aim_distance = formation.get_formation_aim_distance();
  placement.active = true;

  const auto* nation = session->nations().get_nation_for_player(local_owner_id);
  if (nation != nullptr) {
    switch (nation->id) {
    case Game::Systems::NationID::RomanRepublic:
      placement.accent_color = QVector3D(0.86F, 0.68F, 0.22F);
      break;
    case Game::Systems::NationID::Carthage:
      placement.accent_color = QVector3D(0.74F, 0.48F, 0.88F);
      break;
    case Game::Systems::NationID::IronSepulcher:
      placement.accent_color = QVector3D(0.58F, 0.60F, 0.66F);
      break;
    default:
      break;
    }
  }

  const auto& preview = formation.formation_preview();
  placement.slot_markers.reserve(preview.slot_list.size());
  for (const auto& slot : preview.slot_list) {
    Render::GL::FormationSlotMarker marker;
    float const x = std::max(0.6F, slot.half_width);
    float const z = std::max(0.5F, slot.half_depth);
    std::array const corners{QVector3D(x, 0.0F, z),
                             QVector3D(-x, 0.0F, z),
                             QVector3D(-x, 0.0F, -z),
                             QVector3D(x, 0.0F, -z)};
    for (std::size_t i = 0; i < corners.size(); ++i) {
      QVector3D corner = slot.world_position + Game::Formation::planning::rotate_offset(
                                                   corners[i], slot.facing);
      corner.setY(session->terrain().get_terrain_height(corner.x(), corner.z()));
      marker.corners[i] = corner;
    }
    marker.tint = role_tint(slot.role);
    marker.blocked = slot.status == Game::Formation::SlotStatus::Blocked;
    marker.adjusted = slot.status == Game::Formation::SlotStatus::Adjusted;
    placement.slot_markers.push_back(marker);
  }
  return placement;
}

auto prune_selection_action_context(const SelectionPruneContext& context)
    -> SelectionPruneEffects {
  SelectionPruneEffects effects;

  if (context.production_manager != nullptr &&
      context.production_manager->is_placing_construction()) {
    const QString action_id =
        (context.production_manager->pending_builder_construction_type() ==
         QStringLiteral("collect"))
            ? QStringLiteral("collect")
            : QStringLiteral("build");
    if (!state_enabled(context.hud_action_states, action_id)) {
      effects.cancel_construction = true;
    }
  }

  if (context.command_controller != nullptr &&
      context.command_controller->formation().is_placing_formation() &&
      !state_enabled(context.hud_action_states, QStringLiteral("formation"))) {
    effects.cancel_formation = true;
  }

  if (context.cursor_manager == nullptr) {
    return effects;
  }

  if (context.cursor_manager->mode() == CursorMode::PlaceBarracksRally) {
    if (!has_selected_local_barracks(context.world, context.local_owner_id)) {
      effects.cursor_resolution = CursorResolution::CancelBarracksRallyPlacement;
    }
    return effects;
  }

  const QString cursor_action =
      App::Core::action_id_for_cursor_mode(context.cursor_manager->mode());
  if (cursor_action.isEmpty() ||
      state_enabled(context.hud_action_states, cursor_action)) {
    return effects;
  }

  if (context.cursor_manager->mode() == CursorMode::PlaceCommanderRally) {
    effects.cursor_resolution = CursorResolution::CancelCommanderFlagRally;
    return effects;
  }

  if ((context.cursor_manager->mode() == CursorMode::Patrol) &&
      context.command_controller != nullptr &&
      context.command_controller->has_patrol_first_waypoint()) {
    effects.clear_patrol_first_waypoint = true;
  }

  effects.cursor_resolution = CursorResolution::ResetToNormal;
  return effects;
}

} // namespace App::Core::FrameUiCoordinator
