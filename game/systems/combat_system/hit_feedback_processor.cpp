#include "hit_feedback_processor.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "../../core/commander_climb.h"
#include "../../core/commander_flight.h"
#include "../../core/commander_ride.h"
#include "../../core/component_gameplay.h"
#include "../../core/event_manager.h"
#include "../../core/world.h"
#include "../../units/spawn_type.h"
#include "../combat_actions/combat_action_definition.h"
#include "../combat_rules.h"
#include "../formation_combat_geometry.h"
#include "../movement/movement_system_collision.h"
#include "combat_action_predicates.h"
#include "commander_signature_effects.h"
#include "damage_application.h"
#include "target_rules.h"

namespace Game::Systems::Combat {

namespace {

[[nodiscard]] auto
locked_commander_holds_ground(const Engine::Core::Entity& unit) -> bool {
  auto const* commander = unit.get_component<Engine::Core::CommanderComponent>();
  if (commander == nullptr || commander->fpv_controlled ||
      !commander->advanced_combat_enabled) {
    return false;
  }
  auto const* attack = unit.get_component<Engine::Core::AttackComponent>();
  if (attack == nullptr || !attack->in_melee_lock) {
    return false;
  }
  return !is_off_balance(unit);
}

[[nodiscard]] auto
knockback_moves_body(Engine::Core::World& world,
                     const Engine::Core::Entity& unit,
                     const Engine::Core::HitFeedbackComponent& feedback) -> bool {
  if (!gives_to_a_blow(unit)) {
    return false;
  }
  if (CombatRules::is_personal_blow(world.get_entity(feedback.source_attacker_id),
                                    &unit)) {
    return true;
  }
  if (CombatRules::uses_rpg_combat_rules(&unit) ||
      locked_commander_holds_ground(unit)) {
    return false;
  }
  auto const* movement = world.try_get<Engine::Core::MovementComponent>(unit.get_id());
  return movement == nullptr || !movement->get_has_target();
}

[[nodiscard]] auto
knockback_travel_scale(Engine::Core::HitReactionKind kind) noexcept -> float {
  switch (kind) {
  case Engine::Core::HitReactionKind::Flinch:
    return 1.0F;
  case Engine::Core::HitReactionKind::Block:
    return 0.8F;
  case Engine::Core::HitReactionKind::Evade:
    return 1.15F;
  case Engine::Core::HitReactionKind::Stagger:
    return 1.2F;
  case Engine::Core::HitReactionKind::Recoil:
    return 0.9F;
  }
  return 1.0F;
}

// How far a body driven back by `distance` has got after so long. Its feet stop it,
// so it goes fastest as the blow lets go of it.
[[nodiscard]] auto driven_back(float distance, float seconds) -> float {
  constexpr float k_footing_mps2 = 12.0F;
  float const stands_after = std::sqrt(2.0F * distance / k_footing_mps2);
  float const left = 1.0F - std::clamp(seconds / stands_after, 0.0F, 1.0F);
  return distance * (1.0F - (left * left));
}

void apply_knockback_step(Engine::Core::World& world,
                          Engine::Core::Entity& unit,
                          Engine::Core::HitFeedbackComponent& feedback,
                          float since_the_shock) {
  float const travel = knockback_travel_scale(feedback.reaction_kind);
  float const total_x = feedback.knockback_x * travel;
  float const total_z = feedback.knockback_z * travel;
  float const total = std::hypot(total_x, total_z);
  if (total <= 0.0005F) {
    return;
  }
  float const desired = driven_back(total, since_the_shock);
  float const step = desired - feedback.knockback_applied;
  if (step <= 0.0F) {
    return;
  }
  feedback.knockback_applied = desired;
  auto* transform = unit.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr || !knockback_moves_body(world, unit, feedback)) {
    return;
  }
  // What stops his own steps stops this one. Driven into a wall he would never come
  // out of it again.
  MovementCollision::slide_body_to(unit,
                                   *transform,
                                   transform->position.x + (total_x / total * step),
                                   transform->position.z + (total_z / total * step),
                                   true);
}

} // namespace

