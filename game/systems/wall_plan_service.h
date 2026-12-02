#pragma once

#include <QVector3D>

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "../core/entity.h"
#include "nation_id.h"
#include "systems/navigation/wall_network_service.h"
#include "systems/resource_types.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {

enum class WallSegmentFault : std::uint8_t {
  None,
  Occupied,
  Invalid,
  NotEnoughWood,
};

struct PlannedWallSegment {
  int grid_x = 0;
  int grid_z = 0;
  QVector3D world_position;
  std::uint8_t connection_mask = 0;
  float rotation_y = 0.0F;
  bool valid = false;
  bool existing_connection = false;
  WallSegmentFault fault = WallSegmentFault::None;
  GroundVerdict verdict = GroundVerdict::Clear;
  std::string failure_reason;
};

struct WallPlanRequest {
  int owner_id = 0;
  bool gate = false;

  bool ladder = false;
  QVector3D pointer;
  WallGridPosition anchor;
  WallGridPosition target;
  float rotation_y = 0.0F;
  WallCorner corner = WallCorner::Straight;
  bool tower = false;
};

struct WallPlan {
  std::vector<PlannedWallSegment> segments;
  int valid_count = 0;
  int wood_per_segment = 0;
  ResourceAmounts cost;
  ResourceAmounts credit;
  ResourceAmounts net_cost;
  std::vector<Engine::Core::EntityID> replaced;
  [[nodiscard]] auto buildable() const -> bool {
    return valid_count > 0 && std::ranges::all_of(segments, [](const auto& segment) {
             return segment.valid || segment.existing_connection;
           });
  }

  [[nodiscard]] auto wood_cost() const -> int {
    return net_cost.get(ResourceType::Wood);
  }
};

class WallPlanService {
public:
  static auto plan(Engine::Core::World& world,
                   const WallPlanRequest& request,
                   std::span<const Engine::Core::EntityID> crew = {},
                   Engine::Core::EntityID existing_site = 0) -> WallPlan;

  static auto commit(Engine::Core::World& world,
                     const WallPlanRequest& request,
                     const WallPlan& plan,
                     const std::vector<Engine::Core::EntityID>& builders)
      -> std::vector<Engine::Core::EntityID>;
};

} // namespace Game::Systems
