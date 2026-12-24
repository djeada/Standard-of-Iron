#pragma once

#include <QPointF>
#include <QRectF>
#include <QVector3D>

#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <vector>

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Map {
class TerrainService;
}

namespace Render::GL {
class Camera;
}

namespace Game::Systems {

class PickingService {
public:
  PickingService() = default;

  static void bind_surface(const Game::Map::TerrainService* terrain,
                           const Engine::Core::World* world);
  static void unbind_surface(const Engine::Core::World* world);

  static auto surface_height_at(float world_x, float world_z) -> float;

  auto update_hover(float sx,
                    float sy,
                    Engine::Core::World& world,
                    const Render::GL::Camera& camera,
                    int view_w,
                    int view_h) -> Engine::Core::EntityID;

  static auto screen_to_ground(const Render::GL::Camera& camera,
                               int view_w,
                               int view_h,
                               const QPointF& screen_pt,
                               QVector3D& out_world) -> bool;

  static auto screen_to_plane(const Render::GL::Camera& camera,
                              int view_w,
                              int view_h,
                              const QPointF& screen_pt,
                              QVector3D& out_world) -> bool;

  // How far along a ray it meets a wall, its walk or its stair, before `max_t`.
  static auto ray_hits_wall_walk(const Engine::Core::World& world,
                                 const Game::Map::TerrainService* terrain,
                                 const QVector3D& origin,
                                 const QVector3D& direction,
                                 float max_t) -> std::optional<float>;

  // The spot of the player's own wall piece whose body is under the pointer.
  // The ground behind a wall shows through no wall, so a click on its face means it.
  static auto pick_own_wall(const Engine::Core::World& world,
                            const Game::Map::TerrainService& terrain,
                            const Render::GL::Camera& camera,
                            int view_w,
                            int view_h,
                            const QPointF& screen_pt,
                            int owner_id) -> std::optional<QVector3D>;
  static auto screen_to_ground(const QPointF& screen_pt,
                               const Render::GL::Camera& camera,
                               int view_w,
                               int view_h,
                               QVector3D& out_world) -> bool {
    return screen_to_ground(camera, view_w, view_h, screen_pt, out_world);
  }
  static auto screen_to_surface(const Game::Map::TerrainService& terrain,
                                const Render::GL::Camera& camera,
                                int view_w,
                                int view_h,
                                const QPointF& screen_pt,
                                QVector3D& out_world) -> bool;
  static auto screen_to_surface(const Game::Map::TerrainService& terrain,
                                const QPointF& screen_pt,
                                const Render::GL::Camera& camera,
                                int view_w,
                                int view_h,
                                QVector3D& out_world) -> bool {
    return screen_to_surface(terrain, camera, view_w, view_h, screen_pt, out_world);
  }
  static auto world_to_screen(const Render::GL::Camera& camera,
                              int view_w,
                              int view_h,
                              const QVector3D& world,
                              QPointF& out_screen) -> bool;

  static auto pick_single(float sx,
                          float sy,
                          Engine::Core::World& world,
                          const Render::GL::Camera& camera,
                          int view_w,
                          int view_h,
                          int owner_filter,
                          bool prefer_buildings_first) -> Engine::Core::EntityID;

  using EntityFilter = std::function<bool(Engine::Core::EntityID)>;

  // pick_single over only the entities `accept` admits: the nearest one it
  // takes wins, so a corpse or one of the player's own men under the cursor
  // no longer hides the enemy standing beside it.
  static auto pick_single(float sx,
                          float sy,
                          Engine::Core::World& world,
                          const Render::GL::Camera& camera,
                          int view_w,
                          int view_h,
                          int owner_filter,
                          bool prefer_buildings_first,
                          const EntityFilter& accept) -> Engine::Core::EntityID;

  static auto pick_unit_first(float sx,
                              float sy,
                              Engine::Core::World& world,
                              const Render::GL::Camera& camera,
                              int view_w,
                              int view_h,
                              int owner_filter) -> Engine::Core::EntityID;

  static auto pick_in_rect(float x1,
                           float y1,
                           float x2,
                           float y2,
                           Engine::Core::World& world,
                           const Render::GL::Camera& camera,
                           int view_w,
                           int view_h,
                           int owner_filter) -> std::vector<Engine::Core::EntityID>;

  static auto pick_building(float sx,
                            float sy,
                            Engine::Core::World& world,
                            const Render::GL::Camera& camera,
                            int view_w,
                            int view_h) -> Engine::Core::EntityID;

private:
  struct NearestPicks {
    Engine::Core::EntityID unit_id = 0;
    float unit_dist2 = 0.0F;
    Engine::Core::EntityID building_id = 0;
    float building_dist2 = 0.0F;
  };
  static auto pick_nearest(float sx,
                           float sy,
                           Engine::Core::World& world,
                           const Render::GL::Camera& camera,
                           int view_w,
                           int view_h,
                           int owner_filter,
                           const EntityFilter& accept = {}) -> NearestPicks;

  Engine::Core::EntityID m_prev_hover_id = 0;
  int m_hover_grace_ticks = 0;
  static auto project_bounds(const Render::GL::Camera& cam,
                             const QVector3D& center,
                             float hx,
                             float hz,
                             int view_w,
                             int view_h,
                             QRectF& out) -> bool;
};

} // namespace Game::Systems
