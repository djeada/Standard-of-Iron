#include "app/world/minimap_manager.h"

#include <QDebug>
#include <QPainter>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

#include "game/core/component_gameplay.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/map_loader.h"
#include "game/map/render_visibility_rules.h"
#include "game/map/visibility_service.h"
#include "game/render_bridge/minimap/camera_viewport_layer.h"
#include "game/render_bridge/minimap/minimap_generator.h"
#include "game/render_bridge/minimap/minimap_utils.h"
#include "game/render_bridge/minimap/unit_layer.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "scene/camera.h"

namespace {
[[nodiscard]] auto hash_combine(std::uint64_t seed,
                                std::uint64_t value) noexcept -> std::uint64_t {
  seed ^= value + 0x9E3779B97F4A7C15ULL + (seed << 6U) + (seed >> 2U);
  return seed;
}

[[nodiscard]] auto classify_marker(Game::Units::SpawnType type) noexcept
    -> Game::Map::Minimap::MarkerClass {
  using Game::Map::Minimap::MarkerClass;
  switch (type) {
  case Game::Units::SpawnType::Barracks:
  case Game::Units::SpawnType::MercenaryCamp:
  case Game::Units::SpawnType::Castra:
    return MarkerClass::Stronghold;
  default:
    return Game::Units::is_building_spawn(type) ? MarkerClass::Building
                                                : MarkerClass::Troop;
  }
}

[[nodiscard]] auto
side_of(int owner_id,
        int local_owner_id,
        const Game::Systems::OwnerRegistry& owners) -> Game::Map::Minimap::MarkSide {
  using Game::Map::Minimap::MarkSide;
  if (owner_id <= 0) {
    return MarkSide::Neutral;
  }
  // Someone who only watches has no foes.
  if (owner_id == local_owner_id || local_owner_id <= 0) {
    return MarkSide::Own;
  }
  return owners.are_allies(local_owner_id, owner_id) ? MarkSide::Ally : MarkSide::Foe;
}

// Where the edges of the screen meet the ground, in map cells. A camera that looks
// towards the horizon would see for ever, so the view ends after a few times its
// distance.
[[nodiscard]] auto view_corners(const Render::GL::Camera& camera,
                                float screen_width,
                                float screen_height,
                                float tile_size) -> Game::Map::Minimap::ViewCorners {
  constexpr float k_farthest = 4.0F;
  const QVector3D& target = camera.get_target();
  const float farthest = camera.get_distance() * k_farthest;
  const std::array<QPointF, 4> screen{QPointF(0.0, screen_height),
                                      QPointF(0.0, 0.0),
                                      QPointF(screen_width, 0.0),
                                      QPointF(screen_width, screen_height)};
  Game::Map::Minimap::ViewCorners corners;
  for (std::size_t i = 0; i < screen.size(); ++i) {
    QVector3D offset;
    QVector3D origin;
    QVector3D direction;
    if (camera.screen_to_world_ray(screen[i].x(),
                                   screen[i].y(),
                                   screen_width,
                                   screen_height,
                                   origin,
                                   direction)) {
      const float drop = target.y() - origin.y();
      const bool meets_ground = drop * direction.y() > 1.0e-4F;
      offset = meets_ground ? origin + direction * (drop / direction.y()) - target
                            : direction * (farthest * 1000.0F);
      offset.setY(0.0F);
      if (offset.length() > farthest) {
        offset = offset.normalized() * farthest;
      }
    }
    corners[i] = QPointF((target.x() + offset.x()) / tile_size,
                         (target.z() + offset.z()) / tile_size);
  }
  return corners;
}

[[nodiscard]] auto
capture_step_for(const Engine::Core::CaptureComponent& capture) -> std::uint8_t {
  if (!capture.is_being_captured || capture.capture_progress <= 0.0F) {
    return 0;
  }
  const float required = std::max(capture.required_time, 0.0001F);
  const float ratio = std::clamp(capture.capture_progress / required, 0.0F, 1.0F);
  const auto step = static_cast<int>(
      std::ceil(ratio * static_cast<float>(Game::Map::Minimap::k_capture_steps)));
  return static_cast<std::uint8_t>(
      std::clamp(step, 1, static_cast<int>(Game::Map::Minimap::k_capture_steps)));
}

constexpr float k_destination_cluster_grid = 2.0F;
constexpr std::size_t k_max_pending_capture_alerts = 8;
constexpr std::size_t k_max_destinations = 8;
} // namespace

MinimapManager::MinimapManager() = default;

