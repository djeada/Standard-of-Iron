#include "camera_obstruction.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <mutex>
#include <numbers>
#include <utility>
#include <vector>

#include "building_collision_registry.h"
#include "building_line_of_sight.h"
#include "building_roof.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/util/box_field.h"
#include "game/util/planar_math.h"
#include "game/util/planar_vector.h"
#include "game/util/turned_box.h"
#include "rigid_bodies.h"

namespace Game::Systems {

namespace {

// What the lens does about a thing in its way.
enum class Yields : std::uint8_t {
  // Draws in before it.
  DrawsIn,
  // Lets it cross the view, and slides round it: the trunk of a tree.
  GoesRound,
  // Looks over it: a cart, a statue, a boulder. Drawing in before one beside the
  // commander would put the lens in his head.
  LooksOver,
};

// How tall the things are that the lens looks over. A tent, a ruin and a house
// are taller.
constexpr float k_look_over_height = 2.40F;

struct PropOccluder {
  TurnedBox ground;
  float bottom_y{Mass::k_to_its_foot};
  float top_y{0.0F};
  Yields lens{Yields::DrawsIn};
  const BuildingFootprint* roof{nullptr};

  // Under an arcade the lens has the open walk, not the roof above it, but
  // only beside the man: it does not go in between the columns without him.
  [[nodiscard]] auto height_at(const QVector3D& point, bool walk_open) const -> float {
    if (roof == nullptr) {
      return top_y;
    }
    return top_y + (walk_open ? building_height_at_level(
                                    *roof, point.x(), point.z(), point.y() - top_y)
                              : building_roof_height(*roof, point.x(), point.z()));
  }
  // Whether it is in the way of a lens at this height.
  [[nodiscard]] auto rises_past(const QVector3D& point) const -> bool {
    return point.y() >= bottom_y && point.y() <= height_at(point, true);
  }
};

// One that stands so high over the ground at its foot.
auto occluder_of(const Mass& mass, float foundation) -> PropOccluder {
  return {.ground = mass.ground,
          .bottom_y = foundation + mass.bottom,
          .top_y = foundation + mass.top};
}

constexpr float k_camera_stem_half_extent = 0.30F;

constexpr float k_prop_cell_size = 8.0F;

class PropOccluderIndex {
public:
  void rebuild(const Game::Map::TerrainService& terrain) {
    m_occluders.clear();
    auto const& props = terrain.world_props();
    m_occluders.reserve(props.size());
    for (auto const& prop : props) {
      if (!Game::Map::is_solid_world_prop_type(prop.type)) {
        continue;
      }
      float const height = Game::Map::world_prop_occluder_height(prop.type, prop.scale);
      if (height <= 0.0F) {
        continue;
      }
      auto const [world_x, world_z] = terrain.world_prop_world_xz(prop);
      bool const stem = Game::Map::world_prop_blocks_only_its_stem(prop.type);
      auto extents = Game::Map::world_prop_ground_half_extents(prop.type, prop.scale);
      if (stem) {
        extents.x = std::min(extents.x, k_camera_stem_half_extent);
        extents.z = std::min(extents.z, k_camera_stem_half_extent);
      }
      auto const frame = Game::Map::world_prop_frame(prop.rotation);
      TurnedBox const whole{.center_x = world_x,
                            .center_z = world_z,
                            .cosine = frame.cosine,
                            .sine = -frame.sine};
      float const base = terrain.resolve_surface_world_y(world_x, world_z, 0.0F, 0.0F);
      auto const add = [&](PlanarPoint middle, float half_x, float half_z, float rise) {
        auto const at = whole.world(middle);
        m_occluders.push_back({.ground = {.center_x = at.x,
                                          .center_z = at.z,
                                          .half_x = half_x,
                                          .half_z = half_z,
                                          .cosine = whole.cosine,
                                          .sine = whole.sine},
                               .top_y = base + rise,
                               .lens = stem                         ? Yields::GoesRound
                                       : rise <= k_look_over_height ? Yields::LooksOver
                                                                    : Yields::DrawsIn});
      };
      // The camera sees the same solid parts the walker stops at. Boxing the
      // whole model would put the pivot inside it and drop the eye into the
      // commander as soon as they walked up to a shrine.
      auto const boxes = Game::Map::world_prop_footing_boxes(prop.type);
      if (boxes.empty()) {
        add({}, extents.x, extents.z, height);
        continue;
      }
      float const scale = Game::Map::world_prop_render_scale(prop.type) * prop.scale;
      for (auto const& box : boxes) {
        add({.x = (box.min_x + box.max_x) * 0.5F * scale,
             .z = (box.min_z + box.max_z) * 0.5F * scale},
            (box.max_x - box.min_x) * 0.5F * scale,
            (box.max_z - box.min_z) * 0.5F * scale,
            box.top > 0.0F ? box.top * scale : height);
      }
    }

    std::vector<TurnedBox> grounds;
    grounds.reserve(m_occluders.size());
    std::ranges::transform(
        m_occluders, std::back_inserter(grounds), &PropOccluder::ground);
    m_field.build(std::move(grounds), k_prop_cell_size);
  }

