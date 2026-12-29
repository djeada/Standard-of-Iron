#include "combat_status_effect_processor.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "../../audio/cue_ids.h"
#include "../../core/ambient_session.h"
#include "../../core/component_core.h"
#include "../../core/component_gameplay.h"
#include "../../core/component_structures.h"
#include "../../core/event_manager.h"
#include "../../core/world.h"
#include "../../map/terrain_service.h"
#include "../../units/spawn_type.h"
#include "../combat_actions/combat_action_definition.h"
#include "../owner_registry.h"
#include "../projectile_kind.h"
#include "combat_hit_resolver.h"
#include "combat_utils.h"
#include "damage_application.h"
#include "structure_fire.h"

namespace Game::Systems::Combat {

namespace {

using namespace Engine::Core;
using Game::Units::SpawnType;

constexpr float k_oil_reach = 5.0F;
constexpr float k_trip_radius = 2.0F;
constexpr float k_barrel_blast_radius = 3.5F;
constexpr float k_oil_reload = 18.0F;
constexpr float k_spike_interval = 1.5F;

void light_ground(World& world, EntityID source, int owner, QVector3D at, bool barrel) {
  auto* patch = world.create_entity();
  if (patch == nullptr) {
    return;
  }
  world.emplace<TransformComponent>(patch->get_id(), at.x(), at.y(), at.z());
  auto& fire = *world.emplace<FirePatchComponent>(patch->get_id());
  fire.attacker_owner_id = owner;
  // The barrel is consumed by the blast. Its fire belongs to the player
  // even when a victim leaves the patch and dies on a later tick.
  fire.attacker_id = barrel ? NULL_ENTITY : source;
  fire.friendly_fire = false;
  fire.radius = barrel ? k_barrel_blast_radius : 2.5F;
  fire.duration = barrel ? 4.0F : 6.0F;
  fire.remaining_duration = fire.duration;
  fire.burn_damage_per_tick = barrel ? 12 : 9;
  auto cue =
      AudioCueEvent::for_owner(owner, Game::Audio::Cue::k_combat_fireball_impact);
  cue.at(at.x(), at.y(), at.z());
  if (auto* events = Game::Session::services_for(world).events) {
    events->publish(cue);
  }
}

// A crew leaves the site armed. It keeps working even if that crew moves on.
// Resolve a volley after collecting its victims so deaths cannot invalidate a view.
void advance_field_defences(World& world, float delta_time) {
  const auto* services = Game::Session::services_for_or_null(world);
  if (!services || !services->owners || !services->terrain ||
      !services->terrain->field_defences() || services->rules.is_skirmish() ||
      delta_time <= 0.0F) {
    return;
  }

  std::vector<EntityID> ready;
  for (auto [id, building, unit] :
       world.view<BuildingComponent, const UnitComponent>()) {
    if (unit.health <= 0 || !Game::Units::is_field_defence(unit.spawn_type) ||
        unit.spawn_type == SpawnType::Barricade ||
        world.has<PendingRemovalComponent>(id)) {
      continue;
    }
    building.defence_cooldown = std::max(0.0F, building.defence_cooldown - delta_time);
    if (building.defence_cooldown == 0.0F) {
      ready.push_back(id);
    }
  }

  std::sort(ready.begin(), ready.end());
  std::vector<EntityID> nearby;
  std::vector<EntityID> victims;
  for (const auto site : ready) {
    const auto* base = world.try_get<TransformComponent>(site);
    const auto* unit = world.try_get<UnitComponent>(site);
    if (!base || !unit) {
      continue;
    }
    const auto type = unit->spawn_type;
    const int owner = unit->owner_id;
    const auto position = base->position;
    const bool oil = type == SpawnType::BurningOil;
    const bool barrel = type == SpawnType::IncendiaryBarrel;
    const float trip = oil ? k_oil_reach : k_trip_radius;
    const float reach = barrel ? k_barrel_blast_radius : trip;
    float closest = trip * trip;
    QVector3D impact(position.x, position.y, position.z);
    bool triggered = false;
    victims.clear();
    collect_unit_ids_near(
        world, position.x, position.z, reach + k_combat_query_stale_margin, nearby);
    for (const auto id : nearby) {
      const auto* enemy = world.try_get<UnitComponent>(id);
      const auto* at = world.try_get<TransformComponent>(id);
      if (!enemy || !at || enemy->health <= 0 ||
          world.has<PendingRemovalComponent>(id) ||
          !Game::Units::is_troop_spawn(enemy->spawn_type) ||
          Game::Units::is_flying(enemy->spawn_type) ||
          !services->owners->are_enemies(owner, enemy->owner_id)) {
        continue;
      }
      const float dx = at->position.x - position.x;
      const float dz = at->position.z - position.z;
      const float distance = dx * dx + dz * dz;
      if (distance > reach * reach) {
        continue;
      }
      if (distance <= closest) {
        closest = distance;
        triggered = true;
        if (oil) {
          impact = QVector3D(at->position.x, at->position.y, at->position.z);
        }
      }
      victims.push_back(id);
    }
    if (!triggered) {
      continue;
    }

    if (oil || barrel) {
      light_ground(world, site, owner, impact, barrel);
    }
    if (!oil) {
      for (const auto id : victims) {
        if (type == SpawnType::SnareTrap) {
          // Share the timed movement penalty and its recovery with ice magic.
          auto* slow = world.try_get<ChilledStatusComponent>(id);
          if (!slow) {
            slow = world.emplace<ChilledStatusComponent>(id);
          }
          slow->duration = std::max(slow->duration, 5.0F);
          slow->remaining_duration = std::max(slow->remaining_duration, 5.0F);
          slow->slow = std::max(slow->slow, 0.7F);
        } else {
          apply_unit_damage(&world, world.get_entity(id), barrel ? 95 : 32, site);
        }
      }
    }
    if (barrel || type == SpawnType::SnareTrap) {
      world.destroy_entity(site);
    } else {
      auto& building = *world.try_get<BuildingComponent>(site);
      building.defence_cooldown = oil ? k_oil_reload : k_spike_interval;
    }
  }
}

[[nodiscard]] auto entity_position(const Engine::Core::Entity& entity) -> QVector3D {
  auto const* transform = entity.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr) {
    return {0.0F, 0.0F, 0.0F};
  }
  return {transform->position.x, transform->position.y, transform->position.z};
}

auto apply_burning_tick_damage(Engine::Core::World* world,
                               Engine::Core::Entity& target,
                               int damage,
                               Engine::Core::EntityID attacker_id,
                               int effect_owner_id = 0) -> bool {
  if (world == nullptr || damage <= 0) {
    return false;
  }

  auto const result = resolve_projectile_impact_hit(
      world,
      {.contact = {.attacker_id = attacker_id,
                   .target_id = target.get_id(),
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Bow,
                   .attack_family = Engine::Core::CombatAttackFamily::Bow,
                   .attack_direction = Engine::Core::AttackDirection::Thrust,
                   .contact_point = entity_position(target),
                   .from_projectile = true,
                   .projectile_kind = Game::Systems::ProjectileKind::Arrow,
                   .unaimed = true},
       .explicit_raw_damage = damage,
       .effect_owner_id = effect_owner_id});
  return result.applied();
}

auto process_cursed_statuses(Engine::Core::World* world,
                             float delta_time,
                             CombatStatusEffectUpdateResult& result) -> void {
  std::vector<Engine::Core::EntityID> expired;
  for (auto [entity_id, cursed] : world->view<Engine::Core::CursedStatusComponent>()) {
    if (world->has<Engine::Core::PendingRemovalComponent>(entity_id)) {
      continue;
    }

    cursed.remaining_duration = std::max(0.0F, cursed.remaining_duration - delta_time);
    if (cursed.remaining_duration <= 0.0F) {
      expired.push_back(entity_id);
    }
  }
  for (const Engine::Core::EntityID entity_id : expired) {
    world->remove<Engine::Core::CursedStatusComponent>(entity_id);
    ++result.expired_curses;
  }
}

auto process_burning_statuses(Engine::Core::World* world,
                              float delta_time,
                              CombatStatusEffectUpdateResult& result) -> void {
  std::vector<Engine::Core::EntityID> expired;
  for (auto [entity, burning] :
       world->entity_view<Engine::Core::BurningStatusComponent>()) {
    const Engine::Core::EntityID entity_id = entity.get_id();
    if (world->has<Engine::Core::PendingRemovalComponent>(entity_id)) {
      continue;
    }

    auto* unit = world->try_get<Engine::Core::UnitComponent>(entity_id);
    if (unit == nullptr || unit->health <= 0) {
      expired.push_back(entity_id);
      continue;
    }

    burning.remaining_duration =
        std::max(0.0F, burning.remaining_duration - delta_time);
    burning.ignition_elapsed += delta_time;
    burning.tick_accumulator += delta_time;

    float const tick_interval = std::max(0.05F, burning.tick_interval);
    bool extinguished = false;
    while (burning.remaining_duration > 0.0F &&
           burning.tick_accumulator >= tick_interval) {
      burning.tick_accumulator -= tick_interval;

      int damage = burning.damage_per_tick;
      if (auto* undead = world->try_get<Engine::Core::UndeadComponent>(entity_id);
          undead != nullptr) {
        damage = static_cast<int>(
            std::round(static_cast<float>(damage) * undead->fire_damage_multiplier *
                       burning.fire_bonus_multiplier));
      }

      if (apply_burning_tick_damage(world,
                                    entity,
                                    std::max(1, damage),
                                    burning.attacker_id,
                                    burning.fire_owner_id)) {
        ++result.burning_ticks;
      }

      unit = world->try_get<Engine::Core::UnitComponent>(entity_id);
      if (unit == nullptr || unit->health <= 0) {
        extinguished = true;
        break;
      }
    }

    if (extinguished || burning.remaining_duration <= 0.0F) {
      expired.push_back(entity_id);
    }
  }

  for (const Engine::Core::EntityID entity_id : expired) {
    if (world->remove<Engine::Core::BurningStatusComponent>(entity_id)) {
      ++result.expired_burning_statuses;
    }
  }
}

// Venom ticks like fire but burns nothing: the same wound, no flames, and the
// dead take it no harder than the living.
auto process_poisoned_statuses(Engine::Core::World* world, float delta_time) -> void {
  std::vector<Engine::Core::EntityID> expired;
  for (auto [entity, poisoned] :
       world->entity_view<Engine::Core::PoisonedStatusComponent>()) {
    const Engine::Core::EntityID entity_id = entity.get_id();
    if (world->has<Engine::Core::PendingRemovalComponent>(entity_id)) {
      continue;
    }
    auto* unit = world->try_get<Engine::Core::UnitComponent>(entity_id);
    if (unit == nullptr || unit->health <= 0) {
      expired.push_back(entity_id);
      continue;
    }

    poisoned.remaining_duration =
        std::max(0.0F, poisoned.remaining_duration - delta_time);
    poisoned.tick_accumulator += delta_time;
    float const tick_interval = std::max(0.05F, poisoned.tick_interval);
    bool dead = false;
    while (poisoned.remaining_duration > 0.0F &&
           poisoned.tick_accumulator >= tick_interval) {
      poisoned.tick_accumulator -= tick_interval;
      (void)apply_burning_tick_damage(
          world, entity, std::max(1, poisoned.damage_per_tick), poisoned.attacker_id);
      unit = world->try_get<Engine::Core::UnitComponent>(entity_id);
      if (unit == nullptr || unit->health <= 0) {
        dead = true;
        break;
      }
    }
    if (dead || poisoned.remaining_duration <= 0.0F) {
      expired.push_back(entity_id);
    }
  }
  for (const Engine::Core::EntityID entity_id : expired) {
    world->remove<Engine::Core::PoisonedStatusComponent>(entity_id);
  }
}

auto process_chilled_statuses(Engine::Core::World* world, float delta_time) -> void {
  std::vector<Engine::Core::EntityID> expired;
  for (auto [entity_id, chilled] :
       world->view<Engine::Core::ChilledStatusComponent>()) {
    chilled.remaining_duration =
        std::max(0.0F, chilled.remaining_duration - delta_time);
    auto const* unit = world->try_get<Engine::Core::UnitComponent>(entity_id);
    if (chilled.remaining_duration <= 0.0F || unit == nullptr || unit->health <= 0) {
      expired.push_back(entity_id);
    }
  }
  for (const Engine::Core::EntityID entity_id : expired) {
    world->remove<Engine::Core::ChilledStatusComponent>(entity_id);
  }
}

auto process_fire_patches(Engine::Core::World* world,
                          float delta_time,
                          CombatStatusEffectUpdateResult& result) -> void {
  if (world->entities_with<Engine::Core::FirePatchComponent>().empty()) {
    return;
  }

  auto units = world->collect_entities_with<Engine::Core::UnitComponent>();
  for (auto [entity, fire_patch, transform] :
       world->entity_view<Engine::Core::FirePatchComponent,
                          Engine::Core::TransformComponent>()) {
    (void)transform;
    const Engine::Core::EntityID entity_id = entity.get_id();
    if (world->has<Engine::Core::PendingRemovalComponent>(entity_id)) {
      continue;
    }

    fire_patch.remaining_duration =
        std::max(0.0F, fire_patch.remaining_duration - delta_time);
    if (fire_patch.remaining_duration <= 0.0F) {
      world->emplace<Engine::Core::PendingRemovalComponent>(entity_id);
      ++result.expired_fire_patches;
      continue;
    }

    for (auto* candidate : units) {
      if (candidate == nullptr ||
          candidate->has_component<Engine::Core::PendingRemovalComponent>()) {
        continue;
      }

      if (apply_fire_patch_contact_effect(world, entity, *candidate)) {
        ++result.fire_patch_contacts;
      }
    }
  }
}

} // namespace

