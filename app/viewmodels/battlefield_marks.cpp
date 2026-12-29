#include <QColor>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "app/core/client_context.h"
#include "app/input/viewport_state.h"
#include "app/orders/command_controller.h"
#include "app/orders/movement_utils.h"
#include "app/viewmodels/orders_view_model.h"
#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/map/visibility_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/movement/movement_orders_targets.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"
#include "scene/camera.h"

namespace App::ViewModels {
namespace {

auto owner_colour(const Game::Systems::OwnerRegistry& owners, int id) -> QColor {
  const auto rgb = owners.get_owner_color(id);
  return QColor::fromRgbF(rgb[0], rgb[1], rgb[2]);
}

auto on_surface(float x, float z) -> QVector3D {
  return {x, Game::Systems::PickingService::surface_height_at(x, z) + 0.1F, z};
}

// Sample the ground in world space so the boundary follows camera tilt and hills.
auto vein_boundary(const QVector3D& centre) -> QVariantList {
  QVariantList ring;
  constexpr int sides = 32;
  constexpr float radius = Game::Systems::k_cursed_gold_vein_curse_radius;
  for (int i = 0; i <= sides; ++i) {
    const auto angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) / sides;
    ring.append(on_surface(centre.x() + radius * std::cos(angle),
                           centre.z() + radius * std::sin(angle)));
  }
  return ring;
}

} // namespace

auto OrdersViewModel::battlefield_marks(bool banners) const -> QVariantMap {
  using namespace Engine::Core;
  const auto lock = m_host.try_lock_frame();
  if (!lock.owns_lock()) {
    return {{QStringLiteral("busy"), true}};
  }
  auto* world = m_context.world;
  const auto* camera = m_context.active_camera;
  const auto* view = m_context.viewport;
  if (!world || !camera || !view || view->width <= 0 || view->height <= 0) {
    return {};
  }

  auto& session = Game::Session::session_for(*world);
  const auto& owners = session.owners();
  const auto& fog = session.visibility();
  const int local = m_context.local_owner_id;
  const auto seen = [&](int owner, float x, float z) {
    return owner == local || !fog.is_initialized() || fog.is_visible_world(x, z);
  };
  const auto projector = camera->screen_projector(view->width, view->height);
  const auto in_view = [&](const QVector3D& position, int margin) {
    QPointF p;
    return projector.project(position, p) && p.x() >= -margin &&
           p.x() <= view->width + margin && p.y() >= -margin &&
           p.y() <= view->height + margin;
  };
  const bool show_units = banners || camera->get_distance() >= 48.0F;
  QVariantMap commander;
  QVariantList units;
  QVariantList captures;
  QVariantList veins;
  for (auto [id, unit, transform] :
       world->view<const UnitComponent, const TransformComponent>()) {
    if (unit.health <= 0 || world->has<PendingRemovalComponent>(id)) {
      continue;
    }
    const auto& p = transform.position;
    const bool own = unit.owner_id == local;
    const bool leader = world->has<CommanderComponent>(id);
    if (leader && own && commander.isEmpty()) {
      // The commander's readout remains available off camera and with no selection.
      commander = {{QStringLiteral("health"), unit.health},
                   {QStringLiteral("maximum"), std::max(1, unit.max_health)}};
    }
    if (const auto* capture = world->try_get<CaptureComponent>(id);
        capture && capture->is_being_captured && capture->capture_progress > 0.0F &&
        seen(unit.owner_id, p.x, p.z)) {
      const auto site = QVector3D(p.x, p.y + 4.0F, p.z);
      if (in_view(site, 30)) {
        const auto progress =
            capture->capture_progress / std::max(0.001F, capture->required_time);
        captures.append(
            QVariantMap{{QStringLiteral("point"), site},
                        {QStringLiteral("ratio"), std::clamp(progress, 0.0F, 1.0F)},
                        {QStringLiteral("colour"),
                         owner_colour(owners, capture->capturing_player_id)},
                        {QStringLiteral("blocked"), capture->capture_blocked}});
      }
    }
    if (!show_units || !Game::Units::is_troop_spawn(unit.spawn_type) ||
        Game::Core::is_neutral_owner(unit.owner_id) || !seen(unit.owner_id, p.x, p.z)) {
      continue;
    }
    const auto* cover = world->try_get<ForestCoverComponent>(id);
    if (!own && cover && cover->hidden_from(local)) {
      continue;
    }
    const auto point = QVector3D(p.x, p.y + 2.2F * transform.scale.y, p.z);
    if (in_view(point, 20)) {
      units.append(QVariantMap{
          {QStringLiteral("point"), point},
          {QStringLiteral("colour"), owner_colour(owners, unit.owner_id)},
          {QStringLiteral("enemy"), owners.are_enemies(local, unit.owner_id)},
          {QStringLiteral("leader"), leader},
          {QStringLiteral("type"), Game::Units::spawn_typeToQString(unit.spawn_type)}});
    }
  }

  if (const auto* system = world->get_system<Game::Systems::CursedGoldVeinSystem>()) {
    for (const auto& vein : system->vein_markers()) {
      const auto& p = vein.world_position;
      if (vein.destroyed || !seen(vein.owner_id, p.x(), p.z()) || !in_view(p, 160)) {
        continue;
      }
      const bool own = vein.owner_id == local;
      veins.append(QVariantMap{
          {QStringLiteral("point"), on_surface(p.x(), p.z())},
          {QStringLiteral("ring"), vein_boundary(p)},
          {QStringLiteral("own"), own},
          {QStringLiteral("seconds"),
           static_cast<int>(std::ceil(vein.seconds_to_payout))},
          {QStringLiteral("gold"), Game::Systems::k_cursed_gold_vein_gold_per_tick},
          {QStringLiteral("damage"), Game::Systems::k_cursed_gold_vein_curse_damage}});
    }
  }

  return {{QStringLiteral("commander"), commander},
          {QStringLiteral("units"), units},
          {QStringLiteral("captures"), captures},
          {QStringLiteral("veins"), veins}};
}

