#include "game/commander/scramble_system.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_motor.h"
#include "game/commander/commander_traversal.h"
#include "game/core/commander_flight.h"
#include "game/core/component.h"
#include "game/core/fighter_cue.h"
#include "game/core/rampager.h"
#include "game/core/scrambler.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/walkability.h"
#include "game/util/planar_math.h"

namespace Game::Commander {

namespace {

namespace Ground = Game::Systems::LedGround;
using Engine::Core::ScramblerComponent;
using Game::Systems::PlanarPoint;
namespace Walkability = Game::Systems::Walkability;

// After his man a commander runs, and so do the dead after the public.
constexpr float k_running_pace = 1.45F;
constexpr float k_pace_off_the_ground = 0.80F;
constexpr float k_turn_degrees_per_second = 420.0F;

struct Scrambler {
  Engine::Core::World& world;
  CommanderHandles body;
  ScramblerComponent& how;
  float dt;

  [[nodiscard]] auto id() const { return body.entity.get_id(); }
  [[nodiscard]] auto at() const -> PlanarPoint {
    return {.x = body.transform.position.x, .z = body.transform.position.z};
  }
  [[nodiscard]] auto in_the_air() const -> bool {
    return body.commander_data != nullptr ? body.commander_data->jump_active
                                          : how.fall_speed < 0.0F;
  }
  [[nodiscard]] auto height() const -> float {
    return body.commander_data != nullptr ? body.commander_data->jump_height_offset
                                          : how.height;
  }
};

// Where a man under orders could stand: down there his own legs take over again.
[[nodiscard]] auto
on_the_level(const Engine::Core::Entity& man) -> Game::Systems::BodyProfile {
  auto profile = Game::Systems::motor_profile_for(man);
  profile.feet.reset();
  return profile;
}

void fall(Scrambler& he, float speed) {
  if (auto* data = he.body.commander_data) {
    begin_flight(*data, speed);
  } else {
    he.how.fall_speed = std::min(speed, -0.01F);
  }
}

void climb_on(Scrambler& he, Traversal::Climb& climb) {
  if (Traversal::still_there(he.body, climb)) {
    static_cast<void>(Traversal::advance(he.body, climb, he.dt));
    return;
  }
  float const speed =
      Engine::Core::climb_velocity(climb, he.body.transform.scale.y).y();
  he.world.remove<Traversal::Climb>(he.id());
  fall(he, std::min(speed, 0.0F));
}

// Nobody has sent him anywhere this tick: he goes back to where orders reach him.
void look_for_a_way_down(Scrambler& he) {
  constexpr float k_farthest = 16.0F;
  auto const level = on_the_level(he.body.entity);
  if (Walkability::can_stand({he.how.goal_x, 0.0F, he.how.goal_z}, level)) {
    return;
  }
  auto const at = he.at();
  if (auto const down =
          Walkability::nearest_standable({at.x, 0.0F, at.z}, level, k_farthest)) {
    he.how.goal_x = down->x();
    he.how.goal_z = down->z();
    he.how.close_enough = 0.0F;
  }
}

[[nodiscard]] auto way_to_the_goal(const Scrambler& he) -> PlanarPoint {
  // Along the wall first, and at the end of a blind alley out of it again.
  constexpr float k_aside_degrees = 80.0F;
  constexpr float k_farther_degrees = 25.0F;
  constexpr int k_turns_back = 3;
  PlanarPoint const left =
      PlanarPoint{.x = he.how.goal_x, .z = he.how.goal_z} - he.at();
  float const distance = Game::Systems::planar_length(left);
  if (distance <= std::max(he.how.close_enough, 0.05F)) {
    return {};
  }
  float const straight = Game::Systems::yaw_degrees_from_direction(left.x, left.z);
  if (he.how.detour <= 0.0F) {
    return Game::Systems::direction_from_yaw_degrees(straight);
  }
  float const aside =
      k_aside_degrees +
      (k_farther_degrees * static_cast<float>(std::min(he.how.detours, k_turns_back)));
  return Game::Systems::direction_from_yaw_degrees(
      straight + (he.how.detours % 2 == 0 ? -aside : aside));
}

// His own legs take him there, so they are told of it like any other step.
void tell_his_legs(Scrambler& he, PlanarPoint gone) {
  if (he.body.movement != nullptr) {
    he.body.movement->set_manual_velocity(gone.x / he.dt, gone.z / he.dt);
  }
  auto* facts =
      Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(
          &he.body.entity);
  if (facts != nullptr) {
    facts->motor.valid = true;
    facts->motor.accepted_dx = gone.x;
    facts->motor.accepted_dz = gone.z;
    facts->motor.accepted_vx = gone.x / he.dt;
    facts->motor.accepted_vz = gone.z / he.dt;
  }
}

void face(Scrambler& he, PlanarPoint way) {
  auto& transform = he.body.transform;
  transform.rotation.y = Game::Systems::turn_yaw_toward(
      transform.rotation.y,
      Game::Systems::yaw_degrees_from_direction(way.x, way.z),
      k_turn_degrees_per_second * he.dt);
  transform.desired_yaw = transform.rotation.y;
  transform.has_desired_yaw = false;
}

auto stride(Scrambler& he, PlanarPoint velocity) -> PlanarPoint {
  auto const from = he.at();
  QVector3D const here = position_of(he.body.transform);
  QVector3D const step = QVector3D(velocity.x, 0.0F, velocity.z) * he.dt;
  CommanderMotor motor;
  motor.bind_world(&he.world);
  static_cast<void>(motor.advance(he.body.entity,
                                  he.body.transform,
                                  {.from = here,
                                   .to = here + step,
                                   .wish = step,
                                   .source = CommanderDisplacementSource::Walk,
                                   .dt = he.dt}));
  auto const gone = he.at() - from;
  tell_his_legs(he, gone);
  return gone;
}

// What he cannot climb he goes along, and looks for a better place.
void look_for_a_way_round(Scrambler& he, bool stopped) {
  constexpr float k_patience = 0.45F;
  constexpr float k_first_detour = 0.7F;
  constexpr float k_longest_detour = 4.0F;
  auto& how = he.how;
  how.held_up =
      stopped ? how.held_up + he.dt : std::max(0.0F, how.held_up - (0.5F * he.dt));
  how.detour = std::max(0.0F, how.detour - he.dt);
  if (how.held_up <= k_patience) {
    return;
  }
  how.held_up = 0.0F;
  if (how.detour > 0.0F) {
    how.detour = 0.0F; // No farther on this side.
    return;
  }
  ++how.detours;
  how.detour =
      std::min(k_first_detour * static_cast<float>(how.detours), k_longest_detour);
}

// One stride along the way. What stops him he looks at for a moment, and then he tries
// it with his hands.
void go(Scrambler& he, PlanarPoint way) {
  constexpr float k_stopped = 0.35F;
  constexpr float k_looks_at_it = 0.12F;
  bool const commander = he.body.commander_data != nullptr;
  bool const off_the_ground = he.height() > Ground::k_step_height;
  bool const runs = commander || he.world.has<Engine::Core::RampagerComponent>(he.id());
  float const pace = he.body.unit.speed * (runs ? k_running_pace : 1.0F) *
                     (off_the_ground ? k_pace_off_the_ground : 1.0F);
  auto const gone = stride(he, way * pace);
  face(he, way);

  bool const stopped = Game::Systems::planar_dot(gone, way) < k_stopped * pace * he.dt;
  look_for_a_way_round(he, stopped);
  if (!stopped || he.how.held_up < k_looks_at_it) {
    return;
  }
  auto const hold =
      Traversal::find_hold(he.world, he.body, QVector3D(way.x, 0.0F, way.z));
  if (!hold) {
    return;
  }
  he.world.emplace<Traversal::Climb>(he.id(), *hold);
  he.how.held_up = 0.0F;
  he.how.detour = 0.0F;
  he.how.detours = 0;
  if (commander) {
    begin_flight(*he.body.commander_data, 0.0F);
  }
}

// A commander's feet are settled with every other commander's. A troop has no height of
// its own but this.
void settle_his_feet(Scrambler& he, PlanarPoint way) {
  constexpr float k_settles_mps = 4.0F;
  if (he.body.commander_data != nullptr) {
    return;
  }
  auto& at = he.body.transform.position;
  float const ground = Ground::surface_height(at.x, at.z);
  float feet = ground + he.how.height;
  auto const floor =
      Ground::footing({at.x, feet, at.z}, QVector3D(way.x, 0.0F, way.z), feet);
  if (he.how.fall_speed < 0.0F || feet - floor.support > Ground::k_step_height) {
    he.how.fall_speed =
        std::min(he.how.fall_speed, 0.0F) - (flight_gravity(he.how.fall_speed) * he.dt);
    feet += he.how.fall_speed * he.dt;
    if (feet <= floor.support) {
      feet = floor.support;
      he.how.fall_speed = 0.0F;
      publish_cue(he.body.entity, Game::Audio::Cue::k_combat_land);
    }
  } else {
    float const reach = k_settles_mps * he.dt;
    feet += std::clamp(floor.height - feet, -reach, reach);
  }
  he.how.height = std::max(0.0F, feet - ground);
  at.y = ground + he.how.height;
}

[[nodiscard]] auto is_down_again(const Scrambler& he) -> bool {
  constexpr float k_on_the_ground = 0.05F;
  auto const at = he.at();
  return !he.in_the_air() && he.height() < k_on_the_ground &&
         Walkability::can_stand({at.x, 0.0F, at.z}, on_the_level(he.body.entity));
}

[[nodiscard]] auto has_his_hands_full(const Scrambler& he) -> bool {
  auto const* action =
      he.world.try_get<Engine::Core::RpgCommanderActionComponent>(he.id());
  return Game::Systems::CombatActions::running_blow(action) != nullptr ||
         he.world.has<Engine::Core::StaggerComponent>(he.id());
}

// In the air he flies on the way he left the edge.
[[nodiscard]] auto drift_of(const Scrambler& he) -> PlanarPoint {
  auto const* legs = he.body.movement;
  return legs != nullptr ? PlanarPoint{.x = legs->get_vx(), .z = legs->get_vz()}
                         : PlanarPoint{};
}

// False once he has no more use for his hands.
auto advance(Scrambler& he) -> bool {
  if (auto* climb = he.world.try_get<Traversal::Climb>(he.id())) {
    climb_on(he, *climb);
    return true;
  }
  he.how.sent_for = std::max(0.0F, he.how.sent_for - he.dt);
  if (!he.how.wanted()) {
    if (is_down_again(he)) {
      return false;
    }
    look_for_a_way_down(he);
  }
  bool const flying = he.in_the_air();
  auto const way =
      flying || has_his_hands_full(he) ? PlanarPoint{} : way_to_the_goal(he);
  if (Game::Systems::planar_length(way) > 0.0F) {
    go(he, way);
  } else {
    stride(he, flying ? drift_of(he) : PlanarPoint{});
  }
  if (!he.world.has<Traversal::Climb>(he.id())) {
    settle_his_feet(he, way);
  }
  return true;
}

} // namespace

void ScrambleSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr || delta_time <= 0.0F) {
    return;
  }
  std::vector<Engine::Core::EntityID> done;
  for (auto [entity, how, transform, unit] :
       world->entity_view<ScramblerComponent,
                          Engine::Core::TransformComponent,
                          Engine::Core::UnitComponent>()) {
    auto const id = entity.get_id();
    auto* commander = world->try_get<Engine::Core::CommanderComponent>(id);
    if (unit.health <= 0) {
      continue;
    }
    if (commander != nullptr && commander->fpv_controlled) {
      done.push_back(id); // The player has his hands now.
      continue;
    }
    Scrambler he{*world,
                 {entity,
                  transform,
                  unit,
                  commander,
                  world->try_get<Engine::Core::MovementComponent>(id)},
                 how,
                 delta_time};
    if (!advance(he)) {
      done.push_back(id);
    }
  }
  for (auto const id : done) {
    world->remove<ScramblerComponent>(id);
  }
}

} // namespace Game::Commander
