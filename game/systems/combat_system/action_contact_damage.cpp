#include "action_contact_damage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

#include "../../audio/cue_ids.h"
#include "../../core/component_combat.h"
#include "../../core/component_commander.h"
#include "../../core/component_core.h"
#include "../../core/event_manager.h"
#include "../../core/world.h"
#include "../combat_actions/body_impact.h"
#include "../combat_actions/combat_action_events.h"
#include "../combat_actions/commander_combo.h"
#include "../combat_actions/weapon_trace.h"
#include "../combat_rules.h"
#include "../navigation/led_ground.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "authored_action_reaction.h"
#include "combat_action_predicates.h"
#include "combat_hit_resolver.h"
#include "combat_utils.h"
#include "commander_signature_effects.h"
#include "damage_application.h"
#include "damage_processor.h"
#include "rts_melee_contact.h"
#include "structure_combat.h"
#include "target_rules.h"

namespace Game::Systems::Combat {

namespace {

namespace CA = Game::Systems::CombatActions;

using ActionRef = Engine::Core::RpgCommanderActionComponent;

[[nodiscard]] auto
hit_capacity(const ActionRef& action,
             const CA::CombatActionDefinition& definition) -> std::uint8_t {
  // A signature fans out from its first contact. The sweep owns its
  // secondary targets, so a later trace must not hit them a second time.
  if (CA::is_commander_signature(definition.id)) {
    return 1U;
  }
  return std::min<std::uint8_t>(
      action.hit_target_ids.size(),
      static_cast<std::uint8_t>(std::max(0, definition.max_targets)));
}

void record_hit_on_action(ActionRef& action,
                          Engine::Core::EntityID target_id,
                          std::uint16_t soldier_slot,
                          int damage) {
  action.last_hit_target_id = target_id;
  action.last_hit_soldier_slot = soldier_slot;
  action.last_damage = damage;
  action.hit_target_ids[action.hit_target_count] = target_id;
  action.hit_target_soldier_slots[action.hit_target_count] = soldier_slot;
  ++action.hit_target_count;
}

[[nodiscard]] auto
action_already_hit(const Engine::Core::RpgCommanderActionComponent& action,
                   Engine::Core::EntityID entity_id,
                   std::uint16_t soldier_slot) -> bool {
  for (std::uint8_t index = 0; index < action.hit_target_count; ++index) {
    if (action.hit_target_ids[index] == entity_id &&
        action.hit_target_soldier_slots[index] == soldier_slot) {
      return true;
    }
  }
  return false;
}

struct SweptWindow {
  float from{0.0F};
  float to{0.0F};
};

[[nodiscard]] auto swept_window(const ActionRef& action,
                                const CA::CombatActionDefinition& definition)
    -> std::optional<SweptWindow> {
  using CA::CombatActionEventType;
  float const window_start = CA::action_event_normalized_time(
      definition, CombatActionEventType::WeaponTraceStart, 1.0F);
  float const window_end = CA::action_event_normalized_time(
      definition, CombatActionEventType::WeaponTraceEnd, window_start);
  SweptWindow window{action.previous_normalized_action_time,
                     action.normalized_action_time};
  window.from = std::max(window.from, window_start);
  window.to = std::min(window.to, window_end);
  if (window.to <= window.from) {
    return std::nullopt;
  }
  return window;
}

struct IgnoredTargetLists {
  std::array<CA::WeaponTraceIgnoredTarget, ActionRef::k_max_action_hit_targets>
      entries{};
  std::span<const Engine::Core::EntityID> ids{};
  std::span<const CA::WeaponTraceIgnoredTarget> slot_span{};

