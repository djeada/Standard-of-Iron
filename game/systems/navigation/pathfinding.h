#pragma once

#include <QVector3D>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

#include "systems/nav_grid_types.h"

class QJsonObject;

namespace Game::Map {
class TerrainService;
class TerrainHeightMap;
class WorldPropClearanceIndex;
struct FordProfile;
struct WorldProp;
} // namespace Game::Map

namespace Game::Systems {

class BuildingCollisionRegistry;
struct BuildingFootprint;

class Pathfinding {
public:
  [[nodiscard]] static auto building_collisions() -> BuildingCollisionRegistry&;

  enum class CellValue : std::uint8_t {
    Walkable = 0,
    Blocked = 1,
    Tree = 2,
    Boulder = 3,
    IronOre = 4,

    Forest = 5,

    // Something drawn leaves no room there: a tent, a ruin, the rail of a bridge.
    Occupied = 6,
  };

  [[nodiscard]] static constexpr auto is_resource(CellValue value) -> bool {
    return value == CellValue::Tree || value == CellValue::Boulder ||
           value == CellValue::IronOre;
  }

  enum class Passability : std::uint8_t {
    Light = 0,
    Heavy = 1,
  };

  class NavigationGrid {
  public:
    NavigationGrid() = default;
    NavigationGrid(int width, int height);

    void fill(CellValue value);
    [[nodiscard]] auto in_bounds(int x, int y) const -> bool;
    [[nodiscard]] auto get(int x, int y) const -> CellValue;
    void set(int x, int y, CellValue value);

    [[nodiscard]] auto at_unchecked(int x, int y) const noexcept -> CellValue {
      return static_cast<CellValue>(
          m_cells[static_cast<std::size_t>((y * m_width) + x)]);
    }

  private:
    friend class Pathfinding;

    int m_width{0};
    int m_height{0};
    std::vector<std::uint8_t> m_cells;

    // A bit is set for every cell that needs a precise test, including
    // forest cells. Updated with the grid under the same writer lock.
    int m_words_per_row{0};
    std::vector<std::uint64_t> m_occupied;
    void rebuild_occupancy();
    [[nodiscard]] auto
    open_rectangle(int left, int top, int right, int bottom) const -> bool;
  };

  Pathfinding(int width, int height);
  ~Pathfinding();

  void set_grid_offset(float offset_x, float offset_z);

  auto get_grid_offset_x() const -> float { return m_grid_offset_x; }
  [[nodiscard]] auto terrain_service() const -> const Game::Map::TerrainService* {
    return m_terrain;
  }
  auto get_grid_offset_z() const -> float { return m_grid_offset_z; }

  [[nodiscard]] auto grid_cell_size() const -> float { return m_grid_cell_size; }
  [[nodiscard]] auto grid_width() const -> int { return m_width; }
  [[nodiscard]] auto grid_height() const -> int { return m_height; }

  auto world_to_grid(float world_x, float world_z) const -> Point;
  auto grid_to_world(const Point& grid_pos) const -> QVector3D;

  [[nodiscard]] auto cells_covering(float center_x,
                                    float center_z,
                                    float half_x,
                                    float half_z) const -> CellRange;
  [[nodiscard]] auto cell_range_world_bounds(const CellRange& range) const -> WorldRect;

  void set_obstacle(int x, int y, bool is_obstacle);
  auto
  is_walkable(int x, int y, Passability passability = Passability::Light) const -> bool;
  auto is_tree(int x, int y) const -> bool;
  auto is_forest(int x, int y) const -> bool;
  // Which wood a forest cell belongs to: authored forests that touch or
  // overlap share one id, a road cut clean through a wood splits it. 0 for
  // any cell that is not forest ground right now. Forest cover spots only
  // between men standing in the same wood.
  [[nodiscard]] auto forest_region(int x, int y) const -> std::uint32_t;
  auto is_boulder(int x, int y) const -> bool;
  auto is_iron_ore(int x, int y) const -> bool;
  auto cell_value(int x, int y) const -> CellValue;
  // Whether something drawn closes the cell, one of the three above or another. A body
  // that is stopped by shapes and not by cells walks there as far as the shapes let it.
  [[nodiscard]] auto is_occupied(int x, int y) const -> bool;