void process_hit_feedback(Engine::Core::World* world, float delta_time) {
  for (auto [unit, feedback] :
       world->entity_view<Engine::Core::HitFeedbackComponent>()) {
    if (unit.has_component<Engine::Core::PendingRemovalComponent>()) {
      continue;
    }

    feedback.recent_damage_remaining =
        std::max(0.0F, feedback.recent_damage_remaining - delta_time);

    if (!feedback.is_reacting) {
      continue;
    }

    // While the weapon still holds him he shows the shock and nothing that follows it.
    float const shock =
        Animation::shock_seconds(feedback.reaction_kind, feedback.reaction_duration);
    auto const* combat =
        world->try_get<Engine::Core::CombatStateComponent>(unit.get_id());
    bool const held = combat != nullptr && combat->is_hit_paused();
    float const next = feedback.reaction_time + delta_time;
    feedback.reaction_time =
        held ? std::min(next, std::max(feedback.reaction_time, shock)) : next;

    apply_knockback_step(*world, unit, feedback, feedback.reaction_time - shock);

    if (feedback.reaction_time >= feedback.reaction_duration) {
      feedback.is_reacting = false;
      feedback.reaction_time = 0.0F;
      feedback.reaction_intensity = 0.0F;
      feedback.knockback_x = 0.0F;
      feedback.knockback_z = 0.0F;
      feedback.knockback_applied = 0.0F;
    }
  }
}

