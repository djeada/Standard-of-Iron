#include "duellist_system.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

#include "../../../animation/showcase_pose_manifest.h"
#include "../../audio/cue_ids.h"
#include "../../core/ambient_session.h"
#include "../../core/arena_entrant.h"
#include "../../core/commander_climb.h"
#include "../../core/component_combat.h"
#include "../../core/component_commander.h"
#include "../../core/component_gameplay.h"
#include "../../core/component_presentation.h"
#include "../../core/duellist.h"
#include "../../core/event_manager.h"
#include "../../core/height_over_ground.h"
#include "../../core/scrambler.h"
#include "../../core/world.h"
#include "../combat_actions/combat_action_definition.h"
#include "../combat_actions/commander_combo.h"
#include "../combat_actions/commander_defense_timeline.h"
#include "../combat_system/combat_action_predicates.h"
#include "../combat_system/rts_commander_attack.h"
#include "../combat_system/target_assignment.h"
#include "../duel_spacing.h"
#include "../movement/body_profile.h"
#include "../movement/movement_system_collision.h"
#include "../navigation/arena_gates.h"
#include "../navigation/led_ground.h"
#include "../navigation/walkability.h"
#include "../owner_registry.h"
#include "../rpg_combat_system/commander_sight.h"
#include "../run_stamina.h"
#include "champions_gate.h"
#include "duel_tactics.h"

namespace Game::Systems {

namespace {

namespace CA = CombatActions;
using Engine::Core::DuelAnswer;
using Engine::Core::DuelStance;
using Engine::Core::Entity;
using Intent = Engine::Core::CommanderCombatIntentType;

constexpr float k_footwork_acceleration = 9.0F;
constexpr float k_turn_degrees_per_second = 320.0F;
constexpr float k_gathering_turn_degrees_per_second = 120.0F;
// A commander in person walks this much faster than he marches.
constexpr float k_in_person_pace = 1.25F;
constexpr float k_entrance_pace = 0.75F;
constexpr float k_charging_pace = 1.50F;
constexpr float k_at_the_mark = 0.30F;
constexpr float k_behind_the_gate = 2.6F;
constexpr float k_farthest_gate = 24.0F;

// Nobody answers a blow the instant it begins.
constexpr float k_notice_seconds = 0.12F;
constexpr float k_parry_lead_seconds = 0.10F;
constexpr float k_leap_lead_seconds = 0.17F;
constexpr float k_blow_reach_slack = 0.45F;
constexpr float k_aimed_at_him_degrees = 55.0F;
constexpr float k_arrow_metres_per_second = 30.0F;

// What still comes through his guard.
constexpr float k_guard_share = 0.12F;
constexpr float k_lunges_across = 2.4F;
constexpr float k_hears_the_wall = 0.40F;
constexpr std::uint8_t k_most_pressed = 6U;

// A fighter in the arena, and what the world knows about him.
struct Fighter {
  Engine::Core::World& world;
  Entity& entity;

  template <typename Component>
  [[nodiscard]] auto find() const -> Component* {
    return world.try_get<Component>(entity.get_id());
  }
  [[nodiscard]] auto action() const {
    return find<const Engine::Core::RpgCommanderActionComponent>();
  }
  [[nodiscard]] auto guard() const {
    return find<Engine::Core::CommanderGuardComponent>();
  }
};

struct Champion : Fighter {
  Engine::Core::DuellistComponent& duellist;
  Engine::Core::TransformComponent& transform;
  Engine::Core::MovementComponent& movement;
  Engine::Core::UnitComponent& unit;
  Engine::Core::AttackComponent& attack;
  Engine::Core::CommanderComponent& commander;
  const Duel::Style& style;
  float dt;