  template <typename Visit>
  void for_each_near(PlanarPoint place, float reach, Visit&& visit) const {
    m_field.for_each_near(
        place, reach, [&](std::uint32_t index) { visit(m_occluders[index]); });
  }

private:
  std::vector<PropOccluder> m_occluders;
  BoxField m_field;
};

auto prop_occluders(const Game::Map::TerrainService& terrain)
    -> const PropOccluderIndex& {
  static std::mutex mutex;
  static PropOccluderIndex index;
  static const Game::Map::TerrainService* cached_terrain = nullptr;
  static std::uint64_t cached_revision = 0;
  static bool built = false;

  std::lock_guard<std::mutex> const guard(mutex);
  std::uint64_t const revision = terrain.world_props_revision();
  if (!built || cached_terrain != &terrain || cached_revision != revision) {
    index.rebuild(terrain);
    cached_terrain = &terrain;
    cached_revision = revision;
    built = true;
  }
  return index;
}

auto prop_entry_fraction(const PropOccluder& occluder,
                         const QVector3D& pivot,
                         const QVector3D& eye,
                         float radius) -> float {
  QVector3D const delta = eye - pivot;
  auto const& ground = occluder.ground;
  PlanarPoint const start = ground.local(on_the_ground(pivot));
  PlanarPoint const way = ground.into_body(delta.x(), delta.z());
  // The lens may come as close to a face as the man himself stands to it:
  // shoulder to a wall, the view slides along it and does not fold up.
  float const stand_off = ground.distance_to(on_the_ground(pivot));
  if (stand_off > 0.0F) {
    radius = std::min(radius, stand_off * 0.9F);
  }

  auto const span = segment_box_span(
      start.x, start.z, way.x, way.z, ground.half_x + radius, ground.half_z + radius);
  if (!span.has_value()) {
    return 1.0F;
  }
  // At arm's length the pivot may be inside the lens padding. The
  // camera is still free to pull back away from the face.
  if ((std::abs(start.x) > ground.half_x && start.x * way.x > 0.0F) ||
      (std::abs(start.z) > ground.half_z && start.z * way.z > 0.0F)) {
    return 1.0F;
  }
  // Pulling himself up over an edge he is in its stone for a moment. This much of
  // it is beneath his chest and not between him and the lens.
  constexpr float k_lip = 0.60F;
  float const length = delta.length();
  bool lip = stand_off <= 0.0F;
  // Sample only the part inside the facade. A pitched roof can meet the
  // boom at its ridge even with a clear view over both eaves.
  if (occluder.roof != nullptr) {
    constexpr float k_probe_spacing = 0.08F;
    float const distance = length * (span->exit - span->enter);
    int const count =
        std::max(1, static_cast<int>(std::ceil(distance / k_probe_spacing)));
    // A landmark's stairs and individual pillars are part of its profile
    // even while the pivot is still out in the square.
    auto const& lot = *occluder.roof;
    bool const walk_open =
        lot.roof.hall != Game::Units::LandmarkWalk::Hall::None ||
        (body_box_of(lot).overlap_depth(pivot.x(), pivot.z(), 0.0F) >= 0.0F &&
         is_under_building_roof(lot, pivot.x(), pivot.z(), pivot.y() - occluder.top_y));
    // The same over a roof his shoulder is hardly above.
    float const over = lip ? pivot.y() - occluder.height_at(pivot, walk_open) : radius;
    float const above = over > 0.0F ? std::min(radius, over * 0.9F) : radius;
    for (int i = 0; i <= count; ++i) {
      float const t = std::lerp(
          span->enter, span->exit, static_cast<float>(i) / static_cast<float>(count));
      auto const point = pivot + delta * t;
      bool const in_stone = point.y() <= occluder.height_at(point, walk_open) + above;
      if (in_stone && (!lip || t * length >= k_lip)) {
        return lip ? 0.0F : t;
      }
      lip = lip && in_stone;
    }
    return 1.0F;
  }
  auto const met =
      between_heights(*span, pivot.y(), delta.y(), occluder.bottom_y, occluder.top_y);
  return met && !(lip && met->exit * length < k_lip) ? met->enter : 1.0F;
}

// 1 up to `from`, 0 from `to` on, and no corner in between.
auto falling_from_one(float value, float from, float to) -> float {
  float const t = std::clamp((value - from) / (to - from), 0.0F, 1.0F);
  return 1.0F - (t * t * (3.0F - (2.0F * t)));
}

// Calls fn(occluder) for every building near the rectangle whose top is known, block by
// block for a wall and a gate, and for the grates of the gates that are not open.
template <typename Fn>
void for_each_building_top(const CameraObstructionField& field,
                           float min_x,
                           float max_x,
                           float min_z,
                           float max_z,
                           Fn&& fn) {
  if (field.buildings == nullptr || field.terrain == nullptr ||
      !field.terrain->is_initialized()) {
    return;
  }
  float const pad = std::max(0.0F, field.radius);
  field.buildings->for_each_building_in_region(
      min_x - pad,
      max_x + pad,
      min_z - pad,
      max_z + pad,
      [&](const BuildingFootprint& building) {
        if (!building.blocks_navigation || !has_finite_top(building)) {
          return;
        }
        float const foundation = field.terrain->resolve_surface_world_y(
            building.center_x, building.center_z, 0.0F, 0.0F);
        if (building.roof.eave > 0.0F) {
          fn(PropOccluder{
              .ground = walls_of(building), .top_y = foundation, .roof = &building});
        }
        if (building.wall_link) {
          for_each_mass(building,
                        [&](const Mass& mass) { fn(occluder_of(mass, foundation)); });
        }
      });
  for (GateBlocker const& gate : field.shut_gates) {
    fn(occluder_of(gate.grates, 0.0F));
  }
}

auto has_building_heights(const CameraObstructionField& field) -> bool {
  return field.terrain != nullptr && field.terrain->is_initialized();
}

// The props no further than `aside` from the way between two places.
template <typename Visit>
void for_each_prop_along(const CameraObstructionField& field,
                         const QVector3D& from,
                         const QVector3D& to,
                         float aside,
                         Visit&& visit) {
  PlanarPoint const way = on_the_ground(to - from);
  prop_occluders(*field.terrain)
      .for_each_near(on_the_ground(from) + (way * 0.5F),
                     (planar_length(way) * 0.5F) + aside,
                     std::forward<Visit>(visit));
}

} // namespace

auto camera_ceiling_over(const CameraObstructionField& field,
                         const QVector3D& point) -> std::optional<float> {
  std::optional<float> ceiling;
  if (field.buildings == nullptr || field.terrain == nullptr ||
      !field.terrain->is_initialized()) {
    return ceiling;
  }
  constexpr float k_seam = 0.06F;
  field.buildings->for_each_building_in_region(
      point.x() - k_seam,
      point.x() + k_seam,
      point.z() - k_seam,
      point.z() + k_seam,
      [&](const BuildingFootprint& building) {
        if (!building.blocks_navigation || !building.roof.has_walk() ||
            body_box_of(building).overlap_depth(point.x(), point.z(), k_seam) < 0.0F) {
          return;
        }
        float const foundation = field.terrain->resolve_surface_world_y(
            building.center_x, building.center_z, 0.0F, 0.0F);
        float const lid = building_ceiling_at_level(
            building, point.x(), point.z(), point.y() - foundation);
        if (lid > 0.0F) {
          ceiling = ceiling ? std::min(*ceiling, foundation + lid) : foundation + lid;
        }
      });
  return ceiling;
}

auto building_clear_fraction(const CameraObstructionField& field,
                             const QVector3D& pivot,
                             const QVector3D& eye) -> float {
  float clear = 1.0F;
  bool const height_limited = has_building_heights(field);
  if (field.buildings != nullptr) {
    clear = first_building_body_intersection_fraction(
        *field.buildings, pivot, eye, field.radius, 0, height_limited);
  }
  if (clear <= 0.0F || !height_limited) {
    return clear;
  }
  for_each_building_top(
      field,
      std::min(pivot.x(), eye.x()),
      std::max(pivot.x(), eye.x()),
      std::min(pivot.z(), eye.z()),
      std::max(pivot.z(), eye.z()),
      [&](const PropOccluder& wall) {
        clear = std::min(clear, prop_entry_fraction(wall, pivot, eye, field.radius));
      });

  return clear;
}

auto camera_boom_clear_fraction(const CameraObstructionField& field,
                                const QVector3D& pivot,
                                const QVector3D& eye) -> float {
  float clear = building_clear_fraction(field, pivot, eye);
  if (clear <= 0.0F || !has_building_heights(field)) {
    return clear;
  }
  for_each_prop_along(field, pivot, eye, field.radius, [&](const PropOccluder& prop) {
    if (prop.lens == Yields::DrawsIn) {
      clear = std::min(clear, prop_entry_fraction(prop, pivot, eye, field.radius));
    }
  });
  return std::max(clear, 0.0F);
}

auto camera_look_over_rise(const CameraObstructionField& field,
                           const QVector3D& pivot,
                           const QVector3D& eye) -> float {
  constexpr float k_clearance = 0.30F;
  // The eye begins to rise this far before the boom touches the body.
  constexpr float k_approach = 1.1F;
  // What stands against his chest is before him, not between him and the lens.
  constexpr float k_behind_him = 0.7F;
  // Nothing is gained by rising part of the way up a siege tower.
  constexpr float k_worth_rising = 2.0F;
  constexpr float k_too_high = 2.6F;

  QVector3D const boom = eye - pivot;
  float const length = std::hypot(boom.x(), boom.z());
  QVector3D const start =
      pivot + (boom * std::min(0.5F, k_behind_him / std::max(length, 1.0e-4F)));
  float rise = 0.0F;
  auto const look_over = [&](const TurnedBox& ground, float top_y) {
    float const gap = segment_box_gap(ground.local(on_the_ground(start)),
                                      ground.local(on_the_ground(eye)),
                                      ground.half_x + field.radius,
                                      ground.half_z + field.radius);
    float const needed = top_y + k_clearance - eye.y();
    rise = std::max(rise,
                    needed * falling_from_one(gap, 0.0F, k_approach) *
                        falling_from_one(needed, k_worth_rising, k_too_high));
  };
  for (auto const& body : solid_bodies_near(field.world, start, eye, k_approach)) {
    look_over(body.ground, body.top_y);
  }
  if (!has_building_heights(field)) {
    return rise;
  }
  for_each_prop_along(
      field, start, eye, k_approach + field.radius, [&](const PropOccluder& prop) {
        if (prop.lens == Yields::LooksOver) {
          look_over(prop.ground, prop.top_y);
        }
      });
  return rise;
}

auto camera_body_clearance(const CameraObstructionField& field,
                           const QVector3D& point) -> float {
  // Whoever asks wants to know whether there is room for a lens.
  constexpr float k_reach = 2.0F;
  float clearance = k_reach;
  bool const height_limited = has_building_heights(field);
  if (field.buildings != nullptr) {
    clearance = nearest_building_body_clearance(
        *field.buildings, point, k_reach, height_limited);
  }
  if (!height_limited) {
    return clearance;
  }
  auto const measure = [&](const PropOccluder& occluder) {
    if (occluder.lens == Yields::DrawsIn && occluder.rises_past(point)) {
      clearance =
          std::min(clearance, occluder.ground.distance_to(on_the_ground(point)));
    }
  };
  for_each_building_top(field, point.x(), point.x(), point.z(), point.z(), measure);
  for_each_prop_along(field, point, point, k_reach, measure);
  return clearance;
}

auto camera_depenetrated_point(const CameraObstructionField& field,
                               const QVector3D& point) -> QVector3D {
  QVector3D resolved = point;
  bool const height_limited = has_building_heights(field);
  auto const push_out = [&](const PropOccluder& occluder) {
    if (occluder.lens == Yields::DrawsIn && occluder.rises_past(resolved)) {
      resolved += level(occluder.ground.way_out(on_the_ground(resolved), field.radius));
    }
  };
  constexpr int k_passes = 4;
  for (int pass = 0; pass < k_passes; ++pass) {
    QVector3D const before = resolved;

    if (field.buildings != nullptr) {
      QVector3D const cleared = depenetrate_from_building_bodies(
          *field.buildings, resolved, field.radius, height_limited);
      resolved.setX(cleared.x());
      resolved.setZ(cleared.z());
    }

    if (height_limited) {
      QVector3D const probe = resolved;
      for_each_building_top(
          field, probe.x(), probe.x(), probe.z(), probe.z(), push_out);
      for_each_prop_along(field, probe, probe, field.radius, push_out);
    }

    if ((resolved - before).lengthSquared() <= 1.0e-8F) {
      break;
    }
  }
  return resolved;
}

auto camera_round_trunks(const CameraObstructionField& field,
                         const QVector3D& point) -> QVector3D {
  QVector3D aside = point;
  if (!has_building_heights(field)) {
    return aside;
  }
  auto const go_round = [&](const PropOccluder& trunk) {
    PlanarPoint const middle{.x = trunk.ground.center_x, .z = trunk.ground.center_z};
    PlanarPoint const from_it = on_the_ground(aside) - middle;
    float const away = planar_length(from_it);
    float const nearest =
        std::max(trunk.ground.half_x, trunk.ground.half_z) + field.radius;
    if (trunk.lens != Yields::GoesRound || aside.y() > trunk.top_y || away <= 0.0F ||
        away >= 2.0F * nearest) {
      return;
    }
    // From twice as far off, where it moves nothing, it closes in to the trunk itself.
    float const kept = nearest + (away * away / (4.0F * nearest));
    aside += level(from_it * ((kept / away) - 1.0F));
  };
  constexpr float k_reach = 1.5F;
  for_each_prop_along(field, point, point, k_reach, go_round);
  return aside;
}

} // namespace Game::Systems
