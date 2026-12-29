#include "harbour.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ranges>
#include <string>
#include <utility>
#include <variant>

#include "../units/building_body.h"
#include "map_definition.h"

namespace Game::Map {

namespace {

namespace Vessels = Game::Visuals::Vessels;
using Game::Systems::PlanarPoint;
using Game::Systems::TurnedBox;

static_assert(Vessels::k_scale ==
              Game::Units::building_spawn_scale("marketplace").horizontal);

// Between two hulls, and between a hull and the walls of a quay.
constexpr float k_between_hulls = 0.30F;
constexpr float k_off_a_quay = 0.10F;

struct Body {
  std::size_t structure{0U};
  TurnedBox ground;
};

struct Dock {
  std::size_t structure{0U};
  PlanarPoint at;
  float yaw{0.0F};
  int trade{0};
};

auto body_of(const StructureEntry& structure) -> std::optional<TurnedBox> {
  auto const* point = std::get_if<PointStructureGeometry>(&structure.geometry);
  auto const extent = Game::Units::find_building_body_world_extent(
      Game::Units::spawn_type_name(structure.type));
  if (point == nullptr || !extent) {
    return std::nullopt;
  }
  auto box =
      Game::Systems::box_facing({.x = point->position.x(), .z = point->position.z()},
                                structure.rotation,
                                extent->width * 0.5F,
                                extent->depth * 0.5F);
  auto const* landmark =
      std::ranges::find(Game::Units::k_marketplace_landmark_plans,
                        structure.style.toStdString(),
                        [](auto const& plan) { return std::string(plan.style); });
  if (landmark != Game::Units::k_marketplace_landmark_plans.end()) {
    box.half_x = landmark->width * 0.5F;
    box.half_z = landmark->depth * 0.5F;
    return box;
  }
  return box.moved(box.out_of_body(extent->offset_x, extent->offset_z));
}

class Quays {
public:
  explicit Quays(const MapDefinition& map)
      : m_map(map)
      , m_waters(waters_of(map)) {
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
      auto const& structure = map.structures[i];
      auto const body = body_of(structure);
      if (!body) {
        continue;
      }
      m_bodies.push_back({.structure = i, .ground = body->grown(k_off_a_quay)});
      if (structure.type == Game::Units::SpawnType::Marketplace &&
          structure.style == QStringLiteral("dock")) {
        PlanarPoint const at{.x = body->center_x, .z = body->center_z};
        m_docks.push_back({.structure = i,
                           .at = at,
                           .yaw = structure.rotation,
                           .trade = Vessels::dock_trade(at.x, at.z)});
      }
    }
  }

  auto plan() -> Harbour {
    // The ships come first: a boat finds room beside them.
    for (bool const ships : {true, false}) {
      for (auto const& dock : m_docks) {
        auto const caller = Vessels::caller_at(dock.trade);
        if (ships && caller != VesselKind::Boat) {
          (void)moor(dock, caller, Vessels::k_ship_berth);
        } else if (!ships && !taken(dock)) {
          moor_a_boat(dock);
        }
      }
    }
    return std::move(m_harbour);
  }

private:
  [[nodiscard]] auto taken(const Dock& dock) const -> bool {
    return std::ranges::any_of(m_harbour.moorings, [&](const Mooring& mooring) {
      return mooring.dock == dock.structure;
    });
  }

  void moor_a_boat(const Dock& dock) {
    HullFault fault{};
    bool lies_behind_a_hull = false;
    for (float const along : Vessels::k_boat_berths) {
      auto const met = moor(dock, VesselKind::Boat, along);
      if (!met) {
        return;
      }
      fault = *met;
      lies_behind_a_hull |= fault == HullFault::Vessel;
    }
    // Where only its neighbour's hull is in the way there is nothing wrong with a dock.
    if (!lies_behind_a_hull) {
      m_harbour.idle.push_back({.dock = dock.structure, .fault = fault});
    }
  }

  // Puts it there, or tells what is in the way.
  auto
  moor(const Dock& dock, VesselKind kind, float along) -> std::optional<HullFault> {
    Mooring mooring{.dock = dock.structure,
                    .kind = kind,
                    .at = Vessels::berth_at(kind, dock.at, dock.yaw, along),
                    .yaw = dock.yaw + Vessels::k_bow_from_quay};
    if (auto const fault = fault_of(mooring.hull())) {
      return fault;
    }
    auto const level = drawn_water_level_at(m_map.rivers,
                                            m_map.lakes,
                                            drawn_lake_padding(m_map.grid.tile_size),
                                            mooring.at.x,
                                            mooring.at.z);
    if (!level) {
      return HullFault::Aground;
    }
    mooring.level = *level;
    m_harbour.moorings.push_back(mooring);
    return std::nullopt;
  }

  [[nodiscard]] auto fault_of(const TurnedBox& hull) const -> std::optional<HullFault> {
    if (auto const fault = hull_in_open_water(m_waters, hull, k_hull_berth)) {
      return fault;
    }
    if (std::ranges::any_of(m_bodies, [&](const Body& body) {
          return Game::Systems::overlap(hull, body.ground);
        })) {
      return HullFault::Building;
    }
    auto const with_room = hull.grown(k_between_hulls);
    if (std::ranges::any_of(m_harbour.moorings, [&](const Mooring& other) {
          return Game::Systems::overlap(with_room, other.hull());
        })) {
      return HullFault::Vessel;
    }
    return std::nullopt;
  }

  const MapDefinition& m_map;
  Waters m_waters;
  std::vector<Body> m_bodies;
  std::vector<Dock> m_docks;
  Harbour m_harbour;
};

} // namespace

auto hull_in_open_water(const Waters& waters,
                        const TurnedBox& hull,
                        float berth) -> std::optional<HullFault> {
  // Nothing narrower than this passes between two of the places it looks at.
  constexpr float k_step = 0.6F;
  int const across =
      std::max(1, static_cast<int>(std::ceil(hull.half_x * 2.0F / k_step)));
  int const along =
      std::max(1, static_cast<int>(std::ceil(hull.half_z * 2.0F / k_step)));
  for (int i = 0; i <= across; ++i) {
    for (int j = 0; j <= along; ++j) {
      auto const share = [](int step, int steps) {
        return (2.0F * static_cast<float>(step) / static_cast<float>(steps)) - 1.0F;
      };
      auto const at = hull.world(
          {.x = hull.half_x * share(i, across), .z = hull.half_z * share(j, along)});
      if (off_bridge(waters, at.x, at.z) <= berth) {
        return HullFault::Bridge;
      }
      if (water_reach(waters, at.x, at.z) <= berth) {
        return HullFault::Aground;
      }
    }
  }
  return std::nullopt;
}

auto plan_harbour(const MapDefinition& map) -> Harbour {
  return Quays(map).plan();
}

} // namespace Game::Map