MinimapManager::~MinimapManager() = default;

QImage MinimapManager::get_image() const {
  const std::lock_guard<std::mutex> lock(m_published_mutex);
  return m_published_image;
}

void MinimapManager::publish_image() {
  const std::lock_guard<std::mutex> lock(m_published_mutex);
  m_published_image = m_minimap_image;
}

bool MinimapManager::consume_dirty_flag() {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  bool const was_dirty = m_dirty;
  m_dirty = false;
  return was_dirty;
}

namespace {

// Nearly three times what most screens show, which leaves clean edges when it is
// reduced.
constexpr int k_painting_size = 600;

} // namespace

void MinimapManager::generate_for_map(const Game::Map::MapDefinition& map_def,
                                      const Game::Map::TerrainHeightMap* ground) {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);

  Game::Map::Minimap::MinimapOrientation::instance().set_yaw_degrees(
      map_def.camera.yaw_deg);

  Game::Map::Minimap::MinimapGenerator::Config config;
  config.structure_bake =
      Game::Map::Minimap::MinimapGenerator::StructureBake::LandmarksOnly;
  config.pixels_per_tile = static_cast<float>(k_painting_size);
  config.max_image_dimension = k_painting_size;
  config.supersampling = 1;
  Game::Map::Minimap::MinimapGenerator generator(config);
  m_painting = generator.generate(map_def, ground);
  if (m_painting.isNull()) {
    qWarning() << "MinimapManager: Failed to generate minimap";
    return;
  }

  m_world_width = static_cast<float>(map_def.grid.width);
  m_world_height = static_cast<float>(map_def.grid.height);
  m_tile_size = map_def.grid.tile_size;
  m_capture_watch.clear();
  m_capture_alerts.clear();
  m_destinations.clear();
  m_destination_hash = 0;
  m_destinations_dirty = true;
  m_fog_compositor.reset();
  fit_to_display();
}

void MinimapManager::set_display_size(int longest_side) {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  if (longest_side <= 0 || longest_side == m_display_size) {
    return;
  }
  m_display_size = longest_side;
  if (!m_painting.isNull()) {
    fit_to_display();
  }
}

void MinimapManager::fit_to_display() {
  // Premultiplied: the unit and camera overlays are composited onto these images
  // every time the camera moves, and QPainter only blends premultiplied pixels.
  m_minimap_base_image = m_painting
                             .scaled(QSize(m_display_size, m_display_size),
                                     Qt::KeepAspectRatio,
                                     Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_ARGB32_Premultiplied);
  m_fog_compositor.repaint(m_minimap_base_image, m_minimap_fog_image);
  m_minimap_units_image = m_minimap_fog_image;
  m_minimap_image = m_minimap_units_image;

  const int width = m_minimap_base_image.width();
  const int height = m_minimap_base_image.height();
  m_unit_layer.init(width, height, m_world_width, m_world_height, m_tile_size);
  m_camera_viewport_layer.init(width, height, m_world_width, m_world_height);

  m_last_fog_composite_version = std::numeric_limits<std::uint64_t>::max();
  m_last_unit_hash = 0;
  m_camera_viewport_valid = false;
  m_viewport_composite_dirty = true;
  m_units_staged = false;
  m_camera_viewport_staged = false;
  m_staged_markers.clear();
  m_staged_visibility.reset();
  mark_dirty();
  publish_image();
}

void MinimapManager::update_fog(
    const Game::Map::VisibilityService::Snapshot& snapshot) {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  if (m_minimap_base_image.isNull()) {
    return;
  }

  if (!snapshot.initialized || snapshot.cells.empty() || snapshot.width <= 0 ||
      snapshot.height <= 0) {
    clear_fog();
    return;
  }

  if (!m_fog_compositor.apply(m_minimap_base_image, snapshot, m_minimap_fog_image)) {
    return;
  }

  m_minimap_units_image = m_minimap_fog_image;
  m_minimap_image = m_minimap_units_image;
  m_viewport_composite_dirty = true;
  mark_dirty();
  publish_image();
}

void MinimapManager::clear_fog() {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  if (m_minimap_base_image.isNull()) {
    return;
  }

  if (!m_fog_compositor.clear(m_minimap_base_image, m_minimap_fog_image)) {
    return;
  }

  m_last_fog_composite_version = std::numeric_limits<std::uint64_t>::max();
  m_minimap_units_image = m_minimap_fog_image;
  m_minimap_image = m_minimap_units_image;
  m_viewport_composite_dirty = true;
  mark_dirty();
  publish_image();
}

