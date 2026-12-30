#include "render/entity/rider_seats.h"

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <vector>

#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/vessel.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/util/planar_math.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/humanoid/rider_seat.h"
#include "render/creature/humanoid/runtime/formation_instance_layout.h"
#include "render/entity/nations/carthage/elephant_renderer.h"
#include "render/entity/saddle_horse_renderer.h"
#include "render/entity/vessel_renderer.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"

namespace Render::GL {
namespace {

using Engine::Core::EntityID;
using Engine::Core::Mount;
using Engine::Core::TransformComponent;
using Render::Creature::RiderSeatComponent;

// A rider as he is drawn at this moment, and the way his animal faces.
struct Shown {
  QVector3D position;
  float yaw{0.0F};
  float mount_yaw{0.0F};
};

auto shown(Engine::Core::World& world, EntityID rider, const Mount& mount) -> Shown {
  auto const root = Render::Entity::resolve_formation_root(
      world.get_entity(rider), *world.try_get<TransformComponent>(rider));
  auto const* sample =
      world.try_get<Engine::Core::CommanderPresentationSampleComponent>(rider);
  bool const between_ticks = sample != nullptr && sample->presented_valid;
  return {.position = root.position,
          .yaw = root.yaw,
          .mount_yaw = between_ticks ? sample->presented_mount_yaw : mount.yaw};
}

// The pose includes both the raised floor and any air under the hooves.
auto elevation(const Engine::Core::Registry& registry, EntityID rider) -> float {
  auto const* pose =
      registry.try_get<Engine::Core::CreaturePresentationComponent>(rider);
  auto const* commander = registry.try_get<Engine::Core::CommanderComponent>(rider);
  float const lift = pose != nullptr        ? pose->jump_height_offset
                     : commander != nullptr ? commander->jump_height_offset
                                            : 0.0F;
  return std::max(0.0F, lift - Engine::Core::rider_lift(registry, rider));
}

// Stands the animal under him and says how it is to be drawn there.
auto bring_under(TransformComponent& body,
                 Mount mount,
                 const Shown& rider,
                 float lift,
                 const Render::WorldView& view) -> QMatrix4x4 {
  mount.yaw = rider.mount_yaw;
  auto const stands = mount.stands_under(rider.position);
  // The lift was measured at the rider. The ground at the horse's centre
  // can be sloping below the level floor they are both standing on.
  auto const& terrain = view.terrain_or_empty();
  float const ground =
      terrain.resolve_surface_world_y(stands.x(), stands.z(), 0.0F, rider.position.y());
  float const support = lift > 0.0F
                            ? terrain.resolve_surface_world_y(
                                  rider.position.x(), rider.position.z(), lift, ground)
                            : ground;
  body.building_elevation = std::max(0.0F, support - ground);
  body.position = {stands.x(), ground + body.building_elevation, stands.z()};
  body.rotation.y = mount.yaw;

  QMatrix4x4 model;
  model.translate(body.position.x, body.position.y, body.position.z);
  model.rotate(body.rotation.y, 0.0F, 1.0F, 0.0F);
  model.scale(body.scale.x, body.scale.y, body.scale.z);
  return model;
}

auto saddle_of(const MountedAttachmentFrame& frame) -> QMatrix4x4 {
  QMatrix4x4 saddle;
  saddle.setColumn(0, QVector4D(frame.seat_right, 0.0F));
  saddle.setColumn(1, QVector4D(frame.seat_up, 0.0F));
  saddle.setColumn(2, QVector4D(frame.seat_forward, 0.0F));
  saddle.setColumn(3, QVector4D(frame.seat_position, 1.0F));
  return saddle;
}

// The same place and tilt without the size of the animal.
auto without_size(QMatrix4x4 frame) -> QMatrix4x4 {
  for (int const axis : {0, 1, 2}) {
    frame.setColumn(axis,
                    QVector4D(frame.column(axis).toVector3D().normalized(), 0.0F));
  }
  return frame;
}

auto seat_on_horse(const DrawContext& horse, const Shown& rider) -> RiderSeatComponent {
  constexpr float k_sits_easy = 2.5F;
  constexpr float k_rides_hard = 7.5F;
  auto const pose = pose_saddle_horse(horse);
  auto frame = compute_mount_frame(pose.profile);
  (void)apply_authored_horse_mount_pose(pose.motion, frame);
  auto const& gait = pose.going.gait;
  float const hard = (gait.speed - k_sits_easy) / (k_rides_hard - k_sits_easy);
  return {.astride = true,
          .frame = without_size(pose.world * saddle_of(frame)),
          .turn_degrees = Game::Systems::signed_yaw_delta(rider.mount_yaw, rider.yaw),
          .stride_phase = pose.motion.phase,
          .gallop = gait.is_airborne ? 1.0F : std::clamp(hard, 0.0F, 1.0F)};
}

auto seat_on(const Mount& mount,
             const DrawContext& under,
             const Shown& rider) -> RiderSeatComponent {
  switch (mount.kind) {
  case Engine::Core::MountKind::Elephant:
    return {.frame = Carthage::howdah_floor(under)};
  case Engine::Core::MountKind::Boat: {
    RiderSeatComponent helm;
    helm.frame.translate(vessel_helm(under));
    return helm;
  }
  case Engine::Core::MountKind::Horse:
    break;
  }
  return seat_on_horse(under, rider);
}

} // namespace

void seat_riders(Engine::Core::World& world,
                 const Render::WorldView& view,
                 float animation_time) {
  auto const& registry = world.registry();
  auto const ids_of = [](std::span<const EntityID> ids) {
    return std::vector<EntityID>(ids.begin(), ids.end());
  };
  for (auto const id : ids_of(registry.entities_with<RiderSeatComponent>())) {
    world.remove<RiderSeatComponent>(id);
  }
  for (auto const id :
       ids_of(registry.entities_with<Engine::Core::CommanderRideComponent>())) {
    auto const mount = Engine::Core::mount_under(registry, id);
    if (!mount) {
      continue;
    }
    auto const rider = shown(world, id, *mount);
    auto& carrier = *world.try_get<TransformComponent>(mount->id);
    auto const where_it_was = mount->stands;
    DrawContext under{
        .entity = world.get_entity(mount->id), .world = &world, .world_view = view};
    under.model = bring_under(carrier, *mount, rider, elevation(registry, id), view);
    under.animation_time = animation_time;
    if (auto* vessel = world.try_get<Engine::Core::VesselComponent>(mount->id)) {
      // Its oars go on between two ticks as well.
      vessel->rowed +=
          vessel->effort * QVector3D::dotProduct(
                               QVector3D(carrier.position.x, 0.0F, carrier.position.z) -
                                   QVector3D(where_it_was.x(), 0.0F, where_it_was.z()),
                               mount->ahead());
    }
    world.emplace<RiderSeatComponent>(id, seat_on(*mount, under, rider));
  }
}

} // namespace Render::GL