  [[nodiscard]] auto is_terrain_walkable(int x, int y) const -> bool;
  [[nodiscard]] auto is_terrain_square_walkable(Point center, int radius) const -> bool;

  [[nodiscard]] auto is_terrain_segment_walkable(const QVector3D& from,
                                                 const QVector3D& to) const -> bool;
  auto is_world_position_walkable(const QVector3D& world_position,
                                  Passability passability = Passability::Light,
                                  float clearance_radius = 0.0F) const -> bool;

  static constexpr float k_min_traversal_clearance = 0.1F;
  static constexpr float k_max_traversal_clearance = 0.45F;

  [[nodiscard]] static auto traversal_clearance_for_body(float body_radius) -> float {
    return std::clamp(
        body_radius, k_min_traversal_clearance, k_max_traversal_clearance);
  }

  [[nodiscard]] static auto routing_clearance(float requested_radius) -> float {
    return std::min(requested_radius, k_person_body_radius);
  }
  auto is_world_segment_walkable(const QVector3D& from,
                                 const QVector3D& to,
                                 Passability passability = Passability::Light,
                                 float clearance_radius = 0.0F) const -> bool;
  // Whether nothing at all stands within `reach` of a place, in a square around it. A
  // single look at the map of what is occupied, where probing takes one for every step.
  [[nodiscard]] auto is_open_ground_around(const QVector3D& middle,
                                           float reach) const -> bool;
  auto path_waypoint_world_position(const Point& path_cell) const -> QVector3D;

  void update_navigation_grid();

  void prewarm_navigation();

  void mark_navigation_grid_dirty();

  void mark_region_dirty(int min_x, int max_x, int min_z, int max_z);

  void
  mark_building_region_dirty(float center_x, float center_z, float width, float depth);

  void mark_obstruction_released();

  void mark_obstruction_released_at(float center_x, float center_z);

  [[nodiscard]] auto obstruction_revision() const -> std::uint64_t;

  struct ObstructionRelease {
    QVector3D center;
    bool located{false};
  };

  [[nodiscard]] auto last_obstruction_release() const -> ObstructionRelease;

  // Shut gates are walls, except those that open for the side whose walk this is.
  auto find_path(const Point& start,
                 const Point& end,
                 Passability passability = Passability::Light,
                 float clearance_radius = 0.0F,
                 int doors_of = 0) -> std::vector<Point>;

  static constexpr std::uint32_t k_unreachable_region = 0U;

  [[nodiscard]] auto region_of(const Point& cell,
                               Passability passability) -> std::uint32_t;

  [[nodiscard]] auto can_reach(const Point& start,
                               const Point& end,
                               Passability passability = Passability::Light) -> bool;

  // The same for somebody to whom a shut gate is a wall.
  [[nodiscard]] auto can_walk_to(const Point& start,
                                 const Point& end,
                                 Passability passability = Passability::Light) -> bool;

  [[nodiscard]] auto capture_checkpoint() const -> QJsonObject;
  [[nodiscard]] auto restore_checkpoint(const QJsonObject& state) -> bool;

  [[nodiscard]] auto navigation_revision() const -> std::uint64_t {
    return m_navigation_revision.load(std::memory_order_acquire);
  }

  [[nodiscard]] auto find_escape_point(const Point& point,
                                       const Point& target,
                                       Passability passability) -> std::optional<Point>;

  [[nodiscard]] auto
  find_nearest_connected_point(const Point& point,
                               const Point& target,
                               int max_search_radius,
                               Passability passability) -> std::optional<Point>;

  static auto
  find_nearest_walkable_point(const Point& point,
                              int max_search_radius,
                              const Pathfinding& pathfinder,
                              Passability passability = Passability::Light) -> Point;

private:
  auto resolve_walkable_endpoint(const Point& requested,
                                 Point& resolved,
                                 Passability passability,
                                 float clearance_radius) const -> bool;
  void apply_forest_cells(int min_x, int max_x, int min_z, int max_z);
  void rebuild_forest_index();
  void label_forest_regions();
  void force_map_passage_cells_walkable(int min_x, int max_x, int min_z, int max_z);
  void force_navigation_passages_walkable(int min_x, int max_x, int min_z, int max_z);
  void apply_gate_blocker_cells(int min_x, int max_x, int min_z, int max_z);

