#include "camera_obstruction.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <numbers>
#include <unordered_map>
#include <utility>
#include <vector>

#include "building_collision_registry.h"
#include "building_line_of_sight.h"
#include "building_roof.h"
#include "game/core/component_gameplay.h"
#include "game/core/wall_walk_geometry.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/util/planar_math.h"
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
  float x{0.0F};
  float z{0.0F};
  float cosine{1.0F};
  float sine{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
  float top_y{0.0F};
  float bounding_radius{0.0F};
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
};

constexpr float k_camera_stem_half_extent = 0.30F;

constexpr float k_prop_cell_size = 8.0F;

auto cell_key(int cell_x, int cell_z) -> std::int64_t {
  return (static_cast<std::int64_t>(cell_x) << 32) |
         static_cast<std::int64_t>(static_cast<std::uint32_t>(cell_z));
}

auto cell_coord(float world) -> int {
  return static_cast<int>(std::floor(world / k_prop_cell_size));
}

class PropOccluderIndex {
public:
  void rebuild(const Game::Map::TerrainService& terrain) {
    m_occluders.clear();
    m_cells.clear();
    m_max_bounding_radius = 0.0F;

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
      float const base = terrain.resolve_surface_world_y(world_x, world_z, 0.0F, 0.0F);
      auto const add =
          [&](float local_x, float local_z, float half_x, float half_z, float rise) {
            PropOccluder occluder;
            occluder.x = world_x + (frame.cosine * local_x) - (frame.sine * local_z);
            occluder.z = world_z + (frame.sine * local_x) + (frame.cosine * local_z);
            occluder.cosine = frame.cosine;
            occluder.sine = frame.sine;
            occluder.half_x = half_x;
            occluder.half_z = half_z;
            occluder.top_y = base + rise;
            occluder.bounding_radius = std::hypot(half_x, half_z);
            occluder.lens = stem                         ? Yields::GoesRound
                            : rise <= k_look_over_height ? Yields::LooksOver
                                                         : Yields::DrawsIn;
            m_max_bounding_radius =
                std::max(m_max_bounding_radius, occluder.bounding_radius);
            m_occluders.push_back(occluder);
          };
      // The camera sees the same solid parts the walker stops at. Boxing the
      // whole model would put the pivot inside it and drop the eye into the
      // commander as soon as they walked up to a shrine.
      auto const boxes = Game::Map::world_prop_footing_boxes(prop.type);
      if (boxes.empty()) {
        add(0.0F, 0.0F, extents.x, extents.z, height);
        continue;
      }
      float const scale = Game::Map::world_prop_render_scale(prop.type) * prop.scale;
      for (auto const& box : boxes) {
        add((box.min_x + box.max_x) * 0.5F * scale,
            (box.min_z + box.max_z) * 0.5F * scale,
            (box.max_x - box.min_x) * 0.5F * scale,
            (box.max_z - box.min_z) * 0.5F * scale,
            box.top > 0.0F ? box.top * scale : height);
      }
    }

    for (std::uint32_t index = 0; index < m_occluders.size(); ++index) {
      PropOccluder const& occluder = m_occluders[index];
      int const min_x = cell_coord(occluder.x - occluder.bounding_radius);
      int const max_x = cell_coord(occluder.x + occluder.bounding_radius);
      int const min_z = cell_coord(occluder.z - occluder.bounding_radius);
      int const max_z = cell_coord(occluder.z + occluder.bounding_radius);
      for (int cell_z = min_z; cell_z <= max_z; ++cell_z) {
        for (int cell_x = min_x; cell_x <= max_x; ++cell_x) {
          m_cells[cell_key(cell_x, cell_z)].push_back(index);
        }
      }
    }
  }

  [[nodiscard]] auto empty() const -> bool { return m_occluders.empty(); }

  template <typename Fn>
  void
  for_each_near(float min_x, float max_x, float min_z, float max_z, Fn&& fn) const {
    if (m_occluders.empty()) {
      return;
    }
    float const reach = m_max_bounding_radius;
    int const first_x = cell_coord(min_x - reach);
    int const last_x = cell_coord(max_x + reach);
    int const first_z = cell_coord(min_z - reach);
    int const last_z = cell_coord(max_z + reach);
    for (int cell_z = first_z; cell_z <= last_z; ++cell_z) {
      for (int cell_x = first_x; cell_x <= last_x; ++cell_x) {
        auto const bucket = m_cells.find(cell_key(cell_x, cell_z));
        if (bucket == m_cells.end()) {
          continue;
        }
        for (std::uint32_t const index : bucket->second) {
          fn(m_occluders[index]);
        }
      }
    }
  }

