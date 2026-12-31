#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "builder_product_types.h"
#include "game/core/wall_walk_geometry.h"
#include "game/units/landmark_walk.h"
#include "game/util/box_field.h"
#include "game/util/turned_box.h"

class QJsonObject;

namespace Engine::Core {
class BuildingComponent;
class StockpileComponent;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Units {
enum class SpawnType : std::uint8_t;
}

namespace Game::Systems {

class NavigationService;

inline constexpr float k_default_building_grid_padding = 1.0F;
inline constexpr float k_wall_segment_grid_padding = 0.0F;

inline constexpr float k_wall_link_spacing = 2.0F;

[[nodiscard]] inline auto
is_wall_link_building_type(std::string_view building_type) -> bool {
  return building_type == k_builder_product_wall_segment ||
         building_type == k_builder_product_wall_gate;
}

[[nodiscard]] inline auto
is_wall_tower_building_type(std::string_view building_type) -> bool {
  return building_type == "defense_tower";
}

// A block standing on a roof or before it, such as a donjon or a gatehouse,
// in the building's own frame.
struct BuildingRoofCrown {
  float x{0.0F};
  float z{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
  float top{0.0F};
  // A gable over the block: how far its ridge stands above `top`, and
  // whether that ridge runs along the block's z.
  float rise{0.0F};
  bool ridge_along_z{false};
};

// A rectangle of ground in the building's own frame.
struct BuildingPlan {
  float x{0.0F};
  float z{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
};

// What a building hangs out over the street: an awning, a balcony, a barred bay. A
// man passes below it, stands on it, or goes round it.
struct BuildingHanging {
  BuildingPlan plan{};
  float bottom{0.0F};
  float top{0.0F};
};

// Fixed parts with their own ground plan, beyond the roof profile. Keep the
// layout in the footprint so a replay needs neither a renderer nor an entity.
enum class BuildingLayout : std::uint8_t {
  Plain,
  RomanTemple,
  PunicTemple,
  RomanBarracks,
  PunicBarracks,
  Farm,
  RomanAtrium
};

// Height above the foundation and pitch in the building's own frame.
// A zero eave leaves the body solid at every height.
struct BuildingRoof {
  float eave{0.0F};
  float rise{0.0F};
  float ridge{0.0F};
  float half_run{0.0F};
  bool ridge_along_z{false};
  bool dock{false};
  // A lower roof in front of the run, such as the gallery before a hall, or
  // behind it when the building's front is its low side.
  float apron{0.0F};
  bool apron_low{false};
  // A ring this wide around the edge of the top stands this much higher, as
  // a parapet does, or lower, as the ledge of a podium does.
  float rim{0.0F};
  float parapet{0.0F};
  std::array<BuildingRoofCrown, 5> crowns{};
  // Walls that stand back from the edge of the lot. Empty when they fill it.
  BuildingPlan walls{};

  // A walk under the front of the roof, open between its columns: how far
  // back it reaches from the front of the body, and the floor a man has there.
  float arcade{0.0F};
  float arcade_floor{0.0F};
  // The underside of whatever is built over the walk. An upper storey
  // starts here, well below the roof.
  float arcade_ceiling{0.0F};
  // A temple's porch: the walk is at the low end of the body's x, before
  // its doors, instead of along the front of the run.
  bool porch{false};
  // A hall has its own stair, doorways and interior in the lot's turned frame.
  Game::Units::LandmarkWalk::Hall hall{Game::Units::LandmarkWalk::Hall::None};

  [[nodiscard]] auto has_walk() const noexcept -> bool {
    return arcade > 0.0F || hall != Game::Units::LandmarkWalk::Hall::None ||
           layout == BuildingLayout::PunicTemple;
  }

  [[nodiscard]] auto has_stock_yard() const noexcept -> bool {
    return eave > 0.0F && (layout == BuildingLayout::RomanBarracks ||
                           layout == BuildingLayout::PunicBarracks);
  }

  // Empty ones come last.
  std::array<BuildingHanging, 3> hangings{};
  // A battered building is drawn without them, until it is repaired.
  bool battered{false};
  BuildingLayout layout{BuildingLayout::Plain};
};

struct BuildingFootprint {
  float center_x;
  float center_z;
  float width;
  float depth;
  int owner_id;
  Engine::Core::EntityID entity_id;

  float grid_padding{k_default_building_grid_padding};
  bool blocks_navigation{true};

  bool wall_link{false};

  bool wall_gate{false};

  bool wall_tower{false};
  // How a piece of wall goes on, and what leads along it and up to its walk.
  WallWalk::WallPiece wall;
  BuildingRoof roof;
  std::array<std::uint8_t, 4> stock{};

