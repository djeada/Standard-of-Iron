#include "rigid_bodies.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "animation/death_pose_manifest.h"
#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/render_effects_frame.h"
#include "game/units/rigid_body.h"
#include "game/util/planar_math.h"
#include "game/util/planar_vector.h"

namespace Game::Systems {

namespace {

constexpr float k_query_padding = 3.4F;
constexpr float k_skin = 0.015F;
constexpr int k_depenetration_passes = 4;
// Walking straight into a face leaves no motion along it to slide with; below
// this share of the step the body slips round the nearer end of the face at
// this share of its speed, as a person steps round a cart in his way.
constexpr float k_head_on_tangent_share = 0.2F;
constexpr float k_head_on_slip_share = 0.75F;

auto place_of(const Engine::Core::TransformComponent& transform) -> PlanarPoint {
  return {.x = transform.position.x, .z = transform.position.z};
}

// Fraction of start->end at which a body of `radius` enters this one below its top, or
// 1 when it never does.
auto entry_fraction(const SolidBody& body,
                    const QVector3D& start,
                    const QVector3D& end,
                    float radius) -> float {
  auto const& ground = body.ground;
  QVector3D const delta = end - start;
  PlanarPoint const origin = ground.local(on_the_ground(start));
  PlanarPoint const step = ground.into_body(delta.x(), delta.z());
  auto const span = segment_box_span(origin.x,
                                     origin.z,
                                     step.x,
                                     step.z,
                                     ground.half_x + radius,
                                     ground.half_z + radius);
  auto const met =
      span ? between_heights(
                 *span, start.y(), delta.y(), Mass::k_to_its_foot, body.top_y)
           : std::nullopt;
  return met ? met->enter : 1.0F;
}

auto body_at(const Game::Units::RigidBodyShape& shape,
             const Engine::Core::TransformComponent& transform,
             float scale) -> SolidBody {
  float const yaw = transform.rotation.y;
  return {.ground = box_facing(place_of(transform) + (direction_from_yaw_degrees(yaw) *
                                                      (shape.center_ahead * scale)),
                               yaw,
                               shape.half_width * scale,
                               shape.half_length * scale),
          .top_y = transform.position.y + (shape.height * scale)};
}

// A wagon is measured in metres, an engine in the scale it is drawn at.
auto standing_body(const Engine::Core::UnitComponent& unit,
                   const Engine::Core::TransformComponent& transform)
    -> std::optional<SolidBody> {
  if (auto const wagon = Game::Units::rigid_body_shape(unit.spawn_type)) {
    return body_at(*wagon, transform, 1.0F);
  }
  if (auto const engine = Game::Units::engine_body_shape(unit.spawn_type)) {
    return body_at(*engine, transform, transform.scale.x);
  }
  return std::nullopt;
}

// A horse that waits in its place. One that runs or has a man on it makes way itself.
auto standing_horse(const Engine::Core::World& world,
                    Engine::Core::EntityID id) -> std::optional<SolidBody> {
  auto const* saddled = world.try_get<Engine::Core::SaddleHorseComponent>(id);
  auto const horse = saddled != nullptr && saddled->pace <= 0.0F
                         ? Engine::Core::mount_at(world.registry(), id)
                         : std::nullopt;
  auto const* ride = world.try_get<Engine::Core::CommanderRideComponent>(
      Engine::Core::rider_of(world.registry(), id));
  if (!horse ||
      (ride != nullptr &&
       ride->stage != Engine::Core::CommanderRideComponent::Stage::WalkingUp)) {
    return std::nullopt;
  }
  return SolidBody{.ground = box_facing(on_the_ground(horse->stands),
                                        horse->yaw,
                                        horse->half_width(),
                                        horse->half_length()),
                   .top_y = horse->stands.y() +
                            (horse->build().saddle_height * horse->scale)};
}

// An elephant's carcass, from the moment it tips until it starts to sink. The box
// grows as the body comes down, so a man beneath it is shoved clear.
auto fallen_body(const Engine::Core::UnitComponent& unit,
                 const Engine::Core::TransformComponent& transform,
                 const Engine::Core::DeathAnimationComponent& death)
    -> std::optional<SolidBody> {
  using Engine::Core::DeathSequenceState;
  auto const shape = Game::Units::fallen_body_shape(unit.spawn_type);
  float const down = death.state == DeathSequenceState::Dying
                         ? Animation::elephant_collapse_share(
                               death.state_time / std::max(0.01F, death.state_duration))
                         : 1.0F;
  if (!shape || down <= 0.0F || death.state == DeathSequenceState::Sinking) {
    return std::nullopt;
  }
  float const scale = transform.scale.x;
  auto const heading = direction_from_yaw_degrees(transform.rotation.y);
  PlanarPoint const beside{.x = heading.z, .z = -heading.x};
  return SolidBody{.ground = box_facing(place_of(transform) +
                                            (heading * (shape->ahead * scale)) +
                                            (beside * (shape->aside * scale)),
                                        transform.rotation.y,
                                        shape->half_width * scale * down,
                                        shape->half_length * scale * down),
                   .top_y = transform.position.y + (shape->height * scale)};
}

// The boulders stacked over a ramp, as they are drawn: up to three abreast and
// the rest on top of them. Gone once they have been sent down.
auto boulder_stack(const RockfallCacheView& stack) -> SolidBody {
  constexpr int k_abreast = 3;
  constexpr float k_spacing = 1.9F;
  int const bottom = std::min(stack.boulders_left, k_abreast);
  float const r = stack.boulder_radius;
  return {.ground = box_facing(
              on_the_ground(stack.position),
              on_the_ground(stack.downhill),
              r * ((k_spacing * 0.5F * static_cast<float>(bottom - 1)) + 1.0F),
              r * 1.1F),
          .top_y = stack.position.y() +
                   (r * (stack.boulders_left > k_abreast ? 3.2F : 1.8F))};
}

// What this one puts in the way: itself, or its carcass.
void add_bodies_of(const Engine::Core::World& world,
                   Engine::Core::EntityID id,
                   std::vector<SolidBody>& bodies) {
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  auto const* transform = world.try_get<Engine::Core::TransformComponent>(id);
  if (unit == nullptr || transform == nullptr) {
    return;
  }
  bool const alive =
      unit->health > 0 && !world.has<Engine::Core::PendingRemovalComponent>(id);
  auto const* death = world.try_get<Engine::Core::DeathAnimationComponent>(id);
  auto const body = alive              ? standing_body(*unit, *transform)
                    : death != nullptr ? fallen_body(*unit, *transform, *death)
                                       : std::nullopt;
  if (body) {
    bodies.push_back(*body);
  }
}

} // namespace

auto solid_bodies_near(const Engine::Core::World* world,
                       const QVector3D& start,
                       const QVector3D& end,
                       float radius,
                       Engine::Core::EntityID ignore) -> std::vector<SolidBody> {
  std::vector<SolidBody> bodies;
  if (world == nullptr) {
    return bodies;
  }
  PlanarPoint const from = on_the_ground(start);
  PlanarPoint const way = on_the_ground(end) - from;
  PlanarPoint const middle = from + (way * 0.5F);
  float const reach = (planar_length(way) * 0.5F) + k_query_padding + radius;
  world->spatial_index().for_each_in_radius(
      middle.x,
      middle.z,
      reach,
      [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (entry.id != ignore) {
          add_bodies_of(*world, entry.id, bodies);
        }
      });
  for (auto const id : world->entities_with<Engine::Core::SaddleHorseComponent>()) {
    auto const horse = standing_horse(*world, id);
    if (horse && horse->ground.distance_to(middle) <= reach) {
      bodies.push_back(*horse);
    }
  }
  for (auto const& stack : world->render_effects_frame().rockfall_caches) {
    if (planar_length(on_the_ground(stack.position) - middle) <= reach) {
      bodies.push_back(boulder_stack(stack));
    }
  }
  return bodies;
}

auto standing_grounds(const Engine::Core::World& world) -> std::vector<TurnedBox> {
  std::vector<TurnedBox> grounds;
  for (auto [id, unit, transform] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    auto const wagon = Game::Units::rigid_body_shape(unit.spawn_type);
    if (wagon && unit.health > 0 &&
        !world.has<Engine::Core::PendingRemovalComponent>(id)) {
      grounds.push_back(body_at(*wagon, transform, 1.0F).ground);
    }
  }
  for (auto const id : world.entities_with<Engine::Core::SaddleHorseComponent>()) {
    if (auto const horse = standing_horse(world, id)) {
      grounds.push_back(horse->ground);
    }
  }
  return grounds;
}

auto rigid_body_clear_fraction(const std::vector<SolidBody>& bodies,
                               const QVector3D& start,
                               const QVector3D& end,
                               float radius) -> float {
  float clear = 1.0F;
  for (auto const& body : bodies) {
    clear = std::min(clear, entry_fraction(body, start, end, radius));
  }
  return clear;
}

auto first_rigid_body_intersection_fraction(const Engine::Core::World* world,
                                            const QVector3D& start,
                                            const QVector3D& end,
                                            float radius,
                                            Engine::Core::EntityID ignore) -> float {
  return rigid_body_clear_fraction(
      solid_bodies_near(world, start, end, radius, ignore), start, end, radius);
}

namespace {

auto pushed_clear(const std::vector<SolidBody>& bodies,
                  const QVector3D& point,
                  float radius) -> QVector3D {
  QVector3D resolved = point;
  for (int pass = 0; pass < k_depenetration_passes; ++pass) {
    QVector3D const before = resolved;
    for (auto const& body : bodies) {
      if (resolved.y() <= body.top_y) {
        resolved += level(body.ground.way_out(on_the_ground(resolved), radius));
      }
    }
    if ((resolved - before).lengthSquared() <= 1.0e-8F) {
      break;
    }
  }
  return resolved;
}

} // namespace

auto depenetrate_rigid_bodies(const Engine::Core::World* world,
                              const QVector3D& point,
                              float radius) -> QVector3D {
  return pushed_clear(solid_bodies_near(world, point, point, radius), point, radius);
}

auto slide_along_rigid_bodies(const Engine::Core::World* world,
                              const QVector3D& from,
                              const QVector3D& to,
                              float radius) -> QVector3D {
  auto const bodies = solid_bodies_near(world, from, to, radius);
  // Touching a body costs him no motion along it: he is set clear of it first
  // and takes his step from there.
  QVector3D const start = pushed_clear(bodies, from, radius + k_skin);
  QVector3D const motion = to - from;
  float const distance = planar_length(on_the_ground(motion));
  if (distance <= 1.0e-5F) {
    return start;
  }
  QVector3D const goal = start + motion;

  float hit = 1.0F;
  const TurnedBox* met = nullptr;
  for (auto const& body : bodies) {
    float const entry = entry_fraction(body, start, goal, radius);
    if (entry < hit) {
      hit = entry;
      met = &body.ground;
    }
  }
  if (met == nullptr) {
    return goal;
  }

  PlanarPoint const contact = met->local(on_the_ground(start + (motion * hit)));
  bool const on_side = std::abs(std::abs(contact.x) - met->half_x - radius) <=
                       std::abs(std::abs(contact.z) - met->half_z - radius);
  // Along the face, towards its nearer end.
  float const end = std::copysign(1.0F, on_side ? contact.z : contact.x);
  QVector3D const face =
      level(on_side ? met->out_of_body(0.0F, end) : met->out_of_body(end, 0.0F));
  QVector3D along_face = face * QVector3D::dotProduct(motion, face);
  along_face.setY(motion.y());
  if (along_face.length() < distance * k_head_on_tangent_share) {
    along_face = face * (distance * k_head_on_slip_share);
  }
  QVector3D const near = start + motion * std::max(0.0F, hit - (k_skin / distance));
  QVector3D const along = near + (along_face * (1.0F - hit));
  return rigid_body_clear_fraction(bodies, near, along, radius) >= 1.0F ? along : near;
}

} // namespace Game::Systems