private:
  std::vector<PropOccluder> m_occluders;
  std::unordered_map<std::int64_t, std::vector<std::uint32_t>> m_cells;
  float m_max_bounding_radius{0.0F};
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

struct LocalSegment {
  float start_x{0.0F};
  float start_z{0.0F};
  float delta_x{0.0F};
  float delta_z{0.0F};
};

auto to_local(const PropOccluder& occluder,
              const QVector3D& start,
              const QVector3D& delta) -> LocalSegment {
  float const offset_x = start.x() - occluder.x;
  float const offset_z = start.z() - occluder.z;
  return {.start_x = (occluder.cosine * offset_x) + (occluder.sine * offset_z),
          .start_z = (-occluder.sine * offset_x) + (occluder.cosine * offset_z),
          .delta_x = (occluder.cosine * delta.x()) + (occluder.sine * delta.z()),
          .delta_z = (-occluder.sine * delta.x()) + (occluder.cosine * delta.z())};
}

auto prop_entry_fraction(const PropOccluder& occluder,
                         const QVector3D& pivot,
                         const QVector3D& eye,
                         float radius) -> float {
  QVector3D const delta = eye - pivot;
  LocalSegment const local = to_local(occluder, pivot, delta);
  // The lens may come as close to a face as the man himself stands to it:
  // shoulder to a wall, the view slides along it and does not fold up.
  float const stand_off =
      std::hypot(std::max(std::abs(local.start_x) - occluder.half_x, 0.0F),
                 std::max(std::abs(local.start_z) - occluder.half_z, 0.0F));
  if (stand_off > 0.0F) {
    radius = std::min(radius, stand_off * 0.9F);
  }
  float const half_x = occluder.half_x + radius;
  float const half_z = occluder.half_z + radius;

  auto const span = segment_box_span(
      local.start_x, local.start_z, local.delta_x, local.delta_z, half_x, half_z);
  if (!span.has_value()) {
    return 1.0F;
  }
  // At arm's length the pivot may be inside the lens padding. The
  // camera is still free to pull back away from the face.
  if ((std::abs(local.start_x) > occluder.half_x &&
       local.start_x * local.delta_x > 0.0F) ||
      (std::abs(local.start_z) > occluder.half_z &&
       local.start_z * local.delta_z > 0.0F)) {
    return 1.0F;
  }
  // Sample only the part inside the facade. A pitched roof can meet the
  // boom at its ridge even with a clear view over both eaves.
  if (occluder.roof != nullptr) {
    constexpr float k_probe_spacing = 0.08F;
    float const distance = delta.length() * (span->exit - span->enter);
    int const count =
        std::max(1, static_cast<int>(std::ceil(distance / k_probe_spacing)));
    bool const walk_open =
        body_box_of(*occluder.roof).overlap_depth(pivot.x(), pivot.z(), 0.0F) >= 0.0F &&
        is_under_building_roof(
            *occluder.roof, pivot.x(), pivot.z(), pivot.y() - occluder.top_y);
    for (int i = 0; i <= count; ++i) {
      float const t = std::lerp(
          span->enter, span->exit, static_cast<float>(i) / static_cast<float>(count));
      auto const point = pivot + delta * t;
      if (point.y() <= occluder.height_at(point, walk_open) + radius) {
        return t;
      }
    }
    return 1.0F;
  }
  float t_enter = span->enter;
  float t_exit = span->exit;

  constexpr float k_epsilon = 1.0e-5F;
  float const start_y = pivot.y();
  if (std::abs(delta.y()) > k_epsilon) {
    float const t_top = (occluder.top_y - start_y) / delta.y();
    if (delta.y() > 0.0F) {
      t_exit = std::min(t_exit, t_top);
    } else {
      t_enter = std::max(t_enter, t_top);
    }
  } else if (start_y > occluder.top_y) {
    return 1.0F;
  }
  if (t_enter > t_exit || t_enter > 1.0F || t_exit < 0.0F) {
    return 1.0F;
  }
  return std::clamp(t_enter, 0.0F, 1.0F);
}