  float body_center_x{0.0F};
  float body_center_z{0.0F};
  float body_width{0.0F};
  float body_depth{0.0F};

  // The body as it stands: half extents along its own axes and the turn that
  // carries them into the world. body_width and body_depth are the box around
  // that, for callers that only need bounds; anyone who walks beside the
  // building asks for the turned body, or a house built at an angle has four
  // invisible corners standing in the street.
  float body_half_x{0.0F};
  float body_half_z{0.0F};
  float body_cosine{1.0F};
  float body_sine{0.0F};

  BuildingFootprint(float x,
                    float z,
                    float w,
                    float d,
                    int owner,
                    Engine::Core::EntityID id,
                    float padding = k_default_building_grid_padding)
      : center_x(x)
      , center_z(z)
      , width(w)
      , depth(d)
      , owner_id(owner)
      , entity_id(id)
      , grid_padding(padding)
      , body_center_x(x)
      , body_center_z(z)
      , body_width(w)
      , body_depth(d)
      , body_half_x(w * 0.5F)
      , body_half_z(d * 0.5F) {}
};

[[nodiscard]] inline auto
body_box_of(const BuildingFootprint& building) noexcept -> TurnedBox {
  return {.center_x = building.body_center_x,
          .center_z = building.body_center_z,
          .half_x = building.body_half_x,
          .half_z = building.body_half_z,
          .cosine = building.body_cosine,
          .sine = building.body_sine};
}

// A part of the building, turned with it.
[[nodiscard]] inline auto box_on(const BuildingFootprint& building,
                                 const BuildingPlan& plan) noexcept -> TurnedBox {
  auto box = body_box_of(building);
  auto const middle = box.out_of_body(plan.x, plan.z);
  box.center_x = building.center_x + middle.x;
  box.center_z = building.center_z + middle.z;
  box.half_x = plan.half_x;
  box.half_z = plan.half_z;
  return box;
}

// Where the walls stand. A house keeps a strip of its lot for the plinth, the steps
// and the jars before them.
[[nodiscard]] inline auto
walls_of(const BuildingFootprint& building) noexcept -> TurnedBox {
  auto const& walls = building.roof.walls;
  return walls.half_x > 0.0F ? box_on(building, walls) : body_box_of(building);
}

// The lot of a building, square to the grid.
[[nodiscard]] inline auto
lot_of(const BuildingFootprint& building) noexcept -> TurnedBox {
  return {.center_x = building.center_x,
          .center_z = building.center_z,
          .half_x = building.width * 0.5F,
          .half_z = building.depth * 0.5F};
}

// All the ground it takes up, square to the grid: its lot with `margin` round it, and
// its walls where they stand out beyond that.
[[nodiscard]] inline auto ground_of(const BuildingFootprint& building,
                                    float margin) noexcept -> TurnedBox {
  auto const lot = lot_of(building);
  float const body_x = building.body_width * 0.5F;
  float const body_z = building.body_depth * 0.5F;
  float const min_x =
      std::min(lot.center_x - lot.half_x - margin, building.body_center_x - body_x);
  float const max_x =
      std::max(lot.center_x + lot.half_x + margin, building.body_center_x + body_x);
  float const min_z =
      std::min(lot.center_z - lot.half_z - margin, building.body_center_z - body_z);
  float const max_z =
      std::max(lot.center_z + lot.half_z + margin, building.body_center_z + body_z);
  return {.center_x = (min_x + max_x) * 0.5F,
          .center_z = (min_z + max_z) * 0.5F,
          .half_x = (max_x - min_x) * 0.5F,
          .half_z = (max_z - min_z) * 0.5F};
}

struct NavigationPassage {
  float center_x{0.0F};
  float center_z{0.0F};
  float width{2.0F};
  float depth{2.0F};
  Engine::Core::EntityID source_entity_id{0};
};

// What was built when it was taken, for whoever works beside the simulation.
struct BuildingFootprintSnapshot {
  // The lots of all buildings and of the authored obstacles.
  BoxField lots;

  [[nodiscard]] auto is_point_in_building(float x, float z) const -> bool {
    return is_circle_overlapping_building(x, z, 0.0F);
  }
  [[nodiscard]] auto
  is_circle_overlapping_building(float x, float z, float radius) const -> bool;
};

class BuildingCollisionRegistry {
public:
  BuildingCollisionRegistry();
  ~BuildingCollisionRegistry() = default;
  BuildingCollisionRegistry(const BuildingCollisionRegistry&) = delete;
  BuildingCollisionRegistry(BuildingCollisionRegistry&&) = delete;
  auto
  operator=(const BuildingCollisionRegistry&) -> BuildingCollisionRegistry& = delete;
  auto operator=(BuildingCollisionRegistry&&) -> BuildingCollisionRegistry& = delete;

