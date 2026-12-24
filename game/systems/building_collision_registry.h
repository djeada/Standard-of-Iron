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
#include <unordered_map>
#include <vector>

class QJsonObject;

namespace Engine::Core {
class BuildingComponent;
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
is_wall_link_building_type(const std::string& building_type) -> bool {
  return building_type == "wall_segment" || building_type == "wall_gate";
}

[[nodiscard]] inline auto
is_wall_tower_building_type(const std::string& building_type) -> bool {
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
  std::array<BuildingRoofCrown, 4> crowns{};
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
  BuildingRoof roof;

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

// A building's solid body: a box turned about its centre.
struct BuildingBodyBox {
  float center_x{0.0F};
  float center_z{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
  float cosine{1.0F};
  float sine{0.0F};

  // Half extents of the axis-aligned box around the turned one.
  [[nodiscard]] auto bounds_half_x() const noexcept -> float {
    return (std::abs(cosine) * half_x) + (std::abs(sine) * half_z);
  }
  [[nodiscard]] auto bounds_half_z() const noexcept -> float {
    return (std::abs(sine) * half_x) + (std::abs(cosine) * half_z);
  }

  struct Planar {
    float x{0.0F};
    float z{0.0F};
  };

  // A world direction or offset seen along the body's own axes, and back.
  [[nodiscard]] auto into_body(float dx, float dz) const noexcept -> Planar {
    return {.x = (dx * cosine) - (dz * sine), .z = (dx * sine) + (dz * cosine)};
  }
  [[nodiscard]] auto out_of_body(float local_x,
                                 float local_z) const noexcept -> Planar {
    return {.x = (local_x * cosine) + (local_z * sine),
            .z = (local_z * cosine) - (local_x * sine)};
  }

  // How far a circle of `radius` at (x, z) reaches into the body; 0 or less
  // when it stands clear.
  [[nodiscard]] auto
  overlap_depth(float x, float z, float radius) const noexcept -> float {
    Planar const local = into_body(x - center_x, z - center_z);
    float const out_x = local.x - std::clamp(local.x, -half_x, half_x);
    float const out_z = local.z - std::clamp(local.z, -half_z, half_z);
    return radius - std::sqrt((out_x * out_x) + (out_z * out_z));
  }
};

[[nodiscard]] inline auto
body_box_of(const BuildingFootprint& building) noexcept -> BuildingBodyBox {
  return {.center_x = building.body_center_x,
          .center_z = building.body_center_z,
          .half_x = building.body_half_x,
          .half_z = building.body_half_z,
          .cosine = building.body_cosine,
          .sine = building.body_sine};
}

// Where the walls stand. A house keeps a strip of its lot for the plinth, the steps
// and the jars before them.
[[nodiscard]] inline auto
walls_of(const BuildingFootprint& building) noexcept -> BuildingBodyBox {
  auto box = body_box_of(building);
  auto const& walls = building.roof.walls;
  if (walls.half_x > 0.0F) {
    auto const middle = box.out_of_body(walls.x, walls.z);
    box.center_x = building.center_x + middle.x;
    box.center_z = building.center_z + middle.z;
    box.half_x = walls.half_x;
    box.half_z = walls.half_z;
  }
  return box;
}

struct GateTowerBody {
  float center_x{0.0F};
  float center_z{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
};

[[nodiscard]] auto
gate_tower_bodies(const BuildingFootprint& gate) -> std::array<GateTowerBody, 2>;

struct NavigationPassage {
  float center_x{0.0F};
  float center_z{0.0F};
  float width{2.0F};
  float depth{2.0F};
  Engine::Core::EntityID source_entity_id{0};
};

// Footprints binned by the cells their rectangles cover. A city holds
// thousands of footprints and the ground scatter asks about hundreds of
// thousands of spots, so a spot is tested against the few footprints that
// stand near it instead of against the whole town.
class FootprintGrid {
public:
  static constexpr float k_cell_size = 8.0F;
  static constexpr std::uint32_t k_obstacle_ref = 1U << 31U;

  void build(const std::vector<BuildingFootprint>& buildings,
             const std::vector<BuildingFootprint>& obstacles);

  // True when the grid was built from lists of exactly these sizes; a
  // snapshot whose lists were edited afterwards falls back to the full scan.
  [[nodiscard]] auto covers(std::size_t building_count,
                            std::size_t obstacle_count) const noexcept -> bool {
    return m_built && building_count == m_building_count &&
           obstacle_count == m_obstacle_count;
  }

  // Calls fn(ref) for every footprint whose rectangle may lie within reach of
  // the spot, until one call returns true. A ref with k_obstacle_ref set
  // indexes the obstacle list, any other the building list.
  template <typename Fn>
  [[nodiscard]] auto any_near(float x, float z, float reach, Fn&& fn) const -> bool {
    if (m_cols <= 0 || m_rows <= 0) {
      return false;
    }
    int const min_col = std::max(cell_of(x - reach, m_origin_x), 0);
    int const max_col = std::min(cell_of(x + reach, m_origin_x), m_cols - 1);
    int const min_row = std::max(cell_of(z - reach, m_origin_z), 0);
    int const max_row = std::min(cell_of(z + reach, m_origin_z), m_rows - 1);
    for (int row = min_row; row <= max_row; ++row) {
      for (int col = min_col; col <= max_col; ++col) {
        auto const cell =
            static_cast<std::size_t>(row) * static_cast<std::size_t>(m_cols) +
            static_cast<std::size_t>(col);
        for (std::uint32_t at = m_cell_start[cell]; at < m_cell_start[cell + 1]; ++at) {
          if (fn(m_refs[at])) {
            return true;
          }
        }
      }
    }
    return false;
  }

private:
  [[nodiscard]] static auto cell_of(float coordinate, float origin) -> int {
    return static_cast<int>(std::floor((coordinate - origin) / k_cell_size));
  }

  float m_origin_x{0.0F};
  float m_origin_z{0.0F};
  int m_cols{0};
  int m_rows{0};
  std::vector<std::uint32_t> m_cell_start;
  std::vector<std::uint32_t> m_refs;
  std::size_t m_building_count{0};
  std::size_t m_obstacle_count{0};
  bool m_built{false};
};

struct BuildingFootprintSnapshot {
  std::vector<BuildingFootprint> buildings;
  std::vector<BuildingFootprint> obstacles;
  FootprintGrid grid;

  // Bins the lists as they stand now. Queries are correct without it, only
  // slower: they scan every footprint.
  void build_grid() { grid.build(buildings, obstacles); }

  [[nodiscard]] auto is_point_in_building(float x, float z) const -> bool;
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

  void register_building(Engine::Core::EntityID entity_id,
                         const std::string& building_type,
                         float center_x,
                         float center_z,
                         int owner_id,
                         BuildingSize size);

  void resize_building(Engine::Core::EntityID entity_id, BuildingSize size);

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

  // A barracks changes what stands on its ground when the Iron Sepulcher takes
  // it or loses it; the solid body follows what is drawn.
  void set_barracks_guise(Engine::Core::EntityID entity_id,
                          bool sepulcher_shrine,
                          float facing_degrees);

  void set_building_body(Engine::Core::EntityID entity_id,
                         float min_x,
                         float max_x,
                         float min_z,
                         float max_z);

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

  template <typename Fn>
  void for_each_building_in_region(
      float min_x, float max_x, float min_z, float max_z, Fn&& fn) const {
    float const expansion = m_max_half_extent + s_grid_padding;
    int const min_bucket_x = bucket_coord(min_x - expansion);
    int const max_bucket_x = bucket_coord(max_x + expansion);
    int const min_bucket_z = bucket_coord(min_z - expansion);
    int const max_bucket_z = bucket_coord(max_z + expansion);
    for (int bucket_x = min_bucket_x; bucket_x <= max_bucket_x; ++bucket_x) {
      for (int bucket_z = min_bucket_z; bucket_z <= max_bucket_z; ++bucket_z) {
        auto const bucket = m_spatial_buckets.find(bucket_key(bucket_x, bucket_z));
        if (bucket == m_spatial_buckets.end()) {
          continue;
        }
        for (Engine::Core::EntityID const id : bucket->second) {
          auto const index = m_entity_to_index.find(id);
          if (index == m_entity_to_index.end()) {
            continue;
          }
          BuildingFootprint const& footprint = m_buildings[index->second];
          float const half_width = footprint.width * 0.5F + footprint.grid_padding;
          float const half_depth = footprint.depth * 0.5F + footprint.grid_padding;
          if (footprint.center_x + half_width < min_x ||
              footprint.center_x - half_width > max_x ||
              footprint.center_z + half_depth < min_z ||
              footprint.center_z - half_depth > max_z) {
            continue;
          }
          fn(footprint);
        }
      }
    }
  }

  template <typename Fn>
  void for_each_blocker_near(float x, float z, float reach, Fn&& fn) const {
    ensure_blocker_index();
    int const min_x = blocker_cell(x - reach);
    int const max_x = blocker_cell(x + reach);
    int const min_z = blocker_cell(z - reach);
    int const max_z = blocker_cell(z + reach);
    for (int cell_z = min_z; cell_z <= max_z; ++cell_z) {
      for (int cell_x = min_x; cell_x <= max_x; ++cell_x) {
        auto const bucket = m_blocker_cells.find(bucket_key(cell_x, cell_z));
        if (bucket == m_blocker_cells.end()) {
          continue;
        }
        for (std::uint32_t const ref : bucket->second) {
          fn((ref & k_authored_ref) != 0U ? m_authored_obstacles[ref & ~k_authored_ref]
                                          : m_buildings[ref]);
        }
      }
    }
  }

  template <typename Fn>
  void for_each_building_blocker_in_region(
      float min_x, float max_x, float min_z, float max_z, Fn&& fn) const {
    ensure_blocker_index();
    int const cell_min_x = blocker_cell(min_x);
    int const cell_max_x = blocker_cell(max_x);
    int const cell_min_z = blocker_cell(min_z);
    int const cell_max_z = blocker_cell(max_z);
    for (int cell_z = cell_min_z; cell_z <= cell_max_z; ++cell_z) {
      for (int cell_x = cell_min_x; cell_x <= cell_max_x; ++cell_x) {
        auto const bucket = m_blocker_cells.find(bucket_key(cell_x, cell_z));
        if (bucket == m_blocker_cells.end()) {
          continue;
        }
        for (std::uint32_t const ref : bucket->second) {
          if ((ref & k_authored_ref) != 0U) {
            continue;
          }
          fn(m_buildings[ref]);
        }
      }
    }
  }

  // Moves whenever a blocking footprint is added, removed or reshaped, and is
  // never shared between two registries, so a caller that remembers what it
  // found near a spot can tell when to look again.
  [[nodiscard]] auto blocker_revision() const noexcept -> std::uint64_t {
    return m_blocker_revision.load(std::memory_order_acquire);
  }

  template <typename Fn>
  static void for_each_solid_body(const BuildingFootprint& footprint, Fn&& fn) {
    if (!footprint.blocks_navigation) {
      return;
    }
    if (footprint.wall_gate) {
      for (GateTowerBody const& tower : gate_tower_bodies(footprint)) {
        fn(BuildingBodyBox{tower.center_x, tower.center_z, tower.half_x, tower.half_z});
      }
      return;
    }
    fn(body_box_of(footprint));
  }

  template <typename Fn>
  void for_each_solid_body_near(float x, float z, float reach, Fn&& fn) const {
    for_each_blocker_near(x, z, reach, [&fn](const BuildingFootprint& footprint) {
      for_each_solid_body(footprint, fn);
    });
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
  static constexpr float k_spatial_bucket_size = 16.0F;
  static auto bucket_coord(float coordinate) -> int;
  static auto bucket_key(int bucket_x, int bucket_z) -> std::int64_t;
  void add_to_spatial_index(const BuildingFootprint& footprint);
  void remove_from_spatial_index(const BuildingFootprint& footprint);

  std::vector<BuildingFootprint> m_buildings;

  std::vector<BuildingFootprint> m_authored_obstacles;
  std::vector<NavigationPassage> m_navigation_passages;
  std::map<Engine::Core::EntityID, size_t> m_entity_to_index;
  std::unordered_map<std::int64_t, std::vector<Engine::Core::EntityID>>
      m_spatial_buckets;
  float m_max_half_extent{0.0F};

  static constexpr float k_blocker_cell_size = 8.0F;
  static constexpr std::uint32_t k_authored_ref = 1U << 31U;
  static auto blocker_cell(float coordinate) -> int;
  void invalidate_blockers() {
    static std::atomic<std::uint64_t> counter{0};
    m_blocker_index_stale = true;
    m_blocker_revision.store(counter.fetch_add(1, std::memory_order_relaxed) + 1U,
                             std::memory_order_release);
  }
  void ensure_blocker_index() const;

  mutable std::mutex m_blocker_mutex;
  mutable std::atomic<bool> m_blocker_index_stale{true};
  std::atomic<std::uint64_t> m_blocker_revision{0};
  mutable float m_blocker_padding{-1.0F};
  mutable std::unordered_map<std::int64_t, std::vector<std::uint32_t>> m_blocker_cells;

  static const std::map<std::string, BuildingSize, std::less<>> s_building_sizes;

  static float s_grid_padding;

  NavigationService* m_navigation = nullptr;
};

} // namespace Game::Systems
