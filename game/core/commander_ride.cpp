#include "commander_ride.h"

#include <algorithm>
#include <cmath>

#include "animation/rig/mounted_seat.h"
#include "animation/traversal_manifest.h"
#include "component.h"
#include "entity.h"
#include "game/units/rigid_body.h"
#include "game/util/planar_math.h"
#include "registry.h"
#include "vessel.h"

namespace Engine::Core {
namespace {

namespace Seat = Animation::Rig::MountedSeat;
using Animation::traversal_path;
using Animation::TraversalMove;
using Ride = CommanderRideComponent;

constexpr MountBuild k_horse{.pace = 4.4F,
                             .full_pace = 8.8F,
                             .acceleration = 6.0F,
                             .braking = 9.0F,
                             .turn_standing = 200.0F,
                             .turn_running = 92.0F,
                             .jump_speed = 3.4F,
                             .tramples_from = 5.5F,
                             .pace_per_man = 1.6F,
                             .throws = 0.45F,
                             .weight_damage = 45,
                             .half_width = 0.36F,
                             .half_length = 0.95F,
                             .astride = true,
                             .saddle_height = Seat::position.y(),
                             .saddle_behind = -Seat::position.z()};

// He stands in its howdah.
constexpr auto k_elephant_frame =
    Game::Units::standing_frame(Game::Units::SpawnType::Elephant);
constexpr MountBuild k_elephant{.pace = 2.6F,
                                .full_pace = 5.4F,
                                .acceleration = 1.8F,
                                .braking = 3.2F,
                                .turn_standing = 62.0F,
                                .turn_running = 38.0F,
                                .tramples_from = 1.6F,
                                .pace_per_man = 0.7F,
                                .throws = 1.0F,
                                .weight_damage = 105,
                                .half_width = k_elephant_frame->half_width,
                                .half_length = k_elephant_frame->half_length,
                                .saddle_height = 1.83F,
                                .saddle_behind = 0.0875F,
                                .rail_height = 2.10F,
                                .rail_aside = 0.30F};

namespace Vessels = Game::Visuals::Vessels;

// Heavier than anything on four legs and slow to answer the helm.
auto boat_build() -> MountBuild {
  auto const hull = Vessels::lines_of(Vessels::Kind::Boat);
  return {.pace = 3.2F,
          .full_pace = 5.2F,
          .acceleration = 1.5F,
          .braking = 1.2F,
          .turn_standing = 58.0F,
          .turn_running = 42.0F,
          .half_width = hull.half_beam,
          .half_length = hull.half_length,
          .saddle_height = Vessels::helm_floor(),
          .saddle_behind = -Vessels::k_helm,
          .afloat = true};
}

constexpr float k_getting_on_seconds = 0.90F;
constexpr float k_getting_off_seconds = 0.70F;

auto kind_of(const Registry& registry, EntityID animal) -> std::optional<MountKind> {
  if (auto const* horse = registry.try_get<SaddleHorseComponent>(animal)) {
    return horse->health > 0 ? std::optional(MountKind::Horse) : std::nullopt;
  }
  if (auto const* vessel = registry.try_get<VesselComponent>(animal)) {
    // A ship has a crew and a master of its own.
    return vessel->kind == Vessels::Kind::Boat ? std::optional(MountKind::Boat)
                                               : std::nullopt;
  }
  auto const* unit = registry.try_get<UnitComponent>(animal);
  bool const elephant = unit != nullptr && unit->health > 0 &&
                        unit->spawn_type == Game::Units::SpawnType::Elephant;
  return elephant ? std::optional(MountKind::Elephant) : std::nullopt;
}

} // namespace

auto mount_build(MountKind kind) -> const MountBuild& {
  static MountBuild const k_boat = boat_build();
  switch (kind) {
  case MountKind::Elephant:
    return k_elephant;
  case MountKind::Boat:
    return k_boat;
  case MountKind::Horse:
    break;
  }
  return k_horse;
}

auto MountBuild::runs_at(float speed) const -> bool {
  constexpr float k_breaks_into_it = 0.3F;
  return speed > std::lerp(pace, full_pace, k_breaks_into_it);
}

auto Mount::lift(float man) const -> float {
  auto const& animal = build();
  float const hips = animal.astride ? Seat::standing_hips_y : 0.0F;
  return (animal.saddle_height * scale) - (hips * man);
}

auto Mount::ahead() const -> QVector3D {
  auto const way = Game::Systems::direction_from_yaw_degrees(yaw);
  return {way.x, 0.0F, way.z};
}

auto Mount::aside() const -> QVector3D {
  auto const way = ahead();
  return {way.z(), 0.0F, -way.x()};
}

auto Mount::flank_of(const QVector3D& spot) const -> float {
  constexpr float k_clearly = 0.05F;
  return QVector3D::dotProduct(spot - stands, aside()) > k_clearly ? 1.0F : -1.0F;
}

auto Mount::under_saddle() const -> QVector3D {
  return stands - (ahead() * (build().saddle_behind * scale));
}

auto Mount::stands_under(const QVector3D& rider) const -> QVector3D {
  return rider + (ahead() * (build().saddle_behind * scale));
}

auto mount_at(const Registry& registry, EntityID animal) -> std::optional<Mount> {
  auto const kind = kind_of(registry, animal);
  auto const* body = registry.try_get<TransformComponent>(animal);
  if (!kind || body == nullptr || registry.has<PendingRemovalComponent>(animal)) {
    return std::nullopt;
  }
  return Mount{.id = animal,
               .kind = *kind,
               .scale = body->scale.x,
               .stands = {body->position.x, body->position.y, body->position.z},
               .yaw = body->rotation.y};
}

auto mount_health(const Registry& registry, EntityID animal) -> float {
  auto const share = [](int left, int whole) {
    return whole > 0 ? std::clamp(static_cast<float>(left) / static_cast<float>(whole),
                                  0.0F,
                                  1.0F)
                     : 0.0F;
  };
  if (auto const* horse = registry.try_get<SaddleHorseComponent>(animal)) {
    return share(horse->health, SaddleHorseComponent::k_health);
  }
  if (registry.has<VesselComponent>(animal)) {
    return 1.0F;
  }
  auto const* unit = registry.try_get<UnitComponent>(animal);
  return unit != nullptr ? share(unit->health, unit->max_health) : 0.0F;
}

auto has_room_for(const CommanderAbility& ability,
                  const std::optional<Mount>& mount) -> bool {
  return !mount ||
         (mount->build().astride ? ability.in_the_saddle : ability.in_the_howdah);
}

auto mount_under(const Registry& registry, EntityID rider) -> std::optional<Mount> {
  auto const* ride = registry.try_get<Ride>(rider);
  return ride != nullptr && ride->stage == Ride::Stage::Riding
             ? mount_at(registry, ride->mount)
             : std::nullopt;
}

auto mount_under(const Entity& rider) -> std::optional<Mount> {
  auto const* registry = rider.registry();
  return registry != nullptr ? mount_under(*registry, rider.get_id()) : std::nullopt;
}

auto rider_lift(const Registry& registry, EntityID rider) -> float {
  auto const mount = mount_under(registry, rider);
  auto const* man = registry.try_get<TransformComponent>(rider);
  return mount && man != nullptr ? mount->lift(man->scale.y) : 0.0F;
}

auto rider_of(const Registry& registry, EntityID animal) -> EntityID {
  for (EntityID const rider : registry.entities_with<Ride>()) {
    if (registry.try_get<Ride>(rider)->mount == animal) {
      return rider;
    }
  }
  return 0;
}

auto leader_of(const Registry& registry, EntityID body) -> const CommanderComponent* {
  auto const rider = rider_of(registry, body);
  auto const* leader = registry.try_get<CommanderComponent>(rider != 0 ? rider : body);
  return leader != nullptr && leader->fpv_controlled ? leader : nullptr;
}

auto is_on_horseback(const Registry& registry, EntityID id) -> bool {
  auto const* unit = registry.try_get<UnitComponent>(id);
  if (unit != nullptr && Game::Units::is_cavalry(unit->spawn_type)) {
    return true;
  }
  auto const mount = mount_under(registry, id);
  return mount && mount->kind == MountKind::Horse;
}

auto is_on_horseback(const Entity& body) -> bool {
  auto const* registry = body.registry();
  return registry != nullptr && is_on_horseback(*registry, body.get_id());
}

auto swing_moment(const CommanderRideComponent& ride,
                  const Mount& horse) -> SwingMoment {
  bool const off = ride.stage == Ride::Stage::GettingOff;
  float const seconds = off ? k_getting_off_seconds : k_getting_on_seconds;
  float const done = std::clamp(ride.elapsed / seconds, 0.0F, 1.0F);
  auto const move = horse.flank_of(ride.ground) > 0.0F ? TraversalMove::MountRight
                                                       : TraversalMove::MountLeft;
  float const phase = off ? 1.0F - done : done;
  auto const from = traversal_path(move, 0.0F);
  auto const at = traversal_path(move, phase);
  return {.move = move,
          .phase = phase,
          .across = 1.0F - (at.x / from.x),
          .up = 1.0F - (at.y / from.y),
          .turned = Animation::traversal_turn(move, phase),
          .seconds_left = seconds * (1.0F - done)};
}

auto swing_of(const Registry& registry, EntityID rider) -> std::optional<SwingMoment> {
  auto const* ride = registry.try_get<Ride>(rider);
  if (ride == nullptr || (ride->stage != Ride::Stage::GettingOn &&
                          ride->stage != Ride::Stage::GettingOff)) {
    return std::nullopt;
  }
  auto const mount = mount_at(registry, ride->mount);
  return mount && mount->build().astride ? std::optional(swing_moment(*ride, *mount))
                                         : std::nullopt;
}

auto swing_reach(float man) -> float {
  return man * std::abs(traversal_path(TraversalMove::MountLeft, 0.0F).x);
}

} // namespace Engine::Core