namespace {

[[nodiscard]] auto
reaction_knockback_scale(Engine::Core::HitReactionKind kind) noexcept -> float {
  switch (kind) {
  case Engine::Core::HitReactionKind::Flinch:
    return 1.0F;
  case Engine::Core::HitReactionKind::Block:
    return 0.55F;
  case Engine::Core::HitReactionKind::Evade:
    return 1.7F;
  case Engine::Core::HitReactionKind::Stagger:
    return 2.4F;
  case Engine::Core::HitReactionKind::Recoil:
    return 0.7F;
  }
  return 1.0F;
}

[[nodiscard]] auto
reaction_pauses_swing(Engine::Core::HitReactionKind kind) noexcept -> bool {
  return kind == Engine::Core::HitReactionKind::Flinch ||
         kind == Engine::Core::HitReactionKind::Stagger;
}

// Every reaction starts here. A man knocked off his balance shows it for as long as
// he is off it.
void begin_reaction(const Engine::Core::Entity& body,
                    Engine::Core::HitFeedbackComponent& feedback,
                    Engine::Core::HitReactionKind kind,
                    float intensity) {
  auto const* stagger = body.get_component<Engine::Core::StaggerComponent>();
  float const off_balance =
      kind == Engine::Core::HitReactionKind::Stagger && stagger != nullptr
          ? stagger->remaining
          : 0.0F;
  feedback.is_reacting = true;
  feedback.reaction_time = 0.0F;
  feedback.reaction_duration =
      std::max(Engine::Core::hit_reaction_duration(kind), off_balance);
  feedback.reaction_kind = kind;
  feedback.reaction_intensity = intensity;
  feedback.knockback_applied = 0.0F;
  feedback.knockback_x = 0.0F;
  feedback.knockback_z = 0.0F;
}

// How hard a stagger shakes a body, and how many metres it throws it back.
struct StaggerForce {
  float intensity;
  float thrown{0.0F};
};

[[nodiscard]] auto stagger_force(Engine::Core::StaggerTier tier) -> StaggerForce {
  switch (tier) {
  case Engine::Core::StaggerTier::LightFlinch:
    return {.intensity = 0.4F};
  case Engine::Core::StaggerTier::HeavyStagger:
    return {.intensity = 0.75F};
  case Engine::Core::StaggerTier::GuardBreak:
    return {.intensity = 0.85F, .thrown = 0.30F};
  case Engine::Core::StaggerTier::Knockback:
    return {.intensity = 1.0F, .thrown = 0.18F};
  case Engine::Core::StaggerTier::Knockdown:
    return {.intensity = 1.0F, .thrown = 0.12F};
  }
  return {.intensity = 0.4F};
}

struct ImpactStrength {
  float knockback_scale{1.0F};
  float intensity{0.85F};
  // How much longer than usual the body shows it.
  float lasts{1.0F};
};

[[nodiscard]] auto weight_of_his_blow(const Engine::Core::Entity& attacker) -> float {
  auto const* blow = CombatActions::blow_of(
      attacker.get_component<Engine::Core::RpgCommanderActionComponent>());
  return blow != nullptr ? CombatActions::blow_weight(*blow) : 1.0F;
}

[[nodiscard]] auto impact_strength(const Engine::Core::Entity& attacker,
                                   Engine::Core::HitReactionKind kind,
                                   float weapon_weight,
                                   bool personal) -> ImpactStrength {
  auto const* attack = attacker.get_component<Engine::Core::AttackComponent>();
  auto const* unit = attacker.get_component<Engine::Core::UnitComponent>();
  ImpactStrength strength;
  if (attack != nullptr &&
      attack->current_mode == Engine::Core::AttackComponent::CombatMode::Melee) {
    strength = {1.25F, 1.0F};
  } else {
    strength = {0.8F, 0.70F};
  }
  if (unit != nullptr && unit->spawn_type == Game::Units::SpawnType::Elephant) {
    strength = {2.2F, 1.35F};
  }
  strength.knockback_scale *= reaction_knockback_scale(kind) * weapon_weight;
  strength.intensity *= weapon_weight;
  if (kind == Engine::Core::HitReactionKind::Stagger) {
    strength.intensity = std::max(strength.intensity, 1.25F);
  } else if (kind == Engine::Core::HitReactionKind::Recoil) {
    strength.intensity = 0.6F;
  }
  if (personal) {
    // Two men fight and everybody looks at them. The whole body shows such a blow,
    // whatever it was struck with, and it costs the man ground.
    constexpr float k_shows = 1.6F;
    constexpr float k_costs_ground = 1.25F;
    // The arm behind a shield gives and the feet do not: the whole blow goes into them.
    constexpr float k_shoves_a_shield = 1.7F;
    constexpr float k_lasts = 1.4F;
    float const heft = weight_of_his_blow(attacker);
    strength.intensity = std::max(k_shows, strength.intensity * k_shows);
    strength.knockback_scale *= kind == Engine::Core::HitReactionKind::Block
                                    ? k_shoves_a_shield * heft
                                    : k_costs_ground;
    strength.lasts = k_lasts * heft;
  }
  return strength;
}

[[nodiscard]] auto shrugs_off_hit(const Engine::Core::Entity& target,
                                  const Engine::Core::Entity* attacker) -> bool {
  auto const* target_registry = target.registry();
  auto const* attacker_registry = attacker != nullptr ? attacker->registry() : nullptr;
  return target_registry != nullptr &&
         target_registry->has<Engine::Core::ElephantComponent>(target.get_id()) &&
         (attacker == nullptr || attacker_registry == nullptr ||
          !attacker_registry->has<Engine::Core::ElephantComponent>(attacker->get_id()));
}

void turn_toward_attacker(Engine::Core::Entity& target,
                          Engine::Core::TransformComponent& target_transform,
                          const Engine::Core::TransformComponent& attacker_transform) {
  bool const hit_controls_root_facing =
      !target.registry()->has<Engine::Core::WildlifeComponent>(target.get_id()) &&
      !Game::Systems::CombatRules::uses_rpg_combat_rules(&target) &&
      !Game::Systems::FormationCombat::has_formation_slots(target);
  if (!hit_controls_root_facing) {
    return;
  }
  float const face_dx = attacker_transform.position.x - target_transform.position.x;
  float const face_dz = attacker_transform.position.z - target_transform.position.z;
  float const face_dist = std::sqrt(face_dx * face_dx + face_dz * face_dz);
  if (face_dist > 0.001F) {
    target_transform.desired_yaw =
        std::atan2(face_dx, face_dz) * 180.0F / std::numbers::pi_v<float>;
    target_transform.has_desired_yaw = true;
  }
}

// A body gives away from the blow and along the cut at once.
void give_way(Engine::Core::HitFeedbackComponent& feedback,
              float away_x,
              float away_z,
              const QVector3D& travel) {
  constexpr float k_away = 0.55F;
  constexpr float k_along = 0.65F;
  float const x = (away_x * k_away) + (travel.x() * k_along);
  float const z = (away_z * k_away) + (travel.z() * k_along);
  float const length = std::hypot(x, z);
  bool const undecided = length < 0.05F;
  feedback.hit_direction_x = undecided ? away_x : x / length;
  feedback.hit_direction_z = undecided ? away_z : z / length;
}

// A cut across the chest, or a thrust that finds a shoulder, wrings the body round.
// `arm_x` and `arm_z` lead from the middle of the body to where the weapon met it.
[[nodiscard]] auto
wrung_round(float arm_x, float arm_z, const QVector3D& travel, float scale) -> float {
  constexpr float k_half_a_chest = 0.24F;
  float const turn = (arm_z * travel.x()) - (arm_x * travel.z());
  return std::clamp(turn / (k_half_a_chest * std::max(0.05F, scale)), -1.0F, 1.0F);
}

// A man driven back over open ground scuffs it up where he stood.
void scuff_the_ground(Engine::Core::Entity& driven_back,
                      const Engine::Core::TransformComponent& stands,
                      float metres) {
  constexpr float k_seen_from = 0.12F;
  constexpr float k_thickest_at = 0.45F;
  auto const* commander = driven_back.get_component<Engine::Core::CommanderComponent>();
  if (commander == nullptr || metres < k_seen_from || !gives_to_a_blow(driven_back)) {
    return;
  }
  add_burst(driven_back,
            {.x = stands.position.x,
             .y = Game::Commander::feet_height(commander, stands),
             .z = stands.position.z,
             .intensity = std::clamp(metres / k_thickest_at, 0.35F, 0.85F),
             .form = Engine::Core::CommanderSignatureForm::Landing});
}

void apply_attacker_impulse(Engine::Core::Entity& target,
                            Engine::Core::TransformComponent& target_transform,
                            const Engine::Core::Entity& attacker,
                            const Engine::Core::TransformComponent& attacker_transform,
                            Engine::Core::HitFeedbackComponent& feedback,
                            const HitManner& manner,
                            float weapon_weight) {
  bool const personal = CombatRules::is_personal_blow(&attacker, &target);
  auto const strength =
      impact_strength(attacker, manner.reaction, weapon_weight, personal);
  feedback.reaction_intensity = strength.intensity;
  feedback.reaction_duration *= strength.lasts;

  bool const from_weapon_contact =
      manner.contact_point.has_value() && manner.weapon_speed > 0.0F;
  float const from_x =
      from_weapon_contact ? manner.contact_point->x() : attacker_transform.position.x;
  float const from_z =
      from_weapon_contact ? manner.contact_point->z() : attacker_transform.position.z;
  float dx = target_transform.position.x - from_x;
  float dz = target_transform.position.z - from_z;
  if (std::hypot(dx, dz) < 0.001F) {
    dx = target_transform.position.x - attacker_transform.position.x;
    dz = target_transform.position.z - attacker_transform.position.z;
  }
  float const dist = std::sqrt(dx * dx + dz * dz);
  if (dist <= 0.001F) {
    return;
  }
  give_way(feedback, dx / dist, dz / dist, manner.travel);
  if (from_weapon_contact) {
    feedback.hit_twist = wrung_round(-dx, -dz, manner.travel, target_transform.scale.y);
  }
  float const knockback = std::clamp(
      Engine::Core::HitFeedbackComponent::k_max_knockback * strength.knockback_scale,
      0.0F,
      Engine::Core::HitFeedbackComponent::k_max_knockback * (personal ? 4.0F : 2.8F));
  feedback.knockback_x = (dx / dist) * knockback;
  feedback.knockback_z = (dz / dist) * knockback;
  if (personal) {
    scuff_the_ground(target, target_transform, knockback);
  }
  if (!shrugs_off_hit(target, &attacker)) {
    turn_toward_attacker(target, target_transform, attacker_transform);
  }
}

// It is heard when a man loses his footing, and not at every blow that makes him blink.
void announce_new_stagger(const Engine::Core::Entity* entity) {
  Engine::Core::AudioCueEvent cue("combat.stagger");
  if (const auto* transform =
          entity->get_component<Engine::Core::TransformComponent>()) {
    cue.at(transform->position.x, transform->position.y, transform->position.z);
  }
  Engine::Core::EventManager::instance().publish(cue);
}

} // namespace

