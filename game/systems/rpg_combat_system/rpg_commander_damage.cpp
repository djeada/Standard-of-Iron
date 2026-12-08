#include "rpg_commander_damage.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "../../core/component_commander.h"
#include "../../core/event_manager.h"
#include "../../core/world.h"
#include "../../formation/troop_role_registry.h"
#include "../../units/spawn_type.h"
#include "../combat_actions/melee_intent_solver.h"
#include "../combat_system/damage_application.h"
#include "../combat_system/formation_casualties.h"
#include "../combat_system/hit_feedback_processor.h"
#include "../formation_combat_geometry.h"
#include "body_wounds.h"
#include "rpg_bow_draw.h"
#include "rpg_damage_resolver.h"
#include "rpg_targeting.h"

namespace Game::Systems::RpgCombat {

namespace {

struct GuardResolution {
  int damage{0};
  bool blocked{false};
  bool guard_broken{false};
};

// How much poise a blow costs a fighter caught mid-swing, per point of raw
// damage. Two ordinary blows can be traded through; the third breaks the swing.
constexpr float k_swing_poise_cost_per_damage = 4.0F;

constexpr float k_degrees_to_radians = 0.017453292519943295F;

constexpr float k_guard_chest_height = 1.05F;
constexpr float k_guard_stand_off = 0.28F;
constexpr float k_guard_plate_offset = 0.30F;
constexpr float k_guard_plate_radius = 0.60F;

constexpr float k_guard_low_coverage = 0.25F;
constexpr float k_guard_high_coverage = 2.10F;
constexpr float k_guard_contact_side_dot = -0.20F;

auto attack_comes_from_the_front(const Engine::Core::TransformComponent& target,
                                 const Engine::Core::TransformComponent& attacker,
                                 float frontal_arc_dot) -> bool {
  const float yaw = target.rotation.y * k_degrees_to_radians;
  const QVector3D forward(std::sin(yaw), 0.0F, std::cos(yaw));
  QVector3D to_attacker(attacker.position.x - target.position.x,
                        0.0F,
                        attacker.position.z - target.position.z);
  if (to_attacker.lengthSquared() <= 0.0001F) {
    return false;
  }
  to_attacker.normalize();
  return QVector3D::dotProduct(forward, to_attacker) >= frontal_arc_dot;
}

auto contact_enters_guard_arc(Engine::Core::Entity* target,
                              Engine::Core::Entity* attacker,
                              const Engine::Core::CommanderGuardComponent& guard,
                              std::optional<QVector3D> contact_point) -> bool {
  auto const* target_transform =
      target != nullptr ? target->get_component<Engine::Core::TransformComponent>()
                        : nullptr;
  auto const* attacker_transform =
      attacker != nullptr ? attacker->get_component<Engine::Core::TransformComponent>()
                          : nullptr;
  if (target_transform == nullptr || attacker_transform == nullptr) {
    return false;
  }
  if (!attack_comes_from_the_front(
          *target_transform, *attacker_transform, guard.frontal_arc_dot)) {
    return false;
  }
  if (!contact_point.has_value()) {
    return true;
  }

  float const local_height = contact_point->y() - target_transform->position.y;
  if (local_height < k_guard_low_coverage || local_height > k_guard_high_coverage) {
    return false;
  }

  const float yaw = target_transform->rotation.y * k_degrees_to_radians;
  QVector3D const forward(std::sin(yaw), 0.0F, std::cos(yaw));
  QVector3D const to_contact(contact_point->x() - target_transform->position.x,
                             0.0F,
                             contact_point->z() - target_transform->position.z);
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
  QVector3D const chest(target_transform->position.x,
                        target_transform->position.y + k_guard_chest_height,
                        target_transform->position.z);
  QVector3D const plate_centre =
      chest + (forward * k_guard_stand_off) +
      (right * guard.guard_dir_x * k_guard_plate_offset) +
      (QVector3D(0.0F, 1.0F, 0.0F) * guard.guard_dir_y * k_guard_plate_offset);

  float const settled =
      std::clamp(1.0F - (guard.guard_turn_rate /
                         (2.0F * Game::Systems::CombatActions::k_guard_slew_rate)),
                 0.45F,
                 1.0F);
  float const radius = k_guard_plate_radius * settled;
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

auto has_punish_opening(Engine::Core::Entity* target) -> bool {
  if (target == nullptr) {
    return false;
  }
  if (auto* combat_state =
          target->get_component<Engine::Core::CombatStateComponent>()) {
    if (combat_state->animation_state == Engine::Core::CombatAnimationState::WindUp) {
      return true;
    }
  }
  if (auto* commander = target->get_component<Engine::Core::CommanderComponent>()) {
    if (commander->punish_window_remaining > 0.0F) {
      return true;
    }
  }
  if (auto* guard = target->get_component<Engine::Core::CommanderGuardComponent>()) {
    if (guard->guard_break_remaining > 0.0F) {
      return true;
    }
  }
  return false;
}

auto is_player_controlled_commander(Engine::Core::Entity* entity) -> bool {
  auto const* commander =
      entity != nullptr ? entity->get_component<Engine::Core::CommanderComponent>()
                        : nullptr;
  return commander != nullptr && commander->fpv_controlled;
}

void play_guard_cue(Engine::Core::Entity* target, const char* cue_id) {
  if (!is_player_controlled_commander(target)) {
    return;
  }
  Engine::Core::EventManager::instance().publish(Engine::Core::AudioCueEvent(cue_id));
}

auto resolve_perfect_guard(Engine::Core::World* world,
                           Engine::Core::Entity* target,
                           Engine::Core::EntityID attacker_id,
                           std::optional<QVector3D> contact_point) -> bool {
  if (world == nullptr || target == nullptr || attacker_id == 0) {
    return false;
  }

  auto* guard = target->get_component<Engine::Core::CommanderGuardComponent>();
  auto* attacker = world->get_entity(attacker_id);
  if (guard == nullptr || attacker == nullptr || !guard->active ||
      guard->guard_break_remaining > 0.0F || guard->perfect_guard_remaining <= 0.0F ||
      !contact_enters_guard_arc(target, attacker, *guard, contact_point) ||
      !contact_meets_guard_plate(target, *guard, contact_point)) {
    return false;
  }

  guard->perfect_guard_remaining = 0.0F;
  if (auto* commander = target->get_component<Engine::Core::CommanderComponent>()) {
    commander->riposte_window_remaining =
        std::max(commander->riposte_window_remaining, k_riposte_window_seconds);
    commander->riposte_target_id = attacker_id;
    commander->posture = std::max(0.0F, commander->posture - 18.0F);
  }
  Game::Systems::Combat::add_or_extend_stagger(
      attacker, 0.75F, Engine::Core::StaggerTier::HeavyStagger);
  Game::Systems::Combat::apply_hit_feedback(
      attacker,
      target->get_id(),
      world,
      Engine::Core::HitReactionKind::Recoil,
      {.contact_point = contact_point, .weapon_speed = 6.5F});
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
}

// A raised guard in the blow's path soaks it as posture. Posture that fills
// breaks the guard and lets the whole blow through, and so does a blow no
// guard can turn.
auto resolve_commander_guard(Engine::Core::World* world,
                             Engine::Core::Entity* target,
                             int damage,
                             Engine::Core::EntityID attacker_id,
                             CommanderDamageProfile profile,
                             std::optional<QVector3D> contact_point)
    -> GuardResolution {
  GuardResolution result{.damage = damage};
  if (world == nullptr || target == nullptr || attacker_id == 0 || damage <= 0) {
    return result;
  }

  auto* guard = target->get_component<Engine::Core::CommanderGuardComponent>();
  auto* attacker = world->get_entity(attacker_id);
  if (guard == nullptr || attacker == nullptr || !guard->active ||
      guard->guard_break_remaining > 0.0F ||
      !contact_enters_guard_arc(target, attacker, *guard, contact_point)) {
    return result;
  }

  float const authored_pressure = std::max(0.0F, profile.guard_pressure);
  apply_posture_pressure(
      target,
      profile.unblockable
          ? authored_pressure
          : std::max({10.0F, static_cast<float>(damage) * 0.85F, authored_pressure}));
  auto* commander = target->get_component<Engine::Core::CommanderComponent>();
  result.guard_broken =
      commander != nullptr && commander->posture >= commander->posture_max;
  if (result.guard_broken) {
    break_guard(*guard, *commander);
  }
  result.blocked = !profile.unblockable && !result.guard_broken;
  if (result.blocked) {
    result.damage = std::max(
        0,
        static_cast<int>(std::round(static_cast<float>(damage) *
                                    std::clamp(guard->damage_multiplier, 0.0F, 1.0F))));
  }
  return result;
}

// Writes the one record everything downstream reads: what happened to the
// blow, where it came from and what it cost.
void record_blow(Engine::Core::World& world,
                 Engine::Core::Entity& defender,
                 Engine::Core::EntityID attacker_id,
                 std::optional<QVector3D> contact_point,
                 Engine::Core::RpgContactOutcome outcome,
                 Engine::Core::BodyRegion region,
                 int damage) {
  auto* rpg = defender.get_component<Engine::Core::RpgHealthComponent>();
  auto const* transform = defender.get_component<Engine::Core::TransformComponent>();
  if (rpg == nullptr || transform == nullptr) {
    return;
  }
  auto const* attacker_transform =
      world.try_get<Engine::Core::TransformComponent>(attacker_id);
  QVector3D const from =
      attacker_transform != nullptr
          ? QVector3D(
                attacker_transform->position.x, 0.0F, attacker_transform->position.z)
          : contact_point.value_or(
                QVector3D(transform->position.x, 0.0F, transform->position.z));
  auto const* unit = defender.get_component<Engine::Core::UnitComponent>();
  rpg->record({.outcome = outcome,
               .region = region,
               .bearing_degrees = blow_bearing_degrees(*transform, from.x(), from.z()),
               .severity = unit != nullptr && unit->max_health > 0
                               ? static_cast<float>(damage) /
                                     static_cast<float>(unit->max_health)
                               : 0.0F});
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
                       const CommanderDamageProfile& profile) -> bool {
  auto const* unit = target.get_component<Engine::Core::UnitComponent>();
  auto const* body = target.get_component<Engine::Core::TransformComponent>();
  auto const* from = world.try_get<Engine::Core::TransformComponent>(attacker_id);
  if (unit == nullptr || body == nullptr || from == nullptr || profile.unblockable ||
      profile.guard_pressure <= 0.0F ||
      profile.guard_pressure >= k_shield_breaking_pressure ||
      target.has_component<Engine::Core::StaggerComponent>()) {
    return false;
  }
  auto const troop = Game::Units::spawn_typeToTroopType(unit->spawn_type);
  return troop.has_value() &&
         Game::Formation::has_role(
             Game::Formation::TroopRoleRegistry::instance().roles(*troop),
             Game::Formation::RoleTag::Shielded) &&
         std::abs(blow_bearing_degrees(*body, from->position.x, from->position.z)) <=
             k_shield_cover_degrees;
}

void mark_commander_hit(Engine::Core::CommanderComponent& commander,
                        int combo_step,
                        bool power_strike_hit) {

  commander.just_struck_enemy = true;
  commander.last_strike_combo_step = static_cast<std::uint8_t>(combo_step);
  if (power_strike_hit) {
    commander.power_strike_active = false;
  }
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
  int combo_step = 0;
  bool finisher_hit = false;
  bool power_strike_hit = false;
  if (commander != nullptr) {
    constexpr std::array<float, 4> k_combo_mult = {1.0F, 1.1F, 1.2F, 1.5F};
    combo_step = std::min(commander->combo_step, 3);
    finisher_hit = combo_step >= 3;
    damage = static_cast<int>(
        std::roundf(static_cast<float>(damage) * k_combo_mult[combo_step]));
    if (commander->power_strike_active) {
      damage = static_cast<int>(std::roundf(static_cast<float>(damage) * 1.8F));
      power_strike_hit = true;
    }
  }

  bool const riposte = commander != nullptr &&
                       commander->riposte_window_remaining > 0.0F &&
                       commander->riposte_target_id == target->get_id();
  bool const punish_opening = riposte || has_punish_opening(target);
  if (punish_opening) {
    float const punish_multiplier = finisher_hit ? 1.35F : 1.22F;
    damage =
        static_cast<int>(std::roundf(static_cast<float>(damage) * punish_multiplier));
  }

  if (auto* target_rpg = target->get_component<Engine::Core::RpgHealthComponent>();
      target_rpg != nullptr && target_rpg->active) {
    result = deal_damage_to_rpg_commander(
        world, target, damage, commander_id, profile, contact_point, impact_speed);
    if (result.effective_damage > 0 && commander != nullptr) {
      mark_commander_hit(*commander, combo_step, power_strike_hit);
      if (riposte) {
        commander->riposte_window_remaining = 0.0F;
        commander->riposte_target_id = 0;
      }
    }
    return result;
  }

  bool const individual_contact = commander != nullptr &&
                                  target_soldier_slot.has_value() &&
                                  FormationCombat::has_formation_slots(*target);
  bool const caught_open = punish_opening || finisher_hit || power_strike_hit;
  result.blocked =
      !caught_open && shield_turns_blow(*world, *target, commander_id, profile);
  // Only a blow traced onto one soldier's body knows where on him it landed.
  auto const struck_soldier =
      individual_contact ? resolve_soldier_target(*target, *target_soldier_slot)
                         : std::nullopt;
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
          (result.blocked ? k_shield_damage_share : region_damage_scale(struck)))));
  if (individual_contact) {
    auto const& unit = *world->try_get<Engine::Core::UnitComponent>(target->get_id());
    int const count = FormationCombat::resolve_definition(unit).total_count;
    // A trace pays damage once per body it touches, against a pooled unit health bar.
    damage = std::min(damage, std::max(1, unit.max_health / std::max(1, count)));
  }
  auto const application =
      Game::Systems::Combat::apply_unit_damage(world,
                                               target,
                                               damage,
                                               commander_id,
                                               contact_point,
                                               target_soldier_slot,
                                               impact_speed,
                                               {.on_shield = result.blocked});
  result.effective_damage = application.applied_damage;
  result.queued_soldier_casualties = application.queued_soldier_casualties;
  result.killed = application.killed;