namespace {

// Preview one representative route per movement class. A column of cavalry and
// light infantry can reach the same order by different sides of a forest.
auto route_to(Game::Systems::Pathfinding& grid,
              Game::Systems::Pathfinding::Passability passability,
              int owner,
              const QVector3D& from,
              const QVector3D& to) -> QVariantList {
  using namespace Game::Systems;
  QVariantList route;
  const auto start = grid.world_to_grid(from.x(), from.z());
  const auto end = grid.world_to_grid(to.x(), to.z());
  if (start == end) {
    return route;
  }
  if (grid.is_world_segment_walkable(from, to, passability, k_person_body_radius)) {
    return {from, to};
  }

  const auto cells =
      grid.find_path(start, end, passability, k_person_body_radius, owner);
  // A partial search result must never draw a shortcut across blocked ground.
  if (cells.size() < 2 || cells.back() != end) {
    return route;
  }
  route.append(from);
  for (std::size_t i = 1; i + 1 < cells.size(); ++i) {
    const auto& cell = cells[i];
    if (i % 8 != 0 && cell.x - cells[i - 1].x == cells[i + 1].x - cell.x &&
        cell.y - cells[i - 1].y == cells[i + 1].y - cell.y) {
      continue;
    }
    const auto step = grid.path_waypoint_world_position(cell);
    route.append(on_surface(step.x(), step.z()));
  }
  route.append(to);
  return route;
}

} // namespace