  IgnoredTargetLists() = default;
  IgnoredTargetLists(const IgnoredTargetLists&) = delete;
  auto operator=(const IgnoredTargetLists&) -> IgnoredTargetLists& = delete;
};

void collect_ignored_targets(IgnoredTargetLists& lists,
                             const ActionRef& action,
                             const CA::CombatActionDefinition& definition) {
  if (!definition.can_hit_same_target_once) {
    return;
  }
  if (!definition.commander_only) {
    lists.ids = {action.hit_target_ids.data(), action.hit_target_count};
    return;
  }
  for (std::uint8_t index = 0; index < action.hit_target_count; ++index) {
    lists.entries[index] = {
        .entity_id = action.hit_target_ids[index],
        .soldier_slot = action.hit_target_soldier_slots[index],
    };
  }
  lists.slot_span = {lists.entries.data(), action.hit_target_count};
}

[[nodiscard]] auto
resolve_trace_hit(Engine::Core::World& world,
                  Engine::Core::Entity& attacker,
                  const ActionRef& action,
                  const CA::CombatActionDefinition& definition,
                  const CA::WeaponTraceContact& contact) -> CombatHitResult {
  return resolve_commander_action_hit(
      &world,
      {.contact = {.attacker_id = attacker.get_id(),
                   .target_id = contact.target_id,
                   .target_soldier_slot = contact.target_soldier_slot,
                   .action_id = definition.id,
                   .weapon_family = definition.weapon_family,
                   .attack_family = definition.attack_family,
                   .attack_direction = definition.attack_direction,
                   .contact_point = contact.contact_point,
                   .distance = contact.distance,
                   .local_forward = contact.local_forward,
                   .local_right = contact.local_right,
                   .relative_speed = contact.contact_speed},
       .damage_profile = definition.damage,

       .explicit_raw_damage = is_rts_melee_action(definition.id)
                                  ? std::max(1, action.requested_damage)
                                  : 0,
       .bodies_already_struck = action.hit_target_count});
}

void record_commander_contact(Engine::Core::World& world,
                              Engine::Core::Entity& attacker,
                              Engine::Core::Entity& target,
                              const ActionRef& action,
                              const QVector3D& contact_point,
                              const CA::CombatActionDefinition& definition) {
  auto* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  auto const* transform = attacker.get_component<Engine::Core::TransformComponent>();
  if (commander == nullptr || transform == nullptr) {
    return;
  }
  if (CA::is_commander_signature(definition.id)) {
    auto const* attack = attacker.get_component<Engine::Core::AttackComponent>();
    apply_commander_signature_effects(
        world,
        attacker,
        *commander,
        target,
        *transform,
        rts_melee_reach(attack, commander, definition, false),
        action.requested_damage);
    return;
  }
  if (definition.commander_only) {
    record_signature_contact(attacker,
                             *transform,
                             contact_point,
                             commander_strike_form(definition, commander),
                             commander_strike_intensity(definition),
                             std::max(definition.hit_shape.reach, 1.2F));
  }
}

void refund_connected_blow(Engine::Core::Entity& attacker,
                           const CA::CombatActionDefinition& definition,
                           bool heavy) {
  auto* stamina = attacker.get_component<Engine::Core::StaminaComponent>();
  if (stamina == nullptr || !definition.commander_only ||
      !CombatRules::is_player_driven(&attacker)) {
    return;
  }
  auto const* weapon = Engine::Core::melee_weapon_effect(&attacker);
  float const paid = CA::attack_stamina_cost(definition, weapon, heavy);
  auto const* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  bool const earned = commander != nullptr && commander->combo_step > 0 &&
                      (heavy || definition.role == CA::CommanderActionRole::Aerial);
  constexpr float k_committed_link_refund = 0.45F;
  stamina->refund(
      paid *
      (earned ? k_committed_link_refund
              : Engine::Core::CombatStateComponent::k_connected_blow_stamina_refund));
}

void present_trace_impact(Engine::Core::CombatStateComponent& presentation_state,
                          const CA::CombatActionDefinition& definition,
                          float contact_speed) {
  presentation_state.damage_dealt_this_swing = true;
  presentation_state.is_hit_paused = true;
  presentation_state.hit_pause_remaining = std::max(
      presentation_state.hit_pause_remaining,
      definition.commander_only
          ? authored_hit_stop_seconds(definition)
          : Engine::Core::CombatStateComponent::k_combat_animation_hit_pause_duration *
                std::clamp(contact_speed /
                               Game::Systems::Combat::k_reference_weapon_speed,
                           0.5F,
                           1.6F));
  presentation_state.telegraph_cue = Engine::Core::TelegraphCue::Impact;
}

[[nodiscard]] auto
resolve_rts_swing_contact(Engine::Core::World& world,
                          Engine::Core::Entity& attacker,
                          Engine::Core::CombatStateComponent* presentation_state,
                          ActionRef& action,
                          const CA::CombatActionDefinition& definition,
                          const CA::WeaponTraceContact& contact) -> bool {
  if (!is_rts_melee_action(definition.id) ||
      target_uses_rpg_combat(world, contact.target_id)) {
    return false;
  }
  if (auto* struck = world.get_entity(contact.target_id); struck != nullptr) {
    HitManner hit{.contact_point = contact.contact_point,
                  .weapon_speed = contact.contact_speed};
    if (contact.target_soldier_slot !=
        Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot) {
      hit.soldier_slot = contact.target_soldier_slot;
    }
    resolve_rts_melee_contact(world, attacker, action, definition, *struck, hit);
    if (presentation_state != nullptr) {
      presentation_state->damage_dealt_this_swing = true;
    }
  }
  return true;
}

auto strike_structure_in_reach(Engine::Core::World& world,
                               Engine::Core::Entity& attacker,
                               Engine::Core::CombatStateComponent* presentation_state,
                               ActionRef& action,
                               const CA::CombatActionDefinition& definition) -> bool {
  constexpr float k_structure_reach_slack = 0.35F;
  constexpr float k_structure_arc_cosine = 0.42F;
  constexpr float k_structure_contact_speed = 4.0F;
  bool const blade = definition.weapon_family == CA::WeaponFamily::Sword ||
                     definition.weapon_family == CA::WeaponFamily::Spear;
  if (!blade || action.hit_target_count > 0U ||
      !Game::Systems::CombatRules::is_player_driven(&attacker)) {
    return false;
  }
  auto const* attacker_unit =
      world.try_get<Engine::Core::UnitComponent>(attacker.get_id());
  auto const* transform =
      world.try_get<Engine::Core::TransformComponent>(attacker.get_id());
  if (attacker_unit == nullptr || transform == nullptr) {
    return false;
  }
  QVector3D const origin(
      transform->position.x, transform->position.y, transform->position.z);
  float const yaw = transform->rotation.y * (std::numbers::pi_v<float> / 180.0F);
  float const forward_x = std::sin(yaw);
  float const forward_z = std::cos(yaw);
  float const reach =
      std::max(definition.hit_shape.reach, 1.2F) + k_structure_reach_slack;

  Engine::Core::Entity* struck = nullptr;
  float nearest = reach;
  for (auto [candidate, candidate_unit] :
       world.entity_view<Engine::Core::UnitComponent>()) {
    (void)candidate_unit;
    if (&candidate == &attacker || !is_building(&candidate) ||
        !may_attack(attacker_unit,
                    &candidate,
                    {.intent = EngagementIntent::Ordered, .allow_buildings = true})) {
      continue;
    }
    auto const surface = closest_structure_surface(candidate, origin);
    float const dx = surface.point.x() - origin.x();
    float const dz = surface.point.z() - origin.z();
    float const distance = std::hypot(dx, dz);
    if (distance >= nearest) {
      continue;
    }
    if (distance > 0.05F &&
        ((dx * forward_x) + (dz * forward_z)) / distance < k_structure_arc_cosine) {
      continue;
    }
    nearest = distance;
    struck = &candidate;
  }
  if (struck == nullptr) {
    return false;
  }

  int damage = 10;
  if (auto const* attack =
          world.try_get<Engine::Core::AttackComponent>(attacker.get_id())) {
    damage = std::max(1, attack->get_current_damage());
  }
  deal_damage(&world, struck, damage, attacker.get_id());
  if (presentation_state != nullptr) {
    present_trace_impact(*presentation_state, definition, k_structure_contact_speed);
  }
  action.pending_impact_speed = k_structure_contact_speed;
  record_hit_on_action(action,
                       struck->get_id(),
                       Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot,
                       damage);
  return true;
}

// A blade that finds no body may still find the city: a wall, a column, a
// stall, the paving. It bites, throws grit and jars the arm, once a swing.
void strike_scenery(Engine::Core::World& world,
                    Engine::Core::Entity& attacker,
                    Engine::Core::CombatStateComponent* presentation_state,
                    ActionRef& action,
                    const CA::CombatActionDefinition& definition,
                    CA::WeaponTraceTimeSpan span) {
  namespace Ground = Game::Systems::LedGround;
  using Shown = Engine::Core::RpgContactPresentationComponent;
  constexpr float k_scenery_contact_speed = 3.0F;
  constexpr float k_blade_radius = 0.05F;
  bool const blade = definition.weapon_family == CA::WeaponFamily::Sword ||
                     definition.weapon_family == CA::WeaponFamily::Spear;
  if (!blade || action.hit_target_count > 0U ||
      !Game::Systems::CombatRules::is_player_driven(&attacker)) {
    return;
  }
  auto* shown = world.try_get<Shown>(attacker.get_id());
  if (shown != nullptr &&
      std::ranges::any_of(shown->entries, [](auto const& e) { return e.scenery; })) {
    return;
  }
  auto const weapon =
      CA::sample_authored_weapon_trace_segment(attacker, definition, span);
  if (!weapon.valid) {
    return;
  }
  // The point first, then down the blade: a thrust meets a wall with its tip.
  for (float const along : {1.0F, 0.72F, 0.45F}) {
    auto point =
        weapon.current_base + (weapon.current_tip - weapon.current_base) * along;
    float const ground = Ground::surface_height(point.x(), point.z());
    bool const paving = point.y() < ground + 0.03F;
    if (!paving &&
        Ground::contact(
            point.x(), point.z(), k_blade_radius, point.y() - Ground::k_step_height)
                .depth <= 0.0F) {
      continue;
    }
    if (paving) {
      point.setY(ground + 0.03F);
    }
    if (shown == nullptr) {
      shown = world.emplace<Shown>(attacker.get_id());
    }
    if (shown == nullptr) {
      return;
    }
    if (shown->entries.size() >= Shown::k_max_entries) {
      shown->entries.erase(shown->entries.begin());
    }
    shown->entries.push_back({.x = point.x(),
                              .y = point.y(),
                              .z = point.z(),
                              .lifetime = 0.40F,
                              .intensity = paving ? 0.7F : 1.0F,
                              .outcome = Engine::Core::RpgContactOutcome::Block,
                              .scenery = true});
    action.pending_impact_speed =
        std::max(action.pending_impact_speed, k_scenery_contact_speed);
    if (presentation_state != nullptr) {
      presentation_state->is_hit_paused = true;
      presentation_state->hit_pause_remaining =
          std::max(presentation_state->hit_pause_remaining,
                   0.5F * Engine::Core::CombatStateComponent::
                              k_combat_animation_hit_pause_duration);
    }
    if (auto const* unit =
            world.try_get<Engine::Core::UnitComponent>(attacker.get_id())) {
      Engine::Core::EventManager::instance().publish(
          Engine::Core::AudioCueEvent::for_owner(
              unit->owner_id, Game::Audio::Cue::k_combat_hit_structure));
    }
    return;
  }
}

void deal_radial_action_damage(Engine::Core::World& world,
                               Engine::Core::Entity& attacker,
                               ActionRef& action,
                               const CA::CombatActionDefinition& definition,
                               const CA::WeaponTraceContact& impact) {
  float const radius = definition.reaction.radial_radius;
  auto const capacity = hit_capacity(action, definition);
  auto const* transform = attacker.get_component<Engine::Core::TransformComponent>();
  if (radius <= 0.0F || transform == nullptr || action.hit_target_count >= capacity) {
    return;
  }
  // A sweep circles the wielder. A downward blow ripples out from its impact.
  bool const sweep = definition.sweeps_around_wielder();
  auto const centre = sweep ? QVector3D(transform->position.x,
                                        transform->position.y,
                                        transform->position.z)
                            : impact.contact_point;
  for (auto const& body :
       RpgCombat::nearby_melee_foes(world, attacker, centre, radius)) {
    if (action.hit_target_count >= capacity) {
      break;
    }
    if (action_already_hit(action, body.entity_id, body.soldier_slot)) {
      continue;
    }
    auto from = centre;
    from.setY(body.position.y() + body.scale * RpgCombat::k_hurt_body_chest_height);
    CA::WeaponTraceContact const contact{
        .attacker_id = attacker.get_id(),
        .target_id = body.entity_id,
        .target_soldier_slot = body.soldier_slot,
        .contact_point = RpgCombat::hurt_body_contact_point(body, from),
        .distance = RpgCombat::horizontal_distance(body.position, centre),
        .contact_speed = impact.contact_speed};
    auto const result = resolve_trace_hit(world, attacker, action, definition, contact);
    if (!result.attempted) {
      continue;
    }
    apply_authored_action_reaction(world,
                                   attacker,
                                   *body.entity,
                                   definition,
                                   result,
                                   contact.contact_point,
                                   contact.contact_speed);
    record_hit_on_action(
        action, body.entity_id, body.soldier_slot, result.damage.effective_damage);
    if (result.damage.perfect_guarded()) {
      break;
    }
  }
}

} // namespace

void land_weapon_contact(Engine::Core::World& world,
                         Engine::Core::Entity& attacker,
                         Engine::Core::CombatStateComponent* presentation_state,
                         ActionRef& action,
                         const CA::CombatActionDefinition& definition,
                         const CA::WeaponTraceContact& contact) {
  auto const* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  bool const heavy = commander != nullptr && commander->power_strike_active;
  auto const result = resolve_trace_hit(world, attacker, action, definition, contact);
  if (!result.attempted) {
    return;
  }
  bool const first = action.hit_target_count == 0U;
  record_hit_on_action(action,
                       contact.target_id,
                       contact.target_soldier_slot,
                       result.damage.effective_damage);
  if (result.damage.dodged()) {
    return;
  }
  float const speed = contact.contact_speed * (result.damage.blocked() ? 0.5F : 1.0F);
  if (CombatRules::is_player_driven(&attacker)) {
    action.pending_impact_speed = std::max(action.pending_impact_speed, speed);
  }
  if (presentation_state != nullptr) {
    present_trace_impact(*presentation_state, definition, speed);
  }
  if (!result.applied() || result.damage.blocked()) {
    return;
  }
  if (auto* struck = world.get_entity(contact.target_id)) {
    apply_authored_action_reaction(world,
                                   attacker,
                                   *struck,
                                   definition,
                                   result,
                                   contact.contact_point,
                                   contact.contact_speed);
    record_commander_contact(
        world, attacker, *struck, action, contact.contact_point, definition);
  }
  if (first) {
    refund_connected_blow(attacker, definition, heavy);
    deal_radial_action_damage(world, attacker, action, definition, contact);
  }
}

void deal_weapon_trace_damage(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::CombatStateComponent* presentation_state,
    Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) {
  auto const window = swept_window(action, definition);
  if (!window.has_value()) {
    return;
  }
  auto const capacity = hit_capacity(action, definition);
  if (capacity == 0U || action.hit_target_count >= capacity) {
    return;
  }

  IgnoredTargetLists ignored;
  collect_ignored_targets(ignored, action, definition);
  auto const contact = CA::find_weapon_trace_contact(
      world,
      attacker,
      definition,
      {.previous_normalized_time = window->from, .current_normalized_time = window->to},
      action.active_target_id,
      ignored.ids,
      ignored.slot_span);
  if (contact.target_id == 0) {
    if (!strike_structure_in_reach(
            world, attacker, presentation_state, action, definition)) {
      strike_scenery(world,
                     attacker,
                     presentation_state,
                     action,
                     definition,
                     {.previous_normalized_time = window->from,
                      .current_normalized_time = window->to});
    }
    return;
  }
  if (resolve_rts_swing_contact(
          world, attacker, presentation_state, action, definition, contact)) {
    return;
  }

  land_weapon_contact(world, attacker, presentation_state, action, definition, contact);
}

void deal_mount_body_impact(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition) {
  if (!action.action_active ||
      definition.weapon_family != Game::Systems::CombatActions::WeaponFamily::Mount) {
    return;
  }
  auto const target_capacity = hit_capacity(action, definition);
  if (target_capacity == 0U || action.hit_target_count >= target_capacity) {
    return;
  }

  std::span<const Engine::Core::EntityID> ignored_targets{};
  if (definition.can_hit_same_target_once) {
    ignored_targets = {action.hit_target_ids.data(), action.hit_target_count};
  }
  auto const contact = Game::Systems::CombatActions::find_body_impact_contact(
      world, attacker, definition, action.active_target_id, ignored_targets);
  if (contact.target_id == 0) {
    return;
  }

  int impact_damage = 10;
  if (auto const* attack = attacker.get_component<Engine::Core::AttackComponent>()) {
    impact_damage = std::max(1, attack->get_current_damage());
  }
  auto const result = resolve_mounted_charge_impact_hit(
      &world,
      {.contact = {.attacker_id = attacker.get_id(),
                   .target_id = contact.target_id,
                   .action_id = definition.id,
                   .weapon_family = definition.weapon_family,
                   .attack_family = definition.attack_family,
                   .attack_direction = definition.attack_direction,
                   .contact_point = contact.contact_point,
                   .distance = contact.distance,
                   .local_forward = contact.local_forward,
                   .local_right = contact.local_right},
       .damage_profile = definition.damage,
       .explicit_raw_damage = impact_damage});
  if (!result.attempted) {
    return;
  }

  action.last_hit_target_id = contact.target_id;
  action.last_damage = result.damage.effective_damage;
  action.hit_target_ids[action.hit_target_count++] = contact.target_id;
  if (auto* charge = attacker.get_component<Engine::Core::MountedChargeComponent>()) {
    charge->last_impact_target_id = contact.target_id;
  }
}

} // namespace Game::Systems::Combat
