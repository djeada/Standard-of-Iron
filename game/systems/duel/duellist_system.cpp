#include "duellist_system.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "../../../animation/showcase_pose_manifest.h"
#include "../../audio/cue_ids.h"
#include "../../core/ambient_session.h"
#include "../../core/component_combat.h"
#include "../../core/component_commander.h"
#include "../../core/component_gameplay.h"
#include "../../core/component_presentation.h"
#include "../../core/duellist.h"
#include "../../core/event_manager.h"
#include "../../core/world.h"
#include "../combat_actions/combat_action_definition.h"
#include "../combat_actions/commander_combo.h"
#include "../combat_actions/commander_defense_timeline.h"
#include "../combat_system/rts_commander_attack.h"
#include "../duel_spacing.h"
#include "../movement/body_profile.h"
#include "../movement/movement_system_collision.h"
#include "../navigation/walkability.h"
#include "../owner_registry.h"
#include "../run_stamina.h"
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
constexpr float k_at_the_mark = 0.30F;
constexpr float k_behind_the_gate = 2.6F;
constexpr float k_farthest_gate = 24.0F;
constexpr float k_longest_entrance = 16.0F;
// Knocked off his balance he stumbles back, slower and slower.
constexpr float k_stumble_pace = 1.7F;
constexpr float k_stumble_seconds = 0.5F;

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
[[nodiscard]] auto opponent_of(const Champion& he) -> Entity* {
  auto const& owners = *Game::Session::services_for(he.world).owners;
  Entity* nearest = nullptr;
  float shortest = std::numeric_limits<float>::max();
  for (auto [foe, commander, unit, transform] :
       he.world.entity_view<Engine::Core::CommanderComponent,
                            Engine::Core::UnitComponent,
                            Engine::Core::TransformComponent>()) {
    if (unit.health <= 0 || !owners.are_enemies(he.unit.owner_id, unit.owner_id)) {
      continue;
    }
    float const distance = planar_length(
        PlanarPoint{.x = transform.position.x, .z = transform.position.z} - he.at());
    if (distance < shortest) {
      shortest = distance;
      nearest = &foe;
    }
  }
  return nearest;
}

[[nodiscard]] auto off_balance(const Fighter& man) -> bool {
  auto const* stagger = man.find<Engine::Core::StaggerComponent>();
  auto const* guard = man.guard();
  return (stagger != nullptr && stagger->off_balance()) ||
         (guard != nullptr && guard->guard_break_remaining > 0.0F);
}

[[nodiscard]] auto behind_a_spent_blow(const Fighter& man) -> bool {
  auto const* action = man.action();
  auto const* blow = CA::running_blow(action);
  if (blow == nullptr || !blow->melee_weapon()) {
    return false;
  }
  auto const timing = CA::action_timing(*blow);
  return action->normalized_action_time >= timing.strike_end &&
         action->normalized_action_time < timing.exit_safe;
}

[[nodiscard]] auto still_striking(const Fighter& man) -> bool {
  auto const* action = man.action();
  auto const* blow = CA::running_blow(action);
  return blow != nullptr &&
         action->normalized_action_time < CA::action_timing(*blow).exit_safe;
}

// He feels a wall this near on any side of him.
[[nodiscard]] auto room_about(const Champion& he) -> PlanarPoint {
  constexpr int k_sides = 8;
  constexpr float k_wall_sense = 2.2F;
  auto const at = he.at();
  auto const body = motor_profile_for(he.entity);
  PlanarPoint open{};
  for (int side = 0; side < k_sides; ++side) {
    auto const way =
        direction_from_yaw_degrees(360.0F * static_cast<float>(side) / k_sides);
    if (!Walkability::can_stand(
            {at.x + (way.x * k_wall_sense), 0.0F, at.z + (way.z * k_wall_sense)},
            body)) {
      open = open - way;
    }
  }
  return no_longer_than(open, 1.0F);
}