void process_stagger_recovery(Engine::Core::World* world, float delta_time) {
  std::vector<Engine::Core::EntityID> recovered;
  for (auto [entity, stagger] : world->entity_view<Engine::Core::StaggerComponent>()) {
    // One world clock, regardless of how many commanders see this fighter.
    stagger.remaining -= delta_time;
    if (stagger.remaining <= 0.0F) {
      recovered.push_back(entity.get_id());
    }
  }
  for (const Engine::Core::EntityID entity_id : recovered) {
    world->remove<Engine::Core::StaggerComponent>(entity_id);
  }
}

void process_poise_recovery(Engine::Core::World* world, float delta_time) {
  for (auto [entity, poise] : world->entity_view<Engine::Core::PoiseComponent>()) {
    if (entity.has_component<Engine::Core::PendingRemovalComponent>()) {
      continue;
    }
    poise.maximum = std::max(1.0F, poise.maximum);
    poise.current = std::clamp(poise.current, 0.0F, poise.maximum);
    if (poise.regeneration_delay > 0.0F) {
      poise.regeneration_delay = std::max(0.0F, poise.regeneration_delay - delta_time);
      continue;
    }
    poise.current = std::min(
        poise.maximum,
        poise.current + std::max(0.0F, poise.regeneration_per_second) * delta_time);
  }
}