bool MinimapManager::world_to_normalized(float world_x,
                                         float world_z,
                                         float& nx,
                                         float& ny) const {
  if (m_minimap_base_image.isNull() || m_world_width <= 0.0F ||
      m_world_height <= 0.0F) {
    return false;
  }
  const auto [normalized_x, normalized_y] = Game::Map::Minimap::world_to_normalized(
      world_x, world_z, m_world_width, m_world_height, m_tile_size);
  nx = normalized_x;
  ny = normalized_y;
  return true;
}

bool MinimapManager::consume_destinations_dirty() {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  const bool was_dirty = m_destinations_dirty;
  m_destinations_dirty = false;
  return was_dirty;
}

void MinimapManager::update_units(Engine::Core::World* world,
                                  Game::Session::SelectionService* selection_system,
                                  int local_owner_id) {
  stage_units(world, selection_system, local_owner_id);
  paint_staged_units();
}

void MinimapManager::update_camera_viewport(const Render::GL::Camera* camera,
                                            float screen_width,
                                            float screen_height) {
  stage_camera_viewport(camera, screen_width, screen_height);
  paint_staged_camera_viewport();
}

void MinimapManager::paint_staged() {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  paint_staged_units();
  paint_staged_camera_viewport();
}

void MinimapManager::stage_units(Engine::Core::World* world,
                                 Game::Session::SelectionService* selection_system,
                                 int local_owner_id) {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  if (m_minimap_fog_image.isNull() || world == nullptr) {
    return;
  }

  auto& markers = m_marker_scratch;
  markers.clear();

  auto& selected_ids = m_selected_scratch;
  selected_ids.clear();
  if (selection_system != nullptr) {
    const auto& sel = selection_system->get_selected_units();
    selected_ids.assign(sel.begin(), sel.end());
    std::sort(selected_ids.begin(), selected_ids.end());
  }

  auto& capture_watch = m_capture_watch_scratch;
  capture_watch.clear();

  auto& destinations = m_destination_scratch;
  auto& destination_cells = m_destination_cell_scratch;
  destinations.clear();
  destination_cells.clear();
  std::uint64_t destination_hash = 0;

  std::uint64_t unit_hash = hash_combine(0, static_cast<std::uint64_t>(local_owner_id));
  const auto& owners = Game::Session::session_for(*world).owners();
  int last_owner = local_owner_id;
  auto last_side = side_of(local_owner_id, local_owner_id, owners);

  {
    const std::lock_guard<std::recursive_mutex> lock(world->get_entity_mutex());

    for (auto [entity_id, unit, transform] :
         world->view<Engine::Core::UnitComponent, Engine::Core::TransformComponent>()) {
      if (unit.health <= 0 || Game::Units::is_wildlife_spawn(unit.spawn_type) ||
          Game::Units::is_ground_trap(unit.spawn_type)) {
        continue;
      }
      const auto marker_class = classify_marker(unit.spawn_type);
      const bool troop = marker_class == Game::Map::Minimap::MarkerClass::Troop;
      const auto* cover =
          troop ? world->try_get<Engine::Core::ForestCoverComponent>(entity_id)
                : nullptr;
      if (cover != nullptr && cover->hidden_from(local_owner_id)) {
        continue;
      }

      Game::Map::Minimap::UnitMarker marker;
      marker.sheltered = cover != nullptr && cover->shelters_for(local_owner_id);
      marker.world_x = transform.position.x;
      marker.world_z = transform.position.z;
      marker.owner_id = unit.owner_id;
      marker.is_selected =
          std::binary_search(selected_ids.begin(), selected_ids.end(), entity_id);
      marker.marker_class = marker_class;
      if (unit.owner_id != last_owner) {
        last_owner = unit.owner_id;
        last_side = side_of(unit.owner_id, local_owner_id, owners);
      }
      marker.side = last_side;
      if (!troop) {
        marker.building_type = unit.spawn_type;
        marker.rotation_deg = transform.rotation.y;
        const auto* fire =
            world->try_get<Engine::Core::StructureFireComponent>(entity_id);
        marker.burning = fire != nullptr && fire->is_burning();
      }

      if (marker.marker_class == Game::Map::Minimap::MarkerClass::Stronghold) {
        if (const auto* capture =
                world->try_get<Engine::Core::CaptureComponent>(entity_id)) {
          marker.capture_step = capture_step_for(*capture);
          marker.capture_owner_id = capture->capturing_player_id;
          marker.contested = capture->capture_blocked;
          if (marker.capture_step > 0) {
            capture_watch.push_back(CaptureWatch{entity_id,
                                                 capture->capturing_player_id,
                                                 unit.owner_id,
                                                 marker.world_x,
                                                 marker.world_z,
                                                 capture->capture_blocked});
          }
        }
      }

      if (marker.is_selected &&
          marker.marker_class == Game::Map::Minimap::MarkerClass::Troop &&
          destinations.size() < k_max_destinations) {
        if (const auto* movement =
                world->try_get<Engine::Core::MovementComponent>(entity_id)) {
          if (movement->get_has_target()) {
            const float goal_x = movement->get_goal_x();
            const float goal_z = movement->get_goal_y();
            const auto cell_x = static_cast<std::int64_t>(
                std::lround(goal_x / k_destination_cluster_grid));
            const auto cell_z = static_cast<std::int64_t>(
                std::lround(goal_z / k_destination_cluster_grid));
            const std::uint64_t cell_key = hash_combine(
                static_cast<std::uint64_t>(cell_x), static_cast<std::uint64_t>(cell_z));
            const bool duplicate = std::any_of(
                destination_cells.begin(),
                destination_cells.end(),
                [cell_key](std::uint64_t known) { return known == cell_key; });
            float nx = 0.0F;
            float ny = 0.0F;
            if (!duplicate && world_to_normalized(goal_x, goal_z, nx, ny)) {
              destination_cells.push_back(cell_key);
              destinations.push_back(
                  DestinationMarker{.nx = nx, .ny = ny, .owner_id = unit.owner_id});
              destination_hash = hash_combine(destination_hash, cell_key);
            }
          }
        }
      }

      markers.push_back(marker);

      unit_hash = hash_combine(unit_hash, static_cast<std::uint64_t>(entity_id));
      // Only a step to another pixel is worth a new picture.
      const auto [px, py] = m_unit_layer.world_to_pixel(marker.world_x, marker.world_z);
      unit_hash = hash_combine(
          unit_hash,
          (static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(px)))
           << 32U) ^
              static_cast<std::uint32_t>(static_cast<std::int32_t>(std::floor(py))));
      unit_hash = hash_combine(unit_hash,
                               static_cast<std::uint64_t>(marker.owner_id) ^
                                   (static_cast<std::uint64_t>(marker.side) << 32U));
      unit_hash = hash_combine(unit_hash, marker.is_selected ? 1ULL : 0ULL);
      unit_hash =
          hash_combine(unit_hash, static_cast<std::uint64_t>(marker.marker_class));
      unit_hash = hash_combine(unit_hash,
                               static_cast<std::uint64_t>(marker.capture_step) |
                                   (marker.contested ? 0x100ULL : 0ULL) |
                                   (marker.sheltered ? 0x200ULL : 0ULL) |
                                   (marker.burning ? 0x400ULL : 0ULL));
    }
  }
  unit_hash = hash_combine(unit_hash, static_cast<std::uint64_t>(markers.size()));

  collect_capture_alerts(capture_watch);

  if (destination_hash != m_destination_hash) {
    m_destination_hash = destination_hash;
    m_destinations = destinations;
    m_destinations_dirty = true;
  }

  const bool units_changed = (unit_hash != m_last_unit_hash);
  const bool fog_changed = (fog_version() != m_last_fog_composite_version);

  if (units_changed || fog_changed) {
    if (units_changed) {
      m_last_unit_hash = unit_hash;
    }
    m_last_fog_composite_version = fog_version();
    mark_dirty();

    auto& visibility_service = Game::Session::session_for(*world).visibility();
    m_staged_visibility.reset();
    if (visibility_service.is_initialized()) {
      m_staged_visibility = visibility_service.snapshot_ptr();
    }

    m_staged_owner_colors.clear();
    for (const auto& info : owners.get_all_owners()) {
      if (Game::Core::is_neutral_owner(info.owner_id)) {
        continue;
      }
      const auto color = owners.get_owner_color(info.owner_id);
      const auto to_byte = [](float value) {
        return static_cast<std::uint8_t>(std::clamp(value, 0.0F, 1.0F) * 255.0F + 0.5F);
      };
      m_staged_owner_colors.push_back(OwnerColor{
          info.owner_id, to_byte(color[0]), to_byte(color[1]), to_byte(color[2])});
    }

    m_staged_markers.swap(markers);
    m_staged_local_owner_id = local_owner_id;
    m_units_staged = true;
  }
}

