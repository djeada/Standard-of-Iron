#include "render/overlay/patrol_flags.h"

#include <QMatrix4x4>
#include <QVector4D>
#include <qvectornd.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <unordered_set>

#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/visuals/team_colors.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_resources.h"
#include "render/frame/frame_submitter.h"
#include "render/geom/flag.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"

namespace Render::GL {

constexpr float k_position_grid_precision = 10.0F;
constexpr int k_position_hash_shift = 32;

void draw_flag(FrameSubmitter* renderer,
               const DrawResources* resources,
               const Geom::Flag::FlagMatrices& flag) {
  if ((renderer == nullptr) || (resources == nullptr)) {
    return;
  }

  renderer->mesh(
      get_unit_cylinder(),
      Render::Geom::cylinder_between(flag.pole_start, flag.pole_end, flag.pole_radius),
      flag.pole_color,
      resources->white(),
      1.0F);
  renderer->mesh(get_unit_cylinder(),
                 Render::Geom::cylinder_between(
                     flag.crossbeam_start, flag.crossbeam_end, flag.crossbeam_radius),
                 flag.pole_color,
                 resources->white(),
                 1.0F);

  Mesh* cloth_mesh = nullptr;
  Shader* banner_shader = nullptr;
  if (renderer->resources() != nullptr) {
    cloth_mesh = renderer->resources()->banner_mesh();
    banner_shader = renderer->resources()->banner_shader();
  }

  if (cloth_mesh != nullptr && banner_shader != nullptr) {
    Shader* const previous_shader = renderer->get_current_shader();
    renderer->set_current_shader(banner_shader);
    renderer->banner(cloth_mesh,
                     flag.pennant,
                     flag.pennant_color,
                     flag.pennant_trim_color,
                     resources->white(),
                     1.0F);
    renderer->set_current_shader(previous_shader);
  } else {
    renderer->mesh(resources->unit(),
                   flag.pennant_fallback,
                   flag.pennant_color,
                   resources->white(),
                   1.0F);
  }
}

void render_patrol_flags(FrameSubmitter* renderer,
                         const DrawResources* resources,
                         Engine::Core::World& world,
                         const std::optional<QVector3D>& preview_waypoint) {
  if ((renderer == nullptr) || (resources == nullptr)) {
    return;
  }

  std::unordered_set<uint64_t> rendered_positions;

  if (preview_waypoint.has_value()) {
    auto flag = Geom::Flag::create(preview_waypoint->x(),
                                   preview_waypoint->z(),
                                   QVector3D(0.4F, 1.0F, 0.5F),
                                   QVector3D(0.35F, 0.25F, 0.15F),
                                   1.5F);
    draw_flag(renderer, resources, flag);

    auto const grid_x =
        static_cast<int32_t>(preview_waypoint->x() * k_position_grid_precision);
    auto const grid_z =
        static_cast<int32_t>(preview_waypoint->z() * k_position_grid_precision);
    uint64_t const pos_hash = (static_cast<uint64_t>(grid_x) << k_position_hash_shift) |
                              static_cast<uint64_t>(grid_z);
    rendered_positions.insert(pos_hash);
  }

  auto patrol_entities = world.collect_entities_with<Engine::Core::PatrolComponent>();

  for (auto* entity : patrol_entities) {
    auto* patrol = entity->get_component<Engine::Core::PatrolComponent>();
    if ((patrol == nullptr) || !patrol->patrolling || patrol->waypoints.empty()) {
      continue;
    }

    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if ((unit == nullptr) || unit->health <= 0 ||
        !renderer->order_markers_visible_for_owner(unit->owner_id)) {
      continue;
    }

    for (const auto& waypoint : patrol->waypoints) {

      auto const grid_x =
          static_cast<int32_t>(waypoint.first * k_position_grid_precision);
      auto const grid_z =
          static_cast<int32_t>(waypoint.second * k_position_grid_precision);
      uint64_t const pos_hash =
          (static_cast<uint64_t>(grid_x) << k_position_hash_shift) |
          static_cast<uint64_t>(grid_z);

      if (!rendered_positions.insert(pos_hash).second) {
        continue;
      }

      auto flag = Geom::Flag::create(waypoint.first,
                                     waypoint.second,
                                     QVector3D(0.3F, 1.0F, 0.4F),
                                     QVector3D(0.35F, 0.25F, 0.15F),
                                     1.4F);
      draw_flag(renderer, resources, flag);
    }
  }
}

namespace {

constexpr std::size_t k_max_queued_march_units = 48;
constexpr float k_march_dash_length = 0.7F;
constexpr float k_march_dash_stride = 1.15F;
constexpr int k_max_dashes_per_leg = 160;
constexpr float k_march_lift = 0.07F;
const QVector3D k_march_color(1.0F, 0.84F, 0.48F);
const QVector3D k_attack_march_color(1.0F, 0.42F, 0.30F);
const QVector3D k_build_queue_color(0.55F, 0.86F, 1.0F);

void draw_march_leg(FrameSubmitter* renderer,
                    Mesh* dash_mesh,
                    const Game::Map::TerrainService& terrain,
                    const QVector3D& from,
                    const QVector3D& to,
                    const QVector3D& color) {
  QVector3D flat(to.x() - from.x(), 0.0F, to.z() - from.z());
  float const length = flat.length();
  if (length < 0.05F) {
    return;
  }
  flat /= length;
  QVector3D const up(0.0F, 1.0F, 0.0F);
  int dashes = 0;
  for (float along = 0.0F; along < length && dashes < k_max_dashes_per_leg;
       along += k_march_dash_stride, ++dashes) {
    float const dash = std::min(k_march_dash_length, length - along);
    QVector3D const a = from + flat * along;
    QVector3D const b = from + flat * (along + dash);
    QVector3D const ga =
        terrain.resolve_surface_world_position(a.x(), a.z(), 0.0F, from.y());
    QVector3D const gb =
        terrain.resolve_surface_world_position(b.x(), b.z(), 0.0F, to.y());
    QVector3D axis = gb - ga;
    float const span = axis.length();
    if (span < 1.0e-4F) {
      continue;
    }
    axis /= span;
    QVector3D const side = QVector3D::crossProduct(up, axis).normalized();
    QVector3D const normal = QVector3D::crossProduct(axis, side);
    QVector3D const centre = (ga + gb) * 0.5F + up * k_march_lift;
    QMatrix4x4 model;
    model.setColumn(0, QVector4D(side * 0.055F, 0.0F));
    model.setColumn(1, QVector4D(normal * 0.018F, 0.0F));
    model.setColumn(2, QVector4D(axis * (span * 0.5F), 0.0F));
    model.setColumn(3, QVector4D(centre, 1.0F));
    renderer->mesh(dash_mesh, model, color, nullptr, 0.85F);
  }
}

void draw_march_stop(FrameSubmitter* renderer,
                     const DrawResources* resources,
                     const QVector3D& ground,
                     const QVector3D& color,
                     bool last) {
  GroundMarkerCmd ring;
  ring.center = ground;
  ring.outer_radius = last ? 0.85F : 0.6F;
  ring.thickness = 0.09F;
  ring.color = color;
  ring.alpha = 0.7F;
  ring.pattern = Game::Accessibility::TeamPattern::Solid;
  renderer->ground_marker(ring);
  float const height = last ? 1.1F : 0.75F;
  renderer->mesh(get_unit_cylinder(),
                 Render::Geom::cylinder_between(
                     ground, ground + QVector3D(0.0F, height, 0.0F), 0.035F),
                 color,
                 resources->white(),
                 1.0F);
}

} // namespace

void render_queued_marches(FrameSubmitter* renderer,
                           const DrawResources* resources,
                           Engine::Core::World& world,
                           std::span<const Engine::Core::EntityID> selected) {
  if ((renderer == nullptr) || (resources == nullptr) || selected.empty()) {
    return;
  }
  Mesh* const dash_mesh = get_unit_cube();
  if (dash_mesh == nullptr) {
    return;
  }
  const auto& terrain = renderer->world_view().terrain_or_empty();
  std::size_t drawn = 0;
  for (const auto id : selected) {
    if (drawn >= k_max_queued_march_units) {
      break;
    }
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
    if (unit == nullptr || transform == nullptr || unit->health <= 0 ||
        !renderer->order_markers_visible_for_owner(unit->owner_id)) {
      continue;
    }
    QVector3D from(transform->position.x, transform->position.y, transform->position.z);

    // A builder's Shift-queued sites: from the crew through the site it is on
    // to each one waiting its turn.
    if (const auto* builder =
            world.try_get<Engine::Core::BuilderProductionComponent>(id);
        builder != nullptr && !builder->queued_structure_sites.empty()) {
      ++drawn;
      QVector3D site_from = from;
      if (builder->has_construction_site) {
        QVector3D const current = terrain.resolve_surface_world_position(
            builder->construction_site_x, builder->construction_site_z, 0.0F, from.y());
        draw_march_leg(
            renderer, dash_mesh, terrain, site_from, current, k_build_queue_color);
        site_from = current;
      }
      for (std::size_t i = 0; i < builder->queued_structure_sites.size(); ++i) {
        const auto& site = builder->queued_structure_sites[i];
        QVector3D const ground =
            terrain.resolve_surface_world_position(site.x, site.z, 0.0F, site_from.y());
        draw_march_leg(
            renderer, dash_mesh, terrain, site_from, ground, k_build_queue_color);
        draw_march_stop(renderer,
                        resources,
                        ground,
                        k_build_queue_color,
                        i + 1 == builder->queued_structure_sites.size());
        site_from = ground;
      }
    }

    const auto* queued = world.try_get<Engine::Core::QueuedMovesComponent>(id);
    if (queued == nullptr || queued->legs.empty()) {
      continue;
    }
    ++drawn;
    if (const auto* movement = world.try_get<Engine::Core::MovementComponent>(id);
        movement != nullptr && movement->get_has_target()) {
      QVector3D const goal = terrain.resolve_surface_world_position(
          movement->get_goal_x(), movement->get_goal_y(), 0.0F, from.y());
      draw_march_leg(renderer, dash_mesh, terrain, from, goal, k_march_color);
      from = goal;
    }
    for (std::size_t i = 0; i < queued->legs.size(); ++i) {
      const auto& leg = queued->legs[i];
      QVector3D const color = leg.attack_move ? k_attack_march_color : k_march_color;
      QVector3D const ground =
          terrain.resolve_surface_world_position(leg.x, leg.z, 0.0F, leg.y);
      draw_march_leg(renderer, dash_mesh, terrain, from, ground, color);
      draw_march_stop(renderer, resources, ground, color, i + 1 == queued->legs.size());
      from = ground;
    }
  }
}

void render_commander_rally_flags(FrameSubmitter* renderer,
                                  const DrawResources* resources,
                                  Engine::Core::World* world,
                                  int preview_owner_id,
                                  const std::optional<QVector3D>& preview_pos) {
  if ((renderer == nullptr) || (resources == nullptr)) {
    return;
  }

  if (preview_pos.has_value() &&
      renderer->order_markers_visible_for_owner(preview_owner_id)) {
    QVector3D const preview_color = Game::Visuals::team_colorForOwner(preview_owner_id);
    auto flag = Geom::Flag::create(preview_pos->x(),
                                   preview_pos->z(),
                                   preview_color,
                                   QVector3D(0.35F, 0.25F, 0.15F),
                                   1.6F);
    draw_flag(renderer, resources, flag);
  }

  if (world == nullptr) {
    return;
  }
  for (auto* entity :
       world->collect_entities_with<Engine::Core::CommanderComponent>()) {
    auto* commander = entity->get_component<Engine::Core::CommanderComponent>();
    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if ((commander == nullptr) || (unit == nullptr) ||
        !commander->flag_rally_flag_active ||
        !renderer->order_markers_visible_for_owner(unit->owner_id)) {
      continue;
    }
    QVector3D const flag_color = Game::Visuals::team_colorForOwner(unit->owner_id);
    auto flag = Geom::Flag::create(commander->flag_rally_flag_x,
                                   commander->flag_rally_flag_z,
                                   flag_color,
                                   QVector3D(0.35F, 0.25F, 0.15F),
                                   1.6F);
    draw_flag(renderer, resources, flag);
  }
}

} // namespace Render::GL
