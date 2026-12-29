#include "saddle_horse_system.h"

#include <QVector3D>

#include <algorithm>
#include <ranges>

#include "../core/commander_ride.h"
#include "../core/component.h"
#include "../core/world.h"
#include "../util/turned_box.h"
#include "navigation/led_ground.h"
#include "navigation/walkability.h"
#include "rigid_bodies.h"
#include "rpg_combat_system/rpg_targeting.h"

namespace Game::Systems {

namespace {

using Engine::Core::Mount;

// Somebody in the air, such as the one who just leapt off it, is in nobody's way.
auto is_in_the_air(const Engine::Core::World& world,
                   Engine::Core::EntityID id) -> bool {
  auto const* commander = world.try_get<Engine::Core::CommanderComponent>(id);
  return commander != nullptr && commander->jump_active;
}

auto somebody_stands_in(Engine::Core::World& world,
                        const QVector3D& around,
                        const TurnedBox& way) -> bool {
  bool found = false;
  auto& index = world.spatial_index();
  index.refresh(world);
  index.for_each_in_radius(
      around.x(),
      around.z(),
      way.half_z + RpgCombat::k_formation_reach,
      [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (found || entry.health <= 0 || is_in_the_air(world, entry.id) ||
            world.has<Engine::Core::BuildingComponent>(entry.id)) {
          return;
        }
        found = std::ranges::any_of(
            RpgCombat::live_soldier_targets(*world.get_entity(entry.id)),
            [&](const RpgCombat::SoldierTarget& man) {
              return way.distance_to({man.position.x(), man.position.z()}) <
                     man.body_radius;
            });
      });
  return found;
}

// Whether nothing and nobody is before its nose this far.
auto way_is_open(Engine::Core::World& world, const Mount& horse, float reach) -> bool {
  auto const& from = horse.stands;
  auto const end = from + (horse.ahead() * (horse.half_length() + reach));
  auto const middle = (from + end) * 0.5F;
  float const wide = horse.half_width();
  return Walkability::can_traverse(from, end, {.radius = wide, .feet = from.y()}) &&
         first_rigid_body_intersection_fraction(&world, from, end, wide, horse.id) >=
             1.0F &&
         !somebody_stands_in(world,
                             middle,
                             box_facing({middle.x(), middle.z()},
                                        horse.yaw,
                                        wide,
                                        (horse.half_length() + reach) * 0.5F));
}

void run_on(Engine::Core::World& world, const Mount& horse, float& pace, float dt) {
  constexpr float k_slows_down = 4.0F;
  constexpr float k_pulls_up = 14.0F;
  constexpr float k_room = 0.3F;
  float const needs = k_room + (pace * pace / (2.0F * k_pulls_up));
  bool const open = way_is_open(world, horse, needs);
  pace = std::max(0.0F, pace - ((open ? k_slows_down : k_pulls_up) * dt));
  float const travel = pace * dt;
  // Braking distance can exceed the remaining gap after a dismount.
  if ((!open || travel > needs) && !way_is_open(world, horse, travel)) {
    pace = 0.0F;
    return;
  }
  auto const at = horse.stands + (horse.ahead() * travel);
  auto& body = world.try_get<Engine::Core::TransformComponent>(horse.id)->position;
  body.x = at.x();
  body.z = at.z();
}

// One that loses its rider in the middle of a leap still has to come down.
void come_down(Engine::Core::World& world, const Mount& horse, float dt) {
  constexpr float k_falls = 4.5F;
  auto& body = world.try_get<Engine::Core::TransformComponent>(horse.id)->position;
  auto const floor = LedGround::contact(body.x, body.z, horse.half_width(), body.y);
  body.y = std::max(floor.support, body.y - (k_falls * dt));
  world.try_get<Engine::Core::SaddleHorseComponent>(horse.id)->air_clearance =
      body.y - floor.support;
}

} // namespace

void SaddleHorseSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr || delta_time <= 0.0F) {
    return;
  }
  auto const& registry = world->registry();
  for (auto const id : registry.entities_with<Engine::Core::SaddleHorseComponent>()) {
    auto const horse = Engine::Core::mount_at(registry, id);
    auto const rider = Engine::Core::rider_of(registry, id);
    if (!horse || rider != 0) {
      continue;
    }
    auto& pace = world->try_get<Engine::Core::SaddleHorseComponent>(id)->pace;
    if (pace > 0.0F) {
      run_on(*world, *horse, pace, delta_time);
    }
    come_down(*world, *horse, delta_time);
  }
}

} // namespace Game::Systems
