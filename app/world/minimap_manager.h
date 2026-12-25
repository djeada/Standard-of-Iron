#pragma once

#include <QImage>

#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

#include "game/map/visibility_service.h"
#include "game/render_bridge/minimap/camera_viewport_layer.h"
#include "game/render_bridge/minimap/minimap_fog_compositor.h"
#include "game/render_bridge/minimap/unit_layer.h"

namespace Game::Map {
struct MapDefinition;
class TerrainHeightMap;
} // namespace Game::Map

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Session {
class SelectionService;
}

namespace Render::GL {
class Camera;
}

class MinimapManager {
public:
  struct DestinationMarker {
    float nx = 0.0F;
    float ny = 0.0F;
    int owner_id = 0;
  };

  struct CaptureAlert {
    float world_x = 0.0F;
    float world_z = 0.0F;
    int site_owner_id = 0;
    int capturing_owner_id = 0;
    bool contested = false;
  };

  MinimapManager();
  ~MinimapManager();

  // `ground` is the land of the match, if it has been built already.
  void generate_for_map(const Game::Map::MapDefinition& map_def,
                        const Game::Map::TerrainHeightMap* ground = nullptr);
  // The size in real pixels at which the HUD shows the picture. It is made in
  // exactly that size, so that nothing has to scale it later.
  void set_display_size(int longest_side);
  void update_fog(const Game::Map::VisibilityService::Snapshot& snapshot);
  void clear_fog();
  void update_units(Engine::Core::World* world,
                    Game::Session::SelectionService* selection_system,
                    int local_owner_id);
  void update_camera_viewport(const Render::GL::Camera* camera,
                              float screen_width,
                              float screen_height);

  void stage_units(Engine::Core::World* world,
                   Game::Session::SelectionService* selection_system,
                   int local_owner_id);
  void stage_camera_viewport(const Render::GL::Camera* camera,
                             float screen_width,
                             float screen_height);
  void paint_staged();
  [[nodiscard]] bool has_staged_paint() const {
    return m_units_staged || m_camera_viewport_staged;
  }

  [[nodiscard]] bool consume_dirty_flag();

  [[nodiscard]] bool
  world_to_normalized(float world_x, float world_z, float& nx, float& ny) const;

  [[nodiscard]] const std::vector<DestinationMarker>& destinations() const {
    return m_destinations;
  }
  [[nodiscard]] bool consume_destinations_dirty();

  [[nodiscard]] const std::vector<CaptureAlert>& capture_alerts() const {
    return m_capture_alerts;
  }
  void clear_capture_alerts() { m_capture_alerts.clear(); }

  [[nodiscard]] QImage get_image() const;
  [[nodiscard]] bool has_minimap() const { return !m_minimap_base_image.isNull(); }
  [[nodiscard]] float get_world_width() const { return m_world_width; }
  [[nodiscard]] float get_world_height() const { return m_world_height; }
  [[nodiscard]] float get_tile_size() const { return m_tile_size; }
  [[nodiscard]] std::uint64_t fog_version() const { return m_fog_compositor.version(); }
  [[nodiscard]] bool unit_overlay_stale() const {
    return fog_version() != m_last_fog_composite_version;
  }

private:
  struct OwnerColor {
    int owner_id = 0;
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
  };

  void mark_dirty() { m_dirty = true; }
  void fit_to_display();
  void publish_image();
  void paint_staged_units();
  void paint_staged_camera_viewport();

  mutable std::recursive_mutex m_state_mutex;
  mutable std::mutex m_published_mutex;
  QImage m_published_image;

  bool m_units_staged = false;
  int m_staged_local_owner_id = 0;
  Game::Map::VisibilityService::SnapshotPtr m_staged_visibility;
  std::vector<OwnerColor> m_staged_owner_colors;
  std::vector<Game::Map::Minimap::UnitMarker> m_staged_markers;

  bool m_camera_viewport_staged = false;
  bool m_staged_camera_changed = false;

  static constexpr int k_default_display_size = 216;
  int m_display_size = k_default_display_size;

  // The map painted once, finer than any HUD shows it.
  QImage m_painting;
  QImage m_minimap_image;
  QImage m_minimap_base_image;
  QImage m_minimap_fog_image;
  QImage m_minimap_units_image;
  Game::Map::Minimap::MinimapFogCompositor m_fog_compositor;
  Game::Map::Minimap::UnitLayer m_unit_layer;
  Game::Map::Minimap::CameraViewportLayer m_camera_viewport_layer;
  float m_world_width = 0.0F;
  float m_world_height = 0.0F;
  float m_tile_size = 1.0F;

  bool m_dirty = false;
  bool m_viewport_composite_dirty = false;

  std::uint64_t m_last_unit_hash = 0;

  std::uint64_t m_last_fog_composite_version =
      std::numeric_limits<std::uint64_t>::max();
  bool m_camera_viewport_valid = false;
  Game::Map::Minimap::ViewCorners m_view_corners;

  std::vector<Game::Map::Minimap::UnitMarker> m_marker_scratch;
  std::vector<Engine::Core::EntityID> m_selected_scratch;

  struct CaptureWatch {
    Engine::Core::EntityID entity_id = 0;
    int capturing_owner_id = 0;
    int site_owner_id = 0;
    float world_x = 0.0F;
    float world_z = 0.0F;
    bool contested = false;
  };

  void collect_capture_alerts(const std::vector<CaptureWatch>& current);

  std::vector<CaptureWatch> m_capture_watch;
  std::vector<CaptureWatch> m_capture_watch_scratch;
  std::vector<CaptureAlert> m_capture_alerts;
  std::vector<DestinationMarker> m_destinations;
  std::vector<DestinationMarker> m_destination_scratch;
  std::vector<std::uint64_t> m_destination_cell_scratch;
  std::uint64_t m_destination_hash = 0;
  bool m_destinations_dirty = false;
};
