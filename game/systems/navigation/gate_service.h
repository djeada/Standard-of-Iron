#pragma once

#include <QVector3D>

#include <cstdint>
#include <vector>

#include "core/component_gameplay.h"
#include "systems/nav_grid_types.h"

namespace Engine::Core {
class Entity;
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Systems {

class GateService {
public:
  using ManualMode = Engine::Core::GateComponent::ManualMode;

  struct GateExtent {
    float half_x{0.0F};
    float half_z{0.0F};
  };

  [[nodiscard]] static auto structure_extent(float rotation_y) -> GateExtent;

  [[nodiscard]] static auto passage_extent(float rotation_y) -> GateExtent;

  [[nodiscard]] static auto lane_half_width() -> float;

  [[nodiscard]] static auto lane_center(float center_x, float center_z) -> QVector3D;

  [[nodiscard]] static auto lane_extent(float rotation_y) -> GateExtent;

  [[nodiscard]] static auto
  passage_blocker_bounds(float center_x, float center_z, float rotation_y) -> WorldRect;

  [[nodiscard]] static auto is_gate(const Engine::Core::Entity& entity) -> bool;

  [[nodiscard]] static auto serves_owner(const Engine::Core::World& world,
                                         int gate_owner_id,
                                         int unit_owner_id) -> bool;

  [[nodiscard]] static auto
  gate_at(Engine::Core::World& world,
          Engine::Core::EntityID entity_id) -> Engine::Core::Entity*;

  // A shut gate is a wall to an enemy and a door to its own side.
  [[nodiscard]] static auto opens_for(const GateBlocker& gate, int owner_id) -> bool;

  static void refresh_blockers(Engine::Core::World& world);
  static void clear_blockers();
  [[nodiscard]] static auto blockers() -> const std::vector<GateBlocker>&;

  [[nodiscard]] static auto blocks_move(const QVector3D& current,
                                        const QVector3D& target) -> bool;

  [[nodiscard]] static auto blocks_line(const QVector3D& from,
                                        const QVector3D& to) -> bool;

  // The gate this side would leave by to meet somebody outside, the outermost one if it
  // is shut in behind several. Zero when it has none on the way.
  [[nodiscard]] static auto gate_between(const QVector3D& outside,
                                         const QVector3D& inside,
                                         int side) -> Engine::Core::EntityID;

  static auto set_manual_mode(Engine::Core::Entity& gate, ManualMode mode) -> bool;
  static auto cycle_manual_mode(Engine::Core::Entity& gate) -> ManualMode;
};

} // namespace Game::Systems