  if (application.applied_damage > 0) {
    if (commander_entity != nullptr) {
      if (auto* targets = Engine::Core::get_or_add_component<
              Engine::Core::RpgCommanderTargetComponent>(commander_entity)) {
        targets->recent_hit_target_id = target->get_id();
        targets->recent_hit_soldier_slot = target_soldier_slot.value_or(
            Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot);
        targets->recent_hit_timer = 0.28F;
        targets->recent_hit_killed = result.killed;
        ++targets->hit_confirm_sequence;
      }
    }
    if (commander != nullptr) {
      mark_commander_hit(*commander, combo_step, power_strike_hit);
      if (riposte) {
        commander->riposte_window_remaining = 0.0F;
        commander->riposte_target_id = 0;
      }
    }
    if (result.blocked) {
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
      Game::Systems::Combat::publish_formation_hit(
          *target,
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
    if (punish_opening || finisher_hit) {
      auto tier = finisher_hit ? Engine::Core::StaggerTier::Knockback
                               : Engine::Core::StaggerTier::HeavyStagger;
      Game::Systems::Combat::add_or_extend_stagger(
          target, finisher_hit ? 0.75F : 0.45F, tier);
    } else if (application.applied_damage >= 20 && profile.posture_damage <= 0.0F) {
      Game::Systems::Combat::add_or_extend_stagger(
          target, 0.15F, Engine::Core::StaggerTier::LightFlinch);
    }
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

  if (dodge_beats_contact(commander)) {
    result.dodged = true;
    record_blow(*world,
                *commander,
                attacker_id,
                contact_point,
                RpgContactOutcome::Dodge,
                struck,
                0);
    return result;
  }

  if (!profile.unblockable &&
      resolve_perfect_guard(world, commander, attacker_id, contact_point)) {
    result.perfect_guarded = true;
    result.blocked = true;
    play_guard_cue(commander, "combat.perfect_guard");
    record_blow(*world,
                *commander,
                attacker_id,
                contact_point,
                RpgContactOutcome::PerfectGuard,
                struck,
                0);
    return result;
  }

  GuardResolution const guard = resolve_commander_guard(
      world, commander, raw_damage, attacker_id, profile, contact_point);
  result.blocked = guard.blocked;
  result.guard_broken = guard.guard_broken;
  if (result.guard_broken) {
    play_guard_cue(commander, "combat.guard_break");
  } else if (result.blocked) {
    play_guard_cue(commander, "combat.block");
  }

  auto const rpg_result = resolve_rpg_damage(
      world, commander, guard.damage, attacker_id, struck, contact_point, impact_speed);
  result.effective_damage = rpg_result.effective_damage;
  result.killed = rpg_result.killed;
  if (auto const outcome = result.outcome()) {
    record_blow(*world,
                *commander,
                attacker_id,
                contact_point,
                *outcome,
                struck,
                result.effective_damage);
  }

  if (rpg_result.effective_damage <= 0 || result.blocked) {
    return result;
  }

  bool const heavy_blow = raw_damage >= 24 || profile.posture_damage >= 28.0F;
  if (result.guard_broken) {
    Game::Systems::Combat::add_or_extend_stagger(
        commander, 0.65F, Engine::Core::StaggerTier::GuardBreak);
  } else if (has_punish_opening(commander) &&
             !commander->has_component<Engine::Core::StaggerComponent>() &&
             Game::Systems::Combat::spend_poise(
                 *commander,
                 std::max(static_cast<float>(raw_damage), profile.posture_damage) *
                     k_swing_poise_cost_per_damage)) {
    // Caught open, a fighter loses his swing only once his poise is spent. A
    // crowd landing ordinary blows cannot hold him staggered.
    Game::Systems::Combat::add_or_extend_stagger(
        commander,
        heavy_blow ? 0.32F : 0.16F,
        heavy_blow ? Engine::Core::StaggerTier::HeavyStagger
                   : Engine::Core::StaggerTier::LightFlinch);
  }

  apply_posture_pressure(
      commander,
      std::max({6.0F,
                static_cast<float>(rpg_result.effective_damage) * 0.25F,
                profile.posture_damage}));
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