  [[nodiscard]] static auto
  terrain_cell_value(const Game::Map::TerrainService& terrain_service,
                     const Game::Map::TerrainHeightMap* height_map,
                     int x,
                     int z) -> CellValue;

  static auto calculate_heuristic(const Point& a, const Point& b) -> int;

  [[nodiscard]] auto
  clamp_to_grid(int& min_x, int& max_x, int& min_z, int& max_z) const -> bool;

  [[nodiscard]] auto clearance_penalty(int x, int y) const -> int;
  void rebuild_clearance(int min_x, int max_x, int min_z, int max_z);

  void rebuild_elevation(int min_x, int max_x, int min_z, int max_z);
  [[nodiscard]] auto climb_penalty(int from_index, int to_index) const -> int;
  [[nodiscard]] auto wade_penalty(int index) const -> int;

public:
  [[nodiscard]] static auto
  wade_step_penalty(const Game::Map::FordProfile* ford) -> std::uint8_t;
  static constexpr int k_wade_exposure_penalty = 6;

private:
  static constexpr int k_straight_step_cost = 10;
  static constexpr int k_diagonal_step_cost = 14;

  static constexpr int k_edge_step_penalty = 1;

  static constexpr int k_clearance_radius = 3;
  static constexpr int k_turn_penalty = 1;

  static constexpr float k_climb_noise_floor_metres = 0.05F;
  static constexpr int k_climb_cost_per_metre = 40;
  static constexpr int k_max_climb_penalty = 400;

  static constexpr int k_heuristic_weight_numerator = 12;
  static constexpr int k_heuristic_weight_denominator = 10;

  struct SearchBuffers;
  static auto
  search_buffers_by_grid() -> std::unordered_map<const Pathfinding*, SearchBuffers>&;
  static auto search_buffers_for(const Pathfinding* pathfinding) -> SearchBuffers&;
  static void release_search_buffers(const Pathfinding* pathfinding);
  void ensure_working_buffers(SearchBuffers& buffers) const;
  static auto next_generation(SearchBuffers& buffers) -> std::uint32_t;
  static void reset_generations(SearchBuffers& buffers);

  auto to_index(int x, int y) const -> int { return y * m_width + x; }
  auto to_index(const Point& p) const -> int { return to_index(p.x, p.y); }
  auto to_point(int index) const -> Point { return {index % m_width, index / m_width}; }

  [[nodiscard]] auto in_bounds(int x, int y) const noexcept -> bool {
    return x >= 0 && x < m_width && y >= 0 && y < m_height;
  }

  [[nodiscard]] auto cell_is(int x, int y, CellValue value) const noexcept -> bool {
    return in_bounds(x, y) && m_navigation_grid.at_unchecked(x, y) == value;
  }

  auto collect_neighbors(const Point& point,
                         std::array<Point, 8>& buffer,
                         Passability passability) const -> std::size_t;
  void build_path(int start_index,
                  int end_index,
                  std::uint32_t generation,
                  int expected_length,
                  const SearchBuffers& buffers,
                  std::vector<Point>& out_path) const;

  struct QueueNode {
    int index;
    int f_cost;
    int g_cost;
  };

  // What a search knows of one cell. It lies together because a step reads all of it.
  struct SearchCell {
    // The search that last gave the cell a cost and a parent, and the one that last
    // was done with it. Older searches left them behind.
    std::uint32_t reached_in{0};
    std::uint32_t closed_in{0};
    int g_cost{0};
    int parent{-1};
  };

  struct SearchBuffers {
    std::vector<SearchCell> cells;
    std::vector<QueueNode> open_heap;
    std::uint32_t generation_counter{0};
  };

  struct SearchRequest {
    Point start{};
    Point goal{};
    Passability passability{Passability::Light};
    float one_man{0.0F};
    bool centre_clear_of_neighbours{false};
    // Shut gates that open when whoever walks here gets to them.
    std::vector<CellRange> doors;
  };

  struct SearchOutcome {
    int final_cost{-1};
    int best_idx{0};
    int best_h{0};
    int best_g{0};
  };

