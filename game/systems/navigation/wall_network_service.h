#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "systems/ground_verdict.h"
#include "systems/nation_id.h"
#include "util/planar_math.h"

namespace Engine::Core {
class World;
}

namespace Engine::Core {
using EntityID = std::uint64_t;
}

namespace Game::Systems {

struct WallGridPosition {
  int x{0};
  int z{0};
};

enum class WallCorner : std::uint8_t {
  Straight,
  XFirst,
  ZFirst,
};

struct WallAppearance {
  std::string renderer_id;
  float rotation_y{0.0F};
  std::uint8_t connection_mask{0};
};

using GroundProbe =
    std::function<GroundVerdict(float world_x,
                                float world_z,
                                const std::string& building_type,
                                Engine::Core::EntityID ignore_entity_id)>;

struct WallPlacementValidation {
  bool valid{false};
  GroundVerdict verdict{GroundVerdict::Clear};
  std::string failure_reason;
};

struct LadderPlacement {
  bool valid{false};
  Engine::Core::EntityID host_id{0};
  float x{0.0F};
  float z{0.0F};
  float rotation_y{0.0F};
  std::string failure_reason;
};

class WallNetworkService {
public:
  using OccupancySet = std::unordered_set<std::uint64_t>;
  using OwnerOccupancyMap = std::unordered_map<int, OccupancySet>;

  static constexpr int k_segment_spacing = 2;
  static constexpr int k_wall_segment_wood_cost = 6;
  static constexpr int k_wall_gate_wood_cost = 20;
  static constexpr std::uint8_t k_connection_north = 1U << 0U;
  static constexpr std::uint8_t k_connection_east = 1U << 1U;
  static constexpr std::uint8_t k_connection_south = 1U << 2U;
  static constexpr std::uint8_t k_connection_west = 1U << 3U;

  static auto snap_grid_coordinate(int grid_value) -> int;
  static auto snap_world_position(float world_x, float world_z) -> WallGridPosition;
  static auto build_axis_aligned_chain(const WallGridPosition& start,
                                       const WallGridPosition& end)
      -> std::vector<WallGridPosition>;

  static auto build_chain(const WallGridPosition& start,
                          const WallGridPosition& end,
                          WallCorner corner) -> std::vector<WallGridPosition>;

  // Where a map lays its walls: on the grid the pieces stand on, or at an angle to it.
  struct MapGrid {
    int width{0};
    int height{0};
  };
  struct LaidPiece {
    float x{0.0F};
    float z{0.0F};
    float yaw_degrees{0.0F};
  };
  static auto on_the_grid(PlanarPoint place, MapGrid grid) -> PlanarPoint;
  static auto pieces_along(PlanarPoint from,
                           PlanarPoint to,
                           MapGrid grid) -> std::vector<LaidPiece>;

  static auto encode_key(int grid_x, int grid_z) -> std::uint64_t;
  static void add_world_occupancy(Engine::Core::World& world,
                                  OccupancySet& out,
                                  bool include_construction_sites = true);
  static void build_connection_occupancy(Engine::Core::World& world,
                                         OwnerOccupancyMap& out,
                                         bool include_construction_sites = true,
                                         bool include_towers = true);
  static auto compute_connection_mask(const OccupancySet& occupancy,
                                      int grid_x,
                                      int grid_z) -> std::uint8_t;

  static auto compute_connection_mask(const OccupancySet& occupancy,
                                      int grid_x,
                                      int grid_z,
                                      const OccupancySet& ignored) -> std::uint8_t;
  static auto validate_wall_segment_placement(
      Engine::Core::World& world,
      const WallGridPosition& position,
      const GroundProbe& ground,
      bool include_construction_sites = true,
      Engine::Core::EntityID ignore_entity_id = 0) -> WallPlacementValidation;
  static auto find_tower_snap_socket(Engine::Core::World& world,
                                     int owner_id,
                                     float world_x,
                                     float world_z,
                                     const GroundProbe& ground,
                                     float max_snap_distance = 1.5F)
      -> std::optional<WallGridPosition>;
  // Collect only ordinary completed walls inside the requested socket(s).
  static auto has_wall_at(Engine::Core::World& world, WallGridPosition cell) -> bool;
  static auto replacement_walls(Engine::Core::World& world,
                                int owner_id,
                                WallGridPosition center,
                                bool gate,
                                float rotation_y,
                                Engine::Core::EntityID site_id,
                                std::vector<Engine::Core::EntityID>& walls) -> bool;
  static auto resolve_appearance(Game::Systems::NationID nation_id,
                                 std::uint8_t mask) -> WallAppearance;

  static auto resolve_gate_appearance(Game::Systems::NationID nation_id,
                                      std::uint8_t mask,
                                      float current_rotation_y) -> WallAppearance;

  static auto
  find_ladder_placement(Engine::Core::World& world,
                        int owner_id,
                        float world_x,
                        float world_z,
                        Engine::Core::EntityID ignore_entity_id = 0) -> LadderPlacement;

  // Finds out how every wall goes on and which way its town lies, and lays the walks.
  static void refresh_world(Engine::Core::World& world);
  // The walks, stairs and ladders of the walls as they are.
  static void lay_walks(Engine::Core::World& world);
};

} // namespace Game::Systems
