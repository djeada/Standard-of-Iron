#include "vessel_system.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "../core/commander_ride.h"
#include "../core/vessel.h"
#include "../core/world.h"
#include "../map/harbour.h"
#include "../map/shoreline.h"
#include "../map/terrain_service.h"
#include "../util/planar_math.h"
#include "../util/turned_box.h"
#include "building_collision_registry.h"

namespace Game::Systems {

namespace {

using Engine::Core::EntityID;
using Engine::Core::TransformComponent;
using Engine::Core::VesselComponent;

// Whoever steers may bring it this close to a bank, a wall or another hull.
constexpr float k_fended_off = 0.06F;

class Fairway {
public:
  // For what it might do from where it lies now, and no farther off.
  Fairway(const Engine::Core::World& world, EntityID boat)
      : m_world(world)
      , m_boat(boat)
      , m_kind(world.try_get<VesselComponent>(boat)->kind) {
    constexpr float k_looks_about = 12.0F;
    auto const* map = Game::Map::TerrainService::instance().get_height_map();
    if (map == nullptr) {
      return;
    }
    auto const& at = world.try_get<TransformComponent>(boat)->position;
    m_waters = Game::Map::waters_of(*map);
    m_rivers = Game::Map::rivers_near(m_waters, at.x, at.z, k_looks_about);
    m_waters.rivers = m_rivers;
  }

  [[nodiscard]] auto
  has_room(PlanarPoint at, float yaw, float berth = k_fended_off) const -> bool {
    auto const hull = Game::Visuals::Vessels::hull_box(m_kind, at, yaw);
    return !Game::Map::hull_in_open_water(m_waters, hull, berth) &&
           !meets_a_wall(hull.grown(berth)) && !meets_a_hull(hull.grown(berth));
  }

  // About how much open water it has on every side there, as far as that matters.
  [[nodiscard]] auto room(PlanarPoint at, float yaw) const -> float {
    float open = 0.0F;
    for (float const berth : {0.06F, 0.12F, 0.2F, 0.35F, 0.6F, 1.0F, 1.6F, 2.4F}) {
      if (!has_room(at, yaw, berth)) {
        break;
      }
      open = berth;
    }
    return open;
  }

private:
  [[nodiscard]] auto meets_a_wall(const TurnedBox& hull) const -> bool {
    bool found = false;
    BuildingCollisionRegistry::instance().for_each_footprint_near(
        hull.center_x,
        hull.center_z,
        planar_length(hull.half_x, hull.half_z),
        [&](const BuildingFootprint& building) {
          found = found || overlap(hull, body_box_of(building));
        });
    return found;
  }

  [[nodiscard]] auto meets_a_hull(const TurnedBox& hull) const -> bool {
    return std::ranges::any_of(
        m_world.entities_with<VesselComponent>(), [&](EntityID other) {
          return other != m_boat &&
                 overlap(hull,
                         Engine::Core::hull_of(
                             *m_world.try_get<VesselComponent>(other),
                             *m_world.try_get<TransformComponent>(other)));
        });
  }