template <typename Box>
auto to_local(const Box& box, const QVector3D& point) -> PlanarPoint {
  float const offset_x = point.x() - box.x;
  float const offset_z = point.z() - box.z;
  return {.x = (box.cosine * offset_x) + (box.sine * offset_z),
          .z = (-box.sine * offset_x) + (box.cosine * offset_z)};
}

// 1 up to `from`, 0 from `to` on, and no corner in between.
auto falling_from_one(float value, float from, float to) -> float {
  float const t = std::clamp((value - from) / (to - from), 0.0F, 1.0F);
  return 1.0F - (t * t * (3.0F - (2.0F * t)));
}

auto overlaps(const PropOccluder& occluder,
              const QVector3D& point,
              const PlanarPoint& local,
              float radius) -> bool {
  return point.y() <= occluder.height_at(point, true) &&
         std::abs(local.x) < occluder.half_x + radius &&
         std::abs(local.z) < occluder.half_z + radius;
}

auto wall_crest_occluder(const BuildingFootprint& wall,
                         const Game::Map::TerrainService& terrain) -> PropOccluder {
  PropOccluder occluder;
  occluder.x = wall.body_center_x;
  occluder.z = wall.body_center_z;
  occluder.half_x = wall.body_width * 0.5F;
  occluder.half_z = wall.body_depth * 0.5F;
  occluder.top_y = terrain.resolve_surface_world_y(occluder.x, occluder.z, 0.0F, 0.0F) +
                   WallWalk::k_crest_height;
  occluder.bounding_radius = std::hypot(occluder.half_x, occluder.half_z);
  return occluder;
}

constexpr float k_shut_door_half_thickness = 0.3F;

