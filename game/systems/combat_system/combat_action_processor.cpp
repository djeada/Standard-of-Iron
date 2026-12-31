#include "combat_action_processor.h"

#include <QVector3D>

#include <algorithm>
#include <optional>
#include <span>

#include "../../audio/cue_ids.h"
#include "../../core/commander_flight.h"
#include "../../core/commander_ride.h"
#include "../../core/component_gameplay.h"
#include "../../core/duellist.h"
#include "../../core/entity.h"
#include "../../core/fighter_cue.h"
#include "../../core/world.h"
#include "../../units/iron_dragon_geometry.h"
#include "../../util/planar_math.h"
#include "../combat_actions/combat_action_definition.h"
#include "../combat_actions/combat_action_events.h"
#include "../combat_actions/projectile_release.h"
#include "../combat_rules.h"
#include "../duel/duel_tactics.h"
#include "../rpg_combat_system/rpg_bow_draw.h"
#include "../rpg_combat_system/rpg_bow_shot.h"
#include "action_contact_damage.h"
#include "attack_processor.h"
#include "combat_action_predicates.h"
#include "combat_utils.h"
#include "commander_root_motion.h"
#include "commander_signature_effects.h"
#include "elephant_special_processor.h"
#include "mounted_charge_processor.h"
#include "rts_melee_contact.h"

