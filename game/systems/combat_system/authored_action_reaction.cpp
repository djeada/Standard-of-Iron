#include "authored_action_reaction.h"

#include <algorithm>
#include <cmath>

#include "../../core/commander_flight.h"
#include "../../core/commander_ride.h"
#include "../../core/component_gameplay.h"
#include "../../core/world.h"
#include "../combat_rules.h"
#include "../formation_combat_geometry.h"
#include "combat_action_predicates.h"
#include "combat_hit_resolver.h"
#include "combat_utils.h"
#include "damage_application.h"
#include "hit_feedback_processor.h"

namespace Game::Systems::Combat {

namespace {

// A weapon already on its way lands whatever happens to the man behind it, and nobody
// gives up a heavy blow he is gathering for a light one.
[[nodiscard]] auto carries_on_with_his_blow(
    const Engine::Core::RpgCommanderActionComponent* action,
    const Game::Systems::CombatActions::CombatActionDefinition& struck_with) -> bool {
  auto const* his = CombatActions::running_blow(action);
  if (his == nullptr) {
    return false;
  }
  bool const gathering =
      action->normalized_action_time < CombatActions::action_timing(*his).strike;
  return CombatActions::weapon_on_its_way(action) ||
         (gathering &&
          CombatActions::blow_weight(*his) > CombatActions::blow_weight(struck_with));
}

// A commander's own blow stops the man it lands on. What he was about to do comes to
// nothing, and until he has taken it he can do nothing else.
void check_in_his_tracks(
    Engine::Core::Entity& struck,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) {
  auto const* action =
      struck.get_component<Engine::Core::RpgCommanderActionComponent>();
  if (!gives_to_a_blow(struck) || carries_on_with_his_blow(action, definition)) {
    return;
  }
  break_off_blow(struck);
  add_or_extend_stagger(
      &struck,
      Engine::Core::hit_reaction_duration(Engine::Core::HitReactionKind::Flinch),
      Engine::Core::StaggerTier::LightFlinch);
}

void stagger_target(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::Entity& target,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const CombatHitContact& contact) {
  add_or_extend_stagger(
      &target, definition.reaction.stagger_seconds, definition.reaction.stagger_tier);
  apply_hit_feedback(&target,
                     attacker.get_id(),
                     &world,
                     {.contact_point = contact.contact_point,
                      .weapon_speed = std::max(0.0F, contact.relative_speed),
                      .travel = contact.travel,
                      .reaction = Engine::Core::HitReactionKind::Stagger});
}

void launch_target(
    Engine::Core::Entity& attacker,
    Engine::Core::Entity& target,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) {
  // Out of a saddle he is thrown rather than lifted.
  if (Engine::Core::mount_under(target)) {
    add_or_extend_stagger(&target,
                          definition.reaction.stagger_seconds,
                          Engine::Core::StaggerTier::Knockdown);
    return;
  }
  // Commanders already have an airborne motor. Giving them a second
  // launch component would move the ground anchor and the pose twice.
  if (auto* commander = target.get_component<Engine::Core::CommanderComponent>()) {
    if (!commander->jump_active) {
      float const lift = std::min(k_commander_jump_speed_mps,
                                  definition.reaction.launch_impulse * 0.4F);
      Game::Commander::begin_flight(*commander, lift);
    }
    return;
  }
  auto* target_transform = target.get_component<Engine::Core::TransformComponent>();
  auto const* attacker_transform =
      attacker.get_component<Engine::Core::TransformComponent>();
  if (target_transform == nullptr || attacker_transform == nullptr) {
    return;
  }
  float dx = target_transform->position.x - attacker_transform->position.x;
  float dz = target_transform->position.z - attacker_transform->position.z;
  float const length = std::max(0.001F, std::hypot(dx, dz));
  dx /= length;
  dz /= length;
  float const horizontal_impulse = definition.reaction.launch_impulse * 0.24F;
  auto* launch = target.get_component<Engine::Core::CombatLaunchComponent>();
  if (launch == nullptr) {
    launch = target.add_component<Engine::Core::CombatLaunchComponent>();
    if (launch != nullptr) {
      launch->ground_y = target_transform->position.y;
    }
  }
  if (launch != nullptr) {
    launch->velocity_y =
        std::max(launch->velocity_y, definition.reaction.launch_impulse);
    launch->velocity_x = dx * horizontal_impulse;
    launch->velocity_z = dz * horizontal_impulse;
  }
}

} // namespace

void apply_authored_action_reaction(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::Entity& target,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const CombatHitResult& result) {
  if (!result.applied() || result.damage.blocked() || is_building(&target)) {
    return;
  }
  auto const& reaction = definition.reaction;
  if (reaction.launch_impulse > 0.0F && result.damage.queued_soldier_casualties > 0) {
    launch_new_casualties(target,
                          attacker,
                          result.damage.queued_soldier_casualties,
                          reaction.launch_impulse);
  }
  if (result.contact.target_soldier_slot !=
          Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot &&
      FormationCombat::has_formation_slots(target)) {
    // Only the struck soldier reacts. Never lift or stagger his whole unit.
    return;
  }
  hold_at_contact(target, &attacker, CombatActions::hit_stop_seconds(definition));
  auto const* fighter = attacker.get_component<Engine::Core::CommanderComponent>();
  bool const linked_launcher =
      definition.role == CombatActions::CommanderActionRole::Launcher &&
      fighter != nullptr && fighter->combo_step > 0;
  // Damage already tested the defender's poise, including any opening.
  // A clean launcher earned through a previous hit bypasses that check.
  if (!linked_launcher && definition.damage.posture_damage > 0.0F &&
      !result.damage.poise_broken) {
    if (CombatRules::is_personal_blow(&attacker, &target)) {
      check_in_his_tracks(target, definition);
    }
    return;
  }
  if (reaction.stagger_seconds > 0.0F) {
    stagger_target(world, attacker, target, definition, result.contact);
  }
  if (reaction.launch_impulse > 0.0F) {
    launch_target(attacker, target, definition);
  }
}

} // namespace Game::Systems::Combat