auto OrdersViewModel::movement_preview() const -> QVariantMap {
  using namespace Game::Systems;
  using Game::Formation::SlotStatus;
  const auto lock = m_host.try_lock_frame();
  if (!lock.owns_lock()) {
    return {{QStringLiteral("busy"), true}};
  }
  auto* world = m_context.world;
  if (!world || !m_context.commands || !m_last_hover.valid) {
    return {};
  }
  const auto& selected =
      Game::Session::session_for(*world).selection().get_selected_units();
  if (selected.empty()) {
    return {};
  }

  const auto& formation = m_context.commands->formation();
  std::vector<CommandService::GroupSlot> places;
  if (formation.is_placing_formation()) {
    // Match the exact dragged outline, including the player's frontage and facing.
    for (const auto& slot : formation.formation_preview().slot_list) {
      if (slot.is_occupied()) {
        places.push_back({.member = slot.occupant,
                          .position = slot.world_position,
                          .stable_slot_id = slot.id,
                          .facing_angle = slot.facing,
                          .placement = slot.status});
      }
    }
  } else {
    const auto intent = m_context_intent.value("intent").toString();
    if (!m_context_intent.value("hasPosition").toBool()) {
      return {};
    }
    const QVector3D target(m_context_intent.value("x").toFloat(),
                           m_context_intent.value("y").toFloat(),
                           m_context_intent.value("z").toFloat());
    if (intent == QLatin1String("invalid")) {
      places.push_back({.position = target, .placement = SlotStatus::Blocked});
      // Mark the edge of an obstacle near the cursor without revealing unseen cells.
      if (const auto* grid = NavGrid::get_pathfinder()) {
        const auto origin = grid->world_to_grid(target.x(), target.z());
        const auto& fog = Game::Session::session_for(*world).visibility();
        for (int dy = -2; dy <= 2; ++dy) {
          for (int dx = -2; dx <= 2; ++dx) {
            const Point cell{origin.x + dx, origin.y + dy};
            if ((dx == 0 && dy == 0) || cell.x < 0 || cell.y < 0 ||
                cell.x >= grid->grid_width() || cell.y >= grid->grid_height() ||
                grid->is_walkable(cell.x, cell.y)) {
              continue;
            }
            const auto p = grid->grid_to_world(cell);
            if (!fog.is_initialized() || fog.is_visible_world(p.x(), p.z())) {
              places.push_back({.position = p, .placement = SlotStatus::Blocked});
            }
          }
        }
      }
    } else if (intent == QLatin1String("move")) {
      places = App::Utils::preview_ground_move(
          *world, selected, target, m_context.local_owner_id);
    }
  }

  QVariantList targets;
  QVariantList routes;
  auto* grid = NavGrid::get_pathfinder();
  std::array<bool, 2> sampled{};
  for (const auto& place : places) {
    const auto target = on_surface(place.position.x(), place.position.z());
    const bool blocked = place.placement == SlotStatus::Blocked;
    targets.append(QVariantMap{
        {QStringLiteral("point"), target},
        {QStringLiteral("blocked"), blocked},
        {QStringLiteral("adjusted"), place.placement == SlotStatus::Adjusted}});
    if (!grid || blocked) {
      continue;
    }
    const auto* movement =
        world->try_get<Engine::Core::MovementComponent>(place.member);
    const auto* transform =
        world->try_get<Engine::Core::TransformComponent>(place.member);
    const auto* unit = world->try_get<Engine::Core::UnitComponent>(place.member);
    if (!movement || !transform || !unit || Game::Units::is_flying(unit->spawn_type)) {
      continue;
    }
    const auto mode = MovementTargeting::passability_for(*movement);
    auto& done = sampled[static_cast<std::size_t>(mode)];
    if (done) {
      continue;
    }
    done = true;
    const auto& start = transform->position;
    const auto route =
        route_to(*grid, mode, unit->owner_id, on_surface(start.x, start.z), target);
    if (!route.isEmpty()) {
      routes.append(QVariant::fromValue(route));
    }
  }
  return {{QStringLiteral("routes"), routes}, {QStringLiteral("targets"), targets}};
}

} // namespace App::ViewModels