auto gate_tower_occluders(const BuildingFootprint& gate,
                          const Game::Map::TerrainService& terrain)
    -> std::array<PropOccluder, 2> {
  std::array<PropOccluder, 2> towers{};
  auto const masses = gate_masses(gate);
  for (std::size_t side = 0; side < towers.size(); ++side) {
    PropOccluder& tower = towers[side];
    auto const& mass = masses[side];
    tower.x = mass.box.center_x;
    tower.z = mass.box.center_z;
    tower.half_x = mass.box.half_x;
    tower.half_z = mass.box.half_z;
    tower.top_y =
        terrain.resolve_surface_world_y(tower.x, tower.z, 0.0F, 0.0F) + mass.top;
    tower.bounding_radius = std::hypot(tower.half_x, tower.half_z);
  }
  return towers;
}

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
  field.buildings->for_each_building_blocker_in_region(
      min_x - pad,
      max_x + pad,
      min_z - pad,
      max_z + pad,
      [&](const BuildingFootprint& building) {
        if (!building.blocks_navigation || !has_finite_top(building)) {
          return;
        }
        float const reach =
            (building.wall_gate
                 ? Engine::Core::GateComponent::k_structure_half_span
                 : std::hypot(building.body_width, building.body_depth) * 0.5F) +
            field.radius;
        if (building.body_center_x + reach < min_x ||
            building.body_center_x - reach > max_x ||
            building.body_center_z + reach < min_z ||
            building.body_center_z - reach > max_z) {
          return;
        }
        if (building.roof.eave > 0.0F) {
          auto const body = walls_of(building);
          fn(PropOccluder{.x = body.center_x,
                          .z = body.center_z,
                          .cosine = body.cosine,
                          .sine = -body.sine,
                          .half_x = body.half_x,
                          .half_z = body.half_z,
                          .top_y = field.terrain->resolve_surface_world_y(
                              building.center_x, building.center_z, 0.0F, 0.0F),
                          .roof = &building});
          return;
        }
        if (!building.wall_gate) {
          fn(wall_crest_occluder(building, *field.terrain));
          return;
        }
        for (PropOccluder const& tower :
             gate_tower_occluders(building, *field.terrain)) {
          fn(tower);
        }
        for (GateBlocker const& shut : field.shut_gates) {
          if (shut.entity_id != building.entity_id) {
            continue;
          }
          bool const along_x = building.width >= building.depth;
          PropOccluder doors;
          doors.x = building.center_x;
          doors.z = building.center_z;
          doors.half_x = along_x ? Engine::Core::GateComponent::k_passage_half_width
                                 : k_shut_door_half_thickness;
          doors.half_z = along_x ? k_shut_door_half_thickness
                                 : Engine::Core::GateComponent::k_passage_half_width;
          doors.top_y =
              field.terrain->resolve_surface_world_y(doors.x, doors.z, 0.0F, 0.0F) +
              WallWalk::k_gate_crest_height;
          doors.bounding_radius = std::hypot(doors.half_x, doors.half_z);
          fn(doors);
        }
      });
}