void MinimapManager::paint_staged_units() {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  if (!m_units_staged) {
    return;
  }
  m_units_staged = false;
  Game::Map::Minimap::VisibilityCheckFn visibility_check = nullptr;
  if (m_staged_visibility != nullptr) {
    const auto* snapshot = m_staged_visibility.get();
    visibility_check = [snapshot](float world_x, float world_z) -> bool {
      return Game::Map::should_render_non_local_unit(*snapshot, world_x, world_z);
    };
  }

  const auto& colors = m_staged_owner_colors;
  Game::Map::Minimap::PlayerColorFn const player_color =
      [&colors](int owner_id, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
        const auto found =
            std::find_if(colors.begin(), colors.end(), [owner_id](const auto& known) {
              return known.owner_id == owner_id;
            });
        if (found == colors.end()) {
          return false;
        }
        r = found->r;
        g = found->g;
        b = found->b;
        return true;
      };
  m_unit_layer.update(
      m_staged_markers, m_staged_local_owner_id, visibility_check, player_color);
  m_staged_visibility.reset();

  m_minimap_units_image = m_minimap_fog_image;
  const QImage& unit_overlay = m_unit_layer.get_image();
  const QRect& overlay_rect = m_unit_layer.content_rect();
  if (!unit_overlay.isNull() && !overlay_rect.isEmpty()) {
    QPainter painter(&m_minimap_units_image);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.drawImage(overlay_rect, unit_overlay, overlay_rect);
  }
  m_minimap_image = m_minimap_units_image;
  m_viewport_composite_dirty = true;
  publish_image();
}