  [[nodiscard]] auto at() const -> PlanarPoint {
    return {.x = transform.position.x, .z = transform.position.z};
  }
  [[nodiscard]] auto shoots() const -> bool { return !attack.attacks_in_melee(); }
  [[nodiscard]] auto pace() const -> float { return unit.speed * k_in_person_pace; }
  [[nodiscard]] auto dice(std::uint32_t throws = 0U) const -> Duel::Dice {
    return {static_cast<std::uint32_t>(entity.get_id()),
            (duellist.beat * 16U) + throws};
  }
};

void sound(const Champion& he, const char* cue) {
  Engine::Core::AudioCueEvent event(cue);
  auto const& at = he.transform.position;
  event.at(at.x, at.y, at.z);
  Engine::Core::EventManager::instance().publish(event);
}

// The man he has come to fight: the nearest commander of another side who still stands.
[[nodiscard]] auto nearest_commander_against(Engine::Core::World& world,
                                             int owner_id,
                                             PlanarPoint from) -> Entity* {
  auto const& owners = *Game::Session::services_for(world).owners;
  Entity* nearest = nullptr;
  float shortest = std::numeric_limits<float>::max();
  for (auto [foe, commander, unit, transform] :
       world.entity_view<Engine::Core::CommanderComponent,
                         Engine::Core::UnitComponent,
                         Engine::Core::TransformComponent>()) {
    if (unit.health <= 0 || !owners.are_enemies(owner_id, unit.owner_id)) {
      continue;
    }
    float const distance = planar_length(
        PlanarPoint{.x = transform.position.x, .z = transform.position.z} - from);
    if (distance < shortest) {
      shortest = distance;
      nearest = &foe;
    }
  }
  return nearest;
}

[[nodiscard]] auto opponent_of(const Champion& he) -> Entity* {
  return nearest_commander_against(he.world, he.unit.owner_id, he.at());
}

[[nodiscard]] auto off_balance(const Fighter& man) -> bool {
  auto const* stagger = man.find<Engine::Core::StaggerComponent>();
  auto const* guard = man.guard();
  return (stagger != nullptr && stagger->off_balance()) ||
         (guard != nullptr && guard->guard_break_remaining > 0.0F);
}

[[nodiscard]] auto still_striking(const Fighter& man) -> bool {
  auto const* action = man.action();
  auto const* blow = CA::running_blow(action);
  return blow != nullptr && !action->turned_aside() &&
         action->normalized_action_time < CA::action_timing(*blow).exit_safe;
}

[[nodiscard]] auto to_his_mark(const Champion& he) -> PlanarPoint {
  return Duel::mark_of(he.duellist) - he.at();
}

// Every gateway opens toward the middle of the sand. His mark may lie behind a corner
// of this one.
[[nodiscard]] auto to_open_ground(const Champion& he) -> PlanarPoint {
  auto const middle = ArenaGates::middle_of_the_sand(he.world);
  return middle ? *middle - he.at() : to_his_mark(he);
}

struct Surroundings {
  PlanarPoint room{};
  bool in_a_passage{false};
};

// He feels a wall this near on any side of him, and one twice as far off when there is
// another across from it. Between those two there is one way out.
[[nodiscard]] auto surroundings_of(const Champion& he) -> Surroundings {
  constexpr std::size_t k_sides = 8;
  constexpr float k_wall_sense = 2.2F;
  constexpr std::array k_across_a_passage{1.5F, 3.0F, 4.5F};
  if (he.commander.jump_height_offset > LedGround::k_step_height) {
    return {}; // Among the benches one way is as good as another.
  }
  auto const at = he.at();
  auto const body = motor_profile_for(he.entity);
  auto const walled = [&](std::size_t side, float away) {
    auto const way =
        direction_from_yaw_degrees(360.0F * static_cast<float>(side) / k_sides);
    return !Walkability::can_stand({at.x + (way.x * away), 0.0F, at.z + (way.z * away)},
                                   body);
  };
  auto const walled_across = [&](std::size_t side) {
    return std::ranges::any_of(k_across_a_passage,
                               [&](float away) { return walled(side, away); });
  };
  PlanarPoint open{};
  bool in_a_passage = false;
  for (std::size_t side = 0; side < k_sides; ++side) {
    if (walled(side, k_wall_sense)) {
      open = open -
             direction_from_yaw_degrees(360.0F * static_cast<float>(side) / k_sides);
    }
    in_a_passage = in_a_passage || (side < k_sides / 2 && walled_across(side) &&
                                    walled_across(side + (k_sides / 2)));
  }
  return {.room = no_longer_than(in_a_passage ? to_open_ground(he) : open, 1.0F),
          .in_a_passage = in_a_passage};
}

[[nodiscard]] auto is_outside_his_gate(const Champion& he) -> bool {
  for (auto [id, doors, gate] :
       he.world.view<const Engine::Core::GateComponent,
                     const Engine::Core::TransformComponent>()) {
    if (Duel::has_still_to_pass(Duel::mark_of(he.duellist),
                                he.at(),
                                {.x = gate.position.x, .z = gate.position.z})) {
      return true;
    }
  }
  return false;
}

// Where his own blow lands. Body against body it always does.
[[nodiscard]] auto reach_of(const Champion& he, const Fighter& foe) -> float {
  constexpr float k_elbow_room = 0.08F;
  if (he.shoots()) {
    return 0.0F;
  }
  auto const between = DuelSpacing::standoff_between(he.entity, foe.entity);
  return std::max(between.striking, between.minimum + k_elbow_room);
}

[[nodiscard]] auto feet_of(const Champion& he, const Fighter& man) -> QVector3D {
  auto const& at = man.find<Engine::Core::TransformComponent>()->position;
  return {
      at.x,
      LedGround::surface_height(at.x, at.z) +
          Engine::Core::height_over_ground(he.world.registry(), man.entity.get_id()),
      at.z};
}

[[nodiscard]] auto look_at(const Champion& he, const Fighter& foe) -> Duel::Sight {
  auto const& there = foe.find<Engine::Core::TransformComponent>()->position;
  PlanarPoint const way = PlanarPoint{.x = there.x, .z = there.z} - he.at();
  float const distance = planar_length(way);
  auto const around = surroundings_of(he);
  QVector3D const his_feet = feet_of(he, foe);
  QVector3D const my_feet = feet_of(he, he);
  bool const on_foot = LedGround::walks_across(my_feet, his_feet);
  bool const cut_off = planar_dot(way, to_open_ground(he)) > 0.0F;
  // A man who backs into a gateway has walled himself in, and there he has him.
  bool const has_him_cornered = around.in_a_passage && !cut_off;
  return {.way = distance > 1.0e-3F
                     ? way * (1.0F / distance)
                     : direction_from_yaw_degrees(he.transform.rotation.y),
          .distance = distance,
          .reach = reach_of(he, foe),
          .striking = still_striking(he),
          .opening = Combat::lies_open(foe.entity),
          .threw_him_back = Combat::is_thrown_back(foe.entity),
          .room = has_him_cornered ? PlanarPoint{} : around.room,
          .on_foot = on_foot,
          .shoots_from_here = he.shoots() && !on_foot &&
                              Game::Commander::has_clear_sight(
                                  he.world, my_feet, his_feet, he.entity.get_id()),
          .hemmed_in = cut_off && (around.in_a_passage || is_outside_his_gate(he)),
          .life = static_cast<float>(he.unit.health) /
                  static_cast<float>(std::max(1, he.unit.max_health))};
}

struct Stroke {
  std::uint8_t number{0};
  bool can_be_guarded{true};
  float lands_in{0.0F};
};

// The blow his man is bringing at him, once he has had time to see it.
[[nodiscard]] auto stroke_coming(const Champion& he,
                                 const Fighter& foe,
                                 const Duel::Sight& sight) -> std::optional<Stroke> {
  auto const* action = foe.action();
  auto const* blow = CA::running_blow(action);
  if (blow == nullptr || action->turned_aside() ||
      action->action_elapsed_time < k_notice_seconds) {
    return std::nullopt;
  }
  auto const* stands = foe.find<Engine::Core::TransformComponent>();
  float const aims_past = signed_yaw_delta(
      stands->rotation.y, yaw_degrees_from_direction(-sight.way.x, -sight.way.z));
  if (std::abs(aims_past) > k_aimed_at_him_degrees) {
    return std::nullopt;
  }
  auto const timing = CA::action_timing(*blow);
  bool const shot = blow->requires_projectile_release;
  float const lands_at =
      shot ? CA::action_event_normalized_time(
                 *blow, CA::CombatActionEventType::ProjectileRelease, timing.active)
           : timing.strike;
  float const flight = shot ? sight.distance / k_arrow_metres_per_second : 0.0F;
  float const reach =
      shot ? blow->hit_shape.reach
           : DuelSpacing::standoff_between(foe.entity, he.entity).striking +
                 std::max(0.0F, blow->step) + k_blow_reach_slack;
  float const past = (action->normalized_action_time - lands_at) *
                     std::max(0.001F, action->action_duration);
  float const spent =
      shot ? flight + 0.08F
           : (timing.strike_end - timing.strike) * action->action_duration;
  if (sight.distance > reach || past > spent) {
    return std::nullopt;
  }
  return Stroke{.number = action->melee_attack_sequence,
                .can_be_guarded = !blow->damage.unblockable,
                .lands_in = std::max(0.0F, flight - past)};
}

void raise_guard(Champion& he, float parries_for) {
  auto* guard =
      Engine::Core::get_or_add_component<Engine::Core::CommanderGuardComponent>(
          &he.entity);
  if (guard == nullptr || guard->active || guard->guard_break_remaining > 0.0F) {
    return;
  }
  guard->active = true;
  guard->rearm_requires_release = false;
  guard->damage_multiplier = k_guard_share;
  guard->guard_dir_x = 0.0F;
  guard->guard_dir_y = 0.0F;
  guard->perfect_guard_remaining = parries_for;
  sound(he, Game::Audio::Cue::k_combat_guard_raise);
}

void lower_guard(Champion& he) {
  if (auto* guard = he.guard()) {
    guard->active = false;
    guard->perfect_guard_remaining = 0.0F;
  }
}

[[nodiscard]] auto covers_himself(const Fighter& man) -> bool {
  auto const* guard = man.guard();
  return guard != nullptr && guard->active;
}

// The lane through a gate is no wider than whoever comes in by it.
enum class Walls : std::uint8_t {
  KeepsClear,
  BrushesPast
};

void carry(Entity& entity,
           Engine::Core::TransformComponent& transform,
           Engine::Core::MovementComponent& movement,
           PlanarPoint velocity,
           Walls walls,
           float dt) {
  auto const& from = transform.position;
  auto const went = MovementCollision::slide_body_to(entity,
                                                     transform,
                                                     from.x + (velocity.x * dt),
                                                     from.z + (velocity.z * dt),
                                                     walls == Walls::KeepsClear);
  PlanarPoint const gone{.x = went.accepted_dx, .z = went.accepted_dz};
  movement.set_manual_velocity(gone.x / dt, gone.z / dt);
  auto* facts =
      Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(&entity);
  if (facts != nullptr) {
    facts->motor.valid = true;
    facts->motor.accepted_dx = gone.x;
    facts->motor.accepted_dz = gone.z;
    facts->motor.accepted_vx = gone.x / dt;
    facts->motor.accepted_vz = gone.z / dt;
  }
}

void step(Champion& he, PlanarPoint velocity) {
  carry(he.entity,
        he.transform,
        he.movement,
        velocity,
        he.duellist.stance == DuelStance::Entrance ? Walls::BrushesPast
                                                   : Walls::KeepsClear,
        he.dt);
}

void walk(Champion& he, PlanarPoint wanted) {
  PlanarPoint const have{.x = he.movement.get_vx(), .z = he.movement.get_vz()};
  step(he, have + no_longer_than(wanted - have, k_footwork_acceleration * he.dt));

  PlanarPoint const got{.x = he.movement.get_vx(), .z = he.movement.get_vz()};
  bool const held_off =
      planar_dot(got, wanted) < k_hears_the_wall * planar_dot(wanted, wanted) &&
      planar_dot(have, wanted) >= k_hears_the_wall * planar_dot(wanted, wanted);
  if (held_off && he.duellist.stance == DuelStance::Measure) {
    // Something is in his way. He goes round the other way.
    he.duellist.take(DuelStance::Measure, he.duellist.stance_left);
  }
}

void face(Champion& he, PlanarPoint way, float degrees_per_second) {
  he.transform.rotation.y = turn_yaw_toward(he.transform.rotation.y,
                                            yaw_degrees_from_direction(way.x, way.z),
                                            degrees_per_second * he.dt);
  he.transform.desired_yaw = he.transform.rotation.y;
  he.transform.has_desired_yaw = false;
}

void send_him(Champion& he, PlanarPoint goal) {
  auto const id = he.entity.get_id();
  auto* how = he.world.try_get<Engine::Core::ScramblerComponent>(id);
  if (how == nullptr) {
    how = he.world.emplace<Engine::Core::ScramblerComponent>(id);
  }
  how->send_to(goal.x, goal.z, 0.0F);
}

// The stands are no refuge from him. He takes his hands to whatever his feet cannot get
// over, unless he can shoot from where he is.
[[nodiscard]] auto
climbs_after(Champion& he, const Fighter& foe, const Duel::Sight& sight) -> bool {
  auto const id = he.entity.get_id();
  bool const on_his_way = he.world.has<Engine::Core::ScramblerComponent>(id);
  if (he.world.has<Engine::Core::CommanderClimbComponent>(id)) {
    return true;
  }
  auto const* his = foe.find<Engine::Core::CommanderComponent>();
  // Where a leap will take his man shows when he has landed.
  bool const goes_on = his != nullptr && his->jump_active ? on_his_way : !sight.on_foot;
  if (!goes_on || sight.shoots_from_here || still_striking(he)) {
    if (on_his_way) {
      he.world.remove<Engine::Core::ScramblerComponent>(id);
    }
    return false;
  }
  auto const& there = foe.find<Engine::Core::TransformComponent>()->position;
  send_him(he, {.x = there.x, .z = there.z});
  return true;
}

void face_his_man(Champion& he, const Duel::Sight& sight) {
  if (CA::weapon_on_its_way(he.action())) {
    return;
  }
  face(he,
       sight.way,
       sight.striking ? k_gathering_turn_degrees_per_second
                      : k_turn_degrees_per_second);
}

// A leap in full armour takes his breath away. Two in a row are all he has in him, and
// then he has to get it back.
[[nodiscard]] auto has_breath_to_leap(Champion& he) -> bool {
  constexpr float k_wants = 0.32F;
  auto const* breath = ensure_run_stamina(he.entity);
  return breath != nullptr && breath->stamina >= breath->max_stamina * k_wants;
}

void leap(Champion& he, const Duel::Sight& sight) {
  constexpr float k_share_of_his_breath = 0.30F;
  auto* breath = ensure_run_stamina(he.entity);
  auto* rpg = he.find<Engine::Core::RpgHealthComponent>();
  if (breath == nullptr || rpg == nullptr) {
    return;
  }
  breath->spend(breath->max_stamina * k_share_of_his_breath);
  lower_guard(he);
  auto const way = Duel::leap_direction(he.duellist, sight);
  he.commander.dodge_active = true;
  he.commander.dodge_phase = 0.0F;
  he.commander.dodge_dir_x = way.x;
  he.commander.dodge_dir_z = way.z;
  rpg->dodge_grace_remaining = CA::k_commander_dodge_timeline.invulnerable_seconds();
  rpg->dodge_dir_x = way.x;
  rpg->dodge_dir_z = way.z;
  sound(he, Game::Audio::Cue::k_combat_dodge);
}

void carry_leap(Champion& he) {
  float const before = he.commander.dodge_phase;
  float const now =
      std::min(1.0F, before + (he.dt / CA::k_commander_dodge_timeline.roll_seconds));
  float const gone = CA::k_standing_leap_metres *
                     (CA::leap_travelled(now) - CA::leap_travelled(before));
  step(he,
       PlanarPoint{.x = he.commander.dodge_dir_x, .z = he.commander.dodge_dir_z} *
           (gone / he.dt));
  he.commander.dodge_active = now < 1.0F;
  he.commander.dodge_phase = he.commander.dodge_active ? now : 0.0F;
}

// Whoever waits for him at the gate meets his shield first.
void cover_his_way_in(Champion& he, const Duel::Sight& sight) {
  if (he.style.guards > 0.0F && sight.distance < Duel::k_too_near_to_salute) {
    raise_guard(he, 0.0F);
  } else {
    lower_guard(he);
  }
}

void answer_his_man(Champion& he, const Fighter& foe, const Duel::Sight& sight) {
  if (he.duellist.stance == DuelStance::Entrance) {
    cover_his_way_in(he, sight);
    return;
  }
  auto const stroke = he.duellist.on_guard() && !sight.striking
                          ? stroke_coming(he, foe, sight)
                          : std::nullopt;
  if (!stroke) {
    // Once covered he stays so until his man has finished.
    if (!he.duellist.on_guard() || sight.striking || !still_striking(foe)) {
      lower_guard(he);
    }
    return;
  }
  if (stroke->number != he.duellist.stroke_seen) {
    he.duellist.stroke_seen = stroke->number;
    he.duellist.answer = Duel::answer_to_blow(he.style,
                                              stroke->can_be_guarded,
                                              he.duellist.pressed,
                                              he.dice(8U + stroke->number));
    if (he.duellist.answer == DuelAnswer::Leap && !has_breath_to_leap(he)) {
      he.duellist.answer =
          he.style.guards > 0.0F ? DuelAnswer::Guard : DuelAnswer::None;
    }
    he.duellist.pressed =
        std::min<std::uint8_t>(he.duellist.pressed + 1U, k_most_pressed);
  }
  switch (he.duellist.answer) {
  case DuelAnswer::Guard:
    raise_guard(he, 0.0F);
    break;
  case DuelAnswer::Parry:
    if (stroke->lands_in <= k_parry_lead_seconds) {
      raise_guard(he, CA::k_commander_guard_timeline.perfect_window_seconds);
    }
    break;
  case DuelAnswer::Leap:
    if (stroke->lands_in <= k_leap_lead_seconds) {
      leap(he, sight);
    }
    break;
  case DuelAnswer::None:
    lower_guard(he);
    break;
  }
}

// A bow is no good this near. He makes room for it as long as he has the breath.
void make_room(Champion& he, const Duel::Sight& sight) {
  constexpr float k_too_near_to_shoot = 3.6F;
  if (he.shoots() && he.duellist.on_guard() && !sight.striking &&
      sight.distance < k_too_near_to_shoot && has_breath_to_leap(he)) {
    leap(he, sight);
  }
}

// The weapon he fights with from here on. One he has started to swing he keeps.
void choose_weapon(Champion& he, const Duel::Sight& sight) {
  if (!he.attack.can_ranged || !he.attack.can_melee || sight.striking) {
    return;
  }
  using Mode = Engine::Core::AttackComponent::CombatMode;
  he.attack.preferred_mode = Duel::takes_to_the_blade(!he.shoots(), sight.distance)
                                 ? Mode::Melee
                                 : Mode::Ranged;
}

void strike(Champion& he, const Fighter& foe, const Duel::Sight& sight) {
  if (he.duellist.stance != DuelStance::Press || he.duellist.stance_left <= 0.0F ||
      sight.striking || covers_himself(he)) {
    return;
  }
  auto const* action = he.action();
  auto const* landed = CA::combo_source(he.commander, action);
  if (landed != nullptr && he.style.cuts_and_leaps && has_breath_to_leap(he)) {
    leap(he, sight);
    return;
  }
  auto const intent =
      Duel::next_blow(he.style,
                      he.duellist,
                      sight,
                      landed,
                      covers_himself(foe),
                      he.dice(action != nullptr ? action->melee_attack_sequence : 0U));
  bool const out_of_reach = !he.shoots() && sight.distance > sight.reach;
  bool const lunges =
      intent == Intent::Heavy && sight.distance <= sight.reach + k_lunges_across;
  if (out_of_reach && !lunges) {
    return; // He walks up to him first.
  }
  he.duellist.pressed = 0U;
  Combat::begin_duel_blow(he.world, he.entity, foe.entity, intent, out_of_reach);
}

// Raises his weapon to the man he is about to fight, and to the crowd over the one he
// has beaten.
void salute(Champion& he) {
  auto const stance = he.duellist.stance;
  bool const wanted = stance == DuelStance::Salute || stance == DuelStance::Triumph;
  auto const id = he.entity.get_id();
  if (wanted == he.world.has<Engine::Core::ShowcaseRoutineComponent>(id)) {
    return;
  }
  if (!wanted) {
    he.world.remove<Engine::Core::ShowcaseRoutineComponent>(id);
    return;
  }
  auto* routine = he.world.emplace<Engine::Core::ShowcaseRoutineComponent>(id);
  if (routine == nullptr) {
    return;
  }
  using Move = Animation::HumanoidShowcaseMove;
  routine->steps = {{.move = static_cast<std::uint8_t>(Move::GestureSalute),
                     .hold_after = stance == DuelStance::Triumph ? 1.4F : 0.0F}};
  routine->loop = stance == DuelStance::Triumph;
}

void take_stance(Champion& he, DuelStance next, float life = 1.0F) {
  auto dice =
      Duel::Dice(static_cast<std::uint32_t>(he.entity.get_id()), he.duellist.beat + 1U);
  he.duellist.take(next, Duel::seconds_in(next, he.style, life, dice));
}

// He went out over the stands after his man, who is on the sand again. Then he comes in
// as he did the first time, by the nearest gate.
[[nodiscard]] auto
comes_in_again(Champion& he, const Fighter& foe, const Duel::Sight& sight) -> bool {
  constexpr float k_at_the_gate = 1.2F;
  if (sight.on_foot || he.commander.jump_height_offset > LedGround::k_step_height ||
      !ArenaGates::is_on_the_sand(he.world, feet_of(he, foe)) ||
      ArenaGates::is_on_the_sand(he.world, feet_of(he, he))) {
    return false;
  }
  auto const way = ArenaGates::nearest_way_in(he.world, he.at());
  if (!way) {
    return false;
  }
  he.duellist.mark_x = way->mark.x;
  he.duellist.mark_z = way->mark.z;
  if (planar_length(way->outside - he.at()) > k_at_the_gate) {
    send_him(he, way->outside);
    return true;
  }
  he.world.remove<Engine::Core::ScramblerComponent>(he.entity.get_id());
  take_stance(he, DuelStance::Entrance);
  return true;
}

void change_stance(Champion& he, const Duel::Sight& sight) {
  he.duellist.stance_left = std::max(0.0F, he.duellist.stance_left - he.dt);
  auto const* hit = he.find<Engine::Core::HitFeedbackComponent>();
  bool const struck = hit != nullptr && hit->is_reacting &&
                      hit->reaction_kind != Engine::Core::HitReactionKind::Block;
  if (struck && he.duellist.stance < DuelStance::Press && !sight.hemmed_in &&
      he.duellist.pressed < Duel::k_fed_up) {
    take_stance(he, DuelStance::Recover, sight.life); // He gives ground.
    return;
  }
  if (auto const next = Duel::next_stance(he.style, he.duellist, sight, he.dice())) {
    take_stance(he, *next, sight.life);
  }
}

// On his way in he looks where he goes, straight through the gate to his mark. Whoever
// waits for him there he runs down. Later on any open ground will do.
void walk_in(Champion& he, const Duel::Sight& sight) {
  PlanarPoint const goal =
      Duel::has_come_in(he.duellist) ? to_open_ground(he) : to_his_mark(he);
  float const left = planar_length(goal);
  if (left <= k_at_the_mark) {
    he.duellist.stance_left = 0.0F;
    walk(he, {});
    return;
  }
  PlanarPoint const way = goal * (1.0F / left);
  bool const waited_for =
      sight.hemmed_in && sight.distance < Duel::k_too_near_to_salute;
  walk(he, way * (he.pace() * (waited_for ? k_charging_pace : k_entrance_pace)));
  face(he, way, k_turn_degrees_per_second);
}

void keep_his_body(Champion& he) {
  if (auto* rpg = Engine::Core::get_or_add_component<Engine::Core::RpgHealthComponent>(
          &he.entity)) {
    rpg->active = true;
    rpg->dodge_grace_remaining = std::max(0.0F, rpg->dodge_grace_remaining - he.dt);
  }
  auto* poise = Engine::Core::get_or_add_component<Engine::Core::PoiseComponent>(
      &he.entity, he.style.poise);
  if (poise != nullptr && off_balance(he)) {
    // He comes out of it steady on his feet and with his guard whole.
    poise->current = poise->maximum;
    he.commander.posture = 0.0F;
  }
  if (auto* guard = he.guard()) {
    guard->perfect_guard_remaining =
        std::max(0.0F, guard->perfect_guard_remaining - he.dt);
  }
}

void lead(Champion& he) {
  keep_his_body(he);
  salute(he);
  if (he.commander.dodge_active) {
    carry_leap(he);
    return;
  }
  Entity* opponent = opponent_of(he);
  if (opponent == nullptr) {
    lower_guard(he);
    if (he.duellist.stance != DuelStance::Triumph) {
      take_stance(he, DuelStance::Triumph);
    }
    walk(he, {});
    return;
  }
  Fighter const foe{he.world, *opponent};
  auto const sight = look_at(he, foe);
  if (off_balance(he)) {
    lower_guard(he);
    he.duellist.pressed = k_most_pressed; // The next one does not catch him again.
    if (he.duellist.stance != DuelStance::Recover) {
      take_stance(he, DuelStance::Recover);
    }
    walk(he, {}); // The blow itself has driven him back.
    return;
  }
  if (he.duellist.on_guard() &&
      (comes_in_again(he, foe, sight) || climbs_after(he, foe, sight))) {
    lower_guard(he);
    return;
  }
  bool const taken_aback =
      he.world.has<Engine::Core::StaggerComponent>(he.entity.get_id());
  if (!taken_aback) {
    answer_his_man(he, foe, sight);
    make_room(he, sight);
  }
  if (he.commander.dodge_active) {
    return;
  }
  change_stance(he, sight);
  if (he.duellist.stance == DuelStance::Entrance) {
    walk_in(he, sight);
    return;
  }
  if (!taken_aback) {
    strike(he, foe, sight);
  }
  choose_weapon(he, sight);
  bool const stands = still_striking(he) || taken_aback;
  walk(he,
       stands ? PlanarPoint{}
              : Duel::footwork(he.style, he.duellist, sight, he.pace()));
  face_his_man(he, sight);
}

// Who comes in with a champion walks straight to his mark. From there on he fights like
// any other of his kind.
void bring_in_the_others(Engine::Core::World& world, float dt) {
  std::vector<Engine::Core::EntityID> there;
  for (auto [entity, entrant, transform, movement, unit] :
       world.entity_view<Engine::Core::ArenaEntrantComponent,
                         Engine::Core::TransformComponent,
                         Engine::Core::MovementComponent,
                         Engine::Core::UnitComponent>()) {
    PlanarPoint const left{.x = entrant.mark_x - transform.position.x,
                           .z = entrant.mark_z - transform.position.z};
    float const distance = planar_length(left);
    if (unit.health <= 0 || distance <= k_at_the_mark) {
      there.push_back(entity.get_id());
      continue;
    }
    PlanarPoint const way = left * (1.0F / distance);
    carry(entity, transform, movement, way * unit.speed, Walls::BrushesPast, dt);
    transform.rotation.y = turn_yaw_toward(transform.rotation.y,
                                           yaw_degrees_from_direction(way.x, way.z),
                                           k_gathering_turn_degrees_per_second * dt);
    transform.desired_yaw = transform.rotation.y;
    transform.has_desired_yaw = false;
  }
  for (auto const id : there) {
    world.remove<Engine::Core::ArenaEntrantComponent>(id);
  }
}

// Nobody is let off in the arena, and nobody has any business there but his man: not
// even with the gate between them.
void keep_the_others_at_it(Engine::Core::World& world) {
  if (!ArenaGates::middle_of_the_sand(world)) {
    return;
  }
  for (auto [entity, unit, transform, attack] :
       world.entity_view<Engine::Core::UnitComponent,
                         Engine::Core::TransformComponent,
                         Engine::Core::AttackComponent>()) {
    auto const id = entity.get_id();
    if (unit.health <= 0 || world.has<Engine::Core::CommanderComponent>(id) ||
        world.has<Engine::Core::ArenaEntrantComponent>(id) ||
        world.has<Engine::Core::PortalArrivalComponent>(id)) {
      continue;
    }
    PlanarPoint const at{.x = transform.position.x, .z = transform.position.z};
    auto const* man = nearest_commander_against(world, unit.owner_id, at);
    auto const* after = world.try_get<Engine::Core::AttackTargetComponent>(id);
    if (man != nullptr && (after == nullptr || after->target_id != man->get_id())) {
      Combat::assign_attack_target(
          &entity, man->get_id(), Combat::TargetSource::Commitment);
    }
  }
}

} // namespace

void enter_the_arena(Engine::Core::World& world, Entity& fighter, PlanarPoint mark) {
  auto const id = fighter.get_id();
  auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
  if (transform == nullptr) {
    return;
  }
  if (world.has<Engine::Core::CommanderComponent>(id)) {
    *world.emplace<Engine::Core::DuellistComponent>(id) = {
        .stance_left = Duel::k_longest_entrance, .mark_x = mark.x, .mark_z = mark.z};
  } else {
    *world.emplace<Engine::Core::ArenaEntrantComponent>(id) = {.mark_x = mark.x,
                                                               .mark_z = mark.z};
  }

  std::optional<PlanarPoint> gate;
  float nearest = k_farthest_gate;
  for (auto [id, doors, at] : world.view<const Engine::Core::GateComponent,
                                         const Engine::Core::TransformComponent>()) {
    PlanarPoint const here{.x = at.position.x, .z = at.position.z};
    if (float const distance = planar_length(mark - here); distance < nearest) {
      nearest = distance;
      gate = here;
    }
  }
  if (!gate || nearest <= k_at_the_mark) {
    return;
  }
  PlanarPoint const way_in = (mark - *gate) * (1.0F / nearest);
  PlanarPoint const waits = *gate - (way_in * k_behind_the_gate);
  if (!Walkability::can_stand({waits.x, 0.0F, waits.z}, motor_profile_for(fighter))) {
    return;
  }
  transform->position.x = waits.x;
  transform->position.z = waits.z;
  transform->rotation.y = yaw_degrees_from_direction(way_in.x, way_in.z);
}

void DuellistSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr || delta_time <= 0.0F) {
    return;
  }
  bring_in_the_others(*world, delta_time);
  keep_the_others_at_it(*world);
  for (auto [entity, duellist, transform, movement, unit, attack, commander] :
       world->entity_view<Engine::Core::DuellistComponent,
                          Engine::Core::TransformComponent,
                          Engine::Core::MovementComponent,
                          Engine::Core::UnitComponent,
                          Engine::Core::AttackComponent,
                          Engine::Core::CommanderComponent>()) {
    if (unit.health <= 0) {
      continue;
    }
    using Mode = Engine::Core::AttackComponent::CombatMode;
    attack.current_mode = attack.can_ranged && attack.preferred_mode != Mode::Melee
                              ? Mode::Ranged
                              : Mode::Melee;
    Champion he{{*world, entity},
                duellist,
                transform,
                movement,
                unit,
                attack,
                commander,
                Duel::style_of(entity),
                delta_time};
    if (commander.jump_active) {
      step(he, {.x = movement.get_vx(), .z = movement.get_vz()});
    } else {
      lead(he);
    }
  }
}

} // namespace Game::Systems
