#pragma once

#include <atomic>
#include <chrono>
#include <compare>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <vector>

#include "map_definition.h"

class QJsonObject;

namespace Engine::Core {
class World;
}

namespace Game::Systems {
class OwnerRegistry;
}

namespace Game::Map {

class TerrainHeightMap;

enum class VisibilityState : std::uint8_t {
  Unseen = 0,
  Explored = 1,
  Visible = 2
};

class VisibilityService {
public:
  struct Snapshot {
    std::uint64_t version = 0;
    bool initialized = false;
    int width = 0;
    int height = 0;
    float tile_size = 1.0F;
    float half_width = 0.0F;
    float half_height = 0.0F;
    std::vector<std::uint8_t> cells;

    // One stamp for each square of k_land_square cells a side. A square gets a new one
    // when any of it is found out or forgotten, and no stamp is given out twice, so
    // that equal stamps mean the player knows as much of that land as before. Armies
    // on the move change what is in sight many times a second and hardly ever what is
    // known. Empty in a snapshot that was put together by hand.
    static constexpr int k_land_square = 16;
    std::vector<std::uint64_t> land_stamps;
    // The newest of them.
    std::uint64_t newest_land_stamp = 0;

    // The newest stamp within a rectangle of the world, or 0 if there are none.
    [[nodiscard]] auto land_stamp_within(float min_x,
                                         float min_z,
                                         float max_x,
                                         float max_z) const -> std::uint64_t;

    // Stamps the squares in which more or less is known than in the snapshot before,
    // and every one of them when there is nothing to compare with.
    void stamp_land(const Snapshot* before);

    auto state_at(int grid_x, int grid_z) const -> VisibilityState;
    auto is_visible_world(float world_x, float world_z) const -> bool;
    auto is_explored_world(float world_x, float world_z) const -> bool;

  private:
    auto in_bounds(int grid_x, int grid_z) const -> bool;
    auto index(int grid_x, int grid_z) const -> int;
    auto world_to_grid(float world_coord, float half) const -> int;
  };

  using SnapshotPtr = std::shared_ptr<const Snapshot>;

  VisibilityService() = default;
  VisibilityService(const VisibilityService&) = delete;
  VisibilityService(VisibilityService&&) = delete;
  auto operator=(const VisibilityService&) -> VisibilityService& = delete;
  auto operator=(VisibilityService&&) -> VisibilityService& = delete;

  static auto instance() -> VisibilityService&;

  void initialize(int width, int height, float tile_size);
  void reset();
  void shutdown();
  auto update(Engine::Core::World& world, int player_id) -> bool;
  void compute_immediate(Engine::Core::World& world, int player_id);

  auto step(Engine::Core::World& world, int player_id) -> bool;
  void step_on_tick(Engine::Core::World& world,
                    int player_id,
                    std::uint64_t tick,
                    std::uint64_t interval);

  auto is_initialized() const -> bool { return m_initialized; }

  auto get_width() const -> int { return m_width; }
  auto get_height() const -> int { return m_height; }
  auto get_tile_size() const -> float { return m_tile_size; }

  auto state_at(int grid_x, int grid_z) const -> VisibilityState;
  auto is_visible_world(float world_x, float world_z) const -> bool;
  auto is_explored_world(float world_x, float world_z) const -> bool;
  auto snapshot() const -> Snapshot;
  auto snapshot_ptr() const -> SnapshotPtr;
  auto snapshot_if_newer(std::uint64_t known_version) const -> SnapshotPtr;

  void reveal_all();
  void reveal_scouted_areas(std::span<const ScoutedArea> areas);

  auto restore_explored(const std::vector<std::uint8_t>& explored,
                        int width,
                        int height) -> bool;

  ~VisibilityService();

private:
  friend class SimulationVisibility;

  auto in_bounds(int x, int z) const -> bool;
  auto world_to_grid(float world_coord, float half) const -> int;

  struct VisionSource {
    int center_z;
    int center_x;
    int cell_radius;
    float expanded_radius_cells_sq;

    auto operator<=>(const VisionSource&) const = default;
  };

  struct JobPayload {
    SnapshotPtr base;
    std::vector<VisionSource> sources;
    std::uint64_t generation;
  };

  struct JobResult {
    std::vector<std::uint8_t> cells;
    std::uint64_t generation;
    bool changed;
  };

  auto gather_vision_sources(Engine::Core::World& world,
                             int player_id) const -> std::vector<VisionSource>;
  auto compose_job_payload(std::vector<VisionSource> sources) const -> JobPayload;
  void enqueue_job(JobPayload&& payload);
  void integrate_result(JobResult&& result);
  auto should_start_new_job() const -> bool;
  void reset_throttle();
  void reset_worker_state();
  void publish_snapshot_locked(std::vector<std::uint8_t> cells);
  void worker_loop();
  void ensure_worker_running();
  static auto execute_job(const JobPayload& payload) -> JobResult;

  bool m_initialized = false;
  int m_width = 0;
  int m_height = 0;
  float m_tile_size = 1.0F;
  float m_half_width = 0.0F;
  float m_half_height = 0.0F;

  std::mutex m_publish_mutex;
  mutable std::atomic<std::uint64_t> m_generation{0};
  std::shared_ptr<const Snapshot> m_published_snapshot;
  std::chrono::steady_clock::time_point m_last_job_start_time{};

  std::mutex m_queue_mutex;
  std::condition_variable m_queue_cv;
  std::optional<JobPayload> m_pending_payload;
  std::optional<JobResult> m_completed_result;
  std::thread m_worker_thread;
  std::atomic<bool> m_worker_running{false};
  std::atomic<bool> m_shutdown_requested{false};

  std::vector<VisionSource> m_last_sources;
  std::optional<std::uint64_t> m_result_tick;
};

class SimulationVisibility {
public:
  auto grid_for(int owner) -> VisibilityService&;
  [[nodiscard]] auto grid_for(int owner) const -> const VisibilityService*;

  void advance(Engine::Core::World& world,
               const Game::Systems::OwnerRegistry& owners,
               const TerrainHeightMap& map,
               std::uint64_t tick,
               double tick_seconds);
  void set_scouted_areas(const std::vector<ScoutedArea>& areas);
  void clear();
  [[nodiscard]] auto generation() const -> std::uint64_t;
  [[nodiscard]] auto capture_state() const -> QJsonObject;
  [[nodiscard]] auto restore_state(const QJsonObject& state,
                                   const TerrainHeightMap* map,
                                   std::uint64_t completed_tick) -> bool;

private:
  std::map<int, VisibilityService> m_grids;
  std::vector<ScoutedArea> m_scouted_areas;
};

} // namespace Game::Map
