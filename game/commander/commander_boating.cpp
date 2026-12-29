#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_defence.h"
#include "game/commander/commander_riding.h"
#include "game/commander/commander_runtime.h"
#include "game/commander/commander_traversal.h"
#include "game/core/component.h"
#include "game/core/fighter_cue.h"
#include "game/core/vessel.h"
#include "game/core/world.h"
#include "game/systems/building_roof.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/rigid_bodies.h"
#include "game/systems/vessel_system.h"
#include "game/util/box_walk.h"
#include "game/util/planar_math.h"

namespace Game::Commander {

namespace {

namespace LedGround = Game::Systems::LedGround;
using Riding::Mount;
using Riding::Ride;

// Over the side of a boat he gets in one long step, up onto a quay or down from it.
constexpr float k_step_over = 2.9F;
constexpr float k_step_up = 1.5F;

auto helm_of(const Mount& boat) -> QVector3D {
  auto floor = boat.under_saddle();
  floor.setY(boat.stands.y() + (boat.build().saddle_height * boat.scale));
  return floor;
}

auto step_height(float from, float to, float share) -> float {
  constexpr float k_clears_the_side = 0.42F;
  float const arc = 4.0F * k_clears_the_side * share * (1.0F - share);
  return std::lerp(from, to, share) + arc;
}

// Trace the same step in either direction, starting at the helm. He must be
// above the lip when his leading foot reaches it, with room past the fittings.
auto clears_quay(const QVector3D& helm, const QVector3D& shore) -> bool {
  constexpr float k_foot = 0.10F;
  constexpr float k_tread = 0.025F;
  Game::Systems::PlanarPoint const from{helm.x(), helm.z()};
  Game::Systems::PlanarPoint const to{shore.x(), shore.z()};
  bool clear = true;
  Game::Systems::Pathfinding::building_collisions().for_each_blocker_near(
      helm.x(), helm.z(), k_step_over + LedGround::k_body_radius, [&](const auto& lot) {
        if (!clear || !lot.roof.dock) {
          return;
        }
        auto const quay = walls_of(lot);
        float const edge = open_disc_share(quay, from, to, k_foot);
        if (edge >= 1.0F) {
          return;
        }
        float const top = LedGround::surface_height(lot.center_x, lot.center_z) +
                          building_roof_height(lot, to.x, to.z);
        if (!quay.holds(to) || std::abs(shore.y() - top) > k_tread ||
            step_height(helm.y(), shore.y(), edge) < top - k_tread) {
          clear = false;
          return;
        }
        for_each_mass(lot, [&](const auto& part) {
          if (open_disc_share(part.ground, from, to, LedGround::k_body_radius) < 1.0F) {
            clear = false;
          }
        });
      });
  return clear;
}

// Leaves him over that spot with his feet at its height.
void stand_at(const CommanderHandles& body, const QVector3D& feet) {
  float const ground =
      std::min(feet.y(), LedGround::surface_height(feet.x(), feet.z()));
  body.transform.position = {feet.x(), ground, feet.z()};
  body.commander_data->jump_height_offset = feet.y() - ground;
}

} // namespace

auto Riding::can_board(const Mount& boat, const QVector3D& feet) -> bool {
  auto const helm = helm_of(boat);
  auto const step = feet - helm;
  return std::hypot(step.x(), step.z()) <= k_step_over &&
         std::abs(step.y()) <= k_step_up && clears_quay(helm, feet);
}

auto Riding::landing_of(Engine::Core::World& world,
                        const Engine::Core::Entity& commander,
                        const Mount& boat) -> std::optional<QVector3D> {
  constexpr int k_ways_round = 24;
  constexpr float k_ring = 0.35F;
  constexpr float k_full_turn = 2.0F * std::numbers::pi_v<float>;
  auto const helm = helm_of(boat);
  auto const facing = Game::Systems::direction_from_yaw_degrees(
      commander.get_component<Engine::Core::TransformComponent>()->rotation.y);
  std::optional<QVector3D> best;
  bool on_quay = false;
  float shortest = std::numeric_limits<float>::max();
  for (float reach = k_ring * 2.0F; reach <= k_step_over; reach += k_ring) {
    for (int i = 0; i < k_ways_round; ++i) {
      float const turn = k_full_turn * static_cast<float>(i) / k_ways_round;
      QVector3D const way{std::sin(turn), 0.0F, std::cos(turn)};
      auto const place =
          Traversal::footing_at(commander, helm + (way * reach), helm.y(), k_step_up);
      if (!place || !can_board(boat, *place) ||
          Game::Systems::depenetrate_rigid_bodies(
              &world, *place, LedGround::k_body_radius) != *place) {
        continue;
      }
      // Where he looks he would rather land, if it is not much further.
      constexpr float k_rather = 0.6F;
      float const cost =
          reach - (k_rather * ((way.x() * facing.x) + (way.z() * facing.z)));
      // Take the quay over the steep bank below it whenever both are in reach.
      auto const hit = LedGround::contact(
          place->x(), place->z(), LedGround::k_body_radius, place->y());
      if (hit.on_quay != on_quay ? hit.on_quay : cost < shortest) {
        on_quay = hit.on_quay;
        shortest = cost;
        best = place;
      }
    }
  }
  return best;
}

auto CommanderRuntime::aboard(Engine::Core::World& world,
                              const CommanderHandles& body,
                              const Mount& boat,
                              Ride& ride,
                              const QVector3D& wish,
                              MotionOutcome& motion,
                              float dt) -> bool {
  // Its lines are cast off for him.
  world.try_get<Engine::Core::VesselComponent>(boat.id)->moored = false;
  if (ride.stage == Ride::Stage::Riding) {
    sail_on(world, body, boat, wish, motion, dt);
    return true;
  }
  return step_over(body, boat, ride, motion, dt);
}

// From the quay to the helm or back. False once he stands ashore.
auto CommanderRuntime::step_over(const CommanderHandles& body,
                                 const Mount& boat,
                                 Ride& ride,
                                 MotionOutcome& motion,
                                 float dt) -> bool {
  constexpr float k_seconds = 0.55F;
  bool const on = ride.stage == Ride::Stage::GettingOn;
  ride.elapsed += dt;
  float const share = std::min(1.0F, ride.elapsed / k_seconds);
  auto const helm = helm_of(boat);
  auto const from = on ? ride.ground : helm;
  auto const to = on ? helm : ride.ground;
  auto feet = from + ((to - from) * share);
  feet.setY(step_height(from.y(), to.y(), share));
  stand_at(body, feet);

  m_abilities.reset();
  m_input_port.clear_jump_edge();
  m_input_port.clear_dodge_edge();
  m_input_port.drop_combat_edges(m_input_port.tick());
  motion.report.source = CommanderDisplacementSource::Climb;
  motion.report.move =
      QVector3D(to.x() - from.x(), 0.0F, to.z() - from.z()).normalized();
  motion.jump_active = true;
  m_locomotion.commit_motion(motion.report, 0, 0, dt);
  if (share < 1.0F) {
    return true;
  }
  body.commander_data->jump_active = false;
  publish_cue(body.entity, Game::Audio::Cue::k_move_footstep_hard);
  ride.stage = Ride::Stage::Riding;
  return on;
}

// He steers and his men row. He stands where the boat has him, whatever lies under it.
void CommanderRuntime::sail_on(Engine::Core::World& world,
                               const CommanderHandles& body,
                               const Mount& boat,
                               const QVector3D& wish,
                               MotionOutcome& motion,
                               float dt) {
  CommanderDefence::advance_upkeep(body.entity, m_input_port.tick().guard_held, dt);
  auto const& build = boat.build();
  Riding::Gait gait{.yaw = boat.yaw,
                    .speed =
                        world.try_get<Engine::Core::VesselComponent>(boat.id)->pace};
  spur(body, boat, gait);
  gait = Riding::obey(build,
                      gait,
                      {.way = wish,
                       .pace = m_input_port.tick().run ? build.full_pace : build.pace,
                       .dt = dt});
  auto const kept = Game::Systems::Sailing::make_way(
      world, boat.id, {.yaw = gait.yaw, .speed = gait.speed}, wish, dt);
  auto const now = Engine::Core::mount_at(world.registry(), boat.id).value_or(boat);
  stand_at(body, helm_of(now));

  auto& report = motion.report;
  report.source = CommanderDisplacementSource::Ride;
  report.move = now.ahead();
  report.requested_speed = std::abs(gait.speed);
  report.actual_speed = std::abs(kept.speed);
  report.velocity = now.ahead() * kept.speed;
  m_locomotion.m_planar_velocity = report.velocity;
  m_locomotion.commit_motion(report, motion.forward_axis, motion.right_axis, dt);
}

} // namespace Game::Commander