void process_combat_launches(Engine::Core::World* world, float delta_time) {
  std::vector<Engine::Core::EntityID> landed;
  for (auto [entity, launch, transform] :
       world->entity_view<Engine::Core::CombatLaunchComponent,
                          Engine::Core::TransformComponent>()) {
    if (entity.has_component<Engine::Core::PendingRemovalComponent>()) {
      landed.push_back(entity.get_id());
      continue;
    }

    transform.position.x += launch.velocity_x * delta_time;
    transform.position.z += launch.velocity_z * delta_time;
    transform.position.y += launch.velocity_y * delta_time;
    launch.velocity_y -= Engine::Core::CombatLaunchComponent::k_gravity * delta_time;
    float const drag = std::max(
        0.0F,
        1.0F - Engine::Core::CombatLaunchComponent::k_horizontal_drag * delta_time);
    launch.velocity_x *= drag;
    launch.velocity_z *= drag;
    if (transform.position.y <= launch.ground_y && launch.velocity_y <= 0.0F) {
      transform.position.y = launch.ground_y;
      landed.push_back(entity.get_id());
    }
  }
  for (auto const entity_id : landed) {
    world->remove<Engine::Core::CombatLaunchComponent>(entity_id);
  }
}

void process_signature_presentations(Engine::Core::World* world, float delta_time) {
  for (auto [entity_id, presentation] :
       world->view<Engine::Core::CommanderSignaturePresentationComponent>()) {
    (void)entity_id;
    for (auto& entry : presentation.entries) {
      entry.age += delta_time;
    }
    std::erase_if(presentation.entries,
                  [](auto const& entry) { return entry.progress() >= 1.0F; });
  }
}

auto process_combat_status_effects(Engine::Core::World* world,
                                   float delta_time) -> CombatStatusEffectUpdateResult {
  CombatStatusEffectUpdateResult result;
  if (world == nullptr) {
    return result;
  }

  float const clamped_delta_time = std::max(0.0F, delta_time);
  process_stagger_recovery(world, clamped_delta_time);
  process_poise_recovery(world, clamped_delta_time);
  process_combat_launches(world, clamped_delta_time);
  process_signature_presentations(world, clamped_delta_time);
  process_cursed_statuses(world, clamped_delta_time, result);
  process_burning_statuses(world, clamped_delta_time, result);
  process_poisoned_statuses(world, clamped_delta_time);
  process_chilled_statuses(world, clamped_delta_time);
  advance_field_defences(*world, clamped_delta_time);
  process_fire_patches(world, clamped_delta_time, result);

  auto const structure_fires = process_structure_fires(world, clamped_delta_time);
  result.burning_structures = structure_fires.burning_structures;
  result.structure_fire_ticks = structure_fires.fire_ticks;
  result.extinguished_structure_fires = structure_fires.extinguished_fires;
  return result;
}

} // namespace Game::Systems::Combat
