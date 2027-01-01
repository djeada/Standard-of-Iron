#include "combat_hit_resolver.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

#include "../../core/ambient_session.h"
#include "../../core/commander_ride.h"
#include "../../core/component_gameplay.h"
#include "../../core/ownership_constants.h"
#include "../../core/world.h"
#include "../../units/spawn_type.h"
#include "../combat_rules.h"
#include "../defensive_unit_layout_service.h"
#include "../duel/duel_tactics.h"
#include "../formation_combat_geometry.h"
#include "../owner_registry.h"
#include "../rpg_combat_system/body_wounds.h"
#include "../rpg_combat_system/rpg_commander_damage.h"
#include "../rpg_combat_system/rpg_damage_resolver.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "combat_utils.h"
#include "damage_application.h"
#include "damage_processor.h"
#include "mounted_charge_processor.h"
#include "structure_combat.h"
#include "structure_fire.h"
#include "target_rules.h"
#include "weapon_contact_marks.h"

namespace Game::Systems::Combat {

namespace {

using CSC = Engine::Core::CombatStateComponent;

constexpr float k_mounted_charge_knockdown_speed = 6.0F;
constexpr float k_mounted_charge_knockback_speed = 3.5F;
constexpr float k_initial_burning_visual_age = 0.08F;
constexpr float k_min_projectile_area_radius = 0.1F;
constexpr float k_min_fire_patch_radius = 0.5F;
constexpr float k_fire_patch_ground_offset = 0.85F;
constexpr float k_rts_charge_casualty_fraction = 0.25F;
constexpr float k_braced_spear_charge_casualty_fraction = 0.50F;
constexpr float k_catapult_stone_impact_speed = 8.0F;

[[nodiscard]] auto proportional_charge_damage(const Engine::Core::UnitComponent& unit,
                                              float fraction) -> int {
  return std::clamp(
      static_cast<int>(std::ceil(static_cast<float>(unit.health) * fraction)),
      1,
      unit.health);
}

} // namespace

namespace {

void launch_casualties_along(
    Engine::Core::SoldierCasualtyAnimationComponent* casualties,
    const Engine::Core::TransformComponent* casualty_transform,
    float direction_x,
    float direction_z,
    int casualty_count,
    float impact_speed,
    float share);

} // namespace

void launch_new_casualties(Engine::Core::Entity& casualty_unit,
                           const Engine::Core::Entity& impact_source,
                           int casualty_count,
                           float impact_speed) {
  auto* casualties =
      casualty_unit.get_component<Engine::Core::SoldierCasualtyAnimationComponent>();
  auto const* casualty_transform =
      casualty_unit.get_component<Engine::Core::TransformComponent>();
  auto const* source_transform =
      impact_source.get_component<Engine::Core::TransformComponent>();
  if (casualties == nullptr || casualty_transform == nullptr ||
      source_transform == nullptr || casualty_count <= 0) {
    return;
  }
  float dx = 0.0F;
  float dz = 0.0F;
  if (auto const* source_motion =
          impact_source.get_component<Engine::Core::MotionPresentationComponent>();
      source_motion != nullptr && source_motion->speed > 0.1F) {
    dx = source_motion->velocity_x;
    dz = source_motion->velocity_z;
  } else {
    dx = casualty_transform->position.x - source_transform->position.x;
    dz = casualty_transform->position.z - source_transform->position.z;
  }
  launch_casualties_along(
      casualties, casualty_transform, dx, dz, casualty_count, impact_speed, 1.0F);
}

void launch_new_casualties_along(Engine::Core::World& world,
                                 Engine::Core::EntityID casualty_unit,
                                 float direction_x,
                                 float direction_z,
                                 int casualty_count,
                                 float impact_speed,
                                 float share) {
  auto* casualties =
      world.try_get<Engine::Core::SoldierCasualtyAnimationComponent>(casualty_unit);
  auto const* casualty_transform =
      world.try_get<Engine::Core::TransformComponent>(casualty_unit);
  if (casualties == nullptr || casualty_transform == nullptr || casualty_count <= 0) {
    return;
  }
  launch_casualties_along(casualties,
                          casualty_transform,
                          direction_x,
                          direction_z,
                          casualty_count,
                          impact_speed,
                          share);
}

namespace {

void launch_casualties_along(
    Engine::Core::SoldierCasualtyAnimationComponent* casualties,
    const Engine::Core::TransformComponent* casualty_transform,
    float direction_x,
    float direction_z,
    int casualty_count,
    float impact_speed,
    float share) {
  float dx = direction_x;
  float dz = direction_z;
  float const length = std::hypot(dx, dz);
  if (length > 0.001F) {
    dx /= length;
    dz /= length;
  } else {
    dx = 0.0F;
    dz = 1.0F;
  }
  float const yaw = casualty_transform->rotation.y * std::numbers::pi_v<float> / 180.0F;
  float const local_x = std::cos(yaw) * dx - std::sin(yaw) * dz;
  float const local_z = std::sin(yaw) * dx + std::cos(yaw) * dz;
  float const horizontal_impulse =
      share * std::clamp(std::max(impact_speed, 4.0F) * 1.22F, 6.5F, 11.5F);
  float const vertical_impulse =
      share *
      std::clamp(6.8F + std::max(impact_speed - 4.0F, 0.0F) * 0.48F, 6.8F, 9.2F);
  int remaining = casualty_count;
  int launched_index = 0;
  for (auto it = casualties->entries.rbegin();
       it != casualties->entries.rend() && remaining > 0;
       ++it, --remaining, ++launched_index) {

    float const side = (launched_index & 1) == 0 ? -1.0F : 1.0F;
    float const spread =
        side * (0.85F + 0.22F * static_cast<float>(launched_index % 3));
    it->launched = true;
    it->launch_velocity_x = local_x * horizontal_impulse + local_z * spread;
    it->launch_velocity_y =
        vertical_impulse + 0.28F * static_cast<float>(it->slot_index % 3U);
    it->launch_velocity_z = local_z * horizontal_impulse - local_x * spread;
    it->launch_pitch_speed = 235.0F + 28.0F * static_cast<float>(it->slot_index % 3U);
    it->launch_roll_speed =
        side * (95.0F + 17.0F * static_cast<float>(it->slot_index % 4U));
  }
}

// A shot is judged from where it was loosed. Its shooter can be dead,
// elsewhere or fighting hand to hand by the time the shot arrives.
[[nodiscard]] auto projectile_multiplier(const Engine::Core::Entity& target,
                                         const CombatHitContact& contact) -> float {
  if (contact.unaimed || !contact.projectile_origin ||
      !is_shieldable_missile(contact.projectile_kind)) {
    return 1.0F;
  }
  return DefensiveUnitLayoutService::damage_multiplier(
      target, {.is_missile = true, .attack_origin = *contact.projectile_origin});
}

// A shield takes an arrow as it takes a cut. However deep the shaft would have gone
// into the man, it weighs next to nothing.
[[nodiscard]] auto pressure_on_a_shield(const CombatHitContact& contact,
                                        const CombatActions::DamageProfile& authored,
                                        int raw_damage) -> float {
  constexpr float k_lightest = 10.0F;
  constexpr float k_heaviest = 20.0F;
  constexpr float k_share_of_damage = 0.85F;
  if (authored.guard_pressure > 0.0F ||
      !is_shieldable_missile(contact.projectile_kind)) {
    return authored.guard_pressure;
  }
  return std::clamp(
      static_cast<float>(raw_damage) * k_share_of_damage, k_lightest, k_heaviest);
}

[[nodiscard]] auto unit_damage_result(const DamageApplicationResult& application)
    -> RpgCombat::CommanderDamageResult {
  return {.effective_damage = application.applied_damage,
          .queued_soldier_casualties = application.queued_soldier_casualties,
          .killed = application.killed};
}

// Glancing contact stays weak on ordinary slashes. A sweep or dive that
// the commander earned by landing earlier blows carries through the ranks.
[[nodiscard]] auto
contact_profile(const Engine::Core::Entity& attacker,
                const CombatHitRequest& request) -> CombatActions::DamageProfile {
  auto profile = request.damage_profile;
  auto const* commander = attacker.get_component<Engine::Core::CommanderComponent>();
  int const step = commander != nullptr ? commander->combo_step : 0;
  if (step > 0 && !request.contact.from_projectile) {
    // Keep an opening through a passive shield once the lead hit got in.
    // Against an active guard this feeds posture, still allowing parries.
    profile.guard_pressure += 10.0F;
    profile.posture_damage += 4.0F * static_cast<float>(step);
  }
  if (request.bodies_already_struck > 0U) {
    auto const* move =
        CombatActions::find_combat_action_definition(request.contact.action_id);
    bool const radial = move != nullptr && move->reaction.radial_radius > 0.0F;
    float const share = radial && step > 0
                            ? std::min(1.0F, 0.4F + 0.2F * static_cast<float>(step))
                            : 0.35F;
    profile.base_multiplier *= share;
  }
  return profile;
}

// What the weapon in hand does, not what the unit's standing combat mode says:
// a commander who carries a bow and a sword swung his sword for his arrows'
// damage whenever the bow was his RTS weapon.
[[nodiscard]] auto
weapon_damage(const Engine::Core::AttackComponent& attack,
              Game::Systems::CombatActions::WeaponFamily family) -> int {
  using Game::Systems::CombatActions::WeaponFamily;
  switch (family) {
  case WeaponFamily::Bow:
    return attack.can_ranged ? attack.damage : attack.get_current_damage();
  case WeaponFamily::Sword:
  case WeaponFamily::Spear:
  case WeaponFamily::Shield:
  case WeaponFamily::Body:
    return attack.can_melee ? attack.melee_damage : attack.get_current_damage();
  case WeaponFamily::Mount:
  case WeaponFamily::None:
    break;
  }
  return attack.get_current_damage();
}

[[nodiscard]] auto commander_action_raw_damage(
    Engine::Core::Entity& attacker,
    const Game::Systems::CombatActions::DamageProfile& damage_profile,
    Game::Systems::CombatActions::WeaponFamily family) -> int {
  auto const* attack = attacker.get_component<Engine::Core::AttackComponent>();
  const int base = attack != nullptr ? weapon_damage(*attack, family) : 10;
  if (base <= 0 || damage_profile.base_multiplier <= 0.0F) {
    return 0;
  }
  auto const* stamina = attacker.get_component<Engine::Core::StaminaComponent>();
  bool const winded =
      stamina != nullptr && stamina->stamina < CSC::k_low_stamina_threshold;
  float const damage =
      static_cast<float>(base) * (winded ? CSC::k_low_stamina_damage_penalty : 1.0F) *
      Game::Systems::RpgCombat::wound_penalty(attacker,
                                              Engine::Core::BodyRegion::Arms) *
      Duel::force_of(attacker) * damage_profile.base_multiplier;
  return std::max(1, static_cast<int>(std::round(damage)));
}

[[nodiscard]] auto
reported_contact_point(const CombatHitContact& contact) -> std::optional<QVector3D> {
  if (contact.contact_point.isNull()) {
    return std::nullopt;
  }
  return contact.contact_point;
}

[[nodiscard]] auto commander_damage_profile(
    const Game::Systems::CombatActions::DamageProfile& damage_profile,
    std::optional<Engine::Core::AttackDirection> swing = std::nullopt)
    -> Game::Systems::RpgCombat::CommanderDamageProfile {
  return {.posture_damage = damage_profile.posture_damage,
          .guard_pressure = damage_profile.guard_pressure,
          .swing = swing,
          .unblockable = damage_profile.unblockable};
}

// A blow a weapon's finishing bonus counts for: the closing strike of a chain
// or any committed heavy.
[[nodiscard]] auto is_finishing_blow(const Engine::Core::Entity& attacker,
                                     const CombatHitContact& contact) -> bool {
  auto const* definition =
      Game::Systems::CombatActions::find_combat_action_definition(contact.action_id);
  if (definition != nullptr &&
      definition->role == Game::Systems::CombatActions::CommanderActionRole::Finisher) {
    return true;
  }
  auto const* commander =
      attacker.registry() != nullptr
          ? attacker.registry()->try_get<Engine::Core::CommanderComponent>(
                attacker.get_id())
          : nullptr;
  return commander != nullptr && commander->power_strike_active;
}

[[nodiscard]] auto
motion_velocity(const Engine::Core::Entity& entity) -> std::pair<float, float> {
  auto const* motion =
      entity.get_component<Engine::Core::MotionPresentationComponent>();
  if (motion == nullptr || !motion->has_velocity) {
    return {0.0F, 0.0F};
  }
  return {motion->velocity_x, motion->velocity_z};
}

[[nodiscard]] auto relative_contact_speed(const Engine::Core::Entity& attacker,
                                          const Engine::Core::Entity& target) -> float {
  auto const [attacker_vx, attacker_vz] = motion_velocity(attacker);
  auto const [target_vx, target_vz] = motion_velocity(target);
  float const rel_x = attacker_vx - target_vx;
  float const rel_z = attacker_vz - target_vz;
  return std::sqrt(rel_x * rel_x + rel_z * rel_z);
}

[[nodiscard]] auto resolve_special_attack(Engine::Core::World* world,
                                          Engine::Core::EntityID attacker_id)
    -> const Engine::Core::SpecialAttackComponent* {
  if (world == nullptr || attacker_id == 0) {
    return nullptr;
  }

  return world->try_get<Engine::Core::SpecialAttackComponent>(attacker_id);
}

[[nodiscard]] auto
projectile_attacker_owner_id(Engine::Core::World* world,
                             Engine::Core::EntityID attacker_id) -> int {
  if (world == nullptr || attacker_id == 0) {
    return 0;
  }

  const auto* attacker_unit = world->try_get<Engine::Core::UnitComponent>(attacker_id);
  return attacker_unit != nullptr ? attacker_unit->owner_id : 0;
}

[[nodiscard]] auto target_is_undead(const Engine::Core::Entity& entity) -> bool {
  return entity.has_component<Engine::Core::UndeadComponent>();
}

// A dragon marks the centre of a squad. It must be possible to escape the
// warning circle without waiting for the last man in a wide line to follow.
auto fire_reaches(Engine::Core::Entity& unit,
                  const Engine::Core::TransformComponent& at,
                  const QVector3D& impact,
                  float radius,
                  bool centre_only) -> bool {
  if (!centre_only) {
    return FormationCombat::blast_reaches(unit, impact, radius);
  }
  // Fireballs strike the near face. The centre of a large building can be
  // outside the blast even on a direct hit.
  if (is_building(&unit)) {
    return structure_surface_distance(unit, impact) <= radius;
  }
  float const dx = at.position.x - impact.x();
  float const dz = at.position.z - impact.z();
  return dx * dx + dz * dz <= radius * radius;
}

[[nodiscard]] auto
can_affect_with_fire(const OwnerRegistry* owners,
                     int attacker_owner_id,
                     bool friendly_fire,
                     Engine::Core::EntityID attacker_id,
                     const Engine::Core::Entity* candidate,
                     const Engine::Core::UnitComponent* candidate_unit) -> bool {
  if (candidate == nullptr || candidate_unit == nullptr ||
      candidate_unit->health <= 0) {
    return false;
  }
  if (candidate->get_id() == attacker_id) {
    return false;
  }
  if (!friendly_fire && attacker_owner_id != 0 &&
      are_friends(owners, attacker_owner_id, candidate_unit->owner_id)) {
    return false;
  }
  return true;
}

void apply_cursed_projectile_status_if_needed(
    Engine::Core::Entity& target,
    const Engine::Core::SpecialAttackComponent* special_attack,
    const CombatHitContact& contact) {
  if (special_attack == nullptr ||
      contact.projectile_kind != Game::Systems::ProjectileKind::CursedArrow ||
      target_is_undead(target) || special_attack->cursed_stacks_per_hit <= 0) {
    return;
  }

  auto* target_unit = target.get_component<Engine::Core::UnitComponent>();
  if (target_unit == nullptr || target_unit->health <= 0) {
    return;
  }

  auto* morale =
      Engine::Core::get_or_add_component<Engine::Core::MoraleComponent>(target);

  auto* cursed = target.get_component<Engine::Core::CursedStatusComponent>();
  bool created_cursed = false;
  if (cursed == nullptr) {
    cursed = target.add_component<Engine::Core::CursedStatusComponent>();
    created_cursed = cursed != nullptr;
  }
  if (morale == nullptr || cursed == nullptr) {
    return;
  }
  if (created_cursed) {
    cursed->stacks = 0;
  }

  cursed->morale_penalty_per_hit = special_attack->cursed_morale_penalty_per_hit;
  cursed->duration = special_attack->cursed_duration;
  cursed->remaining_duration = special_attack->cursed_duration;
  cursed->stacks += special_attack->cursed_stacks_per_hit;

  morale->morale -= special_attack->cursed_morale_penalty_per_hit *
                    static_cast<float>(special_attack->cursed_stacks_per_hit);
  Engine::Core::refresh_morale_state(*morale);
}

struct BurnProfile {
  float duration{0.0F};
  float tick_interval{0.0F};
  int damage_per_tick{0};
  Engine::Core::EntityID attacker_id{0};
  float fire_bonus_multiplier{1.0F};
  int fire_owner_id{0};
};

[[nodiscard]] auto ignite_unit(Engine::Core::Entity& target,
                               const BurnProfile& profile) -> bool {
  if (profile.damage_per_tick <= 0 || profile.duration <= 0.0F) {
    return false;
  }

  auto* target_unit = target.get_component<Engine::Core::UnitComponent>();
  if (target_unit == nullptr || target_unit->health <= 0) {
    return false;
  }

  auto* burning = target.get_component<Engine::Core::BurningStatusComponent>();
  if (burning == nullptr) {
    burning = target.add_component<Engine::Core::BurningStatusComponent>();
    if (burning != nullptr) {
      burning->duration = profile.duration;
      burning->remaining_duration = profile.duration;
      burning->ignition_elapsed = k_initial_burning_visual_age;
      burning->tick_interval = profile.tick_interval;
      burning->damage_per_tick = profile.damage_per_tick;
      burning->fire_bonus_multiplier = profile.fire_bonus_multiplier;
    }
  }
  if (burning == nullptr) {
    return false;
  }

  burning->duration = std::max(burning->duration, profile.duration);
  burning->remaining_duration = std::max(burning->remaining_duration, profile.duration);
  burning->tick_interval = profile.tick_interval;
  burning->damage_per_tick =
      std::max(burning->damage_per_tick, profile.damage_per_tick);
  burning->attacker_id = profile.attacker_id;
  burning->fire_owner_id = profile.fire_owner_id;
  burning->fire_bonus_multiplier =
      std::max(burning->fire_bonus_multiplier, profile.fire_bonus_multiplier);
  return true;
}

void apply_fireball_burning_status_if_needed(
    Engine::Core::Entity& target,
    const Engine::Core::SpecialAttackComponent* special_attack,
    const CombatHitContact& contact) {
  if (special_attack == nullptr ||
      contact.projectile_kind != Game::Systems::ProjectileKind::Fireball ||
      is_building(&target)) {
    return;
  }
  (void)ignite_unit(target,
                    {.duration = special_attack->burn_duration,
                     .tick_interval = special_attack->burn_tick_interval,
                     .damage_per_tick = special_attack->burn_damage_per_tick,
                     .attacker_id = contact.attacker_id,
                     .fire_bonus_multiplier =
                         special_attack->bonus_damage_multiplier_vs_fire_vulnerable});
}

// Whoever stands under the bolt moves like a man half asleep for a while.
void apply_thunderbolt_numbness_if_needed(Engine::Core::Entity& target,
                                          const CombatHitContact& contact) {
  if (contact.projectile_kind != Game::Systems::ProjectileKind::Thunderbolt ||
      is_building(&target)) {
    return;
  }
  auto* numb =
      Engine::Core::get_or_add_component<Engine::Core::ChilledStatusComponent>(&target);
  if (numb != nullptr) {
    numb->duration = 2.5F;
    numb->remaining_duration = std::max(numb->remaining_duration, numb->duration);
    numb->slow = std::max(numb->slow, 0.5F);
  }
}

void apply_structure_ignition_if_needed(Engine::Core::Entity& target,
                                        const CombatHitContact& contact,
                                        int applied_damage) {
  if (!is_incendiary_projectile_kind(contact.projectile_kind) ||
      !is_building(&target)) {
    return;
  }
  (void)apply_structure_incendiary_damage(target, applied_damage, contact.attacker_id);
}

} // namespace

void apply_weapon_magic(Engine::Core::Entity& target,
                        const Engine::Core::EquippedWeaponEffect& weapon,
                        int blow_damage,
                        Engine::Core::EntityID attacker_id) {
  using Engine::Core::WeaponMagic;
  if (weapon.magic == WeaponMagic::None || blow_damage <= 0 || is_building(&target)) {
    return;
  }
  auto* registry = target.registry();
  auto const* unit =
      registry != nullptr
          ? registry->try_get<Engine::Core::UnitComponent>(target.get_id())
          : nullptr;
  if (unit == nullptr || unit->health <= 0) {
    return;
  }
  int const tick_damage =
      std::max(1,
               static_cast<int>(
                   std::lround(static_cast<float>(blow_damage) * weapon.magic_power)));
  switch (weapon.magic) {
  case WeaponMagic::Fire:
    (void)ignite_unit(target,
                      {.duration = weapon.magic_duration,
                       .tick_interval = weapon.magic_tick,
                       .damage_per_tick = tick_damage,
                       .attacker_id = attacker_id});
    break;
  case WeaponMagic::Poison: {
    auto* poisoned =
        Engine::Core::get_or_add_component<Engine::Core::PoisonedStatusComponent>(
            &target);
    if (poisoned == nullptr) {
      break;
    }
    // A fresh wound renews the venom; it never weakens one already working.
    poisoned->duration = std::max(poisoned->duration, weapon.magic_duration);
    poisoned->remaining_duration = weapon.magic_duration;
    poisoned->tick_interval = std::max(0.1F, weapon.magic_tick);
    poisoned->damage_per_tick = std::max(poisoned->damage_per_tick, tick_damage);
    poisoned->attacker_id = attacker_id;
    break;
  }
  case WeaponMagic::Ice: {
    auto* chilled =
        Engine::Core::get_or_add_component<Engine::Core::ChilledStatusComponent>(
            &target);
    if (chilled == nullptr) {
      break;
    }
    chilled->duration = weapon.magic_duration;
    chilled->remaining_duration = weapon.magic_duration;
    chilled->slow = std::clamp(weapon.magic_power, 0.0F, 0.9F);
    break;
  }
  case WeaponMagic::None:
    break;
  }
}

namespace {

void apply_projectile_impact_effects_if_needed(
    Engine::Core::Entity& target,
    const Engine::Core::SpecialAttackComponent* special_attack,
    const CombatHitContact& contact,
    int applied_damage) {
  apply_cursed_projectile_status_if_needed(target, special_attack, contact);
  apply_fireball_burning_status_if_needed(target, special_attack, contact);
  apply_thunderbolt_numbness_if_needed(target, contact);
  apply_structure_ignition_if_needed(target, contact, applied_damage);
}

[[nodiscard]] auto refresh_burning_status_from_fire_patch(
    Engine::Core::Entity& target,
    const Engine::Core::FirePatchComponent& fire_patch) -> bool {
  const int owner = fire_patch.attacker_id == 0 ? fire_patch.attacker_owner_id : 0;
  return ignite_unit(target,
                     {.duration = fire_patch.burn_duration,
                      .tick_interval = fire_patch.burn_tick_interval,
                      .damage_per_tick = fire_patch.burn_damage_per_tick,
                      .attacker_id = fire_patch.attacker_id,
                      .fire_bonus_multiplier = fire_patch.fire_bonus_multiplier,
                      .fire_owner_id = owner});
}

[[nodiscard]] auto spawn_fire_patch_for_projectile_impact(
    Engine::Core::World* world,
    const ProjectileAreaImpactRequest& request,
    const Engine::Core::SpecialAttackComponent* special_attack,
    int attacker_owner_id) -> bool {
  if (world == nullptr || special_attack == nullptr ||
      special_attack->fire_patch_duration <= 0.0F ||
      special_attack->burn_duration <= 0.0F ||
      special_attack->burn_damage_per_tick <= 0) {
    return false;
  }

  auto* fire_patch_entity = world->create_entity();
  if (fire_patch_entity == nullptr) {
    return false;
  }

  QVector3D const impact_pos = request.impact_point;
  fire_patch_entity->add_component<Engine::Core::TransformComponent>(
      impact_pos.x(), impact_pos.y(), impact_pos.z());
  auto* fire_patch =
      fire_patch_entity->add_component<Engine::Core::FirePatchComponent>();
  if (fire_patch == nullptr) {
    fire_patch_entity->add_component<Engine::Core::PendingRemovalComponent>();
    return false;
  }

  float const ground_y = std::max(0.0F, impact_pos.y() - k_fire_patch_ground_offset);
  auto* fire_patch_transform =
      fire_patch_entity->get_component<Engine::Core::TransformComponent>();
  if (fire_patch_transform != nullptr) {
    fire_patch_transform->position.y = ground_y;
  }

  fire_patch->radius = std::max(k_min_fire_patch_radius,
                                special_attack->fire_patch_radius > 0.0F
                                    ? special_attack->fire_patch_radius
                                    : special_attack->splash_radius);
  fire_patch->duration = special_attack->fire_patch_duration;
  fire_patch->remaining_duration = special_attack->fire_patch_duration;
  fire_patch->burn_duration = special_attack->burn_duration;
  fire_patch->burn_tick_interval = special_attack->burn_tick_interval;
  fire_patch->burn_damage_per_tick = special_attack->burn_damage_per_tick;
  fire_patch->attacker_owner_id = attacker_owner_id;
  fire_patch->attacker_id = request.attacker_id;
  fire_patch->friendly_fire = request.friendly_fire;
  fire_patch->centre_only = is_airborne(world->get_entity(request.attacker_id));
  fire_patch->fire_bonus_multiplier =
      special_attack->bonus_damage_multiplier_vs_fire_vulnerable;
  return true;
}

[[nodiscard]] auto is_spear_brace_contact(const CombatHitContact& contact) -> bool {
  return contact.weapon_family == Game::Systems::CombatActions::WeaponFamily::Spear &&
         contact.attack_direction == Engine::Core::AttackDirection::Thrust;
}

[[nodiscard]] auto
spear_brace_interrupt_speed(const Engine::Core::Entity& attacker) -> float {
  auto const* brace = attacker.get_component<Engine::Core::SpearBraceComponent>();
  if (brace != nullptr && brace->active) {
    return std::max(0.0F, brace->min_interrupt_speed);
  }

  return std::numeric_limits<float>::infinity();
}

void interrupt_mount(Engine::Core::Entity& entity) {
  (void)cancel_mounted_charge(entity,
                              Engine::Core::MountedChargeCancelReason::Interrupted);
  // The slot walker carries each horse's own velocity across ticks.
  // Stop that momentum as well as the order on the formation centre.
  if (auto* ranks =
          entity.get_component<Engine::Core::FormationPresentationComponent>()) {
    for (auto& rider : ranks->soldiers) {
      rider.world_velocity_x = 0.0F;
      rider.world_velocity_z = 0.0F;
    }
  }
  if (auto* movement = entity.get_component<Engine::Core::MovementComponent>()) {
    movement->stop();
  }
}

auto apply_cavalry_interrupt_if_needed(const Engine::Core::Entity& attacker,
                                       Engine::Core::Entity& target,
                                       const CombatHitContact& contact) -> bool {
  float const interrupt_speed = spear_brace_interrupt_speed(attacker);
  if (!is_spear_brace_contact(contact) || !Engine::Core::is_on_horseback(target) ||
      contact.relative_speed < interrupt_speed) {
    return false;
  }

  Game::Systems::Combat::add_or_extend_stagger(
      &target,
      Engine::Core::stagger_seconds(Engine::Core::StaggerTier::Knockdown),
      Engine::Core::StaggerTier::Knockdown);

  interrupt_mount(target);
  return true;
}

[[nodiscard]] auto is_mounted_charge_contact(const CombatHitContact& contact) -> bool {
  return contact.weapon_family == Game::Systems::CombatActions::WeaponFamily::Mount &&
         contact.action_id ==
             Game::Systems::CombatActions::CombatActionId::MountedChargeImpact;
}

auto apply_mounted_charge_stagger_if_needed(Engine::Core::Entity& target,
                                            const CombatHitContact& contact) -> bool {
  if (!is_mounted_charge_contact(contact) ||
      contact.relative_speed < k_mounted_charge_knockback_speed) {
    return false;
  }

  Engine::Core::StaggerTier tier = Engine::Core::StaggerTier::Knockback;
  if (contact.relative_speed >= k_mounted_charge_knockdown_speed) {
    tier = Engine::Core::StaggerTier::Knockdown;
  }

  Game::Systems::Combat::add_or_extend_stagger(
      &target, Engine::Core::stagger_seconds(tier), tier);
  return true;
}

// Which way the weapon was going. Where nobody followed it, straight from the man who
// struck or from where the missile was loosed.
[[nodiscard]] auto way_of_blow(const CombatHitContact& contact,
                               const Engine::Core::Entity* attacker) -> QVector3D {
  if (!contact.travel.isNull() || contact.contact_point.isNull()) {
    return contact.travel;
  }
  if (contact.projectile_origin) {
    return (contact.contact_point - *contact.projectile_origin).normalized();
  }
  auto const* from = attacker != nullptr
                         ? attacker->get_component<Engine::Core::TransformComponent>()
                         : nullptr;
  return from != nullptr ? QVector3D(contact.contact_point.x() - from->position.x,
                                     0.0F,
                                     contact.contact_point.z() - from->position.z)
                               .normalized()
                         : QVector3D();
}

} // namespace

auto resolve_commander_action_hit(Engine::Core::World* world,
                                  const CombatHitRequest& request) -> CombatHitResult {
  CombatHitResult result;
  result.contact = request.contact;
  if (world == nullptr || request.contact.attacker_id == 0 ||
      request.contact.target_id == 0) {
    return result;
  }

  auto* attacker = world->get_entity(request.contact.attacker_id);
  auto* target = world->get_entity(request.contact.target_id);
  if (attacker == nullptr || target == nullptr) {
    return result;
  }

  if (result.contact.relative_speed <= 0.0F) {
    result.contact.relative_speed = relative_contact_speed(*attacker, *target);
  }
  if (auto const* charge =
          attacker->get_component<Engine::Core::MountedChargeComponent>()) {
    result.contact.relative_speed =
        std::max(result.contact.relative_speed, charge->impact_speed);
  }
  result.contact.travel = way_of_blow(result.contact, attacker);
  result.attempted = true;
  auto const profile = contact_profile(*attacker, request);
  result.raw_damage = request.explicit_raw_damage > 0
                          ? request.explicit_raw_damage
                          : commander_action_raw_damage(
                                *attacker, profile, request.contact.weapon_family);
  if (result.raw_damage <= 0) {
    return result;
  }
  auto blow_profile =
      commander_damage_profile(profile, request.contact.attack_direction);
  blow_profile.travel = result.contact.travel;
  if (request.contact.from_projectile) {
    blow_profile.swing.reset();
  } else {
    result.raw_damage = melee_damage_against(*target, result.raw_damage);
    // The weapon's own character: some finish harder, some batter a guard
    // down faster than they cut.
    if (auto const* weapon = Engine::Core::melee_weapon_effect(attacker)) {
      if (weapon->finisher != 0.0F && is_finishing_blow(*attacker, request.contact)) {
        result.raw_damage = std::max(
            1,
            static_cast<int>(std::lround(static_cast<float>(result.raw_damage) *
                                         std::max(0.5F, 1.0F + weapon->finisher))));
      }
      blow_profile.posture_damage *= weapon->posture;
      blow_profile.guard_pressure *= weapon->posture;
    }
  }
  result.damage = Game::Systems::RpgCombat::deal_commander_attack_damage(
      world,
      target,
      result.raw_damage,
      attacker->get_id(),
      blow_profile,
      request.contact.target_soldier_slot ==
              Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot
          ? std::nullopt
          : std::optional<std::uint16_t>(request.contact.target_soldier_slot),
      reported_contact_point(request.contact),
      result.contact.relative_speed);
  if (result.applied() && !request.contact.from_projectile) {
    if (auto const* weapon = Engine::Core::melee_weapon_effect(attacker)) {
      apply_weapon_magic(
          *target, *weapon, result.damage.effective_damage, attacker->get_id());
    }
  }
  if (auto const outcome = result.damage.outcome()) {
    show_weapon_contact(*world,
                        *target,
                        {.point = result.contact.contact_point,
                         .travel = result.contact.travel,
                         .outcome = *outcome,
                         .personal = CombatRules::is_personal_blow(attacker, target)});
  }
  result.interrupted_charge =
      apply_cavalry_interrupt_if_needed(*attacker, *target, result.contact);
  return result;
}

auto resolve_projectile_impact_hit(Engine::Core::World* world,
                                   const CombatHitRequest& request) -> CombatHitResult {
  CombatHitResult result;
  result.contact = request.contact;
  result.contact.from_projectile = true;
  if (world == nullptr || request.contact.target_id == 0 ||
      request.explicit_raw_damage <= 0) {
    return result;
  }

  auto* attacker = world->get_entity(request.contact.attacker_id);
  auto* target = world->get_entity(request.contact.target_id);
  if (target == nullptr) {
    return result;
  }
  auto const* special_attack =
      resolve_special_attack(world, request.contact.attacker_id);

  if (result.contact.relative_speed <= 0.0F && attacker != nullptr) {
    result.contact.relative_speed = relative_contact_speed(*attacker, *target);
  }
  result.contact.travel = way_of_blow(result.contact, attacker);
  result.attempted = true;
  result.raw_damage = std::max(1, request.explicit_raw_damage);
  const bool aimed_shot =
      !request.contact.unaimed &&
      request.contact.action_id == CombatActions::CombatActionId::RpgBowShot;

  if (Game::Systems::CombatRules::uses_rpg_combat_rules(target)) {
    if (request.contact.unaimed) {
      // An existing burn or curse has no approaching weapon to parry. Keep
      // its damage and attribution without replacing the last physical blow.
      auto const damage = RpgCombat::resolve_rpg_damage(world,
                                                        target,
                                                        result.raw_damage,
                                                        request.contact.attacker_id,
                                                        Engine::Core::BodyRegion::Torso,
                                                        {.over_time = true});
      result.damage.effective_damage = damage.effective_damage;
      result.damage.killed = damage.killed;
      return result;
    }
    // A missile arrives point first, at the height it flew in at.
    auto profile = commander_damage_profile(request.damage_profile,
                                            Engine::Core::AttackDirection::Thrust);
    profile.projectile_origin = request.contact.projectile_origin;
    profile.travel = result.contact.travel;
    profile.guard_pressure = pressure_on_a_shield(
        request.contact, request.damage_profile, result.raw_damage);
    profile.direct_attack = aimed_shot;
    result.damage = Game::Systems::RpgCombat::deal_damage_to_rpg_commander(
        world,
        target,
        result.raw_damage,
        request.contact.attacker_id,
        profile,
        reported_contact_point(request.contact),
        result.contact.relative_speed);
    if (auto const outcome = result.damage.outcome()) {
      show_weapon_contact(
          *world,
          *target,
          {.point = result.contact.contact_point,
           .travel = result.contact.travel,
           .outcome = *outcome,
           .personal = CombatRules::is_personal_blow(attacker, target)});
    }
    apply_projectile_impact_effects_if_needed(
        *target, special_attack, result.contact, result.damage.effective_damage);
    return result;
  }

  std::optional<std::uint16_t> hit_slot;
  float const multiplier = projectile_multiplier(*target, request.contact);
  bool const blocked = multiplier < 1.0F;
  auto point = reported_contact_point(request.contact);
  if (blocked && point) {
    point->setY(
        DefensiveUnitLayoutService::shield_surface_y(*target).value_or(point->y()));
    result.contact.contact_point = *point;
  }
  if (point && FormationCombat::has_formation_slots(*target)) {
    auto const bodies = RpgCombat::live_soldier_targets(*target);
    float nearest = std::numeric_limits<float>::max();
    for (auto const& body : bodies) {
      float const distance = (body.position - *point).lengthSquared();
      if (distance < nearest) {
        nearest = distance;
        hit_slot = body.soldier_slot;
      }
    }
  }
  auto const application =
      apply_unit_damage(world,
                        target,
                        result.raw_damage,
                        request.contact.attacker_id,
                        {.contact_point = point,
                         .projectile_multiplier = multiplier,
                         .soldier_slot = hit_slot,
                         .weapon_speed = result.contact.relative_speed,
                         .travel = result.contact.travel,
                         .reaction = blocked ? Engine::Core::HitReactionKind::Block
                                             : Engine::Core::HitReactionKind::Flinch,
                         .direct_attack = aimed_shot,
                         .over_time = request.contact.unaimed,
                         .effect_owner_id = request.effect_owner_id});
  if (hit_slot) {
    result.contact.target_soldier_slot = *hit_slot;
  }
  result.damage = unit_damage_result(application);
  if (blocked && result.applied()) {
    result.damage.contact = Engine::Core::RpgContactOutcome::Block;
  }
  // The arrows of a company fall by the hundred. Only where a shield or a commander
  // had to do with one is it shown by itself.
  bool const personal = aimed_shot && CombatRules::is_personal_blow(attacker, target);
  if (result.applied() && (blocked || personal)) {
    show_weapon_contact(*world,
                        *target,
                        {.point = result.contact.contact_point,
                         .travel = result.contact.travel,
                         .outcome = result.damage.contact,
                         .intensity = personal ? 1.0F : 0.72F,
                         .personal = personal});
  }
  auto const* attacker_unit =
      attacker != nullptr ? attacker->get_component<Engine::Core::UnitComponent>()
                          : nullptr;
  auto const* target_unit = target->get_component<Engine::Core::UnitComponent>();
  bool const catapult_stone_into_infantry =
      attacker != nullptr && attacker_unit != nullptr && target_unit != nullptr &&
      attacker_unit->spawn_type == Game::Units::SpawnType::Catapult &&
      request.contact.projectile_kind == Game::Systems::ProjectileKind::Stone &&
      is_infantry_spawn(target_unit->spawn_type);
  if (catapult_stone_into_infantry) {
    launch_new_casualties(*target,
                          *attacker,
                          application.queued_soldier_casualties,
                          k_catapult_stone_impact_speed);
  }
  apply_projectile_impact_effects_if_needed(
      *target, special_attack, result.contact, application.applied_damage);
  return result;
}

auto resolve_projectile_area_impact_hit(Engine::Core::World* world,
                                        const ProjectileAreaImpactRequest& request)
    -> ProjectileAreaImpactResult {
  ProjectileAreaImpactResult result;
  if (world == nullptr || request.attacker_id == 0 ||
      request.explicit_raw_damage <= 0 || request.radius <= 0.0F) {
    return result;
  }

  auto const* special_attack = resolve_special_attack(world, request.attacker_id);
  int const attacker_owner = projectile_attacker_owner_id(world, request.attacker_id);
  auto const& owners = *Game::Session::services_for(*world).owners;
  float const radius = std::max(k_min_projectile_area_radius, request.radius);
  float const splash_multiplier = std::max(0.0F, request.splash_damage_multiplier);
  bool const dragon_fire = request.projectile_kind == ProjectileKind::Fireball &&
                           is_airborne(world->get_entity(request.attacker_id));
  float const fire_bonus =
      special_attack != nullptr
          ? special_attack->bonus_damage_multiplier_vs_fire_vulnerable
          : 1.0F;

  for (auto [candidate_ref, candidate_unit_ref, candidate_transform_ref] :
       world->entity_view<Engine::Core::UnitComponent,
                          Engine::Core::TransformComponent>()) {
    Engine::Core::Entity* candidate = &candidate_ref;
    auto* candidate_unit = &candidate_unit_ref;
    if (candidate->has_component<Engine::Core::PendingRemovalComponent>()) {
      continue;
    }

    if (!can_affect_with_fire(&owners,
                              attacker_owner,
                              request.friendly_fire,
                              request.attacker_id,
                              candidate,
                              candidate_unit)) {
      continue;
    }

    if (!fire_reaches(*candidate,
                      candidate_transform_ref,
                      request.impact_point,
                      radius,
                      dragon_fire)) {
      continue;
    }

    if (dragon_fire && is_building(candidate) &&
        (Game::Core::is_neutral_owner(candidate_unit->owner_id) ||
         !may_attack(owners, attacker_owner, candidate, {}))) {
      continue;
    }

    int damage = request.explicit_raw_damage;
    if (candidate->get_id() != request.primary_target_id) {
      damage =
          static_cast<int>(std::round(static_cast<float>(damage) * splash_multiplier));
    }
    if (auto* undead = candidate->get_component<Engine::Core::UndeadComponent>();
        undead != nullptr) {
      damage = static_cast<int>(std::round(
          static_cast<float>(damage) * undead->fire_damage_multiplier * fire_bonus));
    }

    auto hit = resolve_projectile_impact_hit(
        world,
        {.contact = {.attacker_id = request.attacker_id,
                     .target_id = candidate->get_id(),
                     .weapon_family = Game::Systems::CombatActions::WeaponFamily::Bow,
                     .attack_family = Engine::Core::CombatAttackFamily::Bow,
                     .attack_direction = Engine::Core::AttackDirection::Thrust,
                     .contact_point = request.impact_point,
                     .from_projectile = true,
                     .projectile_kind = request.projectile_kind},
         .damage_profile = request.damage_profile,
         .explicit_raw_damage = std::max(1, damage)});
    if (hit.attempted) {
      ++result.attempted_hits;
    }
    if (hit.applied()) {
      ++result.applied_hits;
    }
  }

  if (!is_airborne(world->get_entity(request.primary_target_id))) {
    result.fire_patch_spawned = spawn_fire_patch_for_projectile_impact(
        world, request, special_attack, attacker_owner);
  }
  return result;
}

auto apply_fire_patch_contact_effect(Engine::Core::World* world,
                                     Engine::Core::Entity& fire_patch_entity,
                                     Engine::Core::Entity& target) -> bool {
  // Structures already have a separate fire clock, started by the impact.
  if (is_building(&target) ||
      fire_patch_entity.has_component<Engine::Core::PendingRemovalComponent>() ||
      target.has_component<Engine::Core::PendingRemovalComponent>()) {
    return false;
  }

  auto* fire_patch =
      fire_patch_entity.get_component<Engine::Core::FirePatchComponent>();
  auto* fire_patch_transform =
      fire_patch_entity.get_component<Engine::Core::TransformComponent>();
  auto* target_unit = target.get_component<Engine::Core::UnitComponent>();
  auto* target_transform = target.get_component<Engine::Core::TransformComponent>();
  if (fire_patch == nullptr || fire_patch_transform == nullptr ||
      target_transform == nullptr || target_unit == nullptr ||
      Game::Units::is_flying(target_unit->spawn_type)) {
    return false;
  }

  QVector3D const fire(fire_patch_transform->position.x,
                       fire_patch_transform->position.y,
                       fire_patch_transform->position.z);
  if (!fire_reaches(target,
                    *target_transform,
                    fire,
                    fire_patch->radius,
                    fire_patch->centre_only)) {
    return false;
  }

  auto const* owners =
      world != nullptr ? Game::Session::services_for(*world).owners : nullptr;
  return can_affect_with_fire(owners,
                              fire_patch->attacker_owner_id,
                              fire_patch->friendly_fire,
                              fire_patch->attacker_id,
                              &target,
                              target_unit) &&
         refresh_burning_status_from_fire_patch(target, *fire_patch);
}

auto resolve_mounted_charge_impact_hit(
    Engine::Core::World* world, const CombatHitRequest& request) -> CombatHitResult {
  CombatHitResult result;
  result.contact = request.contact;
  if (world == nullptr || request.contact.attacker_id == 0 ||
      request.contact.target_id == 0 || request.explicit_raw_damage <= 0) {
    return result;
  }

  auto* attacker = world->get_entity(request.contact.attacker_id);
  auto* target = world->get_entity(request.contact.target_id);
  if (attacker == nullptr || target == nullptr) {
    return result;
  }

  if (result.contact.relative_speed <= 0.0F) {
    result.contact.relative_speed = relative_contact_speed(*attacker, *target);
  }
  result.attempted = true;
  auto* attacker_unit = attacker->get_component<Engine::Core::UnitComponent>();
  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();
  bool const rts_cavalry_into_infantry =
      attacker_unit != nullptr && target_unit != nullptr &&
      charges_on_horseback(attacker_unit->spawn_type) &&
      is_infantry_spawn(target_unit->spawn_type);
  if (rts_cavalry_into_infantry && FormationCombat::holds_spears(*target)) {
    result.raw_damage = proportional_charge_damage(
        *attacker_unit, k_braced_spear_charge_casualty_fraction);
    auto const application = Game::Systems::Combat::apply_unit_damage(
        world, attacker, result.raw_damage, target->get_id());
    result.damage = unit_damage_result(application);
    // The wall absorbs the charge. Mounted casualties use their grounded
    // fall and the same charge cannot keep hitting other files of spears.
    interrupt_mount(*attacker);
    result.interrupted_charge = true;
    return result;
  }
  result.raw_damage =
      rts_cavalry_into_infantry
          ? proportional_charge_damage(*target_unit, k_rts_charge_casualty_fraction)
          : std::max(1,
                     static_cast<int>(std::round(
                         static_cast<float>(request.explicit_raw_damage) *
                         std::max(0.0F, request.damage_profile.base_multiplier))));

  if (Game::Systems::CombatRules::uses_rpg_combat_rules(target)) {
    result.damage = Game::Systems::RpgCombat::deal_damage_to_rpg_commander(
        world,
        target,
        result.raw_damage,
        attacker->get_id(),
        commander_damage_profile(request.damage_profile));
  } else {
    auto const application = Game::Systems::Combat::apply_unit_damage(
        world, target, result.raw_damage, attacker->get_id());
    result.damage = unit_damage_result(application);
    if (rts_cavalry_into_infantry) {
      launch_new_casualties(*target,
                            *attacker,
                            application.queued_soldier_casualties,
                            result.contact.relative_speed);
    }
  }

  result.interrupted_charge =
      apply_mounted_charge_stagger_if_needed(*target, result.contact);
  return result;
}

} // namespace Game::Systems::Combat