auto has_building_heights(const CameraObstructionField& field) -> bool {
  return field.terrain != nullptr && field.terrain->is_initialized();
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
  field.buildings->for_each_building_blocker_in_region(
      point.x() - k_seam,
      point.x() + k_seam,
      point.z() - k_seam,
      point.z() + k_seam,
      [&](const BuildingFootprint& building) {
        if (building.roof.arcade <= 0.0F ||
            body_box_of(building).overlap_depth(point.x(), point.z(), k_seam) < 0.0F) {
          return;
        }
        float const foundation = field.terrain->resolve_surface_world_y(
            building.center_x, building.center_z, 0.0F, 0.0F);
        if (!is_under_building_roof(
                building, point.x(), point.z(), point.y() - foundation)) {
          return;
        }
        float const lid =
            foundation + std::min(building.roof.arcade_ceiling,
                                  building_roof_height(building, point.x(), point.z()));
        ceiling = ceiling ? std::min(*ceiling, lid) : lid;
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
  auto const& index = prop_occluders(*field.terrain);
  index.for_each_near(
      std::min(pivot.x(), eye.x()),
      std::max(pivot.x(), eye.x()),
      std::min(pivot.z(), eye.z()),
      std::max(pivot.z(), eye.z()),
      [&](const PropOccluder& occluder) {
        if (occluder.lens == Yields::DrawsIn) {
          clear =
              std::min(clear, prop_entry_fraction(occluder, pivot, eye, field.radius));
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
  auto const look_over = [&](const auto& box) {
    float const gap = segment_box_gap(to_local(box, start),
                                      to_local(box, eye),
                                      box.half_x + field.radius,
                                      box.half_z + field.radius);
    float const needed = box.top_y + k_clearance - eye.y();
    rise = std::max(rise,
                    needed * falling_from_one(gap, 0.0F, k_approach) *
                        falling_from_one(needed, k_worth_rising, k_too_high));
  };
  for (auto const& body : solid_bodies_near(field.world, start, eye, k_approach)) {
    look_over(body);
  }
  if (!has_building_heights(field)) {
    return rise;
  }
  prop_occluders(*field.terrain)
      .for_each_near(std::min(start.x(), eye.x()) - k_approach,
                     std::max(start.x(), eye.x()) + k_approach,
                     std::min(start.z(), eye.z()) - k_approach,
                     std::max(start.z(), eye.z()) + k_approach,
                     [&](const PropOccluder& occluder) {
                       if (occluder.lens == Yields::LooksOver) {
                         look_over(occluder);
                       }
                     });
  return rise;
}

auto camera_body_clearance(const CameraObstructionField& field,
                           const QVector3D& point) -> float {
  float clearance = std::numeric_limits<float>::max();
  bool const height_limited = has_building_heights(field);
  if (field.buildings != nullptr) {
    clearance =
        nearest_building_body_clearance(*field.buildings, point, height_limited);
  }

  auto measure = [&](const PropOccluder& occluder) {
    if (occluder.lens != Yields::DrawsIn ||
        point.y() > occluder.height_at(point, true)) {
      return;
    }
    PlanarPoint const local = to_local(occluder, point);
    float const gap_x = std::abs(local.x) - occluder.half_x;
    float const gap_z = std::abs(local.z) - occluder.half_z;
    float distance = 0.0F;
    if (gap_x > 0.0F || gap_z > 0.0F) {
      distance = std::hypot(std::max(gap_x, 0.0F), std::max(gap_z, 0.0F));
    } else {
      distance = std::max(gap_x, gap_z);
    }
    clearance = std::min(clearance, distance);
  };
  if (height_limited) {
    for_each_building_top(field, point.x(), point.x(), point.z(), point.z(), measure);
    auto const& index = prop_occluders(*field.terrain);
    index.for_each_near(point.x(), point.x(), point.z(), point.z(), measure);
  }
  return clearance;
}

auto camera_depenetrated_point(const CameraObstructionField& field,
                               const QVector3D& point) -> QVector3D {
  QVector3D resolved = point;
  bool const height_limited = has_building_heights(field);
  auto push_out = [&](const PropOccluder& occluder) {
    PlanarPoint local = to_local(occluder, resolved);
    if (occluder.lens != Yields::DrawsIn ||
        !overlaps(occluder, resolved, local, field.radius)) {
      return;
    }
    float const half_x = occluder.half_x + field.radius;
    float const half_z = occluder.half_z + field.radius;
    float const overlap_x = half_x - std::abs(local.x);
    float const overlap_z = half_z - std::abs(local.z);
    if (overlap_x <= overlap_z) {
      local.x = local.x >= 0.0F ? half_x : -half_x;
    } else {
      local.z = local.z >= 0.0F ? half_z : -half_z;
    }
    resolved.setX(occluder.x + (occluder.cosine * local.x) - (occluder.sine * local.z));
    resolved.setZ(occluder.z + (occluder.sine * local.x) + (occluder.cosine * local.z));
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
      prop_occluders(*field.terrain)
          .for_each_near(probe.x(), probe.x(), probe.z(), probe.z(), push_out);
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
    float const dx = aside.x() - trunk.x;
    float const dz = aside.z() - trunk.z;
    float const away = planar_length(dx, dz);
    float const nearest = std::max(trunk.half_x, trunk.half_z) + field.radius;
    if (trunk.lens != Yields::GoesRound || aside.y() > trunk.top_y || away <= 0.0F ||
        away >= 2.0F * nearest) {
      return;
    }
    // From twice as far off, where it moves nothing, it closes in to the trunk itself.
    float const kept = nearest + (away * away / (4.0F * nearest));
    aside.setX(trunk.x + (dx * kept / away));
    aside.setZ(trunk.z + (dz * kept / away));
  };
  constexpr float k_reach = 1.5F;
  prop_occluders(*field.terrain)
      .for_each_near(point.x() - k_reach,
                     point.x() + k_reach,
                     point.z() - k_reach,
                     point.z() + k_reach,
                     go_round);
  return aside;
}

} // namespace Game::Systems