auto gives_to_a_blow(const Engine::Core::Entity& body) -> bool {
  using Game::Units::SpawnType;
  auto const* registry = body.registry();
  auto const id = body.get_id();
  if (registry == nullptr) {
    return false;
  }
  auto const* unit = registry->try_get<Engine::Core::UnitComponent>(id);
  // The driver holds the wagon on the road during an ambush. Repeated hits
  // would otherwise push it metres away before the convoy starts moving again.
  bool const rolls_or_flies =
      unit != nullptr && (Game::Units::is_siege_engine_spawn(unit->spawn_type) ||
                          unit->spawn_type == SpawnType::SupplyWagon ||
                          unit->spawn_type == SpawnType::IronDragon);
  return !is_building(&body) && !rolls_or_flies &&
         !registry->has<Engine::Core::ElephantComponent>(id) &&
         !registry->has<Engine::Core::WildlifeComponent>(id) &&
         !registry->has<Engine::Core::CommanderClimbComponent>(id) &&
         !Engine::Core::is_on_horseback(body) && !Engine::Core::mount_under(body) &&
         !FormationCombat::has_formation_slots(body);
}

void hold_at_contact(Engine::Core::Entity& struck,
                     const Engine::Core::Entity* attacker,
                     float seconds) {
  auto* combat = struck.get_component<Engine::Core::CombatStateComponent>();
  bool const carries_on = shrugs_off_hit(struck, attacker) ||
                          (CombatRules::is_player_driven(&struck) &&
                           !CombatRules::is_personal_blow(attacker, &struck));
  if (combat != nullptr && !carries_on) {
    combat->hit_pause_remaining = std::max(combat->hit_pause_remaining, seconds);
  }
}

