#include "rts_melee_contact.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "../../core/rampager.h"
#include "../../core/world.h"
#include "../combat_rules.h"
#include "../formation_combat_geometry.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "action_contact_damage.h"
#include "combat_action_predicates.h"
#include "combat_hit_resolver.h"
#include "combat_utils.h"
#include "commander_signature_effects.h"
#include "damage_application.h"
#include "damage_processor.h"
#include "formation_casualties.h"
#include "game/util/planar_math.h"
#include "melee_exchange.h"
#include "ridden_animal.h"
#include "weapon_contact_marks.h"

namespace Game::Systems::Combat {

namespace {

// Army blows resolve once at the contact event. Keep the wound, sound and
// hit reaction on the same pair of soldiers even if a casualty closes the rank.
[[nodiscard]] auto exchange_contact(Engine::Core::Entity& attacker,
                                    Engine::Core::Entity& target,
                                    const Engine::Core::TransformComponent& from,
                                    const Engine::Core::TransformComponent& to,
                                    std::optional<std::uint16_t> slot,
                                    bool on_shield) -> QVector3D {
  auto const* unit = target.get_component<Engine::Core::UnitComponent>();
  bool const mounted = unit != nullptr && Game::Units::is_cavalry(unit->spawn_type);
  float const scale = std::max(0.05F, to.scale.y);
  float const height = mounted ? 1.58F : (on_shield ? 1.24F : 1.12F);
  // A man up on an animal is struck where he sits, unless the blow finds the animal.
  auto const mount = Engine::Core::mount_under(target);
  float const lift =
      mount && !finds_the_animal(*mount, &attacker, {}) ? mount->lift(scale) : 0.0F;
  QVector3D point(to.position.x, to.position.y + lift + scale * height, to.position.z);
  auto const* formation =
      target.get_component<Engine::Core::FormationPresentationComponent>();
  if (slot && formation && *slot < formation->soldiers.size() &&
      formation->soldiers[*slot].world_motion_valid) {
    auto const& soldier = formation->soldiers[*slot];
    point = {soldier.world_x, point.y() + soldier.elevation, soldier.world_z};
  } else if (slot) {
    auto const body = RpgCombat::resolve_soldier_target(target, *slot);
    if (body && body->soldier_slot == *slot) {
      point.setX(body->position.x());
      point.setZ(body->position.z());
    }
  }

  QVector3D origin(from.position.x, point.y(), from.position.z);
  if (auto const carrier =
          RpgCombat::resolve_damage_carrier(attacker, target.get_id())) {
    origin.setX(carrier->position.x());
    origin.setZ(carrier->position.z());
  }
  auto const toward_blade = origin - point;
  float const depth = scale * (on_shield ? 0.41F : 0.22F);
  return point + toward_blade.normalized() * std::min(depth, toward_blade.length());
}

void present_melee_exchange(Engine::Core::World& world,
                            Engine::Core::Entity& attacker,
                            Engine::Core::Entity& target,
                            const MeleeExchangeBeat& beat,
                            const HitManner& hit) {
  using Outcome = Engine::Core::RpgContactOutcome;
  if (!hit.contact_point) {
    return;
  }
  auto const& point = *hit.contact_point;
  auto const show = [&](Outcome outcome, float intensity) {
    show_weapon_contact(
        world,
        target,
        {.point = point,
         .travel = hit.travel,
         .outcome = outcome,
         .intensity = intensity,
         .personal = CombatRules::is_personal_blow(&attacker, &target)});
  };
  switch (beat.outcome) {
  case MeleeExchangeOutcome::Blocked:
    show(Outcome::Block, 0.90F);
    break;
  case MeleeExchangeOutcome::Evaded:
    // An evasion is the one beat with no damage to drive the reaction.
    apply_hit_feedback(&target, attacker.get_id(), &world, hit);
    publish_formation_hit(
        target, attacker.get_id(), hit.soldier_slot, hit.reaction, &world, point);
    show(Outcome::Dodge, 0.60F);
    break;
  case MeleeExchangeOutcome::Heavy:
    show(Outcome::Damage, 1.25F);
    break;
  case MeleeExchangeOutcome::Clean:
  case MeleeExchangeOutcome::Plain:
    show(Outcome::Damage, 0.72F);
    break;
  }
  if (beat.attacker_recoils) {
    apply_hit_feedback(&attacker,
                       target.get_id(),
                       &world,
                       {.reaction = Engine::Core::HitReactionKind::Recoil});
  }
}

void record_melee_hit_on_action(Engine::Core::RpgCommanderActionComponent& action,
                                Engine::Core::EntityID target_id,
                                int damage) {
  action.last_hit_target_id = target_id;
  action.last_damage = damage;
  if (action.hit_target_count < action.hit_target_ids.size()) {
    action.hit_target_ids[action.hit_target_count++] = target_id;
  }
}

void land_commander_blow(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::Entity& target,
    Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const Engine::Core::TransformComponent& from) {
  // Army combat can select the nearest live soldier at the authored contact
  // event. The actual damage, reaction, collateral and hit confirmation all
  // follow the same path as a weapon traced frame by frame on the ground.
  auto const targets = RpgCombat::live_soldier_targets(target);
  if (targets.empty()) {
    return;
  }
  QVector3D const origin(from.position.x,
                         from.position.y +
                             from.scale.y * RpgCombat::k_hurt_body_chest_height,
                         from.position.z);
  auto const& body = *std::min_element(
      targets.begin(), targets.end(), [&](const auto& a, const auto& b) {
        return (a.position - origin).lengthSquared() <
               (b.position - origin).lengthSquared();
      });
  land_weapon_contact(
      world,
      attacker,
      action,
      definition,
      {.attacker_id = attacker.get_id(),
       .target_id = body.entity_id,
       .target_soldier_slot = body.soldier_slot,
       .contact_point = RpgCombat::hurt_body_contact_point(body, origin),
       .distance = RpgCombat::horizontal_distance(origin, body.position),
       .contact_speed = k_reference_weapon_speed});
}

[[nodiscard]] auto
faces(float yaw_degrees, const QVector3D& from, const QVector3D& to) -> bool {
  constexpr float k_widest_swing_degrees = 80.0F;
  constexpr float k_radians = std::numbers::pi_v<float> / 180.0F;
  float const dx = to.x() - from.x();
  float const dz = to.z() - from.z();
  float const yaw = yaw_degrees * k_radians;
  float const facing = (std::sin(yaw) * dx + std::cos(yaw) * dz) /
                       std::max(Game::Systems::planar_length(dx, dz), 0.0001F);
  return facing >= std::cos(k_widest_swing_degrees * k_radians);
}

[[nodiscard]] auto
swing_is_within_facing_cone(Engine::Core::World& world,
                            Engine::Core::Entity& attacker,
                            Engine::Core::Entity& target,
                            const Engine::Core::TransformComponent& attacker_transform,
                            const Engine::Core::TransformComponent& target_transform,
                            float reach) -> bool {
  auto const* attack = world.try_get<Engine::Core::AttackComponent>(attacker.get_id());
  bool const attacker_has_ranks = FormationCombat::has_formation_slots(attacker);
  bool const soldiers_face_the_animal =
      world.has<Engine::Core::WildlifeComponent>(target.get_id()) && attacker_has_ranks;
  bool const soldiers_face_their_lock =
      attack != nullptr && attack->melee_locked_on(target.get_id()) &&
      attacker_has_ranks && FormationCombat::has_formation_slots(target);
  if (soldiers_face_the_animal || soldiers_face_their_lock) {
    return true;
  }
  if (attacker_has_ranks) {
    // The man who strikes must have an enemy in front of him. The middle of
    // the enemy unit says nothing about that: a rider in its ranks has often
    // passed it.
    if (auto const carrier =
            RpgCombat::resolve_damage_carrier(attacker, target.get_id())) {
      auto const men = RpgCombat::live_soldier_targets(target);
      return std::ranges::any_of(men, [&](auto const& man) {
        return RpgCombat::horizontal_distance(carrier->position, man.position) <=
                   reach + man.body_radius &&
               faces(carrier->yaw_degrees, carrier->position, man.position);
      });
    }
  }
  return faces(attacker_transform.rotation.y,
               {attacker_transform.position.x, 0.0F, attacker_transform.position.z},
               {target_transform.position.x, 0.0F, target_transform.position.z});
}

[[nodiscard]] auto target_is_in_reach(
    Engine::Core::Entity& attacker,
    Engine::Core::Entity& target,
    const Engine::Core::TransformComponent& attacker_transform,
    const Engine::Core::TransformComponent& target_transform,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    float distance) -> bool {
  auto const* attack = attacker.get_component<Engine::Core::AttackComponent>();
  auto const* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  bool const advanced_commander_melee =
      is_advanced_rts_commander_melee(attacker, definition);
  float const reach =
      rts_melee_reach(attack, commander, definition, advanced_commander_melee);
  bool in_range =
      is_in_range(&attacker,
                  &target,
                  reach + Engine::Core::AttackComponent::k_melee_contact_range_grace);
  if (advanced_commander_melee && !is_building(&target)) {
    float const effective_reach =
        reach + Engine::Core::AttackComponent::k_melee_contact_range_grace +
        combat_radius(&target);
    bool const height_valid =
        attack == nullptr ||
        std::abs(target_transform.position.y - attacker_transform.position.y) <=
            attack->max_height_difference;
    in_range = distance <= effective_reach && height_valid &&
               !structure_separates_combatants(&attacker, &target);
  }
  return in_range;
}

} // namespace

void resolve_rts_melee_contact(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    Engine::Core::Entity& target,
    HitManner hit) {
  auto* attacker_transform = attacker.get_component<Engine::Core::TransformComponent>();
  auto* target_transform = target.get_component<Engine::Core::TransformComponent>();
  if (attacker_transform == nullptr || target_transform == nullptr) {
    return;
  }
  auto const* attack = attacker.get_component<Engine::Core::AttackComponent>();
  auto* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  bool const signature_strike =
      commander != nullptr && CombatActions::is_commander_signature(definition.id);
  bool const advanced = is_advanced_rts_commander_melee(attacker, definition);
  float const reach = rts_melee_reach(attack, commander, definition, advanced);

  if ((advanced || signature_strike) && !is_building(&target)) {
    land_commander_blow(
        world, attacker, target, action, definition, *attacker_transform);
    return;
  }

  auto const beat = signature_strike
                        ? MeleeExchangeBeat{}
                        : melee_exchange_beat_for_outcome(action.exchange_outcome);
  int const base_damage = std::max(1, action.requested_damage);
  int const strike_damage =
      signature_strike ? base_damage : melee_exchange_damage(base_damage, beat);
  int const damage = melee_damage_against(target, strike_damage);
  hit.reaction = beat.target_reaction;
  if (!hit.contact_point && !is_building(&target)) {
    hit.soldier_slot = preferred_formation_hit_slot(&target, &attacker);
    hit.contact_point =
        exchange_contact(attacker,
                         target,
                         *attacker_transform,
                         *target_transform,
                         hit.soldier_slot,
                         hit.reaction == Engine::Core::HitReactionKind::Block);
  }
  if (damage > 0) {
    deal_damage(&world, &target, damage, attacker.get_id(), hit);
  }
  record_melee_hit_on_action(action, target.get_id(), damage);
  action.last_hit_soldier_slot = hit.soldier_slot.value_or(
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot);

  if (!signature_strike) {
    present_melee_exchange(world, attacker, target, beat, hit);
    return;
  }
  apply_commander_signature_effects(
      world, attacker, *commander, target, *attacker_transform, reach, strike_damage);
}

void deal_rts_melee_contact_damage(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) {
  auto* attacker_transform =
      world.try_get<Engine::Core::TransformComponent>(attacker.get_id());
  if (world.has<Engine::Core::RampagerComponent>(attacker.get_id())) {
    return; // It came down among the people.
  }
  auto* target = world.get_entity(action.active_target_id);
  if (attacker_transform == nullptr ||
      !rts_melee_target_still_stands(world, attacker, action)) {
    halt_action(action);
    return;
  }
  auto* target_transform = target->get_component<Engine::Core::TransformComponent>();
  float const dx = target_transform->position.x - attacker_transform->position.x;
  float const dz = target_transform->position.z - attacker_transform->position.z;
  float const distance = Game::Systems::planar_length(dx, dz);
  bool const in_range = target_is_in_reach(
      attacker, *target, *attacker_transform, *target_transform, definition, distance);
  float const reach =
      rts_melee_reach(
          world.try_get<Engine::Core::AttackComponent>(attacker.get_id()),
          world.try_get<Engine::Core::CommanderComponent>(attacker.get_id()),
          definition,
          is_advanced_rts_commander_melee(attacker, definition)) +
      Engine::Core::AttackComponent::k_melee_contact_range_grace;
  if (!in_range ||
      !swing_is_within_facing_cone(
          world, attacker, *target, *attacker_transform, *target_transform, reach)) {
    halt_action(action);
    return;
  }
  resolve_rts_melee_contact(world, attacker, action, definition, *target);
}

} // namespace Game::Systems::Combat
