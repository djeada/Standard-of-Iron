#include "formation_terrain_constraint.h"

#include <algorithm>
#include <cmath>

#include "game/map/bridge_geometry.h"
#include "game/util/planar_math.h"

namespace Game::Systems::Combat {

void append_bridge_rails(const Game::Map::Bridge& bridge,
                         float tile_size,
                         std::vector<TurnedBox>& walls) {
  PlanarPoint const start{bridge.start.x(), bridge.start.z()};
  PlanarPoint const run{bridge.end.x() - start.x, bridge.end.z() - start.z};
  float const length = planar_length(run);
  if (length < 0.01F) {
    return;
  }
  auto const forward = run * (1.0F / length);
  PlanarPoint const across{forward.z, -forward.x};
  auto const add = [&](float from, float to, float centre, float half_width) {
    auto const middle = start + forward * ((from + to) * 0.5F);
    for (float const side : {-1.0F, 1.0F}) {
      walls.push_back(box_facing(middle + across * (side * centre),
                                 forward,
                                 half_width,
                                 (to - from) * 0.5F));
    }
  };
  // Each landing narrows monotonically towards the straight run. Cover
  // both ends of each short interval, and keep the straight run one box.
  constexpr float k_interval = 0.5F;
  float const width = std::max(bridge.width, Game::Map::k_min_bridge_width);
  float from = -Game::Map::bridge_visual_landing_run(width);
  auto profile = Game::Map::bridge_profile_at(bridge, tile_size, from);
  while (from < length * 0.5F) {
    if (profile.blend >= 1.0F) {
      add(from, length - from, profile.rail_centre, profile.rail_half_thickness);
      break;
    }
    float const to = std::min(from + k_interval, length * 0.5F);
    auto const next = Game::Map::bridge_profile_at(bridge, tile_size, to);
    float const centre = (profile.rail_centre + next.rail_centre) * 0.5F;
    float const half_width = profile.rail_half_thickness +
                             std::abs(profile.rail_centre - centre);
    add(from, to, centre, half_width);
    add(length - to, length - from, centre, half_width);
    from = to;
    profile = next;
  }
}

auto terrain_walkable_at(const Pathfinding& pathfinder, float x, float z) -> bool {
  auto const cell = pathfinder.world_to_grid(x, z);
  return pathfinder.is_terrain_walkable(cell.x, cell.y);
}

auto soldier_may_stand(const Pathfinding& pathfinder,
                       const HillFooting& footing,
                       float x,
                       float z) -> bool {
  return terrain_walkable_at(pathfinder, x, z) && footing.holds(x, z);
}

void pull_onto_terrain(const Pathfinding& pathfinder,
                       float anchor_x,
                       float anchor_z,
                       QVector3D& destination,
                       const HillFooting& footing) {
  auto const stands = [&](float x, float z) {
    return soldier_may_stand(pathfinder, footing, x, z);
  };
  if (!stands(anchor_x, anchor_z)) {
    return;
  }
  float const dx = destination.x() - anchor_x;
  float const dz = destination.z() - anchor_z;
  float const distance = Game::Systems::planar_length(dx, dz);
  if (distance < 1.0e-4F) {
    return;
  }
  auto const stands_at = [&](float out) {
    return stands(anchor_x + dx / distance * out, anchor_z + dz / distance * out);
  };
  // Out from the company's own footing towards the slot. A soldier's place is
  // ground his company reaches across ground: the far side of a rim or a ditch
  // stands just as well, and a man put there has the whole obstacle between
  // him and his company the moment it turns away.
  // Half a cell a probe: nothing a cell wide slips between two of them.
  constexpr float k_probe_step = 0.5F;
  float open = 0.0F;
  float blocked = distance;
  bool cut_short = !stands_at(distance);
  for (float out = k_probe_step; out < distance; out += k_probe_step) {
    if (!stands_at(out)) {
      blocked = out;
      cut_short = true;
      break;
    }
    open = out;
  }
  if (!cut_short) {
    return;
  }
  // Close in on the edge itself. Stopping at the last quarter-metre that
  // stands made the goal hop by that much each time the slot drew on.
  constexpr int k_refinements = 5;
  for (int refine = 0; refine < k_refinements; ++refine) {
    float const middle = (blocked + open) * 0.5F;
    (stands_at(middle) ? open : blocked) = middle;
  }
  // Stand a pace in from the edge where there is room: a goal on the very
  // line pins the soldier against each corner of the slope's cells in turn.
  constexpr float k_edge_margin = 0.35F;
  float const reach = std::max(0.0F, open - k_edge_margin);
  destination.setX(anchor_x + dx / distance * reach);
  destination.setZ(anchor_z + dz / distance * reach);
}

auto constrain_step_to_terrain(const Pathfinding& pathfinder,
                               float from_x,
                               float from_z,
                               float& step_x,
                               float& step_z,
                               const HillFooting& footing) -> bool {
  auto const stands = [&](float x, float z) {
    return soldier_may_stand(pathfinder, footing, x, z);
  };
  // A man still below the top is free to climb: only one already standing is
  // held to it.
  if (!stands(from_x, from_z)) {
    return footing.active() &&
           constrain_step_to_terrain(pathfinder, from_x, from_z, step_x, step_z);
  }
  if (stands(from_x + step_x, from_z + step_z)) {
    return false;
  }
  if (stands(from_x + step_x, from_z)) {
    step_z = 0.0F;
  } else if (stands(from_x, from_z + step_z)) {
    step_x = 0.0F;
  } else {
    step_x = 0.0F;
    step_z = 0.0F;
  }
  return true;
}

} // namespace Game::Systems::Combat