auto spend_poise(Engine::Core::Entity& body, float amount) -> bool {
  auto const* unit = body.get_component<Engine::Core::UnitComponent>();
  float const capacity =
      body.has_component<Engine::Core::CommanderComponent>()
          ? 300.0F
          : (unit != nullptr ? std::clamp(static_cast<float>(unit->max_health) * 0.35F,
                                          20.0F,
                                          100.0F)
                             : 20.0F);
  auto* poise =
      Engine::Core::get_or_add_component<Engine::Core::PoiseComponent>(&body, capacity);
  if (poise == nullptr || amount <= 0.0F) {
    return false;
  }
  poise->current = std::max(0.0F, poise->current - amount);
  poise->regeneration_delay =
      Engine::Core::PoiseComponent::k_regeneration_delay_seconds;
  bool const broken = poise->current <= 0.0F;
  if (broken) {
    poise->current = poise->maximum * 0.5F;
  }
  return broken;
}

void add_or_extend_stagger(Engine::Core::Entity* entity, float duration) {
  add_or_extend_stagger(entity, duration, Engine::Core::StaggerTier::LightFlinch);
}

void add_or_extend_stagger(Engine::Core::Entity* entity,
                           float duration,
                           Engine::Core::StaggerTier tier) {
  using namespace Engine::Core;
  if (entity == nullptr || duration <= 0.0F) {
    return;
  }
  bool const existing = entity->has_component<StaggerComponent>();
  auto* stagger = get_or_add_component<StaggerComponent>(entity, duration);
  if (stagger == nullptr) {
    return;
  }
  stagger->remaining = std::max(stagger->remaining, duration);
  bool const had_lost_his_footing =
      existing && stagger->tier != StaggerTier::LightFlinch;
  if (existing && tier <= stagger->tier) {
    return;
  }
  stagger->tier = tier;
  if (stagger->off_balance() && !had_lost_his_footing) {
    announce_new_stagger(entity);
  }
  auto* feedback = get_or_add_component<HitFeedbackComponent>(entity);
  if (feedback == nullptr) {
    return;
  }
  bool const flinches = tier == StaggerTier::LightFlinch;
  if (flinches && feedback->is_reacting) {
    return;
  }
  // One reaction, at contact. Extending a stagger must not restart it every
  // frame or every time another commander sees it. The blow that did it is shown as
  // hard as it was.
  auto const force = stagger_force(tier);
  bool const just_struck = feedback->is_reacting && feedback->reaction_time <= 0.0F;
  begin_reaction(
      *entity,
      *feedback,
      flinches ? HitReactionKind::Flinch : HitReactionKind::Stagger,
      std::max(force.intensity, just_struck ? feedback->reaction_intensity : 0.0F));
  feedback->knockback_x = feedback->hit_direction_x * force.thrown;
  feedback->knockback_z = feedback->hit_direction_z * force.thrown;
}