namespace Game::Systems::Combat {

namespace {

namespace CA = Game::Systems::CombatActions;

auto update_commander_bow_draw(
    Engine::Core::Entity& entity,
    const Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    float delta_time) -> Game::Systems::RpgCombat::BowDrawTick {
  Game::Systems::RpgCombat::BowDrawTick tick;
  tick.allowed_delta = delta_time;

  auto* aim = entity.get_component<Engine::Core::RpgCommanderAimComponent>();
  if (aim == nullptr || !CombatRules::is_player_driven(&entity)) {
    return tick;
  }

  float stamina_ratio = 1.0F;
  if (auto const* stamina = entity.get_component<Engine::Core::StaminaComponent>();
      stamina != nullptr && stamina->max_stamina > 0.0F) {
    stamina_ratio = std::clamp(stamina->stamina / stamina->max_stamina, 0.0F, 1.0F);
  }

  tick = Game::Systems::RpgCombat::update_bow_draw(
      *aim, action, definition, stamina_ratio, delta_time);
  // A steadier bow groups tighter. The draw recomputes the spread from scratch
  // every tick, so scaling it here never compounds.
  auto const* bow = Engine::Core::ranged_weapon_effect(&entity);
  if (bow != nullptr) {
    aim->spread_degrees *= bow->steadiness;
  }

  if (tick.started_draw) {
    Engine::Core::publish_cue(entity, Game::Audio::Cue::k_combat_bow_draw);
  }
  if (tick.reached_full_draw) {
    Engine::Core::publish_cue(entity, Game::Audio::Cue::k_combat_bow_full_draw);
  }
  if (tick.started_straining) {
    Engine::Core::publish_cue(entity, Game::Audio::Cue::k_combat_bow_strain);
  }
  if (tick.relaxed) {
    Engine::Core::publish_cue(entity, Game::Audio::Cue::k_combat_ability_refused);
  }
  if (tick.at_full_draw) {
    if (auto* stamina = entity.get_component<Engine::Core::StaminaComponent>()) {
      constexpr float k_full_draw_stamina_drain = 6.0F;
      float const drain =
          k_full_draw_stamina_drain * (bow != nullptr ? bow->stamina : 1.0F);
      stamina->drain(drain * (delta_time - tick.allowed_delta));
    }
  }
  return tick;
}

auto action_contact_event(
    const Game::Systems::CombatActions::CombatActionDefinition& definition)
    -> Game::Systems::CombatActions::CombatActionEventType {

  for (auto const& event : definition.events) {
    if (event.type ==
        Game::Systems::CombatActions::CombatActionEventType::ActiveStart) {
      return Game::Systems::CombatActions::CombatActionEventType::ActiveStart;
    }
  }
  return Game::Systems::CombatActions::CombatActionEventType::WeaponTraceStart;
}

void handle_rts_melee_contact_event(Engine::Core::World& world,
                                    Engine::Core::Entity& entity,
                                    Engine::Core::RpgCommanderActionComponent& action,
                                    const CA::CombatActionDefinition& definition) {
  bool const stomp = definition.id == CA::CombatActionId::RtsElephantStomp;
  if (stomp && Engine::Core::rider_of(world.registry(), entity.get_id()) != 0) {
    land_ridden_stomp(world, entity);
    return;
  }
  if (!melee_contact_comes_from_the_sweep(world, entity, definition, action)) {
    deal_rts_melee_contact_damage(world, entity, action, definition);
  } else if (!rts_melee_target_still_stands(world, entity, action)) {
    halt_action(action);
  }
  if (stomp && action.hit_target_count > 0U) {
    (void)apply_elephant_stomp_impact(&world, &entity);
  }
}

void release_rts_shot(Engine::Core::World& world,
                      Engine::Core::Entity& entity,
                      Engine::Core::RpgCommanderActionComponent& action,
                      const CA::CombatActionDefinition& definition) {
  auto const* special = entity.get_component<Engine::Core::SpecialAttackComponent>();
  bool released = false;
  if (special != nullptr && special->use_projectile_system) {
    released = CA::release_projectile_for_action(&world,
                                                 entity,
                                                 definition,
                                                 action.active_target_id,
                                                 action.requested_damage)
                   .released;
  } else {
    released = release_rts_arrow_volley(
        world, entity, action.active_target_id, action.requested_damage);
  }
  if (!released) {
    return;
  }
  action.last_hit_target_id = action.active_target_id;
  action.last_damage = std::max(1, action.requested_damage);
  if (CA::is_commander_signature(definition.id)) {
    apply_signature_shot_effects(world, entity, action.active_target_id);
  }
}

void loose_commander_arrow(Engine::Core::World& world,
                           Engine::Core::Entity& entity,
                           Engine::Core::RpgCommanderActionComponent& action,
                           const CA::CombatActionDefinition& definition) {
  auto const loosed =
      Game::Systems::RpgCombat::loose_aimed_arrow(world, entity, definition);
  if (loosed.released) {
    action.active_target_id = loosed.target_id;
    action.active_target_soldier_slot = loosed.soldier_slot;
    action.last_hit_target_id = loosed.target_id;
    action.last_damage = loosed.damage;
  }
}

void handle_projectile_release_event(Engine::Core::World& world,
                                     Engine::Core::Entity& entity,
                                     Engine::Core::RpgCommanderActionComponent& action,
                                     const CA::CombatActionDefinition& definition) {
  if (definition.id == CA::CombatActionId::RtsBowShot ||
      definition.id == CA::CombatActionId::RtsCommanderShot) {
    release_rts_shot(world, entity, action, definition);
    return;
  }
  if (definition.weapon_family == CA::WeaponFamily::Bow &&
      !is_rts_attack_action(definition.id) && CombatRules::is_player_driven(&entity) &&
      entity.has_component<Engine::Core::RpgCommanderAimComponent>()) {
    loose_commander_arrow(world, entity, action, definition);
    return;
  }
  auto const release = CA::release_projectile_for_action(
      &world, entity, definition, action.active_target_id);
  if (release.released) {
    action.last_hit_target_id = release.target_id;
    action.last_damage = release.damage;
  }
}

// What a player hears of a rival's blow before it lands: a string drawn back, the
// breath he puts into a heavy one, and the weapon on its way.
[[nodiscard]] auto
warning_of(const CA::CombatActionDefinition& definition,
           CA::CombatActionEventType moment) -> std::optional<const char*> {
  bool const heavy = CA::is_heavy_blow(definition);
  bool const shot = definition.requires_projectile_release;
  if (moment == CA::CombatActionEventType::WindupStart && (shot || heavy)) {
    return shot ? Game::Audio::Cue::k_combat_rival_draws
                : Game::Audio::Cue::k_combat_rival_gathers;
  }
  if (moment == CA::CombatActionEventType::WeaponTraceStart && !shot) {
    return heavy ? Game::Audio::Cue::k_combat_rival_swing_heavy
                 : Game::Audio::Cue::k_combat_rival_swing;
  }
  return std::nullopt;
}

void sound_the_swing(Engine::Core::World& world,
                     const Engine::Core::Entity& entity,
                     const Engine::Core::RpgCommanderActionComponent& action,
                     const CA::CombatActionDefinition& definition,
                     CA::CombatActionEventType moment) {
  if (CombatRules::is_player_driven(&entity)) {
    if (moment == CA::CombatActionEventType::WeaponTraceStart &&
        !is_rts_attack_action(definition.id)) {
      Engine::Core::publish_cue(entity,
                                CA::is_heavy_blow(definition)
                                    ? Game::Audio::Cue::k_combat_melee_swing_heavy
                                    : Game::Audio::Cue::k_combat_melee_swing);
    }
    return;
  }
  auto const* aimed_at = world.get_entity(action.active_target_id);
  auto const* stands = world.try_get<Engine::Core::TransformComponent>(entity.get_id());
  auto const warning = warning_of(definition, moment);
  if (warning && stands != nullptr && CombatRules::is_player_driven(aimed_at) &&
      CombatRules::is_personal_blow(&entity, aimed_at)) {
    auto const& at = stands->position;
    Engine::Core::publish_cue(*aimed_at, *warning, QVector3D(at.x, at.y, at.z));
  }
}

// The foot he throws forward comes down as the blow lands.
void stamp_on_the_ground(Engine::Core::World& world,
                         Engine::Core::Entity& entity,
                         const CA::CombatActionDefinition& definition) {
  constexpr float k_lead_foot = 0.52F;
  constexpr float k_ordinary = 0.42F;
  auto const* commander =
      world.try_get<Engine::Core::CommanderComponent>(entity.get_id());
  auto const* stands = world.try_get<Engine::Core::TransformComponent>(entity.get_id());
  if (commander == nullptr || stands == nullptr || !definition.commander_only ||
      definition.step <= 0.0F || commander->jump_active ||
      Engine::Core::is_on_horseback(entity)) {
    return;
  }
  auto const [ahead_x, ahead_z] = direction_from_yaw_degrees(stands->rotation.y);
  float const ahead = k_lead_foot * stands->scale.x;
  add_burst(entity,
            {.x = stands->position.x + (ahead_x * ahead),
             .y = Game::Commander::feet_height(commander, *stands),
             .z = stands->position.z + (ahead_z * ahead),
             .intensity = k_ordinary * CA::blow_weight(definition),
             .form = Engine::Core::CommanderSignatureForm::Landing});
}

// Both sides need to hear the warning. A cancelled attack never gets the
// second half of the sound, which belongs to the projectile leaving the jaws.
void sound_dragon_inhale(const Engine::Core::World& world, Engine::Core::EntityID id) {
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  if (unit == nullptr || unit->spawn_type != Game::Units::SpawnType::IronDragon) {
    return;
  }
  if (auto const* tr = world.try_get<Engine::Core::TransformComponent>(id)) {
    Engine::Core::AudioCueEvent cue(Game::Audio::Cue::k_combat_dragon_inhale);
    cue.at(tr->position.x,
           tr->position.y + Game::Units::IronDragonGeometry::k_flight_height,
           tr->position.z);
    Engine::Core::EventManager::instance().publish(cue);
  }
}

void handle_action_events(Engine::Core::World& world,
                          Engine::Core::Entity& entity,
                          Engine::Core::RpgCommanderActionComponent& action,
                          const CA::CombatActionDefinition& definition,
                          std::span<const CA::CombatActionEvent> events) {
  handle_mounted_charge_action_events(entity, action, definition, events);
  auto const contact_event = action_contact_event(definition);
  for (auto const& event : events) {
    bool const advanced_rts_melee = is_advanced_rts_commander_melee(entity, definition);
    if (event.type == CA::CombatActionEventType::WindupStart &&
        definition.id == CA::CombatActionId::RtsBowShot) {
      sound_dragon_inhale(world, entity.get_id());
    }
    sound_the_swing(world, entity, action, definition, event.type);
    if (event.type == CA::CombatActionEventType::WeaponTraceEnd) {
      stamp_on_the_ground(world, entity, definition);
    }
    if (event.type == contact_event &&
        (is_rts_melee_action(definition.id) || advanced_rts_melee) &&
        action.hit_target_count == 0U) {
      handle_rts_melee_contact_event(world, entity, action, definition);
      continue;
    }
    if (event.type == CA::CombatActionEventType::ProjectileRelease) {
      handle_projectile_release_event(world, entity, action, definition);
    }
  }
}

[[nodiscard]] auto
interrupts_rts_attack(Engine::Core::Entity& entity,
                      const Engine::Core::RpgCommanderActionComponent& action,
                      CA::CombatActionId action_id) -> bool {
  auto const* unit = entity.get_component<Engine::Core::UnitComponent>();
  auto const* target = entity.get_component<Engine::Core::AttackTargetComponent>();
  bool const shooting_from_a_melee =
      !is_rts_melee_action(action_id) &&
      action_id != CA::CombatActionId::RtsCommanderShot && in_rts_melee_lock(&entity);
  return unit == nullptr || unit->health <= 0 || shooting_from_a_melee ||
         entity.has_component<Engine::Core::StaggerComponent>() ||
         (target != nullptr && target->target_id != 0 &&
          target->target_id != action.active_target_id);
}

void deal_contact_damage_for_tick(Engine::Core::World& world,
                                  Engine::Core::Entity& entity,
                                  Engine::Core::RpgCommanderActionComponent& action,
                                  const CA::CombatActionDefinition& definition) {
  // Contact selection must agree with handle_rts_melee_contact_event, even
  // when the AI is playing a full commander move against a player.
  if (melee_contact_comes_from_the_sweep(world, entity, definition, action)) {
    deal_weapon_trace_damage(world, entity, action, definition);
  }
  deal_mount_body_impact(world, entity, action, definition);
}

} // namespace

void process_authored_combat_action(Engine::Core::World* world,
                                    Engine::Core::Entity& entity,
                                    float delta_time) {
  if (world == nullptr) {
    return;
  }
  auto* action =
      world->try_get<Engine::Core::RpgCommanderActionComponent>(entity.get_id());
  auto* aim = world->try_get<Engine::Core::RpgCommanderAimComponent>(entity.get_id());
  // The contact resolver finishes reporting a parried blow before this tick.
  // Stop a live swing and clear any link still waiting after recovery.
  if (is_off_balance(entity) &&
      world->has<Engine::Core::CommanderComponent>(entity.get_id())) {
    break_off_blow(entity);
  }
  auto const* definition = CA::running_blow(action);
  if (definition == nullptr) {
    if (aim != nullptr) {
      Game::Systems::RpgCombat::clear_bow_draw(*aim);
    }
    return;
  }

  if (is_rts_attack_action(definition->id) &&
      interrupts_rts_attack(entity, *action, definition->id)) {
    halt_action(*action);
    return;
  }

  float action_delta = delta_time;
  if (definition->id == CA::CombatActionId::RpgBowShot ||
      definition->id == CA::CombatActionId::CommanderBowPowerShot ||
      definition->id == CA::CombatActionId::CommanderBowEvasiveShot) {
    auto const draw =
        update_commander_bow_draw(entity, *action, *definition, delta_time);
    if (draw.relaxed) {
      abandon_blow(entity);
      return;
    }
    action_delta = draw.allowed_delta;
  }
  if (world->has<Engine::Core::DuellistComponent>(entity.get_id())) {
    auto const* champion =
        world->try_get<Engine::Core::CommanderComponent>(entity.get_id());
    action_delta *= Duel::windup_pace(Duel::style_of(entity),
                                      *definition,
                                      action->normalized_action_time,
                                      champion != nullptr ? champion->combo_step : 0);
  }

  auto const events =
      CA::advance_combat_action_events(*action, action_delta, *definition);
  apply_rts_commander_root_motion(*world, entity, *action, *definition, delta_time);
  handle_action_events(*world, entity, *action, *definition, events);
  deal_contact_damage_for_tick(*world, entity, *action, *definition);
}

} // namespace Game::Systems::Combat
