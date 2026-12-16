#include "app/commander/commander_presentation.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "app/audio/city_soundscape.h"
#include "game/audio/audio_cues.h"
#include "game/commander/commander_motor.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/combat_actions/commander_defense_timeline.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"

namespace App::Core {

namespace {

constexpr float k_footstep_min_bob_amplitude = 0.25F;
constexpr float k_footstep_bob_offset = 1.5F * std::numbers::pi_v<float>;

struct EngagementFraming {
  Engine::Core::FightContext fight_context{Engine::Core::FightContext::None};
  float threat_side_bias{0.0F};
  Engine::Core::EntityID nearest_pressing_id{0};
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
  float nearest_distance = 0.0F;
  for (auto const& slot : engagement->engagement_slots) {
    if (!slot.pressing) {
      continue;
    }

    if (framing.nearest_pressing_id == 0 || slot.distance < nearest_distance) {
      framing.nearest_pressing_id = slot.entity_id;
      nearest_distance = slot.distance;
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

auto is_aiming_bow(const Engine::Core::Entity& commander) -> bool {
  auto const* aim_state =
      commander.get_component<Engine::Core::RpgCommanderAimComponent>();
  auto const* bow_action =
      commander.get_component<Engine::Core::RpgCommanderActionComponent>();
  bool const bow_stance =
      aim_state != nullptr && aim_state->stance == Engine::Core::FpvWeaponStance::Bow;
  return aim_state != nullptr &&
         (aim_state->is_drawing() ||
          (bow_stance && bow_action != nullptr && bow_action->action_running));
}

auto soft_focus_position(Engine::Core::World& world,
                         Engine::Core::EntityID nearest_pressing_id)
    -> std::optional<QVector3D> {
  auto* front =
      nearest_pressing_id != 0 ? world.get_entity(nearest_pressing_id) : nullptr;
  if (front == nullptr) {
    return std::nullopt;
  }
  if (auto const sample = Game::Systems::RpgCombat::resolve_soldier_target(
          *front, Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot);
      sample.has_value()) {
    return sample->position;
  }
  return std::nullopt;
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

void CommanderPresentation::publish_sample(
    Engine::Core::Entity& commander,
    const Engine::Core::TransformComponent& transform,
    float dt) {
  auto* sample = Engine::Core::get_or_add_component<
      Engine::Core::CommanderPresentationSampleComponent>(&commander);
  if (sample == nullptr) {
    return;
  }

  auto const* registry = commander.registry();
  auto const* data =
      registry != nullptr
          ? registry->try_get<Engine::Core::CommanderComponent>(commander.get_id())
          : nullptr;
  float const feet =
      transform.position.y + (data != nullptr ? data->jump_height_offset : 0.0F);
  auto const previous = sample->position;
  float const step_x = transform.position.x - previous.x;
  float const step_z = transform.position.z - previous.z;
  bool const teleported =
      !sample->valid || ((step_x * step_x) + (step_z * step_z)) >
                            (Engine::Core::k_presentation_teleport_threshold *
                             Engine::Core::k_presentation_teleport_threshold);

  sample->previous_position = sample->valid ? previous : transform.position;
  sample->previous_yaw = sample->valid ? sample->yaw : transform.rotation.y;
  sample->previous_feet = sample->valid ? sample->feet : feet;
  sample->position = transform.position;
  sample->yaw = transform.rotation.y;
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
    m_pose.feet = transform.position.y;
    m_pose.lift = 0.0F;
    m_pose.alpha = 1.0F;
    m_pose.extrapolated = false;
    m_pose_valid = true;
    return m_pose;
  }

  float const age = m_clock.advance(*sample, dt);
  m_pose = Engine::Core::resolve_presentation_pose(*sample, age);
  // The body is drawn on the ground it stands over. Between two ticks that
  // ground is not halfway between theirs, so the lift is measured from it here.
  m_pose.lift = m_pose.feet - (Game::Commander::CommanderMotor::is_on_wall(commander)
                                   ? m_pose.position.y
                                   : Game::Systems::LedGround::surface_height(
                                         m_pose.position.x, m_pose.position.z));
  m_pose_valid = true;
  sample->presented_position = m_pose.position;
  sample->presented_yaw = m_pose.yaw;
  sample->presented_valid = true;
  return m_pose;
}

void CommanderPresentation::snap() {
  m_snap_requested = true;
  m_pose_valid = false;
  m_clock.reset();
}

auto build_camera_inputs(Engine::Core::World& world,
                         Engine::Core::Entity& commander,
                         const CameraFeed& feed,
                         const Engine::Core::PresentationPose& pose)
    -> CommanderCameraInputs {
  auto const framing = read_engagement(commander);

  CommanderCameraInputs inputs;
  inputs.dt = feed.dt;
  inputs.view_yaw_degrees = feed.view_yaw;
  inputs.view_pitch_degrees = feed.view_pitch;
  inputs.move_speed = feed.move_speed;
  inputs.run_held = feed.run_held;
  inputs.move_right_axis = feed.move_right_axis;
  inputs.aiming_bow = is_aiming_bow(commander);
  if (auto const* cmd = commander.get_component<Engine::Core::CommanderComponent>()) {
    inputs.airborne = cmd->jump_active;
    inputs.close_camera_mode = cmd->close_camera_mode;
  }
  inputs.lock_target_active = feed.lock_target_position.has_value();
  inputs.dodge_fov_kick = feed.dodge_fov_kick;
  inputs.dodge_rolling = feed.dodge_rolling;
  inputs.dodge_tilt_progress =
      1.0F -
      std::clamp(feed.dodge_timer / std::max(feed.dodge_span, 0.05F), 0.0F, 1.0F);
  inputs.dodge_direction = feed.dodge_direction;
  inputs.commander_position = QVector3D(pose.position.x, pose.feet, pose.position.z);
  inputs.lock_target_position = feed.lock_target_position;
  if (!feed.lock_target_position.has_value()) {
    inputs.soft_focus_position =
        soft_focus_position(world, framing.nearest_pressing_id);
  }
  inputs.fight_context = framing.fight_context;
  inputs.threat_side_bias = framing.threat_side_bias;
  inputs.crowd_density =
      crowd_density(world, commander.get_id(), inputs.commander_position);
  auto& camera_session = Game::Session::session_for(world);
  inputs.terrain = &camera_session.terrain();
  inputs.buildings = &camera_session.building_collision();
  inputs.shut_gates = Game::Systems::GateService::blockers();
  inputs.world = &world;
  return inputs;
}

void play_footstep_if_stride_landed(const CommanderCameraRig& rig,
                                    const Engine::Core::World& world,
                                    Engine::Core::EntityID commander_id,
                                    bool running,
                                    float previous_bob_phase) {
  if (rig.bob_amplitude() < k_footstep_min_bob_amplitude) {
    return;
  }

  const auto stride_index = [](float phase) {
    return static_cast<long long>(std::floor((phase - k_footstep_bob_offset) /
                                             (2.0F * std::numbers::pi_v<float>)));
  };
  if (stride_index(rig.bob_phase()) == stride_index(previous_bob_phase)) {
    return;
  }

  if (running) {
    Game::Audio::play_cue(Game::Audio::Cue::k_move_footstep_run);
    return;
  }

  const auto* terrain =
      world.try_get<Engine::Core::TerrainContextComponent>(commander_id);
  if (terrain != nullptr && terrain->is_on_bridge) {
    Game::Audio::play_cue(Game::Audio::Cue::k_move_footstep_hard);
    return;
  }

  if (const auto* transform =
          world.try_get<Engine::Core::TransformComponent>(commander_id)) {
    using Surface = Game::Audio::FootstepSurface;
    switch (Game::Audio::CitySoundscape::classify_footstep_surface(
        world, transform->position.x, transform->position.z)) {
    case Surface::StoneInterior:
      Game::Audio::play_cue(Game::Audio::Cue::k_move_footstep_stone_interior);
      return;
    case Surface::Stone:
      Game::Audio::play_cue(Game::Audio::Cue::k_move_footstep_hard);
      return;
    case Surface::Gravel:
      Game::Audio::play_cue(Game::Audio::Cue::k_move_footstep_gravel);
      return;
    case Surface::Grass:
      break;
    }
  }
  Game::Audio::play_cue(Game::Audio::Cue::k_move_footstep);
}

} // namespace App::Core