void MinimapManager::collect_capture_alerts(const std::vector<CaptureWatch>& current) {
  for (const auto& watch : current) {
    const auto previous = std::find_if(m_capture_watch.begin(),
                                       m_capture_watch.end(),
                                       [&watch](const CaptureWatch& known) {
                                         return known.entity_id == watch.entity_id;
                                       });
    const bool is_new = previous == m_capture_watch.end();
    const bool changed_hands =
        !is_new && previous->capturing_owner_id != watch.capturing_owner_id;
    const bool became_contested = !is_new && !previous->contested && watch.contested;
    if (!is_new && !changed_hands && !became_contested) {
      continue;
    }

    if (m_capture_alerts.size() >= k_max_pending_capture_alerts) {
      break;
    }
    m_capture_alerts.push_back(CaptureAlert{watch.world_x,
                                            watch.world_z,
                                            watch.site_owner_id,
                                            watch.capturing_owner_id,
                                            watch.contested});
  }

  m_capture_watch.assign(current.begin(), current.end());
}

void MinimapManager::stage_camera_viewport(const Render::GL::Camera* camera,
                                           float screen_width,
                                           float screen_height) {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  if (m_minimap_image.isNull() || camera == nullptr) {
    return;
  }

  const auto corners = view_corners(
      *camera,
      screen_width,
      std::max(screen_height, 1.0F),
      std::max(m_tile_size, Game::Map::Minimap::Constants::k_min_tile_size));
  constexpr qreal k_still = 0.01;
  const bool moved = !std::equal(corners.begin(),
                                 corners.end(),
                                 m_view_corners.begin(),
                                 [](const QPointF& now, const QPointF& before) {
                                   return (now - before).manhattanLength() <= k_still;
                                 });
  if (moved || !m_camera_viewport_valid) {
    m_view_corners = corners;
    m_camera_viewport_valid = true;
    m_staged_camera_changed = true;
  }
  m_camera_viewport_staged = true;
}

void MinimapManager::paint_staged_camera_viewport() {
  const std::lock_guard<std::recursive_mutex> state_lock(m_state_mutex);
  if (!m_camera_viewport_staged) {
    return;
  }
  m_camera_viewport_staged = false;
  if (!m_staged_camera_changed && !m_viewport_composite_dirty) {
    return;
  }
  if (m_minimap_image.isNull()) {
    return;
  }

  if (m_staged_camera_changed) {
    m_staged_camera_changed = false;
    m_camera_viewport_layer.update(m_view_corners);
  }

  m_minimap_image = m_minimap_units_image;

  const QImage& viewport_overlay = m_camera_viewport_layer.get_image();
  const QRect& overlay_rect = m_camera_viewport_layer.content_rect();
  if (!viewport_overlay.isNull() && !overlay_rect.isEmpty()) {
    QPainter painter(&m_minimap_image);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.drawImage(overlay_rect, viewport_overlay, overlay_rect);
  }
  m_viewport_composite_dirty = false;
  mark_dirty();
  publish_image();
}
