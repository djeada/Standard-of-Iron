#include "rpg_commander_damage.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "../../audio/cue_ids.h"
#include "../../core/commander_ride.h"
#include "../../core/component_commander.h"
#include "../../core/duellist.h"
#include "../../core/fighter_cue.h"
#include "../../core/world.h"
#include "../../formation/troop_role_registry.h"
#include "../../units/spawn_type.h"
#include "../combat_actions/melee_intent_solver.h"
#include "../combat_rules.h"
#include "../combat_system/combat_action_predicates.h"
#include "../combat_system/damage_application.h"
#include "../combat_system/formation_casualties.h"
#include "../combat_system/hit_feedback_processor.h"
#include "../combat_system/ridden_animal.h"
#include "../combat_system/target_rules.h"
#include "../formation_combat_geometry.h"
#include "body_wounds.h"
#include "rpg_bow_draw.h"
#include "rpg_damage_resolver.h"
#include "rpg_targeting.h"

namespace Game::Systems::RpgCombat {

namespace {

using Game::Commander::Skill;

struct GuardResolution {
  int damage{0};
  Engine::Core::RpgContactOutcome contact{Engine::Core::RpgContactOutcome::Damage};
};

// How much poise a blow costs a fighter caught mid-swing, per point of raw
// damage. Two ordinary blows can be traded through; the third breaks the swing.
constexpr float k_swing_poise_cost_per_damage = 4.0F;
// A champion takes the weight of the blow and not its damage. A heavy one knocks him
// out of his swing, a light one only when he is shaken already.
constexpr float k_duel_swing_poise_share = 2.0F;

constexpr float k_degrees_to_radians = 0.017453292519943295F;

constexpr float k_guard_stand_off = 0.28F;
constexpr float k_guard_plate_offset = 0.30F;
constexpr float k_guard_plate_radius = 0.60F;

constexpr float k_guard_low_coverage = 0.25F;
constexpr float k_guard_high_coverage = 2.10F;
constexpr float k_guard_contact_side_dot = -0.20F;

// The guard and the screen cue must see the same incoming direction. In a
// formation the man carrying the blow can be on the far side of the defender
// from his unit's centre. An arrow keeps the direction it was fired from.
auto blow_origin(Engine::Core::Entity* attacker,
                 Engine::Core::EntityID defender,
                 const CommanderDamageProfile& profile) -> std::optional<QVector3D> {
  if (profile.projectile_origin || attacker == nullptr) {
    return profile.projectile_origin;
  }
  if (auto const carrier = resolve_damage_carrier(*attacker, defender)) {
    return carrier->position;
  }
  auto const* body = attacker->get_component<Engine::Core::TransformComponent>();
  if (body == nullptr) {
    return std::nullopt;
  }
  return QVector3D(body->position.x, body->position.y, body->position.z);
}

auto contact_enters_guard_arc(const Engine::Core::TransformComponent& target,
                              const QVector3D& from,
                              float frontal_arc_dot,
                              std::optional<QVector3D> contact_point) -> bool {
  float const yaw = target.rotation.y * k_degrees_to_radians;
  QVector3D const forward(std::sin(yaw), 0.0F, std::cos(yaw));
  QVector3D const to_attacker(
      from.x() - target.position.x, 0.0F, from.z() - target.position.z);
  if (to_attacker.lengthSquared() <= 0.0001F ||
      QVector3D::dotProduct(forward, to_attacker.normalized()) < frontal_arc_dot) {
    return false;
  }
  if (!contact_point.has_value()) {
    return true;
  }

  float const local_height =
      (contact_point->y() - target.position.y) / std::max(0.05F, target.scale.y);
  if (local_height < k_guard_low_coverage || local_height > k_guard_high_coverage) {
    return false;
  }

  QVector3D const to_contact(contact_point->x() - target.position.x,
                             0.0F,
                             contact_point->z() - target.position.z);
  if (to_contact.lengthSquared() <= 0.0001F) {
    return true;
  }
  return QVector3D::dotProduct(forward, to_contact.normalized()) >=
         k_guard_contact_side_dot;
}

auto contact_meets_guard_plate(Engine::Core::Entity* target,
                               const Engine::Core::CommanderGuardComponent& guard,
                               std::optional<QVector3D> contact_point) -> bool {
  auto const* target_transform =
      target != nullptr ? target->get_component<Engine::Core::TransformComponent>()
                        : nullptr;
  if (target_transform == nullptr) {
    return false;
  }
  if (!contact_point.has_value()) {
    return true;
  }

  const float yaw = target_transform->rotation.y * k_degrees_to_radians;
  QVector3D const forward(std::sin(yaw), 0.0F, std::cos(yaw));
  QVector3D const right(forward.z(), 0.0F, -forward.x());
  float const scale = std::max(0.05F, target_transform->scale.y);
  QVector3D const chest(target_transform->position.x,
                        target_transform->position.y + k_hurt_body_chest_height * scale,
                        target_transform->position.z);
  QVector3D const plate_centre =
      chest + scale * ((forward * k_guard_stand_off) +
                       (right * guard.guard_dir_x * k_guard_plate_offset) +
                       (QVector3D(0.0F, 1.0F, 0.0F) * guard.guard_dir_y *
                        k_guard_plate_offset));

  float const settled =
      std::clamp(1.0F - (guard.guard_turn_rate /
                         (2.0F * Game::Systems::CombatActions::k_guard_slew_rate)),
                 0.45F,
                 1.0F);
  float const radius = k_guard_plate_radius * scale * settled;
  return (*contact_point - plate_centre).lengthSquared() <= radius * radius;
}

auto dodge_beats_contact(Engine::Core::Entity* target) -> bool {
  auto const* rpg = target != nullptr
                        ? target->get_component<Engine::Core::RpgHealthComponent>()
                        : nullptr;
  return rpg != nullptr && rpg->active && rpg->dodge_grace_remaining > 0.0F;
}

void apply_posture_pressure(Engine::Core::Entity* target, float pressure) {
  if (target == nullptr || pressure <= 0.0F) {
    return;
  }
  auto* commander = target->get_component<Engine::Core::CommanderComponent>();
  if (commander == nullptr) {
    return;
  }
  commander->posture =
      std::clamp(commander->posture + pressure, 0.0F, commander->posture_max);
}

auto has_punish_opening(const Engine::Core::Entity& target) -> bool {
  using namespace Engine::Core;
  auto const* combat = target.get_component<CombatStateComponent>();
  auto const* commander = target.get_component<CommanderComponent>();
  auto const* guard = target.get_component<CommanderGuardComponent>();
  return (combat != nullptr &&
          combat->animation_state == CombatAnimationState::WindUp) ||
         (commander != nullptr && commander->punish_window_remaining > 0.0F) ||
         (guard != nullptr && guard->guard_break_remaining > 0.0F);
}

// How much more a blow is worth that catches its man open, 1 when it does not. Rivals
// wait for each other's openings: that is where a duel is won.
[[nodiscard]] auto worth_of_an_opening(const Engine::Core::Entity& target,
                                       bool riposte,
                                       bool finisher) -> float {
  constexpr float k_riposte = 1.7F;
  constexpr float k_finisher = 1.35F;
  constexpr float k_rival_lies_open = 1.6F;
  constexpr float k_drawing_back = 1.22F;
  if (riposte) {
    return k_riposte;
  }
  bool const rival_lies_open =
      target.has_component<Engine::Core::CommanderComponent>() &&
      Combat::lies_open(target);
  if (!rival_lies_open && !has_punish_opening(target)) {
    return 1.0F;
  }
  return finisher ? k_finisher : rival_lies_open ? k_rival_lies_open : k_drawing_back;
}

void play_guard_cue(const Engine::Core::World& world,
                    const Engine::Core::Entity& target,
                    const Engine::Core::Entity* attacker,
                    const char* cue) {
  if (CombatRules::is_player_driven(&target)) {
    Engine::Core::publish_cue(target, cue);
  } else if (attacker != nullptr &&
             world.has<Engine::Core::DuellistComponent>(target.get_id())) {
    Engine::Core::publish_cue(*attacker, cue);
  }
}

// What a blow costs a commander's poise. One caught with his guard down pays more.
[[nodiscard]] auto
poise_cost(bool champion, float raw_damage, float posture_damage, bool open) -> float {
  if (!open) {
    return posture_damage;
  }
  return champion
             ? posture_damage * k_duel_swing_poise_share
             : std::max(raw_damage, posture_damage) * k_swing_poise_cost_per_damage;
}

auto resolve_perfect_guard(Engine::Core::World* world,
                           Engine::Core::Entity* target,
                           Engine::Core::Entity* attacker,
                           Engine::Core::CommanderGuardComponent& guard,
                           std::optional<QVector3D> contact_point,
                           const QVector3D& travel) -> bool {
  if (attacker == nullptr || guard.perfect_guard_remaining <= 0.0F ||
      !contact_meets_guard_plate(target, guard, contact_point)) {
    return false;
  }

  guard.perfect_guard_remaining = 0.0F;
  if (auto* commander = target->get_component<Engine::Core::CommanderComponent>()) {
    const float extra =
        commander->fpv_controlled && commander->progression.knows(Skill::Riposte)
            ? 0.5F
            : 0.0F;
    commander->riposte_window_remaining =
        std::max(commander->riposte_window_remaining, k_riposte_window_seconds + extra);
    commander->riposte_target_id = attacker->get_id();
    commander->posture = std::max(0.0F, commander->posture - 18.0F);
  }
  Game::Systems::Combat::add_or_extend_stagger(
      attacker, 0.75F, Engine::Core::StaggerTier::HeavyStagger);
  Game::Systems::Combat::apply_hit_feedback(
      attacker,
      target->get_id(),
      world,
      // His own weapon is thrown back at him.
      {.contact_point = contact_point,
       .weapon_speed = 6.5F,
       .travel = -travel,
       .reaction = Engine::Core::HitReactionKind::Stagger});
  if (auto const parried_slot =
          Game::Systems::Combat::preferred_formation_hit_slot(attacker, target);
      parried_slot.has_value()) {
    Game::Systems::Combat::publish_formation_hit(*attacker,
                                                 target->get_id(),
                                                 parried_slot,
                                                 Engine::Core::HitReactionKind::Stagger,
                                                 world,
                                                 contact_point,
                                                 1.30F);
  }
  return true;
}

void break_guard(Engine::Core::CommanderGuardComponent& guard,
                 Engine::Core::CommanderComponent& commander) {
  guard.guard_break_remaining = std::max(guard.guard_break_remaining, 1.0F);
  guard.rearm_requires_release = true;
  guard.active = false;
  guard.perfect_guard_remaining = 0.0F;
  commander.punish_window_remaining = std::max(commander.punish_window_remaining, 1.0F);
  commander.posture = commander.posture_max;
  commander.break_combo();
}

// A raised guard in the blow's path soaks it as posture. Posture that fills
// breaks the guard and lets the whole blow through, and so does a blow no
// guard can turn.
auto resolve_commander_guard(Engine::Core::Entity* target,
                             Engine::Core::CommanderGuardComponent& guard,
                             int damage,
                             const CommanderDamageProfile& profile) -> GuardResolution {
  using Engine::Core::RpgContactOutcome;
  // Authored pressure is in posture points. Using pooled army HP here made
  // even a single light hit from a commander almost break a fresh guard.
  float const pressure = profile.guard_pressure > 0.0F || profile.unblockable
                             ? profile.guard_pressure
                             : std::max(10.0F, static_cast<float>(damage) * 0.85F);
  auto* commander = target->get_component<Engine::Core::CommanderComponent>();
  const bool braced = !profile.unblockable && commander != nullptr &&
                      commander->fpv_controlled &&
                      commander->progression.knows(Skill::Guard);
  apply_posture_pressure(target, braced ? pressure * 0.8F : pressure);
  if (commander != nullptr && commander->posture >= commander->posture_max) {
    break_guard(guard, *commander);
    return {damage, RpgContactOutcome::GuardBreak};
  }
  if (profile.unblockable) {
    return {.damage = damage};
  }
  float const share = std::clamp(guard.damage_multiplier, 0.0F, 1.0F);
  return {static_cast<int>(std::lround(static_cast<float>(damage) * share)),
          RpgContactOutcome::Block};
}

// Writes the one record everything downstream reads: what happened to the
// blow, where it came from and what it cost.
void record_blow(Engine::Core::Entity& defender,
                 const std::optional<QVector3D>& origin,
                 Engine::Core::RpgContactOutcome outcome,
                 Engine::Core::BodyRegion region,
                 int damage) {
  auto* rpg = defender.get_component<Engine::Core::RpgHealthComponent>();
  auto const* transform = defender.get_component<Engine::Core::TransformComponent>();
  if (rpg == nullptr || transform == nullptr) {
    return;
  }
  auto const from =
      origin.value_or(QVector3D(transform->position.x, 0.0F, transform->position.z));
  auto const* unit = defender.get_component<Engine::Core::UnitComponent>();
  rpg->record({.outcome = outcome,
               .region = region,
               .bearing_degrees = blow_bearing_degrees(*transform, from.x(), from.z()),
               .severity = unit != nullptr && unit->max_health > 0
                               ? static_cast<float>(damage) /
                                     static_cast<float>(unit->max_health)
                               : 0.0F});
}

// What the animal under him loses to a blow that was meant for him and found it.
auto taken_by_his_mount(Engine::Core::World& world,
                        const Engine::Core::Entity& rider,
                        int damage,
                        Engine::Core::Entity* attacker,
                        const Combat::HitManner& manner) -> std::optional<int> {
  auto const mount = Engine::Core::mount_under(rider);
  return mount && Combat::finds_the_animal(*mount, attacker, manner)
             ? std::optional(Combat::strike_animal(
                   world, rider, *mount, damage, attacker, manner))
             : std::nullopt;
}

constexpr float k_shield_breaking_pressure = 22.0F;
constexpr float k_shield_cover_degrees = 65.0F;
constexpr float k_shield_damage_share = 0.40F;

// A soldier who carries a shield, faces the blow and is not committed to a
// swing of his own turns an ordinary blow on it. Heavy blows, blows from the
// flank and blows that catch him open go through.
auto shield_turns_blow(Engine::Core::World& world,
                       Engine::Core::Entity& target,
                       Engine::Core::EntityID attacker_id,
                       const CommanderDamageProfile& profile,
                       const std::optional<SoldierTarget>& soldier,
                       std::optional<QVector3D> contact_point) -> bool {
  auto const* unit = target.get_component<Engine::Core::UnitComponent>();
  auto const* body = target.get_component<Engine::Core::TransformComponent>();
  auto const* from = world.try_get<Engine::Core::TransformComponent>(attacker_id);
  if (unit == nullptr || body == nullptr || from == nullptr || profile.unblockable ||
      profile.guard_pressure <= 0.0F ||
      profile.guard_pressure >= k_shield_breaking_pressure ||
      target.has_component<Engine::Core::StaggerComponent>()) {
    return false;
  }
  auto defender = *body;
  if (soldier) {
    defender.position.x = soldier->position.x();
    defender.position.y = soldier->position.y();
    defender.position.z = soldier->position.z();
    defender.rotation.y = soldier->yaw_degrees;
  }
  auto const troop = Game::Units::spawn_typeToTroopType(unit->spawn_type);
  return troop.has_value() &&
         Game::Formation::has_role(
             Game::Formation::TroopRoleRegistry::instance().roles(*troop),
             Game::Formation::RoleTag::Shielded) &&
         contact_enters_guard_arc(
             defender,
             {from->position.x, from->position.y, from->position.z},
             std::cos(k_shield_cover_degrees * k_degrees_to_radians),
             contact_point);
}

} // namespace

CommanderDamageResult
deal_commander_attack_damage(Engine::Core::World* world,
                             Engine::Core::Entity* target,
                             int raw_damage,
                             Engine::Core::EntityID commander_id,
                             CommanderDamageProfile profile,
                             std::optional<std::uint16_t> target_soldier_slot,
                             std::optional<QVector3D> contact_point,
                             float impact_speed) {
  CommanderDamageResult result;
  if (world == nullptr || target == nullptr || raw_damage <= 0 || commander_id == 0) {
    return result;
  }

  auto* commander_entity = world->get_entity(commander_id);
  auto* commander =
      commander_entity != nullptr
          ? commander_entity->get_component<Engine::Core::CommanderComponent>()
          : nullptr;

  int damage = raw_damage;
  bool finisher_hit = false;
  bool power_strike_hit = false;
  if (commander != nullptr) {
    constexpr std::array<float, 4> k_combo_mult = {1.0F, 1.1F, 1.2F, 1.5F};
    int const combo_step =
        std::clamp(commander->combo_step, 0, commander->k_max_combo_step);
    finisher_hit = combo_step == commander->k_max_combo_step;
    const float training = commander->fpv_controlled && profile.swing
                               ? commander->progression.melee_multiplier()
                               : 1.0F;
    damage = static_cast<int>(
        std::roundf(static_cast<float>(damage) * k_combo_mult[combo_step] * training));
    if (commander->power_strike_active) {
      damage = static_cast<int>(std::roundf(static_cast<float>(damage) * 1.8F));
      power_strike_hit = true;
    }
  }

  bool const riposte = commander != nullptr &&
                       commander->riposte_window_remaining > 0.0F &&
                       commander->riposte_target_id == target->get_id();
  float const worth = worth_of_an_opening(*target, riposte, finisher_hit);
  bool const punish_opening = worth > 1.0F;
  damage = static_cast<int>(std::roundf(static_cast<float>(damage) * worth));

  auto const confirm_contact = [&]() {
    bool const blocked = result.blocked();
    // Mark an actual damage bonus. A heavy animation, a kill or shield
    // chip damage alone cannot turn an ordinary strike into a critical.
    result.critical =
        !blocked && result.effective_damage > 0 &&
        (result.critical || punish_opening || finisher_hit || power_strike_hit);
    if (commander != nullptr && (result.effective_damage > 0 || blocked)) {
      using Targets = Engine::Core::RpgCommanderTargetComponent;
      if (auto* targets =
              Engine::Core::get_or_add_component<Targets>(commander_entity)) {
        targets->confirm_contact(
            target->get_id(),
            target_soldier_slot.value_or(Targets::k_no_soldier_slot),
            result.killed_body(),
            blocked,
            result.critical);
      }
    }
    if (result.effective_damage > 0 && !blocked && commander != nullptr) {
      if (profile.swing) {
        commander->combo_window_remaining = commander->k_combo_window_seconds;
      }
      commander->power_strike_active = false;
      if (riposte) {
        commander->riposte_window_remaining = 0.0F;
        commander->riposte_target_id = 0;
      }
    }
  };

  if (auto* target_rpg = target->get_component<Engine::Core::RpgHealthComponent>();
      target_rpg != nullptr && target_rpg->active) {
    profile.direct_attack = true;
    result = deal_damage_to_rpg_commander(
        world, target, damage, commander_id, profile, contact_point, impact_speed);
    confirm_contact();
    return result;
  }

  bool const individual_contact = commander != nullptr &&
                                  target_soldier_slot.has_value() &&
                                  FormationCombat::has_formation_slots(*target);
  bool const caught_open = punish_opening || finisher_hit || power_strike_hit;
  // Only a blow traced onto one soldier's body knows where on him it landed.
  auto const struck_soldier =
      individual_contact ? resolve_soldier_target(*target, *target_soldier_slot)
                         : std::nullopt;
  if (!caught_open &&
      shield_turns_blow(
          *world, *target, commander_id, profile, struck_soldier, contact_point)) {
    result.contact = Engine::Core::RpgContactOutcome::Block;
  }
  auto const struck = struck_soldier.has_value()
                          ? struck_region(struck_soldier->position,
                                          struck_soldier->yaw_degrees,
                                          contact_point,
                                          profile.swing,
                                          struck_soldier->scale)
                          : Engine::Core::BodyRegion::Torso;
  damage = std::max(
      1,
      static_cast<int>(std::lround(
          static_cast<float>(damage) *
          (result.blocked() ? k_shield_damage_share : region_damage_scale(struck)))));
  if (individual_contact) {
    auto const& unit = *world->try_get<Engine::Core::UnitComponent>(target->get_id());
    int const count = FormationCombat::resolve_definition(unit).total_count;
    // A trace pays damage once per body it touches, against a pooled unit health bar.
    damage = std::min(damage, std::max(1, unit.max_health / std::max(1, count)));
  }
  auto const application = Game::Systems::Combat::apply_unit_damage(
      world,
      target,
      damage,
      commander_id,
      {.contact_point = contact_point,
       .soldier_slot = target_soldier_slot,
       .weapon_speed = impact_speed,
       .travel = profile.travel,
       .reaction = result.blocked() ? Engine::Core::HitReactionKind::Block
                                    : Engine::Core::HitReactionKind::Flinch,
       .direct_attack = true});
  result.effective_damage = application.applied_damage;
  result.queued_soldier_casualties = application.queued_soldier_casualties;
  result.killed = application.killed;
  result.critical = struck == Engine::Core::BodyRegion::Head;

  confirm_contact();
  if (application.applied_damage <= 0 || result.blocked()) {
    return result;
  }
  bool const heavy_impact = caught_open || profile.posture_damage >= 28.0F ||
                            impact_speed >= 6.8F ||
                            struck == Engine::Core::BodyRegion::Head;
  auto const* target_unit =
      world->try_get<Engine::Core::UnitComponent>(target->get_id());
  if (heavy_impact && target_unit != nullptr && target_unit->health > 0) {
    auto const react_slot = target_soldier_slot.has_value()
                                ? target_soldier_slot
                                : Game::Systems::Combat::preferred_formation_hit_slot(
                                      target, commander_entity);
    Game::Systems::Combat::publish_formation_hit(*target,
                                                 commander_id,
                                                 react_slot,
                                                 Engine::Core::HitReactionKind::Stagger,
                                                 world,
                                                 contact_point,
                                                 finisher_hit ? 1.35F : 1.18F);
  }
  if (individual_contact) {
    return result;
  }
  if (profile.posture_damage > 0.0F && !Combat::is_building(target)) {
    result.poise_broken = Combat::spend_poise(*target, profile.posture_damage);
  }
  if (punish_opening || finisher_hit) {
    auto tier = finisher_hit ? Engine::Core::StaggerTier::Knockback
                             : Engine::Core::StaggerTier::HeavyStagger;
    Game::Systems::Combat::add_or_extend_stagger(
        target, finisher_hit ? 0.75F : 0.45F, tier);
  } else if (application.applied_damage >= 20 && profile.posture_damage <= 0.0F) {
    Game::Systems::Combat::add_or_extend_stagger(
        target, 0.15F, Engine::Core::StaggerTier::LightFlinch);
  }

  return result;
}

CommanderDamageResult
deal_damage_to_rpg_commander(Engine::Core::World* world,
                             Engine::Core::Entity* commander,
                             int raw_damage,
                             Engine::Core::EntityID attacker_id,
                             CommanderDamageProfile profile,
                             std::optional<QVector3D> contact_point,
                             float impact_speed) {
  using Engine::Core::RpgContactOutcome;
  CommanderDamageResult result;
  if (world == nullptr || commander == nullptr || raw_damage <= 0) {
    return result;
  }
  auto const* transform = commander->get_component<Engine::Core::TransformComponent>();
  auto const struck = transform != nullptr
                          ? struck_region(QVector3D(transform->position.x,
                                                    transform->position.y,
                                                    transform->position.z),
                                          transform->rotation.y,
                                          contact_point,
                                          profile.swing,
                                          transform->scale.y)
                          : Engine::Core::BodyRegion::Torso;

  auto* attacker = world->get_entity(attacker_id);
  auto const origin = blow_origin(attacker, commander->get_id(), profile);
  auto const direction = origin ? origin : contact_point;
  if (auto const taken = taken_by_his_mount(
          *world,
          *commander,
          raw_damage,
          attacker,
          {.contact_point = contact_point,
           .projectile_multiplier =
               profile.projectile_origin ? std::optional(1.0F) : std::nullopt,
           .weapon_speed = impact_speed,
           .travel = profile.travel,
           .direct_attack = profile.direct_attack})) {
    result.effective_damage = *taken;
    record_blow(
        *commander, direction, result.contact, Engine::Core::BodyRegion::Legs, *taken);
    return result;
  }
  if (dodge_beats_contact(commander)) {
    result.contact = RpgContactOutcome::Dodge;
    record_blow(*commander, direction, result.contact, struck, 0);
    return result;
  }

  auto* shield = commander->get_component<Engine::Core::CommanderGuardComponent>();
  bool const covered = shield != nullptr && shield->active &&
                       shield->guard_break_remaining <= 0.0F && transform != nullptr &&
                       origin &&
                       contact_enters_guard_arc(
                           *transform, *origin, shield->frontal_arc_dot, contact_point);
  if (covered && !profile.unblockable &&
      resolve_perfect_guard(
          world, commander, attacker, *shield, contact_point, profile.travel)) {
    result.contact = RpgContactOutcome::PerfectGuard;
    play_guard_cue(
        *world, *commander, attacker, Game::Audio::Cue::k_combat_perfect_guard);
    record_blow(*commander, direction, result.contact, struck, 0);
    return result;
  }

  GuardResolution const guard =
      covered ? resolve_commander_guard(commander, *shield, raw_damage, profile)
              : GuardResolution{.damage = raw_damage};
  result.contact = guard.contact;
  if (result.guard_broken()) {
    play_guard_cue(
        *world, *commander, attacker, Game::Audio::Cue::k_combat_guard_break);
  } else if (result.blocked()) {
    play_guard_cue(*world, *commander, attacker, Game::Audio::Cue::k_combat_block);
  }

  auto const rpg_result = resolve_rpg_damage(
      world,
      commander,
      guard.damage,
      attacker_id,
      struck,
      {.contact_point = contact_point,
       .weapon_speed = impact_speed,
       .travel = profile.travel,
       .reaction = result.blocked() ? Engine::Core::HitReactionKind::Block
                                    : Engine::Core::HitReactionKind::Flinch,
       .direct_attack = profile.direct_attack});
  result.effective_damage = rpg_result.effective_damage;
  result.killed = rpg_result.killed;
  result.critical = !result.blocked() && result.effective_damage > 0 &&
                    struck == Engine::Core::BodyRegion::Head;
  if (auto const outcome = result.outcome()) {
    record_blow(*commander, direction, *outcome, struck, result.effective_damage);
  }

  if (rpg_result.effective_damage <= 0 || result.blocked()) {
    return result;
  }

  bool const heavy_blow = raw_damage >= 24 || profile.posture_damage >= 28.0F;
  if (result.guard_broken()) {
    Game::Systems::Combat::add_or_extend_stagger(
        commander, 0.65F, Engine::Core::StaggerTier::GuardBreak);
  } else {
    // Spend poise once per blow. A vulnerable swing raises the cost of the
    // same test, and the authored reaction consumes its result.
    bool const open = has_punish_opening(*commander) &&
                      !commander->has_component<Engine::Core::StaggerComponent>();
    float const base = static_cast<float>(raw_damage);
    float const cost =
        poise_cost(world->has<Engine::Core::DuellistComponent>(commander->get_id()),
                   base,
                   profile.posture_damage,
                   open);
    result.poise_broken = cost > 0.0F && Combat::spend_poise(*commander, cost);
    if (open && result.poise_broken) {
      Combat::add_or_extend_stagger(commander,
                                    heavy_blow ? 0.32F : 0.16F,
                                    heavy_blow
                                        ? Engine::Core::StaggerTier::HeavyStagger
                                        : Engine::Core::StaggerTier::LightFlinch);
    }
    apply_posture_pressure(commander,
                           profile.posture_damage > 0.0F
                               ? profile.posture_damage
                               : std::max(6.0F, base * 0.25F));
  }
  auto* aim =
      world->try_get<Engine::Core::RpgCommanderAimComponent>(commander->get_id());
  auto* action =
      world->try_get<Engine::Core::RpgCommanderActionComponent>(commander->get_id());
  if (aim != nullptr && action != nullptr) {
    (void)unsettle_bow_draw(*aim, *action, heavy_blow);
  }
  return result;
}

} // namespace Game::Systems::RpgCombat
