#include "app/commander/commander_presentation.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "app/audio/city_soundscape.h"
#include "game/audio/audio_cues.h"
#include "game/commander/commander_motor.h"
#include "game/core/commander_climb.h"
#include "game/core/commander_ride.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"

namespace App::Core {

namespace {

struct EngagementFraming {
  Engine::Core::FightContext fight_context{Engine::Core::FightContext::None};
  float threat_side_bias{0.0F};
};

auto read_engagement(const Engine::Core::Entity& commander) -> EngagementFraming {
  EngagementFraming framing;
  auto const* engagement =
      commander.get_component<Engine::Core::RpgEngagementComponent>();
  if (engagement == nullptr) {
    return framing;
  }
  framing.fight_context = engagement->fight_context;

  constexpr float k_bias_dead_zone_degrees = 20.0F;
  constexpr float k_bias_full_degrees = 60.0F;
  float pressure_bias = 0.0F;
  for (auto const& slot : engagement->engagement_slots) {
    if (!slot.pressing) {
      continue;
    }
    float const off_axis =
        std::clamp((std::abs(slot.signed_angle_degrees) - k_bias_dead_zone_degrees) /
                       (k_bias_full_degrees - k_bias_dead_zone_degrees),
                   0.0F,
                   1.0F);
    pressure_bias += slot.signed_angle_degrees < 0.0F ? off_axis : -off_axis;
  }
  if (framing.fight_context == Engine::Core::FightContext::Skirmish) {
    framing.threat_side_bias = std::clamp(pressure_bias, -1.0F, 1.0F);
  }
  return framing;
}

void read_bow_stance(const Engine::Core::Entity& commander,
                     CommanderCameraInputs& inputs) {
  auto const* aim_state =
      commander.get_component<Engine::Core::RpgCommanderAimComponent>();
  auto const* bow_action =
      commander.get_component<Engine::Core::RpgCommanderActionComponent>();
  inputs.bow_ready =
      aim_state != nullptr && aim_state->stance == Engine::Core::FpvWeaponStance::Bow;
  inputs.aiming_bow =
      inputs.bow_ready && (aim_state->is_drawing() ||
                           (bow_action != nullptr && bow_action->action_running));
  // Seen from behind, a man has his sword on the left and draws a bow on the right.
  inputs.weapon_side = inputs.bow_ready ? 1.0F : -1.0F;
}

auto crowd_density(Engine::Core::World& world,
                   Engine::Core::EntityID commander_id,
                   const QVector3D& centre) -> float {
  constexpr float k_crowd_radius = 3.5F;
  constexpr float k_unit_reach = 18.0F;
  constexpr float k_crowded_bodies = 9.0F;
  int bodies = 0;
  world.spatial_index().for_each_in_radius(
      centre.x(),
      centre.z(),
      k_unit_reach,
      [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        if (entry.id == commander_id ||
            world.has<Engine::Core::BuildingComponent>(entry.id)) {
          return;
        }
        auto const* unit = world.try_get<Engine::Core::UnitComponent>(entry.id);
        if (unit == nullptr || unit->health <= 0) {
          return;
        }
        auto* candidate = world.get_entity(entry.id);
        if (candidate == nullptr) {
          return;
        }
        for (auto const& soldier :
             Game::Systems::RpgCombat::live_soldier_targets(*candidate)) {
          float const dx = soldier.position.x() - centre.x();
          float const dz = soldier.position.z() - centre.z();
          if ((dx * dx) + (dz * dz) <= k_crowd_radius * k_crowd_radius) {
            ++bodies;
          }
        }
      });
  return std::clamp(static_cast<float>(bodies) / k_crowded_bodies, 0.0F, 1.0F);
}

} // namespace

namespace {

// From the moment he goes to get on, so that it is steady by the time it carries him.
auto yaw_of_his_animal(const Engine::Core::Entity& commander) -> std::optional<float> {
  auto const* ride = commander.get_component<Engine::Core::CommanderRideComponent>();
  auto const mount = ride != nullptr && commander.registry() != nullptr
                         ? Engine::Core::mount_at(*commander.registry(), ride->mount)
                         : std::nullopt;
  return mount ? std::optional(mount->yaw) : std::nullopt;
}

// A rendered frame can be up to a tick ahead of the motor. Never predict
// through a wall, or below the surface reached during a landing.
void constrain_presented_step(
    const Engine::Core::Entity& commander,
    const Engine::Core::CommanderPresentationSampleComponent& sample,
    float scale,
    Engine::Core::PresentationPose& pose) {
  namespace Ground = Game::Systems::LedGround;
  using Ride = Engine::Core::CommanderRideComponent;
  using Game::Commander::LongBody;
  auto const* ride = commander.get_component<Ride>();
  if (sample.snap || pose.alpha == 1.0F ||
      commander.get_component<Engine::Core::CommanderClimbComponent>() != nullptr ||
      (ride && (ride->stage == Ride::Stage::GettingOn ||
                ride->stage == Ride::Stage::GettingOff))) {
    return;
  }
  auto const mount = Engine::Core::mount_under(commander);
  float const lift = mount ? mount->lift(scale) : 0.0F;
  float const radius = mount ? std::max(Ground::k_body_radius, mount->half_width())
                             : Ground::k_body_radius;
  QVector3D const from(sample.position.x, sample.feet - lift, sample.position.z);
  QVector3D const to(pose.position.x, pose.feet - lift, pose.position.z);
  auto const body = mount ? LongBody::facing(*mount, pose.mount_yaw) : LongBody{};
  auto const center = to + (body.nose + body.croup) * 0.5F;
  auto const contact = Ground::contact(center.x(), center.z(), radius, to.y(), lift);
  auto const clear = [&] {
    if (!mount) {
      return !pose.extrapolated ||
             Ground::clears_buildings(from, to, radius, from.y(), lift);
    }
    for (auto const& end : {to + body.nose, to + body.croup}) {
      if (Ground::contact(end.x(), end.z(), radius, to.y(), lift).depth >
          Game::Commander::k_contact_skin) {
        return false;
      }
    }
    return body.clears_from(LongBody::facing(*mount, sample.mount_yaw),
                            from,
                            to,
                            {.radius = radius, .feet = from.y(), .rider_lift = lift});
  };
  if (contact.depth > Game::Commander::k_contact_skin ||
      contact.support > to.y() + Ground::k_step_height || !clear()) {
    pose = Engine::Core::resolve_presentation_pose(sample, sample.tick_seconds);
    return;
  }
  pose.feet = std::max(pose.feet, contact.support + lift);
}

} // namespace

void CommanderPresentation::publish_sample(
    Engine::Core::Entity& commander,
    const Engine::Core::TransformComponent& transform,
    float dt) {
  auto* sample = Engine::Core::get_or_add_component<
      Engine::Core::CommanderPresentationSampleComponent>(&commander);
  if (sample == nullptr) {
    return;
  }

  auto const* data = commander.get_component<Engine::Core::CommanderComponent>();
  float const feet =
      transform.position.y + (data != nullptr ? data->jump_height_offset : 0.0F);
  float const mount_yaw = yaw_of_his_animal(commander).value_or(transform.rotation.y);
  auto const previous = sample->position;
  float const step_x = transform.position.x - previous.x;
  float const step_z = transform.position.z - previous.z;
  bool const teleported =
      !sample->valid || ((step_x * step_x) + (step_z * step_z)) >
                            (Engine::Core::k_presentation_teleport_threshold *
                             Engine::Core::k_presentation_teleport_threshold);

  sample->previous_position = sample->valid ? previous : transform.position;
  sample->previous_yaw = sample->valid ? sample->yaw : transform.rotation.y;
  sample->previous_mount_yaw = sample->valid ? sample->mount_yaw : mount_yaw;
  sample->previous_feet = sample->valid ? sample->feet : feet;
  sample->position = transform.position;
  sample->yaw = transform.rotation.y;
  sample->mount_yaw = mount_yaw;
  sample->feet = feet;
  sample->tick_seconds = dt;
  sample->snap = teleported || m_snap_requested;
  sample->valid = true;
  sample->presented_valid = false;
  ++sample->tick_sequence;
  m_snap_requested = false;
}

auto CommanderPresentation::advance_pose(
    Engine::Core::Entity& commander,
    const Engine::Core::TransformComponent& transform,
    float dt) -> Engine::Core::PresentationPose {
  auto* sample =
      commander.get_component<Engine::Core::CommanderPresentationSampleComponent>();
  if (sample == nullptr || !sample->valid) {
    m_pose.position = transform.position;
    m_pose.yaw = transform.rotation.y;
    m_pose.mount_yaw = transform.rotation.y;
    auto const* data = commander.get_component<Engine::Core::CommanderComponent>();
    m_pose.lift = data != nullptr ? data->jump_height_offset : 0.0F;
    m_pose.feet = transform.position.y + m_pose.lift;
    m_pose.alpha = 1.0F;
    m_pose.extrapolated = false;
    m_pose_valid = true;
    return m_pose;
  }

  float const age = m_clock.advance(*sample, dt);
  m_pose = Engine::Core::resolve_presentation_pose(*sample, age);
  constrain_presented_step(commander, *sample, transform.scale.y, m_pose);
  // The body is drawn on the ground it stands over. Between two ticks that
  // ground is not halfway between theirs, so the lift is measured from it here.
  float const ground =
      Game::Systems::LedGround::surface_height(m_pose.position.x, m_pose.position.z);
  m_pose.feet = std::max(m_pose.feet, ground);
  m_pose.lift = m_pose.feet - ground;
  m_pose_valid = true;
  sample->presented_position = m_pose.position;
  sample->presented_yaw = m_pose.yaw;
  sample->presented_mount_yaw = m_pose.mount_yaw;
  sample->presented_valid = true;
  return m_pose;
}

void CommanderPresentation::snap() {
  m_snap_requested = true;
  m_pose_valid = false;
  m_clock.reset();
}

namespace {

// The lens draws back while he still gets on, and in again while he gets off.
auto carried_by(const Engine::Core::Entity& commander)
    -> std::optional<Engine::Core::MountKind> {
  using Ride = Engine::Core::CommanderRideComponent;
  auto const* ride = commander.get_component<Ride>();
  bool const carried = ride != nullptr && (ride->stage == Ride::Stage::GettingOn ||
                                           ride->stage == Ride::Stage::Riding);
  auto const mount = carried && commander.registry() != nullptr
                         ? Engine::Core::mount_at(*commander.registry(), ride->mount)
                         : std::nullopt;
  return mount ? std::optional(mount->kind) : std::nullopt;
}

} // namespace

void complete_camera_inputs(Engine::Core::World& world,
                            Engine::Core::Entity& commander,
                            const Engine::Core::PresentationPose& pose,
                            CommanderCameraInputs& inputs) {
  inputs.commander_position = QVector3D(pose.position.x, pose.feet, pose.position.z);
  if (auto const* body = commander.get_component<Engine::Core::TransformComponent>()) {
    inputs.commander_scale = std::max(0.05F, body->scale.y);
  }
  read_bow_stance(commander, inputs);
  if (auto const* data = commander.get_component<Engine::Core::CommanderComponent>()) {
    inputs.airborne = data->jump_active;
    inputs.close_camera_mode = data->close_camera_mode;
  }
  inputs.mount = carried_by(commander);
  // He is over what is no higher than his chest before the lens could follow.
  constexpr float k_worth_following = 1.3F;
  auto const* climb = commander.get_component<Engine::Core::CommanderClimbComponent>();
  if (climb != nullptr && !inputs.mount &&
      climb->lip.y() - climb->from.y() > k_worth_following) {
    inputs.wall_ahead = climb->inward();
  }

  auto const* targets =
      commander.get_component<Engine::Core::RpgCommanderTargetComponent>();
  auto const* locked = inputs.lock_target_position && targets != nullptr
                           ? world.try_get<Engine::Core::TransformComponent>(
                                 targets->explicit_lock_target_id)
                           : nullptr;
  if (locked != nullptr) {
    inputs.lock_target_scale = std::max(0.05F, locked->scale.y);
  }
  auto const framing = read_engagement(commander);
  inputs.fight_context = framing.fight_context;
  inputs.threat_side_bias = framing.threat_side_bias;
  inputs.crowd_density =
      crowd_density(world, commander.get_id(), inputs.commander_position);
  auto& session = Game::Session::session_for(world);
  inputs.terrain = &session.terrain();
  inputs.buildings = &session.building_collision();
  inputs.shut_gates = Game::Systems::GateService::blockers();
  inputs.world = &world;
}

namespace {

auto surface_underfoot(const Engine::Core::World& world,
                       Engine::Core::EntityID commander_id)
    -> Game::Audio::FootstepSurface {
  using Surface = Game::Audio::FootstepSurface;
  const auto* terrain =
      world.try_get<Engine::Core::TerrainContextComponent>(commander_id);
  if (terrain != nullptr && terrain->is_on_bridge) {
    return Surface::Stone;
  }
  const auto* transform = world.try_get<Engine::Core::TransformComponent>(commander_id);
  return transform != nullptr ? Game::Audio::CitySoundscape::classify_footstep_surface(
                                    world, transform->position.x, transform->position.z)
                              : Surface::Grass;
}

auto footstep_cue(Game::Audio::FootstepSurface surface, bool running) -> const char* {
  using Surface = Game::Audio::FootstepSurface;
  switch (surface) {
  case Surface::StoneInterior:
    return Game::Audio::Cue::k_move_footstep_stone_interior;
  case Surface::Stone:
    return Game::Audio::Cue::k_move_footstep_hard;
  case Surface::Gravel:
    return Game::Audio::Cue::k_move_footstep_gravel;
  case Surface::Grass:
    break;
  }
  return running ? Game::Audio::Cue::k_move_footstep_run
                 : Game::Audio::Cue::k_move_footstep;
}

} // namespace

void play_footstep(const Engine::Core::World& world,
                   Engine::Core::EntityID commander_id,
                   bool running) {
  constexpr float k_running_step_volume = 1.35F;
  Game::Audio::play_cue(footstep_cue(surface_underfoot(world, commander_id), running),
                        running ? k_running_step_volume : 1.0F);
}

void play_hoof(const Engine::Core::World& world,
               Engine::Core::EntityID commander_id,
               Engine::Core::MountKind kind,
               float speed) {
  constexpr float k_softly = 0.65F;
  constexpr float k_flat_out = 8.0F;
  bool const paved =
      surface_underfoot(world, commander_id) != Game::Audio::FootstepSurface::Grass;
  auto const* cue = kind == Engine::Core::MountKind::Elephant
                        ? Game::Audio::Cue::k_move_elephant_step
                    : paved ? Game::Audio::Cue::k_move_hoof_hard
                            : Game::Audio::Cue::k_move_hoof;
  Game::Audio::play_cue(
      cue, std::lerp(k_softly, 1.0F, std::clamp(speed / k_flat_out, 0.0F, 1.0F)));
}

void play_oars(float speed) {
  constexpr float k_softly = 0.6F;
  constexpr float k_flat_out = 5.0F;
  Game::Audio::play_cue(
      Game::Audio::Cue::k_move_oar_stroke,
      std::lerp(k_softly, 1.0F, std::clamp(speed / k_flat_out, 0.0F, 1.0F)));
}

} // namespace App::Core
