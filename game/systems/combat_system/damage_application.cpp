#include "damage_application.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "../../core/ambient_session.h"
#include "../../core/commander_ride.h"
#include "../../core/component.h"
#include "../../core/death_sequence.h"
#include "../../core/event_manager.h"
#include "../../core/world.h"
#include "../../formation/army_formation_registry.h"
#include "../../units/spawn_type.h"
#include "../building_collision_registry.h"
#include "../combat_rules.h"
#include "../defensive_unit_layout_service.h"
#include "../economy/nation_economy_system.h"
#include "../formation_combat_geometry.h"
#include "../movement/order_service.h"
#include "../navigation/wall_network_service.h"
#include "../owner_registry.h"
#include "../spawn_flare.h"
#include "../troop_count_registry.h"
#include "combat_utils.h"
#include "formation_casualties.h"
#include "game/audio/cue_ids.h"
#include "game/core/presentation_coverage.h"
#include "structure_combat.h"
#include "threat_alert.h"

namespace Game::Systems::Combat {

namespace {

auto is_valid_retaliation_attacker(Engine::Core::Entity* attacker) -> bool {
  if (attacker == nullptr) {
    return false;
  }
  auto const* unit = attacker->get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {
    return false;
  }
  if (is_building(attacker)) {
    return unit->spawn_type == Game::Units::SpawnType::DefenseTower;
  }
  return true;
}

auto note_wildlife_aggressor(Engine::Core::Entity* target,
                             Engine::Core::EntityID attacker_id) -> bool {
  auto* wildlife = target->get_component<Engine::Core::WildlifeComponent>();
  if (wildlife == nullptr) {
    return false;
  }
  wildlife->aggressor_id = attacker_id;
  wildlife->hostile_timer = Game::Wildlife::k_hostility_duration;
  wildlife->think_cooldown = 0.0F;
  return true;
}

void assign_retaliation_target_if_needed(Engine::Core::World* world,
                                         Engine::Core::Entity* target,
                                         Engine::Core::Entity* attacker) {
  if ((target == nullptr) || (attacker == nullptr) || (world == nullptr)) {
    return;
  }

  if (!is_valid_retaliation_attacker(attacker)) {
    return;
  }

  if (note_wildlife_aggressor(target, attacker->get_id())) {
    return;
  }

  answer_attacker(world, target, attacker, AnswerPolicy::KeepCurrentFight);
}

void queue_structure_impact(Engine::Core::Entity& target,
                            const Engine::Core::Entity* attacker,
                            const std::optional<QVector3D>& contact_point) {
  auto const* target_transform =
      target.get_component<Engine::Core::TransformComponent>();
  if (target_transform == nullptr) {
    return;
  }

  QVector3D source(target_transform->position.x,
                   target_transform->position.y,
                   target_transform->position.z - 2.0F);
  if (auto const* attacker_transform =
          attacker != nullptr
              ? attacker->get_component<Engine::Core::TransformComponent>()
              : nullptr;
      attacker_transform != nullptr) {
    source = {attacker_transform->position.x,
              attacker_transform->position.y,
              attacker_transform->position.z};
  }

  auto const profile = structure_attack_profile(attacker);
  auto const surface = closest_structure_surface(target, source);
  QVector3D const point = contact_point.value_or(
      structure_impact_point(target, source, 0.0F, profile.impact_height));

  float radius = 0.38F;
  float intensity = 1.0F;
  float lifetime = 0.75F;
  switch (profile.impact_style) {
  case StructureImpactStyle::LightMelee:
    break;
  case StructureImpactStyle::HeavyMelee:
    radius = 0.48F;
    intensity = 1.25F;
    lifetime = 0.90F;
    break;
  case StructureImpactStyle::Elephant:
    radius = 0.78F;
    intensity = 2.2F;
    lifetime = 1.25F;
    break;
  case StructureImpactStyle::Ballista:
    radius = 0.55F;
    intensity = 1.7F;
    lifetime = 1.0F;
    break;
  case StructureImpactStyle::Catapult:
    radius = 0.95F;
    intensity = 2.6F;
    lifetime = 1.4F;
    break;
  case StructureImpactStyle::Magic:
    radius = 0.68F;
    intensity = 1.9F;
    lifetime = 1.15F;
    break;
  }

  auto* presentation = Engine::Core::get_or_add_component<
      Engine::Core::StructureDamagePresentationComponent>(&target);
  if (presentation == nullptr) {
    return;
  }
  constexpr std::size_t k_max_structure_impacts = 16U;
  if (presentation->impacts.size() >= k_max_structure_impacts) {
    presentation->impacts.erase(presentation->impacts.begin());
  }
  presentation->impacts.push_back({
      .x = point.x(),
      .y = point.y(),
      .z = point.z(),
      .normal_x = surface.outward_normal.x(),
      .normal_z = surface.outward_normal.z(),
      .age = 0.0F,
      .lifetime = lifetime,
      .radius = radius,
      .intensity = intensity,
      .style = static_cast<std::uint8_t>(profile.impact_style),
  });
}

struct LayoutDamage {
  int amount;
  int without_defence;
};

[[nodiscard]] auto scaled_damage(int damage, float multiplier) -> int {
  if (multiplier >= 0.999F && multiplier <= 1.001F) {
    return damage;
  }
  return std::max(
      1, static_cast<int>(std::lround(static_cast<float>(damage) * multiplier)));
}

[[nodiscard]] auto
apply_defensive_unit_layout_damage_scaling(const Engine::Core::Entity& target,
                                           const Engine::Core::Entity* attacker,
                                           const HitManner& manner,
                                           int damage) -> LayoutDamage {
  float multiplier =
      Game::Formation::ArmyFormationRuntime::damage_taken_multiplier(target);
  // For feedback, compare against the same blow with the same army cohesion
  // and attacker output, omitting only the defender's unit layout.
  float without_defence = multiplier;
  if (manner.projectile_multiplier) {
    multiplier *= *manner.projectile_multiplier;
  } else if (attacker != nullptr) {
    const auto* transform = attacker->get_component<Engine::Core::TransformComponent>();
    if (transform != nullptr) {
      auto const& pos = transform->position;
      multiplier *= DefensiveUnitLayoutService::damage_multiplier(
          target,
          {.is_cavalry_impact = Engine::Core::is_on_horseback(*attacker),
           .attack_origin = QVector3D(pos.x, pos.y, pos.z)});
    }
    float const output =
        DefensiveUnitLayoutService::attack_output_multiplier(*attacker);
    multiplier *= output;
    without_defence *= output;
  }

  int const amount = scaled_damage(damage, multiplier);
  return {amount,
          multiplier == without_defence ? amount
                                        : scaled_damage(damage, without_defence)};
}

struct AttackerInfo {
  Engine::Core::Entity* entity{nullptr};
  int owner_id{0};
  std::optional<Game::Units::SpawnType> spawn_type;
};

[[nodiscard]] auto
resolve_attacker(Engine::Core::World* world,
                 Engine::Core::EntityID attacker_id) -> AttackerInfo {
  AttackerInfo info;
  if (attacker_id == 0 || world == nullptr) {
    return info;
  }
  info.entity = world->get_entity(attacker_id);
  if (const auto* attacker_unit =
          world->try_get<Engine::Core::UnitComponent>(attacker_id);
      attacker_unit != nullptr) {
    info.owner_id = attacker_unit->owner_id;
    info.spawn_type = attacker_unit->spawn_type;
  }
  return info;
}

constexpr float k_ram_roof_ranged_damage_scale = 0.1F;

constexpr float k_tower_hide_ranged_damage_scale = 0.15F;

auto apply_roof_cover(const Engine::Core::UnitComponent& target,
                      const Engine::Core::Entity* attacker,
                      int damage) -> int {
  bool const ram = target.spawn_type == Game::Units::SpawnType::Ram;
  bool const tower = target.spawn_type == Game::Units::SpawnType::SiegeTower;
  if ((!ram && !tower) || attacker == nullptr || damage <= 0) {
    return damage;
  }
  const auto* atk = attacker->get_component<Engine::Core::AttackComponent>();
  const auto* unit = attacker->get_component<Engine::Core::UnitComponent>();
  const bool siege =
      unit != nullptr && Game::Units::is_siege_engine_spawn(unit->spawn_type);
  if (atk == nullptr || siege ||
      atk->current_mode != Engine::Core::AttackComponent::CombatMode::Ranged) {
    return damage;
  }
  float const scale =
      ram ? k_ram_roof_ranged_damage_scale : k_tower_hide_ranged_damage_scale;
  return std::max(1, static_cast<int>(static_cast<float>(damage) * scale));
}

// Only his quarry can give a personal foe the killing blow.
auto apply_personal_quarrel(const Engine::Core::Entity& target,
                            int health,
                            Engine::Core::EntityID attacker_id,
                            int damage) -> int {
  constexpr int k_bystander_divisor = 10;
  const auto* foe = target.get_component<Engine::Core::PersonalFoeComponent>();
  if (foe == nullptr || foe->quarry == attacker_id || damage <= 0) {
    return damage;
  }
  if (health <= 1) {
    return 0;
  }
  return std::min(std::max(1, damage / k_bystander_divisor), health - 1);
}

void drop_dead_preferred_slot(std::optional<std::uint16_t>& preferred_soldier_slot,
                              const FormationCombat::FormationLayout& layout) {
  if (!preferred_soldier_slot.has_value()) {
    return;
  }
  bool const slot_is_live = std::any_of(layout.live_slots.begin(),
                                        layout.live_slots.end(),
                                        [preferred_soldier_slot](auto const& slot) {
                                          return slot.index == *preferred_soldier_slot;
                                        });
  if (!slot_is_live) {
    preferred_soldier_slot.reset();
  }
}

void react_wildlife_to_hit(Engine::Core::Entity& target, int health) {
  auto* const registry = target.registry();
  auto* wildlife = registry->try_get<Engine::Core::WildlifeComponent>(target.get_id());
  if (wildlife == nullptr) {
    return;
  }
  if (wildlife->flinch_timer <= 0.0F) {
    wildlife->flinch_timer =
        Engine::Core::WildlifeComponent::k_flinch_animation_seconds;
  }
  wildlife->watched_health = health;
  if (wildlife->species == Game::Wildlife::Species::Sheep) {
    wildlife->held_timer = std::max(wildlife->held_timer, 0.22F);
    if (auto* movement =
            registry->try_get<Engine::Core::MovementComponent>(target.get_id())) {
      movement->stop();
    }
  }
}

void release_melee_lock_partner(Engine::Core::World* world,
                                Engine::Core::Entity& target,
                                Engine::Core::AttackComponent* target_atk) {
  if ((target_atk == nullptr) || !target_atk->in_melee_lock ||
      target_atk->melee_lock_target_id == 0 || world == nullptr) {
    return;
  }
  auto* lock_partner = world->get_entity(target_atk->melee_lock_target_id);
  auto* partner_atk =
      (lock_partner != nullptr &&
       !lock_partner->has_component<Engine::Core::PendingRemovalComponent>())
          ? lock_partner->get_component<Engine::Core::AttackComponent>()
          : nullptr;
  if ((partner_atk != nullptr) &&
      partner_atk->melee_lock_target_id == target.get_id()) {
    partner_atk->release_melee_lock();
  }
}

struct HitContext {
  Engine::Core::World* world{nullptr};
  Engine::Core::Entity* target{nullptr};
  Engine::Core::UnitComponent* unit{nullptr};
  Engine::Core::EntityID attacker_id{0};
  AttackerInfo attacker;
  const HitManner& manner;
  bool structure{false};
  int effective_damage{0};
  bool killing_blow{false};
  int men_felled{0};
};

void present_formation_hit(const HitContext& hit,
                           DamageApplicationResult& result,
                           const FormationCombat::FormationLayout& previous_layout) {
  auto preferred_soldier_slot = hit.manner.soldier_slot;
  drop_dead_preferred_slot(preferred_soldier_slot, previous_layout);
  auto const preferred_hit_slot =
      preferred_soldier_slot.has_value()
          ? preferred_soldier_slot
          : preferred_formation_hit_slot(hit.target, hit.attacker.entity);
  publish_formation_hit(*hit.target,
                        hit.attacker_id,
                        preferred_hit_slot,
                        hit.manner.reaction,
                        hit.world,
                        hit.manner.contact_point);
  result.queued_soldier_casualties = begin_soldier_casualties(hit.target,
                                                              hit.attacker.entity,
                                                              result.previous_health,
                                                              result.new_health,
                                                              preferred_hit_slot,
                                                              previous_layout);
  if (result.queued_soldier_casualties > 0 && !hit.killing_blow && !hit.structure) {
    spawn_blood_stain(hit.world, hit.target, 0.0F, 0U, hit.manner.contact_point);
  }
}

// The bell that tells a player one of his own has risen.
void ring_promotion(const HitContext& hit) {
  if (!hit.world->presentation_enabled()) {
    return;
  }
  auto bell = Engine::Core::AudioCueEvent::for_owner(
      hit.attacker.owner_id, Game::Audio::Cue::k_build_unit_ready, 0.65F);
  if (const auto* transform =
          hit.world->try_get<Engine::Core::TransformComponent>(hit.attacker_id)) {
    const auto& position = transform->position;
    bell.at(position.x, position.y, position.z);
  }
  Engine::Core::EventManager::instance().publish(bell);
}

// Commander actions count soldiers felled. Troop experience is based on
// health lost to any unblocked hit, including volleys and charges.
void award_experience(const HitContext& hit, int health_lost) {
  if (hit.manner.on_shield() || hit.attacker.entity == nullptr || hit.structure ||
      !Game::Units::is_combatant_spawn(hit.unit->spawn_type) ||
      !Game::Session::services_for(*hit.world)
           .owners->are_enemies(hit.attacker.owner_id, hit.unit->owner_id)) {
    return;
  }
  if (auto* commander =
          hit.world->try_get<Engine::Core::CommanderComponent>(hit.attacker_id)) {
    if (hit.manner.direct_attack && commander->fpv_controlled) {
      const bool rival =
          hit.world->has<Engine::Core::CommanderComponent>(hit.target->get_id());
      const int bonus = rival ? (hit.killing_blow ? 36 : 0) : 16 * hit.men_felled;
      const int level = commander->progression.level();
      commander->progression.earn(4 + bonus);
      if (commander->progression.level() > level) {
        ring_promotion(hit);
      }
    }
    return;
  }

  // Count actual health lost, including ordinary volleys and charges. A
  // projectile landing after its crew died cannot bring them back to life.
  auto* attacker = hit.world->try_get<Engine::Core::UnitComponent>(hit.attacker_id);
  if (attacker == nullptr || attacker->health <= 0 || attacker->is_veteran() ||
      !attacker->can_earn_veterancy()) {
    return;
  }
  constexpr int threshold = Engine::Core::UnitComponent::k_veteran_xp;
  attacker->combat_xp += std::min(health_lost, threshold - attacker->combat_xp);
  if (attacker->combat_xp == threshold && NationEconomySystem::promote(*attacker, 1) &&
      hit.world->presentation_enabled()) {
    attach_spawn_flare(*hit.world,
                       hit.attacker_id,
                       attacker->spawn_type,
                       Engine::Core::SpawnFlareStyle::Upgrade);
    ring_promotion(hit);
  }
}

void publish_hit_event(const HitContext& hit,
                       const LayoutDamage& scaled,
                       const DamageApplicationResult& result) {
  using Engine::Core::LayoutImpact;
  auto impact = LayoutImpact::Neutral;
  // Do not attribute overkill, rounding or a later damage cap to the shields.
  if (hit.effective_damage == scaled.amount &&
      scaled.amount != scaled.without_defence) {
    int const actual = result.previous_health - result.new_health;
    int const ordinary = std::min(result.previous_health, scaled.without_defence);
    if (actual < ordinary) {
      impact = LayoutImpact::Shielded;
    } else if (actual > ordinary) {
      impact = LayoutImpact::Exposed;
    }
  }
  Game::Units::SpawnType const attacker_type = hit.attacker.spawn_type.value_or(
      hit.manner.sourceless_as.value_or(Game::Units::SpawnType::Swordsman));
  Engine::Core::EventManager::instance().publish(
      Engine::Core::CombatHitEvent(hit.attacker_id,
                                   hit.target->get_id(),
                                   hit.effective_damage,
                                   attacker_type,
                                   hit.killing_blow,
                                   hit.attacker.owner_id,
                                   hit.unit->owner_id,
                                   hit.structure,
                                   hit.men_felled,
                                   hit.manner.on_shield(),
                                   hit.manner.contact_point,
                                   impact,
                                   hit.manner.over_time,
                                   hit.manner.trampled));
}

void react_to_survived_hit(const HitContext& hit) {
  react_wildlife_to_hit(*hit.target, hit.unit->health);
  if (!hit.manner.over_time) {
    apply_hit_feedback(hit.target, hit.attacker_id, hit.world, hit.manner);
  }
  assign_retaliation_target_if_needed(hit.world, hit.target, hit.attacker.entity);
}

void resolve_death(const HitContext& hit) {
  auto* target = hit.target;
  auto* world = hit.world;
  Engine::Core::EventManager::instance().publish(
      Engine::Core::UnitDiedEvent(target->get_id(),
                                  hit.unit->owner_id,
                                  hit.unit->spawn_type,
                                  hit.attacker_id,
                                  hit.attacker.owner_id));
  if (Game::Units::is_building_spawn(hit.unit->spawn_type)) {
    Engine::Core::note_coverage(Engine::Core::CoverageEvent::StructureDestroyed);
  }

  auto* target_atk = target->get_component<Engine::Core::AttackComponent>();
  release_melee_lock_partner(world, *target, target_atk);

  if (world != nullptr && hit.structure) {
    Game::Session::services_for(*world).building_collision->unregister_building(
        target->get_id());
  }
  if (world != nullptr &&
      target->get_component<Engine::Core::WallSegmentComponent>() != nullptr) {
    WallNetworkService::refresh_world(*world);
  }
  if (auto* movement = target->get_component<Engine::Core::MovementComponent>()) {
    movement->stop();
  }
  Game::Systems::OrderService::exit_hold_mode(target);
  if (target_atk != nullptr) {
    target_atk->release_melee_lock();
  }
  auto* target_selector = target->get_component<Engine::Core::AttackTargetComponent>();
  if (target_selector != nullptr) {
    target_selector->target_id = 0;
    target_selector->should_chase = false;
  }
  if (!hit.structure && hit.killing_blow) {
    spawn_blood_stain(world, target, 0.0F, 0U, hit.manner.contact_point);
  }
  begin_death_sequence(target, hit.attacker.entity);
}

} // namespace

DamageApplicationResult apply_unit_damage(Engine::Core::World* world,
                                          Engine::Core::Entity* target,
                                          int damage,
                                          Engine::Core::EntityID attacker_id,
                                          const HitManner& manner) {
  DamageApplicationResult result;
  if (target == nullptr || damage <= 0) {
    return result;
  }
  auto* unit = target->get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {
    return result;
  }

  HitContext hit{.world = world,
                 .target = target,
                 .unit = unit,
                 .attacker_id = attacker_id,
                 .attacker = resolve_attacker(world, attacker_id),
                 .manner = manner};
  if (manner.over_time && hit.attacker.entity == nullptr) {
    hit.attacker.owner_id = manner.effect_owner_id;
  }
  hit.structure = is_building(target);
  int const raw_damage =
      hit.structure ? resolve_structure_damage(hit.attacker.entity, damage) : damage;
  auto const scaled = hit.structure
                          ? LayoutDamage{raw_damage, raw_damage}
                          : apply_defensive_unit_layout_damage_scaling(
                                *target, hit.attacker.entity, manner, raw_damage);
  hit.effective_damage = apply_personal_quarrel(
      *target,
      unit->health,
      attacker_id,
      apply_roof_cover(*unit, hit.attacker.entity, scaled.amount));
  result.previous_health = unit->health;
  result.new_health = result.previous_health;
  if (hit.effective_damage <= 0 || result.previous_health <= 0) {
    return result;
  }
  if (const auto* capture = target->get_component<Engine::Core::CaptureComponent>();
      capture != nullptr && capture->capture_objective) {
    hit.effective_damage =
        std::min(hit.effective_damage, std::max(0, result.previous_health - 1));
    if (hit.effective_damage <= 0) {
      return result;
    }
  }
  result.applied_damage = hit.effective_damage;
  result.new_health = std::max(0, result.previous_health - hit.effective_damage);
  result.killed = result.new_health <= 0;
  hit.killing_blow = result.previous_health <= hit.effective_damage;
  auto const previous_layout = FormationCombat::resolve_layout(*target);

  int const men_before = hit.structure ? 0 : Game::Systems::squad_men(*unit);
  unit->health = result.new_health;
  if (!hit.structure) {
    int const men_after = unit->health > 0 ? Game::Systems::squad_men(*unit) : 0;
    hit.men_felled = std::max(0, men_before - men_after);
  }

  present_formation_hit(hit, result, previous_layout);
  award_experience(hit, result.previous_health - result.new_health);
  publish_hit_event(hit, scaled, result);
  if (hit.structure) {
    queue_structure_impact(*target, hit.attacker.entity, manner.contact_point);
  }
  if (unit->health > 0) {
    react_to_survived_hit(hit);
    if (hit.structure && world != nullptr) {
      Game::Session::services_for(*world).building_collision->show_wear(
          target->get_id(), unit->health, unit->max_health);
    }
    // What was put in the way to be broken raises no alarm.
    if (hit.structure && !Game::Units::is_field_defence(unit->spawn_type)) {
      Engine::Core::EventManager::instance().publish(
          Engine::Core::BuildingAttackedEvent(target->get_id(),
                                              unit->owner_id,
                                              unit->spawn_type,
                                              attacker_id,
                                              hit.attacker.owner_id,
                                              hit.effective_damage));
    }
  } else {
    resolve_death(hit);
  }
  return result;
}

} // namespace Game::Systems::Combat
