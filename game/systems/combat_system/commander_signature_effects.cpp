#include "commander_signature_effects.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "../../core/commander_flight.h"
#include "../../core/world.h"
#include "../rpg_combat_system/rpg_commander_damage.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "combat_action_predicates.h"
#include "combat_utils.h"
#include "damage_application.h"
#include "damage_processor.h"

namespace Game::Systems::Combat {

namespace {

void record_contact_for_action(
    Engine::Core::Entity& attacker,
    const Engine::Core::TransformComponent& attacker_transform,
    const Engine::Core::Entity& primary_target) {
  auto const* target_transform =
      primary_target.get_component<Engine::Core::TransformComponent>();
  auto const* action =
      attacker.get_component<Engine::Core::RpgCommanderActionComponent>();
  auto const* blow = CombatActions::blow_of(action);
  if (target_transform == nullptr || blow == nullptr) {
    return;
  }
  record_signature_contact(attacker,
                           attacker_transform,
                           near_side_of(attacker_transform, *target_transform),
                           *blow);
}

void sweep_secondary_targets(Engine::Core::World& world,
                             Engine::Core::Entity& attacker,
                             Engine::Core::CommanderComponent& commander,
                             Engine::Core::Entity& primary_target,
                             const Engine::Core::TransformComponent& attacker_transform,
                             float reach,
                             int damage) {
  auto const& pos = attacker_transform.position;
  QVector3D const origin(pos.x, pos.y, pos.z);
  int const sweep_damage = std::max(1, damage / 2);
  // A signature has a fixed number of opposing units it can catch. Find
  // their nearest exposed bodies in reach, then let each defend the blow.
  std::vector<Engine::Core::EntityID> touched{primary_target.get_id()};
  for (auto const& body :
       RpgCombat::nearby_melee_foes(world, attacker, origin, reach + 0.4F)) {
    if (static_cast<int>(touched.size()) >= commander.signature_max_targets) {
      break;
    }
    if (std::ranges::find(touched, body.entity_id) != touched.end()) {
      continue;
    }
    touched.push_back(body.entity_id);
    auto from = origin;
    from.setY(body.position.y() + body.scale * RpgCombat::k_hurt_body_chest_height);
    auto const result = RpgCombat::deal_commander_attack_damage(
        &world,
        body.entity,
        melee_damage_against(*body.entity, sweep_damage),
        attacker.get_id(),
        {.guard_pressure = 22.0F},
        body.has_soldier_slot() ? std::optional(body.soldier_slot) : std::nullopt,
        RpgCombat::hurt_body_contact_point(body, from));
    if (result.perfect_guarded()) {
      break;
    }
    if (result.effective_damage > 0 && !result.blocked() &&
        commander.signature_stagger_seconds > 0.0F) {
      add_or_extend_stagger(body.entity,
                            commander.signature_stagger_seconds * 0.6F,
                            Engine::Core::StaggerTier::LightFlinch);
    }
  }
}

} // namespace

auto commander_strike_form(
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const Engine::Core::CommanderComponent* commander)
    -> Engine::Core::CommanderSignatureForm {
  using Game::Systems::CombatActions::CombatActionId;
  using Game::Systems::CombatActions::CommanderActionRole;
  using Game::Systems::CombatActions::WeaponFamily;
  if (definition.weapon_family == WeaponFamily::Bow) {
    return Engine::Core::CommanderSignatureForm::Shot;
  }
  if (definition.sweeps_around_wielder()) {
    return Engine::Core::CommanderSignatureForm::Sweep;
  }
  if (definition.id == CombatActionId::RtsCommanderThrust) {
    return commander != nullptr && commander->signature_max_targets > 1
               ? Engine::Core::CommanderSignatureForm::Sweep
               : Engine::Core::CommanderSignatureForm::Thrust;
  }
  if (definition.attack_direction == Engine::Core::AttackDirection::Thrust) {
    return Engine::Core::CommanderSignatureForm::Thrust;
  }
  if (definition.role == CommanderActionRole::Finisher ||
      definition.role == CommanderActionRole::Dive ||
      definition.role == CommanderActionRole::Launcher ||
      definition.attack_direction == Engine::Core::AttackDirection::Overhead ||
      definition.attack_direction == Engine::Core::AttackDirection::HeavyOverhead) {
    return Engine::Core::CommanderSignatureForm::Slam;
  }
  return Engine::Core::CommanderSignatureForm::Cut;
}

auto commander_strike_intensity(
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const Engine::Core::CommanderComponent* commander) -> float {
  constexpr float k_ordinary = 0.70F;
  constexpr float k_per_weight = 0.45F;
  constexpr float k_per_link = 0.16F;
  float const own =
      CombatActions::is_commander_signature(definition.id)
          ? 1.0F
          : std::min(1.0F,
                     k_ordinary + k_per_weight *
                                      (CombatActions::blow_weight(definition) - 1.0F));
  int const link = commander != nullptr ? std::clamp(commander->combo_step, 0, 3) : 0;
  return own * (1.0F + k_per_link * static_cast<float>(link));
}

auto near_side_of(const Engine::Core::TransformComponent& attacker_transform,
                  const Engine::Core::TransformComponent& target_transform)
    -> QVector3D {
  constexpr float k_share = 0.72F;
  constexpr float k_height = 0.58F;
  auto const& from = attacker_transform.position;
  auto const& to = target_transform.position;
  return {from.x + ((to.x - from.x) * k_share),
          from.y + k_height,
          from.z + ((to.z - from.z) * k_share)};
}

void add_burst(
    Engine::Core::Entity& commander,
    const Engine::Core::CommanderSignaturePresentationComponent::Entry& burst) {
  using Bursts = Engine::Core::CommanderSignaturePresentationComponent;
  auto* bursts = Engine::Core::get_or_add_component<Bursts>(&commander);
  if (bursts == nullptr) {
    return;
  }
  if (bursts->entries.size() >= Bursts::k_max_entries) {
    bursts->entries.erase(bursts->entries.begin());
  }
  bursts->entries.push_back(burst);
}

void record_signature_contact(
    Engine::Core::Entity& attacker,
    const Engine::Core::TransformComponent& attacker_transform,
    const QVector3D& contact,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) {
  float const dx = contact.x() - attacker_transform.position.x;
  float const dz = contact.z() - attacker_transform.position.z;
  float const length = std::max(0.0001F, std::hypot(dx, dz));
  auto const* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  // The burst outlives the blow, so it keeps the strength the blow had.
  add_burst(attacker,
            {.x = contact.x(),
             .y = Game::Commander::feet_height(commander, attacker_transform),
             .z = contact.z(),
             .dir_x = dx / length,
             .dir_z = dz / length,
             .intensity = commander_strike_intensity(definition, commander),
             .form = commander_strike_form(definition, commander)});
}

void apply_commander_signature_effects(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::CommanderComponent& commander,
    Engine::Core::Entity& primary_target,
    const Engine::Core::TransformComponent& attacker_transform,
    float reach,
    int damage) {
  record_contact_for_action(attacker, attacker_transform, primary_target);
  if (commander.signature_stagger_seconds > 0.0F) {
    Game::Systems::Combat::add_or_extend_stagger(
        &primary_target,
        commander.signature_stagger_seconds,
        Engine::Core::StaggerTier::LightFlinch);
  }
  if (commander.signature_max_targets <= 1) {
    return;
  }
  sweep_secondary_targets(
      world, attacker, commander, primary_target, attacker_transform, reach, damage);
}

void apply_signature_shot_effects(Engine::Core::World& world,
                                  Engine::Core::Entity& shooter,
                                  Engine::Core::EntityID target_id) {
  auto* commander = shooter.get_component<Engine::Core::CommanderComponent>();
  if (commander == nullptr) {
    return;
  }
  auto* shot_target = world.get_entity(target_id);
  if (shot_target != nullptr && commander->signature_stagger_seconds > 0.0F) {
    Game::Systems::Combat::add_or_extend_stagger(
        shot_target,
        commander->signature_stagger_seconds,
        Engine::Core::StaggerTier::LightFlinch);
  }
  auto const* shooter_transform =
      shooter.get_component<Engine::Core::TransformComponent>();
  auto const* shot_transform =
      shot_target != nullptr
          ? shot_target->get_component<Engine::Core::TransformComponent>()
          : nullptr;
  if (shooter_transform != nullptr && shot_transform != nullptr) {
    record_signature_contact(shooter,
                             *shooter_transform,
                             near_side_of(*shooter_transform, *shot_transform),
                             *CombatActions::find_combat_action_definition(
                                 CombatActions::CombatActionId::RtsCommanderShot));
  }
}

} // namespace Game::Systems::Combat