  [[nodiscard]] auto make_search_request(const Point& start,
                                         const Point& goal,
                                         Passability passability,
                                         float clearance_radius) const -> SearchRequest;
  // Where the request leads, whatever it takes to get there.
  auto search(SearchRequest request) -> std::vector<Point>;
  [[nodiscard]] auto
  search_cell_walkable(const SearchRequest& request, int x, int y) const -> bool;
  [[nodiscard]] auto search_clearance_cost(int x, int y) const -> int;
  // The goal, or the nearest ground to it that the walk can get to.
  auto goal_in_reach(const SearchRequest& request) -> Point;
  [[nodiscard]] auto run_search(SearchBuffers& buffers,
                                const SearchRequest& request,
                                std::uint32_t generation) const -> SearchOutcome;
  void relax_neighbors(SearchBuffers& buffers,
                       const SearchRequest& request,
                       const QueueNode& current,
                       const Point& current_point,
                       int start_idx,
                       std::uint32_t generation) const;
  [[nodiscard]] auto step_is_open(const SearchRequest& request,
                                  const Point& from,
                                  int step_x,
                                  int step_z) const -> bool;
  [[nodiscard]] auto
  path_from_outcome(const SearchBuffers& buffers,
                    const SearchRequest& request,
                    const SearchOutcome& outcome,
                    std::uint32_t generation) const -> std::vector<Point>;

  struct PathCacheKey {
    int start_x;
    int start_y;
    int end_x;
    int end_y;
    Passability passability;
    int clearance_quarters;
    std::uint64_t doors;

    auto operator==(const PathCacheKey&) const -> bool = default;
  };

  struct PathCacheKeyHash {
    auto operator()(const PathCacheKey& key) const noexcept -> std::size_t;
  };

  static auto heap_less(const QueueNode& lhs, const QueueNode& rhs) -> bool;
  static void push_open_node(SearchBuffers& buffers, const QueueNode& node);
  static auto pop_open_node(SearchBuffers& buffers) -> QueueNode;

  struct RegionMap {
    std::vector<std::uint32_t> labels;
    std::uint64_t revision{0};
    std::vector<std::size_t> sizes;
    std::uint32_t main_label{0};
    bool sizes_valid{false};
  };

  struct NavChange {
    std::uint64_t revision{0};
    int min_x{0};
    int max_x{0};
    int min_z{0};
    int max_z{0};
  };

  struct CachedPath {
    std::vector<Point> path;
    std::uint64_t last_used{0};
    int min_x{0};
    int max_x{0};
    int min_z{0};
    int max_z{0};
  };

  static constexpr std::size_t k_max_tracked_nav_changes = 64U;
  static constexpr std::size_t k_max_cached_paths = 2048U;

  void note_navigation_change(int min_x, int max_x, int min_z, int max_z);
  auto navigation_changes_since(std::uint64_t from_revision,
                                std::uint64_t to_revision,
                                std::vector<NavChange>& changes) -> bool;
  void drop_paths_crossing_changes(std::uint64_t from_revision,
                                   std::uint64_t to_revision);
  void evict_cold_paths();

  static constexpr std::size_t k_passability_count = 2U;

  void region_labels(const Point& first,
                     const Point& second,
                     Passability passability,
                     std::uint32_t& first_label,
                     std::uint32_t& second_label,
                     bool gates_seal = false);
  auto in_one_region(const Point& start,
                     const Point& end,
                     Passability passability,
                     bool gates_seal) -> bool;
  void rebuild_region_map(RegionMap& map,
                          Passability passability,
                          bool gates_seal = false) const;
  auto current_region_map(Passability passability) -> const RegionMap&;
  auto current_gate_sealed_region_map(Passability passability) -> const RegionMap&;
  auto region_map_survives(const RegionMap& map,
                           Passability passability,
                           std::uint64_t revision,
                           bool gates_seal = false) -> bool;
  [[nodiscard]] auto closed_gate_cells(int min_x,
                                       int max_x,
                                       int min_z,
                                       int max_z) const -> std::vector<int>;
  [[nodiscard]] auto region_connects(int x,
                                     int y,
                                     Passability passability,
                                     const std::vector<int>& gate_cells) const -> bool;
  static void ensure_region_sizes(RegionMap& map);
  [[nodiscard]] static auto region_size(const RegionMap& map,
                                        std::uint32_t label) -> std::size_t;
  [[nodiscard]] auto label_at(const RegionMap& map,
                              const Point& cell) const -> std::uint32_t;
  [[nodiscard]] auto gate_cells(const GateBlocker& gate) const -> CellRange;
  [[nodiscard]] auto
  regions_in_reach(const RegionMap& map,
                   const SearchRequest& request) const -> std::vector<std::uint32_t>;
  [[nodiscard]] auto
  nearest_cell_in_region(const RegionMap& map,
                         const std::vector<std::uint32_t>& regions,
                         const Point& point,
                         const Point& tie_break,
                         int max_search_radius,
                         Passability passability,
                         float clearance_radius) const -> std::optional<Point>;