  static auto instance() -> BuildingCollisionRegistry&;

  struct BuildingSize {
    float width;
    float depth;
  };

  using RegionDirtyHook = void (*)(BuildingCollisionRegistry& source,
                                   float center_x,
                                   float center_z,
                                   float width,
                                   float depth);
  using GridDirtyHook = void (*)(BuildingCollisionRegistry& source);

  struct ObstructionRelease {
    float center_x{0.0F};
    float center_z{0.0F};
    bool located{false};
  };

  using ObstructionReleasedHook = void (*)(BuildingCollisionRegistry& source,
                                           const ObstructionRelease& release);
  static void set_region_dirty_hook(RegionDirtyHook hook);
  static void set_grid_dirty_hook(GridDirtyHook hook);
  static void set_obstruction_released_hook(ObstructionReleasedHook hook);

  void bind_navigation(NavigationService* navigation) { m_navigation = navigation; }
  [[nodiscard]] auto navigation() const -> NavigationService* { return m_navigation; }

  static auto get_building_size(std::string_view building_type) -> BuildingSize;
  static auto get_building_size(Game::Units::SpawnType building_type) -> BuildingSize;

  struct BuildingBody {
    float width;
    float depth;
    float offset_x;
    float offset_z;
  };

  static auto get_building_body(const std::string& building_type) -> BuildingBody;

  static auto axis_aligned_size(BuildingSize size,
                                float facing_degrees) -> BuildingSize;

  // The body and roof of a building of this kind, described without
  // registering it, for callers that only know what is drawn.
  static auto describe_building(
      const std::string& building_type,
      float center_x,
      float center_z,
      float facing_degrees,
      const Engine::Core::BuildingComponent* building = nullptr) -> BuildingFootprint;

  static auto rotate_body_offset(BuildingBody body,
                                 float facing_degrees) -> BuildingBody;

  static auto get_building_grid_padding(const std::string& building_type) -> float;

  void register_building(Engine::Core::EntityID entity_id,
                         const std::string& building_type,
                         float center_x,
                         float center_z,
                         int owner_id,
                         float facing_degrees = 0.0F,
                         const Engine::Core::BuildingComponent* building = nullptr);

  // Something of this size that stands there, whatever it is.
  void register_footprint(const BuildingFootprint& footprint);

  // A piece of wall or a gate as the wall network has shaped and turned it.
  void shape_wall(Engine::Core::EntityID entity_id,
                  const WallWalk::WallPiece& piece,
                  float facing_degrees);

  void unregister_building(Engine::Core::EntityID entity_id);

  void set_authored_obstacles(std::vector<BuildingFootprint> obstacles);
  void clear_authored_obstacles();

  [[nodiscard]] auto
  authored_obstacles() const -> const std::vector<BuildingFootprint>& {
    return m_authored_obstacles;
  }

  void apply_building_body(Engine::Core::EntityID entity_id,
                           const std::string& building_type,
                           float facing_degrees);

  // Whoever changes the health of a building in play says how much is left of it.
  void show_wear(Engine::Core::EntityID entity_id, int health, int max_health);

  void show_stockpile(Engine::Core::EntityID entity_id,
                      const Engine::Core::StockpileComponent& stores);

  // A barracks changes what stands on its ground when the Iron Sepulcher takes
  // it or loses it; the solid body follows what is drawn.
  void set_barracks_guise(Engine::Core::EntityID entity_id,
                          bool sepulcher_shrine,
                          float facing_degrees);

  void update_building_position(Engine::Core::EntityID entity_id,
                                float center_x,
                                float center_z);

  void update_building_owner(Engine::Core::EntityID entity_id, int owner_id);

  void set_building_navigation_blocking(Engine::Core::EntityID entity_id,
                                        bool blocks_navigation);

  [[nodiscard]] auto
  find_building(Engine::Core::EntityID entity_id) const -> const BuildingFootprint*;

  [[nodiscard]] auto
  get_all_buildings() const -> const std::vector<BuildingFootprint>& {
    return m_buildings;
  }

  // Calls fn(footprint) for every building of which anything, or its margin, reaches
  // into the rectangle.
  template <typename Fn>
  void for_each_building_in_region(
      float min_x, float max_x, float min_z, float max_z, Fn&& fn) const {
    grounds().for_each_within(
        {.x = (min_x + max_x) * 0.5F, .z = (min_z + max_z) * 0.5F},
        (max_x - min_x) * 0.5F,
        (max_z - min_z) * 0.5F,
        [&](std::size_t index) {
          if (index < m_buildings.size()) {
            fn(m_buildings[index]);
          }
        });
  }

