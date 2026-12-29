#include "game/commander/commander_riding.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_heading.h"
#include "game/commander/commander_runtime.h"
#include "game/commander/commander_traversal.h"
#include "game/core/component.h"
#include "game/core/fighter_cue.h"
#include "game/core/ford_rules.h"
#include "game/core/vessel.h"
#include "game/core/world.h"
#include "game/systems/combat_system/ridden_animal.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/movement/order_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/rigid_bodies.h"
#include "game/util/planar_math.h"
#include "game/util/turned_box.h"

namespace Game::Commander {
namespace Riding {
namespace {

namespace Ground = Game::Systems::LedGround;
using Engine::Core::SaddleHorseComponent;
using Engine::Core::TransformComponent;

// Beside an animal he keeps clear of its flank by his own shoulders.
constexpr float k_beside = Game::Systems::k_person_body_radius + 0.02F;

auto on_the_level(const QVector3D& way) -> QVector3D {
  return {way.x(), 0.0F, way.z()};
}

// Both feet on the ground and nothing else to do.
auto is_free(const Engine::Core::Entity& commander) -> bool {
  auto const* data = commander.get_component<Engine::Core::CommanderComponent>();
  auto const& registry = *commander.registry();
  auto const id = commander.get_id();
  return data != nullptr && data->fpv_controlled && !data->jump_active &&
         !data->dodge_active && !data->tumbling && !registry.has<Ride>(id) &&
         !registry.has<Traversal::Climb>(id) &&
         !registry.has<Engine::Core::RaftRiderComponent>(id);
}

// Both the rider and the length of the animal must fit beneath the roof
// before committing to an animation that bypasses the walking motor.
auto room_to_ride(const Mount& mount, float scale) -> bool {
  float const lift = mount.lift(scale);
  float const radius = std::max(Ground::k_body_radius, mount.half_width());
  auto const body = LongBody::facing(mount, mount.yaw);
  auto const seat = mount.under_saddle();
  for (auto const& at : {seat, seat + body.nose, seat + body.croup}) {
    if (Ground::contact(at.x(), at.z(), radius, seat.y(), lift).depth > 0.0F) {
      return false;
    }
  }
  return Ground::clears_buildings(
      seat + body.croup, seat + body.nose, radius, seat.y(), lift);
}

// A landing may be clear even when a post separates it from the saddle.
// Follow the same swing the animation takes, including its initial step.
auto clear_swing(const Mount& mount,
                 const QVector3D& place,
                 float scale,
                 bool getting_off) -> bool {
  auto const seat = mount.under_saddle();
  if (!mount.build().astride) {
    return Ground::clears_buildings(place, seat, Ground::k_body_radius, seat.y(), 0.0F);
  }
  Ride ride{.mount = mount.id,
            .stage = getting_off ? Ride::Stage::GettingOff : Ride::Stage::GettingOn,
            .ground = place};
  float const seconds = Engine::Core::swing_moment(ride, mount).seconds_left;
  auto before = in_the_swing(ride, mount, scale);
  constexpr int k_samples = 12;
  for (int i = 1; i <= k_samples; ++i) {
    ride.elapsed = seconds * static_cast<float>(i) / k_samples;
    auto const at = in_the_swing(ride, mount, scale);
    auto const hit = Ground::contact(at.x(), at.z(), Ground::k_body_radius, at.y());
    if (hit.depth > 0.0F || hit.support > at.y() + Ground::k_step_height ||
        !Ground::clears_buildings(before, at, Ground::k_body_radius, at.y(), 0.0F)) {
      return false;
    }
    before = at;
  }
  return true;
}

} // namespace

auto place_beside(Engine::Core::World& world,
                  const Engine::Core::Entity& commander,
                  const Mount& mount) -> std::optional<QVector3D> {
  auto const& transform = *commander.get_component<TransformComponent>();
  auto const& at = transform.position;
  auto const* ride = commander.get_component<Ride>();
  bool const getting_off = ride != nullptr && ride->stage == Ride::Stage::Riding;
  float const near = mount.flank_of({at.x, at.y, at.z});
  for (float const flank : {near, -near}) {
    auto const spot = mount.under_saddle() +
                      (mount.aside() * (flank * (mount.half_width() + k_beside)));
    auto const place =
        Traversal::footing_at(commander, spot, mount.stands.y(), Ground::k_step_height);
    if (place && std::abs(place->y() - mount.stands.y()) <= Ground::k_step_height &&
        Game::Systems::depenetrate_rigid_bodies(
            &world, *place, Ground::k_body_radius) == *place &&
        clear_swing(mount, *place, transform.scale.y, getting_off)) {
      return place;
    }
  }
  return std::nullopt;
}

auto animal_in_reach(Engine::Core::World& world,
                     const Engine::Core::Entity& commander) -> std::optional<Mount> {
  constexpr float k_reach = 2.4F;
  constexpr float k_widest_look = 5.5F;
  auto const* at = commander.get_component<TransformComponent>();
  auto const* unit = commander.get_component<Engine::Core::UnitComponent>();
  if (at == nullptr || unit == nullptr || !is_free(commander)) {
    return std::nullopt;
  }
  auto const& here = at->position;
  float const feet =
      feet_height(commander.get_component<Engine::Core::CommanderComponent>(), *at);
  std::optional<Mount> nearest;
  float reach = k_reach;
  auto const from = QVector3D(here.x, feet, here.z);
  auto const consider = [&](Engine::Core::EntityID animal) {
    auto const mount = Engine::Core::mount_at(world.registry(), animal);
    if (!mount || Engine::Core::rider_of(world.registry(), animal) != 0 ||
        world.has<Engine::Core::RaftRiderComponent>(animal) ||
        (mount->build().afloat
             ? !can_board(*mount, from)
             : std::abs(mount->stands.y() - feet) > Ground::k_step_height)) {
      return;
    }
    float const gap = Game::Systems::box_facing({mount->stands.x(), mount->stands.z()},
                                                mount->yaw,
                                                mount->half_width(),
                                                mount->half_length())
                          .distance_to({here.x, here.z});
    if (gap < reach &&
        (mount->build().afloat || (room_to_ride(*mount, at->scale.y) &&
                                   place_beside(world, commander, *mount)))) {
      reach = gap;
      nearest = mount;
    }
  };
  for (auto const animal : world.registry().entities_with<SaddleHorseComponent>()) {
    // One that still runs lets nobody up.
    if (world.try_get<SaddleHorseComponent>(animal)->pace <= 0.0F) {
      consider(animal);
    }
  }
  for (auto const boat :
       world.registry().entities_with<Engine::Core::VesselComponent>()) {
    consider(boat);
  }
  auto& index = world.spatial_index();
  index.refresh(world);
  index.for_each_in_radius(here.x, here.z, k_widest_look, [&](auto const& entry) {
    if (entry.owner_id == unit->owner_id) {
      consider(entry.id);
    }
  });
  return nearest;
}

auto way_round(const Mount& mount,
               const QVector3D& from,
               const QVector3D& place) -> QVector3D {
  constexpr float k_clear = 0.10F;
  auto const ahead = mount.ahead();
  auto const outward = mount.aside() * mount.flank_of(place);
  auto const here = from - mount.stands;
  float const wide = mount.half_width() + k_beside;
  float const along = QVector3D::dotProduct(here, ahead);
  float const clear = mount.half_length() + k_beside + k_clear;
  if (QVector3D::dotProduct(here, outward) >= wide - k_clear) {
    return place;
  }
  if (std::abs(along) >= clear - k_clear) {
    return from + outward;
  }
  return from + (ahead * std::copysign(1.0F, along));
}

auto in_the_swing(const Ride& ride, const Mount& mount, float man) -> QVector3D {
  // The last step to its flank is a part of the swing.
  constexpr float k_step_seconds = 0.15F;
  auto const now = Engine::Core::swing_moment(ride, mount);
  auto const seat = mount.under_saddle();
  auto const flank_spot =
      seat +
      (mount.aside() * (mount.flank_of(ride.ground) * Engine::Core::swing_reach(man)));
  bool const off = ride.stage == Ride::Stage::GettingOff;
  float const since_the_ground = off ? now.seconds_left : ride.elapsed;
  float const step = std::max(0.0F, 1.0F - (since_the_ground / k_step_seconds));
  auto feet = seat + ((flank_spot - seat) * (1.0F - now.across)) +
              (on_the_level(ride.ground - flank_spot) * step);
  feet.setY(std::lerp(ride.ground.y(), mount.stands.y() + mount.lift(man), now.up));
  return feet;
}

auto up_the_flank(const Mount& mount, const QVector3D& feet) -> Traversal::Climb {
  auto const& build = mount.build();
  auto const seat = mount.under_saddle();
  auto const into = mount.aside() * -mount.flank_of(feet);
  auto lip = seat - (into * (build.rail_aside * mount.scale));
  lip.setY(mount.stands.y() + (build.rail_height * mount.scale));
  auto floor = seat;
  floor.setY(mount.stands.y() + (build.saddle_height * mount.scale));
  return {.from = feet, .lip = lip, .into = into, .to = floor};
}

namespace {

// How far it still has to turn to go that way.
auto left_to_turn(const Gait& gait, const QVector3D& way) -> float {
  return Game::Systems::signed_yaw_delta(
      gait.yaw, Game::Systems::yaw_degrees_from_direction(way.x(), way.z()));
}

auto approach(float now, float goal, float step) -> float {
  return now + std::clamp(goal - now, -step, step);
}

} // namespace

auto is_behind(const Gait& gait, const QVector3D& way) -> bool {
  constexpr float k_behind = 100.0F;
  return !way.isNull() && std::abs(left_to_turn(gait, way)) > k_behind;
}

auto obey(const MountBuild& build, Gait gait, const Reins& reins) -> Gait {
  // It goes on at its pace through a gentle bend and stops to turn right round.
  constexpr float k_gentle = 25.0F;
  constexpr float k_sharpest = 100.0F;
  // The last degrees it eases into the new heading.
  constexpr float k_ease = 7.0F;
  float goal = 0.0F;
  if (!reins.way.isNull()) {
    float const share = std::clamp(std::abs(gait.speed) / build.full_pace, 0.0F, 1.0F);
    float const off = left_to_turn(gait, reins.way);
    float const fastest = std::lerp(build.turn_standing, build.turn_running, share);
    gait.yaw = wrap_angle_degrees(
        gait.yaw + (std::clamp(off * k_ease, -fastest, fastest) * reins.dt));
    goal =
        reins.pace *
        std::clamp((k_sharpest - std::abs(off)) / (k_sharpest - k_gentle), 0.0F, 1.0F);
  }
  float const change =
      goal > gait.speed ? build.acceleration * reins.spurs : build.braking;
  gait.speed = approach(gait.speed, goal, change * reins.dt);
  return gait;
}

auto carry(Engine::Core::World& world,
           const Mount& mount,
           const QVector3D& rider,
           const Gait& gait,
           float feet) -> Mount {
  auto now = mount;
  now.yaw = gait.yaw;
  now.stands = now.stands_under(rider);
  now.stands.setY(feet);
  auto& body = *world.try_get<TransformComponent>(mount.id);
  body.position = {now.stands.x(), feet, now.stands.z()};
  body.rotation.y = gait.yaw;
  body.desired_yaw = gait.yaw;
  return now;
}

void keep_in_hand(Engine::Core::World& world, const Mount& mount) {
  if (mount.kind != Engine::Core::MountKind::Elephant) {
    return;
  }
  world.remove<Engine::Core::AttackTargetComponent>(mount.id);
  world.remove<Engine::Core::ElephantPanicComponent>(mount.id);
  Game::Systems::OrderService::reset_movement(world.get_entity(mount.id));
}

void let_go(Engine::Core::World& world, Engine::Core::EntityID rider, float pace) {
  auto const* ride = world.try_get<Ride>(rider);
  if (auto* horse = world.try_get<SaddleHorseComponent>(ride->mount)) {
    horse->pace = std::max(0.0F, pace);
  }
  world.remove<Ride>(rider);
}

void set_down(Engine::Core::World& world, Engine::Core::Entity& commander) {
  constexpr float k_search = 6.0F;
  constexpr float k_search_ashore = 60.0F;
  // It bolts from under a man who dies in the saddle.
  constexpr float k_bolts = 3.5F;
  auto const id = commander.get_id();
  auto const* ride = world.try_get<Ride>(id);
  if (ride == nullptr) {
    return;
  }
  bool const on_foot = ride->stage == Ride::Stage::WalkingUp;
  bool const dead = commander.get_component<Engine::Core::UnitComponent>()->health <= 0;
  auto const mount = Engine::Core::mount_at(world.registry(), ride->mount);
  auto& data = *commander.get_component<Engine::Core::CommanderComponent>();
  bool const afloat = mount && mount->build().afloat;
  auto place = !mount || on_foot ? std::nullopt
               : afloat          ? landing_of(world, commander, *mount)
                                 : place_beside(world, commander, *mount);
  let_go(world,
         id,
         std::max(dead ? k_bolts : 0.0F,
                  std::hypot(data.fpv_motion_vx, data.fpv_motion_vz)));
  if (on_foot) {
    return;
  }
  auto& at = commander.get_component<TransformComponent>()->position;
  float const feet = at.y + data.jump_height_offset;
  if (afloat && dead) {
    return;
  }
  if (!place && afloat) {
    place = Game::Systems::Walkability::nearest_standable(
        {at.x, 0.0F, at.z},
        Game::Systems::body_profile_for(commander),
        k_search_ashore);
  }
  if (!place) {
    // A forced handoff in a narrow lane must not choose the saddle itself
    // or a point beyond a nearby wall. Search from ground level.
    auto profile = Game::Systems::motor_profile_for(commander);
    profile.feet = mount ? mount->stands.y() : feet;
    profile.radius = Ground::k_body_radius;
    QVector3D const from(at.x, *profile.feet, at.z);
    place = Game::Systems::Walkability::nearest_standable(
        from, profile, k_search, std::nullopt, [&](const QVector3D& spot) {
          if (mount) {
            auto const animal =
                Game::Systems::box_facing({mount->stands.x(), mount->stands.z()},
                                          mount->yaw,
                                          mount->half_width(),
                                          mount->half_length());
            if (animal.distance_to({spot.x(), spot.z()}) < Ground::k_body_radius) {
              return false;
            }
          }
          auto const ground = Traversal::footing_at(
              commander, spot, *profile.feet, Ground::k_step_height);
          return ground &&
                 Game::Systems::Walkability::can_traverse(from, *ground, profile) &&
                 Game::Systems::depenetrate_rigid_bodies(
                     &world, *ground, Ground::k_body_radius) == *ground;
        });
  }
  if (place) {
    at.x = place->x();
    at.z = place->z();
  }
  at.y = Ground::surface_height(at.x, at.z);
  // Leave him on the floor beside the horse. Whoever died up there falls from there.
  float const floor =
      Ground::contact(at.x,
                      at.z,
                      Ground::k_body_radius,
                      afloat && place ? place->y() : (mount ? mount->stands.y() : feet))
          .support;
  data.jump_height_offset = std::max(0.0F, (dead ? feet : floor) - at.y);
}

} // namespace Riding

namespace {

using Riding::Gait;
using Riding::Mount;
using Riding::Ride;
namespace LedGround = Game::Systems::LedGround;

auto facing(float yaw) -> QVector3D {
  auto const way = Game::Systems::direction_from_yaw_degrees(yaw);
  return {way.x, 0.0F, way.z};
}

} // namespace

void CommanderRuntime::ride(Engine::Core::World& world,
                            Engine::Core::EntityID commander_id,
                            int owner) {
  auto* commander = controlled_commander(world, commander_id, owner);
  auto* transform = world.try_get<Engine::Core::TransformComponent>(commander_id);
  auto* unit = world.try_get<Engine::Core::UnitComponent>(commander_id);
  if (commander == nullptr || transform == nullptr || unit == nullptr) {
    return;
  }
  auto const body = resolve_handles(*commander, *transform, *unit);
  auto* on = world.try_get<Ride>(commander_id);
  if (on == nullptr ? !go_and_get_on(world, body) : !get_off(world, body, *on)) {
    m_abilities.refuse("commander.ride", owner);
  }
}

auto CommanderRuntime::go_and_get_on(Engine::Core::World& world,
                                     const CommanderHandles& body) -> bool {
  auto const mount = Riding::animal_in_reach(world, body.entity);
  auto const place = !mount ? std::nullopt
                     : mount->build().afloat
                         ? std::optional(Traversal::feet_of(body))
                         : Riding::place_beside(world, body.entity, *mount);
  if (!place) {
    return false;
  }
  auto* ride = world.emplace<Ride>(body.entity.get_id());
  ride->mount = mount->id;
  ride->ground = *place;
  return true;
}

auto CommanderRuntime::get_off(Engine::Core::World& world,
                               const CommanderHandles& body,
                               Ride& ride) -> bool {
  constexpr float k_steps_down = 1.5F;
  auto const id = body.entity.get_id();
  if (ride.stage == Ride::Stage::WalkingUp) {
    // He thinks better of it.
    world.remove<Ride>(id);
    return true;
  }
  auto const mount = Engine::Core::mount_under(world.registry(), id);
  if (!mount) {
    // Halfway up or down he goes on with it.
    return true;
  }
  if (CommanderLocomotion::airborne(body)) {
    return false;
  }
  bool const afloat = mount->build().afloat;
  auto const place = afloat ? Riding::landing_of(world, body.entity, *mount)
                            : Riding::place_beside(world, body.entity, *mount);
  if (!place) {
    // Out on the water, or hemmed in, he stays where he is.
    return false;
  }
  if (!afloat &&
      (!mount->build().astride || m_locomotion.planar_speed() > k_steps_down)) {
    leap_off(world, body, *mount, mount->flank_of(*place));
    return true;
  }
  begin_flight(*body.commander_data, 0.0F);
  m_locomotion.m_planar_velocity = {};
  ride.stage = Ride::Stage::GettingOff;
  ride.ground = *place;
  ride.elapsed = 0.0F;
  publish_cue(body.entity, Game::Audio::Cue::k_move_grip);
  return true;
}

// Off its back in one bound, whatever its pace.
void CommanderRuntime::leap_off(Engine::Core::World& world,
                                const CommanderHandles& body,
                                const Mount& mount,
                                float flank) {
  constexpr float k_rise = 2.8F;
  constexpr float k_clear_of_it = 2.8F;
  constexpr float k_walks_on = 1.2F;
  auto& velocity = m_locomotion.m_planar_velocity;
  m_abilities.reset();
  Riding::let_go(world, body.entity.get_id(), std::max(k_walks_on, velocity.length()));
  velocity += mount.aside() * (flank * k_clear_of_it);
  begin_flight(*body.commander_data, k_rise);
  m_locomotion.m_wait_for_jump_release = true;
  publish_cue(body.entity, Game::Audio::Cue::k_combat_jump);
}

// It has gone down under him, or he has been knocked off it.
void CommanderRuntime::thrown(Engine::Core::World& world,
                              const CommanderHandles& body) {
  constexpr float k_thrown_up = 1.6F;
  m_abilities.reset();
  Riding::let_go(world, body.entity.get_id(), m_locomotion.planar_speed());
  begin_flight(*body.commander_data, k_thrown_up);
  m_locomotion.tumble(body);
}

auto CommanderRuntime::advance_ride(Engine::Core::World& world,
                                    const CommanderHandles& body,
                                    const TickFacts& facts,
                                    MoveBasis& basis,
                                    MotionOutcome& motion,
                                    float dt) -> bool {
  using Stage = Ride::Stage;
  auto const id = body.entity.get_id();
  auto* ride = world.try_get<Ride>(id);
  if (ride == nullptr) {
    return false;
  }
  auto const mount = Engine::Core::mount_at(world.registry(), ride->mount);
  if (ride->stage == Stage::WalkingUp) {
    if (!mount || !walk_up(body, *mount, *ride, facts, basis, dt)) {
      world.remove<Ride>(id);
    }
    return false;
  }
  if (mount && mount->build().afloat) {
    if (!aboard(world, body, *mount, *ride, basis.move, motion, dt)) {
      world.remove<Ride>(id);
    }
    return true;
  }
  if (!mount || facts.knocked_down) {
    thrown(world, body);
    return false;
  }
  Riding::keep_in_hand(world, *mount);
  if (ride->stage == Stage::GettingOn && !mount->build().astride) {
    // He goes up an elephant by hand, like a wall, and may let go of it like one.
    if (world.has<Traversal::Climb>(id)) {
      return false;
    }
    if (CommanderLocomotion::airborne(body)) {
      world.remove<Ride>(id);
      return false;
    }
    ride->stage = Stage::Riding;
    publish_cue(body.entity, Game::Audio::Cue::k_wildlife_elephant_rumble);
  }
  if (ride->stage == Stage::Riding) {
    ride_on(world, body, *mount, basis.move, motion, dt);
  } else if (!swing(body, *mount, *ride, motion, dt)) {
    world.remove<Ride>(id);
  }
  return true;
}

// A few steps to its flank, which turn his own the moment he heads elsewhere, leaps or
// strikes. False once he does.
auto CommanderRuntime::walk_up(const CommanderHandles& body,
                               const Mount& mount,
                               Ride& ride,
                               const TickFacts& facts,
                               MoveBasis& basis,
                               float dt) -> bool {
  constexpr float k_patience = 4.0F;
  // Whatever key took him here he may still hold for a moment.
  constexpr float k_lets_go_of_the_keys = 0.25F;
  constexpr float k_turned_away = -0.3F;
  constexpr float k_there = 0.10F;
  auto const& tick = m_input_port.tick();
  auto const here = Traversal::feet_of(body);
  auto way = Riding::way_round(mount, here, ride.ground) - here;
  way.setY(0.0F);
  way.normalize();
  ride.elapsed += dt;
  bool const turns_away =
      ride.elapsed > k_lets_go_of_the_keys &&
      QVector3D::dotProduct(basis.move.normalized(), way) < k_turned_away;
  if (tick.jump_pressed || tick.dodge_pressed || tick.primary_pressed || turns_away ||
      facts.staggered() || ride.elapsed > k_patience) {
    return false;
  }
  auto const left = ride.ground - here;
  if (!mount.build().afloat && std::hypot(left.x(), left.z()) > k_there) {
    basis.move = way;
    return true;
  }
  // The horse or the surroundings can change while he approaches.
  if (!mount.build().afloat &&
      (!Riding::room_to_ride(mount, body.transform.scale.y) ||
       !Riding::clear_swing(mount, here, body.transform.scale.y, false))) {
    return false;
  }
  basis.move = {};
  ride.stage = Ride::Stage::GettingOn;
  ride.ground = here;
  ride.elapsed = 0.0F;
  m_lunge.reset();
  if (mount.build().astride || mount.build().afloat) {
    m_locomotion.m_planar_velocity = {};
    begin_flight(*body.commander_data, 0.0F);
    publish_cue(body.entity,
                mount.build().afloat ? Game::Audio::Cue::k_combat_jump
                                     : Game::Audio::Cue::k_move_grip);
  } else {
    m_locomotion.take_hold(body, Riding::up_the_flank(mount, here));
  }
  return true;
}

// Into the saddle in one swing over its croup, or out of it the same way. False once
// he stands beside it again.
auto CommanderRuntime::swing(const CommanderHandles& body,
                             const Mount& mount,
                             Ride& ride,
                             MotionOutcome& motion,
                             float dt) -> bool {
  auto& data = *body.commander_data;
  ride.elapsed += dt;
  bool const over = Engine::Core::swing_moment(ride, mount).seconds_left <= 0.5F * dt;
  if (over) {
    ride.elapsed += dt;
  }
  auto const feet = Riding::in_the_swing(ride, mount, body.transform.scale.y);
  float const ground = LedGround::surface_height(feet.x(), feet.z());
  auto const hit =
      LedGround::contact(feet.x(), feet.z(), LedGround::k_body_radius, feet.y());
  body.transform.position = {feet.x(), ground, feet.z()};
  data.jump_height_offset = std::max(hit.support, feet.y()) - ground;

  m_abilities.reset();
  m_input_port.clear_jump_edge();
  m_input_port.clear_dodge_edge();
  m_input_port.drop_combat_edges(m_input_port.tick());
  motion.report.source = CommanderDisplacementSource::Climb;
  motion.report.move =
      facing(mount.yaw + Engine::Core::swing_moment(ride, mount).turned);
  motion.jump_active = true;
  m_locomotion.commit_motion(motion.report, 0, 0, dt);
  if (!over) {
    return true;
  }
  data.jump_active = false;
  publish_cue(body.entity, Game::Audio::Cue::k_move_footstep_hard);
  bool const on = ride.stage == Ride::Stage::GettingOn;
  ride.stage = Ride::Stage::Riding;
  return on;
}

// The way nearest to the one he asks for that is clear this far. It turns along a wall
// and round a post, to the side it is turning to already.
auto CommanderRuntime::clear_way(const CommanderHandles& body,
                                 const QVector3D& way,
                                 float heading,
                                 float look) const -> QVector3D {
  constexpr std::array k_aside{
      0.0F, 15.0F, -15.0F, 30.0F, -30.0F, 45.0F, -45.0F, 60.0F, -60.0F};
  auto const from = position_of(body.transform);
  float const yaw = Game::Systems::yaw_degrees_from_direction(way.x(), way.z());
  float const lean = std::copysign(1.0F, Game::Systems::signed_yaw_delta(yaw, heading));
  for (float const aside : k_aside) {
    auto const tried = facing(yaw + (aside * lean));
    if (m_motor.way_is_clear(body.entity, from, from + (tried * look))) {
      return tried;
    }
  }
  return {};
}

// What it makes of the way he points it: as much as the ground and whatever stands
// there allow.
auto CommanderRuntime::take_the_reins(Engine::Core::World& world,
                                      const CommanderHandles& body,
                                      const Mount& mount,
                                      const Gait& gait,
                                      const QVector3D& wish,
                                      float dt) const -> Gait {
  constexpr float k_foresight_seconds = 0.35F;
  constexpr float k_at_hand = 0.15F;
  constexpr float k_careful = 0.4F;
  constexpr float k_backs_out = 1.3F;
  constexpr float k_rush_pace = 1.25F;
  constexpr float k_rush_spurs = 4.0F;
  auto const& build = mount.build();
  auto const from = position_of(body.transform);
  bool const rushes = m_abilities.rushing();
  Riding::Reins reins{.spurs = rushes ? k_rush_spurs : 1.0F, .dt = dt};
  if (!wish.isNull()) {
    auto const slope = LedGround::slope_at(from.x(), from.z());
    float const at_hand = LongBody::facing(mount, gait.yaw).nose.length() + k_at_hand;
    float const ahead = std::abs(gait.speed) * k_foresight_seconds;
    reins.way = clear_way(body, wish, gait.yaw, at_hand + ahead);
    reins.pace = rushes                    ? build.full_pace * k_rush_pace
                 : m_input_port.tick().run ? build.full_pace
                                           : build.pace;
    if (reins.way.isNull()) {
      reins.way = clear_way(body, wish, gait.yaw, at_hand);
      reins.pace = build.pace * k_careful;
    }
    reins.pace *=
        Game::Systems::FordRules::speed_multiplier(
            world.try_get<Engine::Core::WadingComponent>(body.entity.get_id())) *
        pace_on_slope(reins.way, slope.grade, slope.downhill);
  }
  auto const next = Riding::obey(build, gait, reins);
  auto const fits = [&](float yaw) {
    return m_motor.finds_room(body.entity, from, LongBody::facing(mount, yaw));
  };
  if (next.yaw == gait.yaw || fits(next.yaw) || !fits(gait.yaw)) {
    return next;
  }
  // No room to turn in: straight on, or back out if his way lies behind it.
  return {.yaw = gait.yaw,
          .speed = Riding::is_behind(gait, reins.way)
                       ? std::max(-k_backs_out, gait.speed - (build.braking * dt))
                       : next.speed};
}

// Space takes a horse over things. There is no rolling out of a saddle, and nothing
// makes an elephant leap.
void CommanderRuntime::spur(const CommanderHandles& body,
                            const Mount& mount,
                            Gait& gait) {
  constexpr float k_spring_forward = 3.2F;
  auto const& tick = m_input_port.tick();
  float const jump_speed = mount.build().jump_speed;
  bool const jumps = jump_speed > 0.0F;
  bool const leaps = tick.jump_pressed && jumps && !CommanderLocomotion::airborne(body);
  if (leaps) {
    begin_flight(*body.commander_data, jump_speed);
    gait.speed = std::max(gait.speed, k_spring_forward);
    publish_cue(body.entity, Game::Audio::Cue::k_combat_jump);
  }
  if (tick.jump_pressed && jumps && !leaps) {
    publish_cue(body.entity, Game::Audio::Cue::k_combat_ability_refused);
  }
  if (tick.jump_pressed && !jumps) {
    m_abilities.refuse("commander.jump", body.unit.owner_id);
  }
  if (tick.jump_pressed) {
    m_input_port.record_jump(leaps ? EdgeOutcome::Consumed : EdgeOutcome::Refused);
    m_input_port.clear_jump_edge();
  }
  if (tick.dodge_pressed) {
    m_abilities.refuse("commander.dodge", body.unit.owner_id);
    m_input_port.record_dodge(EdgeOutcome::Refused);
    m_input_port.clear_dodge_edge();
  }
}

void CommanderRuntime::ride_on(Engine::Core::World& world,
                               const CommanderHandles& body,
                               const Mount& mount,
                               const QVector3D& wish,
                               MotionOutcome& motion,
                               float dt) {
  // What each man under its feet gives the lens.
  constexpr float k_jolt = 0.7F;
  auto& data = *body.commander_data;
  auto& velocity = m_locomotion.m_planar_velocity;
  auto const from = position_of(body.transform);
  float const ground = LedGround::surface_height(from.x(), from.z());
  float const lift = mount.lift(body.transform.scale.y);
  bool const rushes = m_abilities.horse_rushes(dt);
  CommanderDefence::advance_upkeep(body.entity, m_input_port.tick().guard_held, dt);

  Gait gait{.yaw = mount.yaw, .speed = QVector3D::dotProduct(velocity, mount.ahead())};
  spur(body, mount, gait);
  bool const in_the_air = CommanderLocomotion::airborne(body);
  if (!in_the_air) {
    // With a loose rein it rushes straight on.
    gait = take_the_reins(
        world, body, mount, gait, rushes && wish.isNull() ? mount.ahead() : wish, dt);
  }
  auto ahead = facing(gait.yaw);
  velocity = ahead * gait.speed;
  auto& report = motion.report;
  report.move = ahead;
  report.requested_speed = std::abs(gait.speed);
  m_locomotion.travel(body,
                      m_motor,
                      {.source = CommanderDisplacementSource::Ride,
                       .airborne = in_the_air,
                       .dt = dt,
                       .body = LongBody::facing(mount, gait.yaw)},
                      report);
  if (m_motor.last_result().turn_blocked) {
    // Translation and heading are one move. A rejected turn cannot be
    // applied to the animal later by carry().
    gait.yaw = mount.yaw;
    ahead = mount.ahead();
    report.move = ahead;
  }
  report.source = CommanderDisplacementSource::Ride;
  // However it slides along what it meets, it runs the way it faces.
  float const pace = QVector3D::dotProduct(velocity, ahead);
  velocity = ahead * pace;
  auto const foot_offset = ahead * (mount.build().saddle_behind * mount.scale);
  (void)settle_feet(body, from, ground, lift, dt, foot_offset);
  auto const now = Riding::carry(world,
                                 mount,
                                 position_of(body.transform),
                                 gait,
                                 feet_height(&data, body.transform) - lift);
  motion.jump_active = CommanderLocomotion::airborne(body);
  int const men = motion.jump_active
                      ? 0
                      : Game::Systems::Combat::run_down(world, body.entity, now, pace);
  if (men > 0) {
    auto const under = static_cast<float>(men);
    velocity -= ahead * (under * mount.build().pace_per_man);
    m_camera_push -= ahead * (under * k_jolt);
    m_abilities.reset();
  }
  if (mount.build().astride) {
    motion.saddle_yaw = gait.yaw;
  }
  m_locomotion.commit_motion(report, motion.forward_axis, motion.right_axis, dt);
}

} // namespace Game::Commander