  auto process_dirty_regions() -> DirtyRegion;

  void update_region(int min_x, int max_x, int min_z, int max_z);
  struct BuildingCellRanges {
    CellRange hard;
    CellRange padded;
  };
  [[nodiscard]] auto
  building_cell_ranges(const BuildingFootprint& building) const -> BuildingCellRanges;
  void apply_building_cells(
      const BuildingFootprint& building, int min_x, int max_x, int min_z, int max_z);
  void open_padding_lanes(
      const std::vector<CellValue>& base, int min_x, int max_x, int min_z, int max_z);
  // The cells a prop covers, and those beside it.
  [[nodiscard]] auto cells_near(const Game::Map::WorldProp& prop) const -> CellRange;
  void cover_cells(const Game::Map::WorldProp& prop, const CellRange& region);
  void apply_props(const CellRange& region);
  // Nobody is led where the things that are drawn leave no room for a man.
  void close_cells_without_room(const CellRange& region);
  // The ground about every prop that came or went since the grid last looked.
  [[nodiscard]] auto ground_of_changed_props(
      const Game::Map::WorldPropClearanceIndex& now) const -> std::vector<DirtyRegion>;

  int m_width, m_height;
  NavigationGrid m_navigation_grid;
  Game::Map::TerrainService* m_terrain{nullptr};

  float m_grid_cell_size{1.0F};
  float m_grid_offset_x{0.0F}, m_grid_offset_z{0.0F};
  std::atomic<bool> m_navigation_grid_dirty;
  mutable std::shared_mutex m_navigation_mutex;
  mutable std::mutex m_path_cache_mutex;

  mutable std::mutex m_dirty_mutex;
  std::vector<DirtyRegion> m_dirty_regions;
  bool m_full_update_required{true};
  std::atomic<std::uint64_t> m_applied_world_props_revision{0};
  std::atomic<std::uint64_t> m_obstruction_revision{0};
  std::atomic<float> m_obstruction_center_x{0.0F};
  std::atomic<float> m_obstruction_center_z{0.0F};
  std::atomic<bool> m_obstruction_center_located{false};
  std::atomic<std::uint64_t> m_applied_terrain_topology_revision{0};
  // What is_terrain_walkable answered for each cell, filled on first ask and
  // dropped when the terrain's topology revision moves: the terrain under a
  // cell does not change in play, and the movement and standing checks ask
  // about the same few thousand cells on every tick. 0 = not asked yet.
  mutable std::unique_ptr<std::atomic<std::uint8_t>[]> m_terrain_walkable;
  mutable std::atomic<std::uint64_t> m_terrain_walkable_revision{0};
  mutable std::mutex m_terrain_walkable_mutex;
  // The props as the grid has them.
  std::shared_ptr<const Game::Map::WorldPropClearanceIndex> m_props;
  std::vector<bool> m_forest_cells;
  std::vector<std::uint32_t> m_forest_region;
  std::vector<std::uint8_t> m_clearance_penalty;
  std::vector<float> m_cell_height;
  std::vector<std::uint8_t> m_wade_penalty;
  std::atomic<std::uint64_t> m_navigation_revision{1};
  std::uint64_t m_path_cache_revision{0};
  std::uint64_t m_path_cache_clock{0};
  std::unordered_map<PathCacheKey, CachedPath, PathCacheKeyHash> m_path_cache;
  mutable std::mutex m_nav_change_mutex;
  std::vector<NavChange> m_nav_changes;
  mutable std::mutex m_region_mutex;
  std::array<RegionMap, k_passability_count> m_region_maps;
  std::array<RegionMap, k_passability_count> m_gate_sealed_region_maps;
};

} // namespace Game::Systems