  // The same for all that lies so close to a place, authored obstacles included.
  template <typename Fn>
  void for_each_footprint_with_bounds(float x, float z, float reach, Fn&& fn) const {
    auto const& field = grounds();
    field.for_each_within({.x = x, .z = z}, reach, reach, [&](std::size_t index) {
      fn(index < m_buildings.size() ? m_buildings[index]
                                    : m_authored_obstacles[index - m_buildings.size()],
         field.boxes()[index]);
    });
  }

  template <typename Fn>
  void for_each_footprint_near(float x, float z, float reach, Fn&& fn) const {
    for_each_footprint_with_bounds(
        x, z, reach, [&](const BuildingFootprint& lot, const TurnedBox&) { fn(lot); });
  }

  // And for what stands in the way there.
  template <typename Fn>
  void for_each_blocker_near(float x, float z, float reach, Fn&& fn) const {
    for_each_footprint_near(x, z, reach, [&fn](const BuildingFootprint& footprint) {
      if (footprint.blocks_navigation) {
        fn(footprint);
      }
    });
  }

  // Moves whenever a blocking footprint is added, removed or reshaped, and is
  // never shared between two registries, so a caller that remembers what it
  // found near a spot can tell when to look again.
  [[nodiscard]] auto blocker_revision() const noexcept -> std::uint64_t {
    return m_blocker_revision.load(std::memory_order_acquire);
  }

  // What stops people on foot: the bodies of houses, the towers of gates, and runs of
  // wall, each run one box.
  [[nodiscard]] auto solid_bodies() const -> const BoxField& {
    refresh_fields();
    return m_solid_bodies;
  }

  [[nodiscard]] auto is_point_in_building(
      float x, float z, Engine::Core::EntityID ignore_entity_id = 0) const -> bool;

  [[nodiscard]] auto is_point_in_blocking_building(float x, float z) const -> bool;

  [[nodiscard]] auto is_rect_overlapping_blocking_building(
      float min_x,
      float max_x,
      float min_z,
      float max_z,
      Engine::Core::EntityID ignore_entity_id = 0) const -> bool;

  [[nodiscard]] auto blocking_penetration_depth(float x, float z) const -> float;

  [[nodiscard]] auto segment_crosses_blocking_building(float start_x,
                                                       float start_z,
                                                       float end_x,
                                                       float end_z) const -> bool;

  [[nodiscard]] auto segment_crosses_wall(float start_x,
                                          float start_z,
                                          float end_x,
                                          float end_z) const -> bool;

  [[nodiscard]] auto is_circle_overlapping_building(
      float x,
      float z,
      float radius,
      Engine::Core::EntityID ignore_entity_id = 0) const -> bool;

  [[nodiscard]] auto footprint_snapshot() const -> BuildingFootprintSnapshot;
  [[nodiscard]] auto capture_checkpoint() const -> QJsonObject;
  [[nodiscard]] auto restore_checkpoint(const QJsonObject& state) -> bool;

  void set_navigation_passages(std::vector<NavigationPassage> passages);

  [[nodiscard]] auto point_in_navigation_passage(float x, float z) const -> bool;

  [[nodiscard]] auto
  navigation_passages() const -> const std::vector<NavigationPassage>& {
    return m_navigation_passages;
  }

  static constexpr float k_default_grid_padding = k_default_building_grid_padding;
  static void set_grid_padding(float padding);
  static auto get_grid_padding() -> float;

  void clear();

private:
  void release_authored_obstacles_within(float center_x,
                                         float center_z,
                                         float width,
                                         float depth);
  std::vector<BuildingFootprint> m_buildings;
  std::vector<BuildingFootprint> m_authored_obstacles;
  std::vector<NavigationPassage> m_navigation_passages;
  std::map<Engine::Core::EntityID, size_t> m_entity_to_index;

  // The ground of m_buildings first, then that of the authored obstacles.
  [[nodiscard]] auto grounds() const -> const BoxField& {
    refresh_fields();
    return m_grounds;
  }
  void invalidate_fields() {
    static std::atomic<std::uint64_t> counter{0};
    m_fields_stale = true;
    m_blocker_revision.store(counter.fetch_add(1, std::memory_order_relaxed) + 1U,
                             std::memory_order_release);
  }
  void refresh_fields() const;

  mutable std::mutex m_fields_mutex;
  mutable std::atomic<bool> m_fields_stale{true};
  std::atomic<std::uint64_t> m_blocker_revision{0};
  mutable BoxField m_grounds;
  mutable BoxField m_solid_bodies;

  static const std::map<std::string, BuildingSize, std::less<>> s_building_sizes;

  static float s_grid_padding;

  NavigationService* m_navigation = nullptr;
};

} // namespace Game::Systems
