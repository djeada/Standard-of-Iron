#include "commander_sight.h"

#include <cmath>

#include "game/core/ambient_session.h"
#include "game/core/commander_flight.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_line_of_sight.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/rigid_bodies.h"

namespace Game::Commander {

namespace {

constexpr float k_eye_height = 1.5F;
constexpr float k_chest_height = 1.0F;
constexpr float k_probe_step = 0.5F;
constexpr float k_end_margin = 0.75F;
constexpr float k_grazing_tolerance = 0.15F;

auto ground_allows_sight(const Game::Map::TerrainService& terrain,
                         const QVector3D& from,
                         const QVector3D& to) -> bool {
  if (!terrain.is_initialized()) {
    return true;
  }
  float const dx = to.x() - from.x();
  float const dz = to.z() - from.z();
  float const length = std::hypot(dx, dz);
  if (length <= 2.0F * k_end_margin) {
    return true;
  }
  float const from_y = from.y() + k_eye_height;
  float const to_y = to.y() + k_chest_height;
  for (float along = k_end_margin; along <= length - k_end_margin;
       along += k_probe_step) {
    float const t = along / length;
    float const ground =
        terrain.get_terrain_height(from.x() + (dx * t), from.z() + (dz * t));
    if (ground > from_y + ((to_y - from_y) * t) + k_grazing_tolerance) {
      return false;
    }
  }
  return true;
}

[[nodiscard]] auto stands_on_a_building(const Game::Map::TerrainService& terrain,
                                        const QVector3D& feet) -> bool {
  return terrain.is_initialized() &&
         feet.y() - terrain.get_terrain_height(feet.x(), feet.z()) >
             k_commander_step_height;
}

// From the ground a building hides whatever is behind it. From up there what counts is
// the line between the two men.
auto buildings_allow_sight(const Game::Session::AmbientServices& services,
                           const QVector3D& from,
                           const QVector3D& to) -> bool {
  constexpr float k_eye = 0.9F;
  constexpr float k_chest = 0.7F;
  QVector3D const ground_from(from.x(), 0.0F, from.z());
  QVector3D const ground_to(to.x(), 0.0F, to.z());
  if (Game::Systems::has_clear_building_los(
          *services.building_collision, ground_from, ground_to)) {
    return true;
  }
  if (!stands_on_a_building(*services.terrain, from) &&
      !stands_on_a_building(*services.terrain, to)) {
    return false;
  }
  return Game::Systems::building_clear_fraction(
             {.buildings = services.building_collision,
              .terrain = services.terrain,
              .shut_gates = Game::Systems::GateService::blockers()},
             from + QVector3D(0.0F, k_eye, 0.0F),
             to + QVector3D(0.0F, k_chest, 0.0F)) >= 1.0F;
}

} // namespace

auto has_clear_sight(const Engine::Core::World& world,
                     const QVector3D& from,
                     const QVector3D& to,
                     Engine::Core::EntityID ignore) -> bool {
  auto const& services = Game::Session::services_for(world);
  QVector3D const ground_from(from.x(), 0.0F, from.z());
  QVector3D const ground_to(to.x(), 0.0F, to.z());
  return buildings_allow_sight(services, from, to) &&
         Game::Systems::first_rigid_body_intersection_fraction(
             &world, ground_from, ground_to, 0.0F, ignore) >= 1.0F &&
         ground_allows_sight(*services.terrain, from, to);
}

} // namespace Game::Commander