  const Engine::Core::World& m_world;
  EntityID m_boat;
  Game::Visuals::Vessels::Kind m_kind;
  Game::Map::Waters m_waters;
  std::vector<Game::Map::RiverSegment> m_rivers;
};

// How hard its men pull, and how far that has taken them.
void work_the_oars(
    VesselComponent& boat, bool rowing, float gone, float turned, float dt) {
  constexpr float k_to_the_oars = 2.2F;
  // To turn it round on the spot takes them some strokes as well.
  constexpr float k_metres_a_degree = 0.045F;
  float const change = k_to_the_oars * dt;
  boat.effort = std::clamp(boat.effort + (rowing ? change : -change), 0.0F, 1.0F);
  boat.rowed += boat.effort * (gone + (std::abs(turned) * k_metres_a_degree));
}

[[nodiscard]] auto
off_by(PlanarPoint from, PlanarPoint way, float metres) -> PlanarPoint {
  return {.x = from.x + (way.x * metres), .z = from.z + (way.z * metres)};
}

// Which way its men push it off where it has no room to turn: to the most open water at
// arm's length. Nowhere if it lies wedged in.
auto push_off(const Fairway& fairway,
              PlanarPoint from,
              float held,
              const QVector3D& wish,
              float step) -> PlanarPoint {
  constexpr int k_ways = 16;
  constexpr float k_arms_length = 0.6F;
  constexpr float k_rather = 0.05F;
  PlanarPoint best{};
  float widest = -1.0F;
  for (int i = 0; i < k_ways; ++i) {
    auto const way =
        direction_from_yaw_degrees(360.0F * static_cast<float>(i) / k_ways);
    if (!fairway.has_room(off_by(from, way, step), held)) {
      continue;
    }
    float const room = fairway.room(off_by(from, way, k_arms_length), held) +
                       (k_rather * ((way.x * wish.x()) + (way.z * wish.z())));
    if (room > widest) {
      widest = room;
      best = way;
    }
  }
  return best;
}

} // namespace

auto Sailing::make_way(Engine::Core::World& world,
                       EntityID boat,
                       const Course& course,
                       const QVector3D& wish,
                       float dt) -> Course {
  constexpr float k_pushes_off = 0.9F;
  auto& vessel = *world.try_get<VesselComponent>(boat);
  auto& body = *world.try_get<TransformComponent>(boat);
  Fairway const fairway(world, boat);
  PlanarPoint const from{.x = body.position.x, .z = body.position.z};
  float const held = body.rotation.y;
  float const step = k_pushes_off * dt;
  auto const push =
      wish.isNull() || course.yaw == held || fairway.has_room(from, course.yaw)
          ? PlanarPoint{}
          : push_off(fairway, from, held, wish, step);

  // What it would do, and what is left of that where it has no room.
  struct Try {
    float yaw;
    float speed;
    float pushed;
  };
  std::array const tries{Try{course.yaw, course.speed, 0.0F},
                         Try{course.yaw, course.speed, step},
                         Try{held, course.speed, step},
                         Try{course.yaw, 0.0F, 0.0F},
                         Try{course.yaw, 0.0F, step},
                         Try{held, 0.0F, step},
                         Try{held, course.speed, 0.0F}};
  Course kept{.yaw = held};
  for (auto const& attempt : tries) {
    auto const to = off_by(off_by(from, push, attempt.pushed),
                           direction_from_yaw_degrees(attempt.yaw),
                           attempt.speed * dt);
    if (fairway.has_room(to, attempt.yaw)) {
      kept = {.yaw = attempt.yaw, .speed = attempt.speed};
      body.position.x = to.x;
      body.position.z = to.z;
      break;
    }
  }
  body.rotation.y = kept.yaw;
  body.desired_yaw = kept.yaw;
  vessel.pace = kept.speed;
  work_the_oars(vessel,
                !wish.isNull(),
                std::abs(kept.speed) * dt,
                signed_yaw_delta(held, kept.yaw),
                dt);
  return kept;
}

void VesselSystem::update(Engine::Core::World* world, float delta_time) {
  constexpr float k_water_slows_it = 0.8F;
  if (world == nullptr || delta_time <= 0.0F) {
    return;
  }
  for (auto const id : world->entities_with<VesselComponent>()) {
    auto const& vessel = *world->try_get<VesselComponent>(id);
    if ((vessel.pace == 0.0F && vessel.effort == 0.0F) ||
        Engine::Core::mount_under(world->registry(),
                                  Engine::Core::rider_of(world->registry(), id))) {
      continue;
    }
    (void)Sailing::make_way(
        *world,
        id,
        {.yaw = world->try_get<TransformComponent>(id)->rotation.y,
         .speed = std::max(0.0F, vessel.pace - (k_water_slows_it * delta_time))},
        {},
        delta_time);
  }
}

} // namespace Game::Systems