void apply_hit_feedback(Engine::Core::Entity* target,
                        Engine::Core::EntityID attacker_id,
                        Engine::Core::World* world,
                        const HitManner& manner) {
  if (target == nullptr) {
    return;
  }
  float const weapon_weight =
      manner.weapon_speed > 0.0F
          ? std::clamp(manner.weapon_speed / k_reference_weapon_speed, 0.55F, 2.1F)
          : 1.0F;
  auto* feedback =
      Engine::Core::get_or_add_component<Engine::Core::HitFeedbackComponent>(target);
  if (feedback == nullptr) {
    return;
  }
  begin_reaction(*target, *feedback, manner.reaction, 0.85F);
  feedback->hit_direction_x = 0.0F;
  feedback->hit_direction_z = 0.0F;
  feedback->hit_twist = 0.0F;
  feedback->source_attacker_id = attacker_id;
  feedback->recent_damage_remaining =
      Engine::Core::HitFeedbackComponent::k_recent_damage_window;

  auto* attacker =
      world != nullptr && attacker_id != 0 ? world->get_entity(attacker_id) : nullptr;
  auto* target_transform = target->get_component<Engine::Core::TransformComponent>();
  auto const* attacker_transform =
      attacker != nullptr ? attacker->get_component<Engine::Core::TransformComponent>()
                          : nullptr;
  if (target_transform != nullptr && attacker_transform != nullptr) {
    apply_attacker_impulse(*target,
                           *target_transform,
                           *attacker,
                           *attacker_transform,
                           *feedback,
                           manner,
                           weapon_weight);
  }

  if (reaction_pauses_swing(manner.reaction)) {
    hold_at_contact(
        *target,
        attacker,
        Engine::Core::CombatStateComponent::k_combat_animation_hit_pause_duration);
  }
}

} // namespace Game::Systems::Combat