[[nodiscard]] auto look_at(const Champion& he, const Fighter& foe) -> Duel::Sight {
  auto const& there = foe.find<Engine::Core::TransformComponent>()->position;
  PlanarPoint const way = PlanarPoint{.x = there.x, .z = there.z} - he.at();
  float const distance = planar_length(way);
  return {.way = distance > 1.0e-3F
                     ? way * (1.0F / distance)
                     : direction_from_yaw_degrees(he.transform.rotation.y),
          .distance = distance,
          .reach = he.shoots()
                       ? 0.0F
                       : DuelSpacing::standoff_between(he.entity, foe.entity).striking,
          .striking = still_striking(he),
          .opening = off_balance(foe) || behind_a_spent_blow(foe),
          .room = room_about(he),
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
  if (blow == nullptr || action->action_elapsed_time < k_notice_seconds) {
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

void step(Champion& he, PlanarPoint velocity) {
  auto const from = he.at();
  // The lane through a gate is no wider than he is.
  bool const keeps_clear_of_walls = he.duellist.stance != DuelStance::Entrance;
  auto const went = MovementCollision::slide_body_to(he.entity,
                                                     he.transform,
                                                     from.x + (velocity.x * he.dt),
                                                     from.z + (velocity.z * he.dt),
                                                     keeps_clear_of_walls);
  PlanarPoint const gone{.x = went.accepted_dx, .z = went.accepted_dz};
  he.movement.set_manual_velocity(gone.x / he.dt, gone.z / he.dt);
  auto* facts =
      Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(
          &he.entity);
  if (facts != nullptr) {
    facts->motor.valid = true;
    facts->motor.accepted_dx = gone.x;
    facts->motor.accepted_dz = gone.z;
    facts->motor.accepted_vx = gone.x / he.dt;
    facts->motor.accepted_vz = gone.z / he.dt;
  }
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
  constexpr float k_wants = 0.60F;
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

void answer_his_man(Champion& he, const Fighter& foe, const Duel::Sight& sight) {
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

void strike(Champion& he, const Fighter& foe, const Duel::Sight& sight) {
  if (he.duellist.stance != DuelStance::Press || he.duellist.stance_left <= 0.0F ||
      sight.striking || covers_himself(he) ||
      he.find<Engine::Core::StaggerComponent>() != nullptr) {
    return;
  }
  auto const* action = he.action();
  auto const intent =
      Duel::next_blow(he.style,
                      sight,
                      CA::combo_source(he.commander, action),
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

void change_stance(Champion& he, const Duel::Sight& sight) {
  he.duellist.stance_left = std::max(0.0F, he.duellist.stance_left - he.dt);
  auto const* hit = he.find<Engine::Core::HitFeedbackComponent>();
  bool const struck = hit != nullptr && hit->is_reacting &&
                      hit->reaction_kind != Engine::Core::HitReactionKind::Block;
  if (struck && he.duellist.stance < DuelStance::Press &&
      he.duellist.pressed < Duel::k_fed_up) {
    take_stance(he, DuelStance::Recover, sight.life); // He gives ground.
    return;
  }
  if (auto const next = Duel::next_stance(he.style, he.duellist, sight, he.dice())) {
    take_stance(he, *next, sight.life);
  }
}

// On his way in he looks where he goes, straight through the gate to his mark.
void walk_in(Champion& he) {
  PlanarPoint const to_mark =
      PlanarPoint{.x = he.duellist.mark_x, .z = he.duellist.mark_z} - he.at();
  float const left = planar_length(to_mark);
  if (left <= k_at_the_mark) {
    he.duellist.stance_left = 0.0F;
    walk(he, {});
    return;
  }
  PlanarPoint const way = to_mark * (1.0F / left);
  walk(he, way * (he.pace() * k_entrance_pace));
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
    auto const* reels = he.find<Engine::Core::StaggerComponent>();
    float const share =
        reels != nullptr ? std::min(1.0F, reels->remaining / k_stumble_seconds) : 0.0F;
    step(he, sight.way * (-k_stumble_pace * share));
    return;
  }
  answer_his_man(he, foe, sight);
  if (he.commander.dodge_active) {
    return;
  }
  change_stance(he, sight);
  if (he.duellist.stance == DuelStance::Entrance) {
    walk_in(he);
    return;
  }
  strike(he, foe, sight);
  bool const stands = still_striking(he);
  walk(he,
       stands ? PlanarPoint{}
              : Duel::footwork(he.style, he.duellist, sight, he.pace()));
  face_his_man(he, sight);
}

} // namespace

void enter_the_arena(Engine::Core::World& world, Entity& champion, PlanarPoint mark) {
  auto* transform = world.try_get<Engine::Core::TransformComponent>(champion.get_id());
  auto* duellist = world.emplace<Engine::Core::DuellistComponent>(champion.get_id());
  if (transform == nullptr || duellist == nullptr) {
    return;
  }
  *duellist = {.stance_left = k_longest_entrance, .mark_x = mark.x, .mark_z = mark.z};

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
  if (!Walkability::can_stand({waits.x, 0.0F, waits.z}, motor_profile_for(champion))) {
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
  for (auto [entity, duellist, transform, movement, unit, attack, commander] :
       world->entity_view<Engine::Core::DuellistComponent,
                          Engine::Core::TransformComponent,
                          Engine::Core::MovementComponent,
                          Engine::Core::UnitComponent,
                          Engine::Core::AttackComponent,
                          Engine::Core::CommanderComponent>()) {
    if (unit.health <= 0 || commander.jump_active) {
      continue;
    }
    using Mode = Engine::Core::AttackComponent::CombatMode;
    attack.current_mode = attack.can_ranged ? Mode::Ranged : Mode::Melee;
    Champion he{{*world, entity},
                duellist,
                transform,
                movement,
                unit,
                attack,
                commander,
                Duel::style_of(Engine::Core::attack_family_of(
                    entity, unit.spawn_type, attack.current_mode)),
                delta_time};
    lead(he);
  }
}

} // namespace Game::Systems
