#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "game/map/map_definition.h"
#include "game/util/box_field.h"

namespace Game::Map {

class WorldPropClearanceIndex {
public:
  void rebuild(const std::vector<WorldProp>& props, float cell_size);

  [[nodiscard]] auto overlaps(float world_x, float world_z, float radius) const -> bool;

  [[nodiscard]] auto
  overlap_depth(float world_x, float world_z, float radius) const -> float;

  // The same against only what stands in a hand-walked body's way.
  [[nodiscard]] auto
  walker_overlap_depth(float world_x, float world_z, float radius) const -> float;

  // What a body led by hand finds here; see world_prop_footing.
  [[nodiscard]] auto footing(float world_x,
                             float world_z,
                             float radius,
                             float reach) const -> WorldPropFooting;

  // The ground they take, for those who walk round them.
  [[nodiscard]] auto ground() const -> const Game::Systems::BoxField& {
    return m_ground;
  }

  // The solid ones, in world coordinates, each standing on the box of the same index.
  [[nodiscard]] auto props() const -> const std::vector<WorldProp>& { return m_props; }

  [[nodiscard]] auto empty() const -> bool { return m_props.empty(); }

  [[nodiscard]] auto body_count() const -> std::size_t { return m_props.size(); }

private:
  std::vector<WorldProp> m_props;
  Game::Systems::BoxField m_ground;
};

class TerrainService;

[[nodiscard]] auto build_world_prop_clearance_index(const TerrainService& terrain)
    -> std::shared_ptr<const WorldPropClearanceIndex>;

// The same, kept until the props change.
[[nodiscard]] auto shared_world_prop_clearance_index(const TerrainService& terrain)
    -> std::shared_ptr<const WorldPropClearanceIndex>;
[[nodiscard]] auto
shared_world_prop_clearance_index() -> std::shared_ptr<const WorldPropClearanceIndex>;

} // namespace Game::Map
