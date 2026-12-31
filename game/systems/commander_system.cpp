#include "commander_system.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <optional>

#include "../core/ambient_session.h"
#include "../core/commander_ability.h"
#include "../core/commander_climb.h"
#include "../core/commander_flight.h"
#include "../core/component_gameplay.h"
#include "../core/duellist.h"
#include "../core/event_manager.h"
#include "../core/own_feet.h"
#include "../core/own_strength.h"
#include "../core/world.h"
#include "combat_actions/commander_combo.h"
#include "commander_equipment.h"
#include "healing_rules.h"
#include "nation_registry.h"
#include "owner_registry.h"
#include "player_feedback.h"
#include "rpg_combat_system/body_wounds.h"
#include "systems/economy/nation_collapse_service.h"
#include "systems/movement/command_service.h"
#include "systems/movement/route_follow_system_gate.h"
#include "systems/navigation/led_ground.h"
#include "troop_profile_service.h"
#include "units/spawn_type.h"
#include "util/asset_text.h"

namespace Game::Systems {

namespace {} // namespace

namespace {

constexpr float k_flag_rally_arrival_threshold_sq = 2.25F;
constexpr float k_flag_rally_order_tolerance_sq = 4.0F;

constexpr float k_off_school_aura_scale = 0.5F;

[[nodiscard]] auto distance_sq(const Engine::Core::TransformComponent& a,
                               const Engine::Core::TransformComponent& b) -> float {
  const float dx = a.position.x - b.position.x;
  const float dz = a.position.z - b.position.z;
  return dx * dx + dz * dz;
}

[[nodiscard]] auto distance_sq(float ax, float az, float bx, float bz) -> float {
  float const dx = ax - bx;
  float const dz = az - bz;
  return dx * dx + dz * dz;
}

auto morale_for(Engine::Core::World* world,
                Engine::Core::EntityID entity_id) -> Engine::Core::MoraleComponent* {
  auto* morale = world->try_get<Engine::Core::MoraleComponent>(entity_id);
  if (morale == nullptr) {
    morale = world->emplace<Engine::Core::MoraleComponent>(entity_id);
  }
  return morale;
}

auto resolve_troop_type(const Engine::Core::UnitComponent* unit)
    -> std::optional<Game::Units::TroopType> {
  if (unit == nullptr) {
    return std::nullopt;
  }
  return Game::Units::spawn_typeToTroopType(unit->spawn_type);
}

auto is_living_troop(const Engine::Core::UnitComponent* unit) -> bool {
  return unit != nullptr && unit->health > 0 &&
         Game::Units::is_troop_spawn(unit->spawn_type);
}

enum class WeaponSchool : std::uint8_t {
  Sword,
  Spear,
  Bow,
  Other
};

auto weapon_school_of(Game::Units::SpawnType spawn_type) -> WeaponSchool {
  using Game::Units::SpawnType;
  switch (spawn_type) {
  case SpawnType::Swordsman:
  case SpawnType::MountedSwordsman:
  case SpawnType::SkeletonSwordsman:
    return WeaponSchool::Sword;
  case SpawnType::Spearman:
  case SpawnType::HorseSpearman:
    return WeaponSchool::Spear;
  case SpawnType::Archer:
  case SpawnType::HorseArcher:
  case SpawnType::SkeletonArcher:
    return WeaponSchool::Bow;
  default:
    return WeaponSchool::Other;
  }
}

auto aura_affinity_factor(Game::Units::SpawnType commander_affinity,
                          Game::Units::SpawnType candidate) -> float {
  WeaponSchool const wanted = weapon_school_of(commander_affinity);
  if (wanted == WeaponSchool::Other) {
    return 1.0F;
  }
  return weapon_school_of(candidate) == wanted ? 1.0F : k_off_school_aura_scale;
}

void halt_rally_movement(Engine::Core::MovementComponent* movement) {
  if (movement == nullptr) {
    return;
  }

  movement->stop();
}

[[nodiscard]] auto
movement_targets_rally(const Engine::Core::MovementComponent* movement,
                       const Engine::Core::CommanderComponent& commander) -> bool {
  if (movement == nullptr || !movement->get_has_target()) {
    return false;
  }

  return distance_sq(movement->get_goal_x(),
                     movement->get_goal_y(),
                     commander.flag_rally_pending_x,
                     commander.flag_rally_pending_z) <=
             k_flag_rally_order_tolerance_sq ||
         distance_sq(movement->get_target_x(),
                     movement->get_target_y(),
                     commander.flag_rally_pending_x,
                     commander.flag_rally_pending_z) <= k_flag_rally_order_tolerance_sq;
}

[[nodiscard]] auto
is_flag_rally_interrupted(Engine::Core::Entity& entity,
                          const Engine::Core::CommanderComponent& commander,
                          const Engine::Core::TransformComponent& transform) -> bool {
  if (!commander.flag_rally_in_progress) {
    return false;
  }

  if (commander.jump_active || commander.power_strike_active) {
    return true;
  }

  if (auto* rpg_action =
          entity.get_component<Engine::Core::RpgCommanderActionComponent>();
      rpg_action != nullptr &&
      rpg_action->phase != Engine::Core::RpgCommanderActionPhase::None) {
    return true;
  }

  if (auto* attack_target = entity.get_component<Engine::Core::AttackTargetComponent>();
      attack_target != nullptr && attack_target->target_id != 0) {
    return true;
  }

  if (auto* attack = entity.get_component<Engine::Core::AttackComponent>();
      attack != nullptr && attack->in_melee_lock) {
    return true;
  }

  if (auto* combat_state = entity.get_component<Engine::Core::CombatStateComponent>();
      combat_state != nullptr &&
      combat_state->animation_state != Engine::Core::CombatAnimationState::Idle) {
    return true;
  }

  auto* movement = entity.get_component<Engine::Core::MovementComponent>();
  if (!commander.flag_rally_at_position) {
    if (distance_sq(transform.position.x,
                    transform.position.z,
                    commander.flag_rally_pending_x,
                    commander.flag_rally_pending_z) <=
        k_flag_rally_arrival_threshold_sq) {
      return false;
    }
    return !movement_targets_rally(movement, commander);
  }

  return movement != nullptr && movement->get_has_target() &&
         !movement_targets_rally(movement, commander);
}

auto try_trigger_rally(Engine::Core::World* world,
                       Engine::Core::Entity* commander_entity,
                       Engine::Core::CommanderComponent& commander,
                       const Engine::Core::UnitComponent& unit,
                       const Engine::Core::TransformComponent& origin) -> bool {
  if (world == nullptr || commander_entity == nullptr ||
      commander.rally_cooldown_remaining > 0.0F) {
    return false;
  }

  const float rally_radius_sq = commander.rally_range * commander.rally_range;
  bool restored_any = false;
  const Engine::Core::EntityID commander_id = commander_entity->get_id();
  for (auto [candidate_id, candidate_unit_ref, candidate_transform] :
       world->view<const Engine::Core::UnitComponent,
                   const Engine::Core::TransformComponent>()) {
    if (candidate_id == commander_id) {
      continue;
    }

    const auto* candidate_unit = &candidate_unit_ref;
    if (!is_living_troop(candidate_unit) || candidate_unit->owner_id != unit.owner_id ||
        distance_sq(origin, candidate_transform) > rally_radius_sq) {
      continue;
    }

    auto* morale = world->try_get<Engine::Core::MoraleComponent>(candidate_id);
    if (morale == nullptr || (!morale->wavering && !morale->routing)) {
      continue;
    }

    morale->morale += commander.rally_morale_restore;
    morale->shock_timer = 0.0F;
    refresh_morale_state(*morale);
    restored_any = true;
  }

  if (restored_any) {
    commander.rally_cooldown_remaining = commander.rally_cooldown;
    commander.rally_feedback_time = 1.5F;
  }
  return restored_any;
}

void reset_commander_modified_stats(Engine::Core::World* world) {
  for (auto [entity_id, unit_ref] : world->view<Engine::Core::UnitComponent>()) {
    auto* unit = &unit_ref;
    if (!is_living_troop(unit)) {
      continue;
    }
    const auto troop_type = resolve_troop_type(unit);
    if (!troop_type.has_value()) {
      continue;
    }

    const auto& profile =
        TroopProfileService::instance().get_profile_ref(unit->nation_id, *troop_type);
    unit->speed = profile.combat.speed;

    if (auto* attack = world->try_get<Engine::Core::AttackComponent>(entity_id)) {
      auto const* own = world->try_get<Engine::Core::OwnStrengthComponent>(entity_id);
      attack->damage = own != nullptr ? own->damage : profile.combat.ranged_damage;
      attack->melee_damage = own != nullptr ? own->damage : profile.combat.melee_damage;
    }
  }

  for (auto [entity_id, buff] :
       world->view<Engine::Core::CommanderAuraBuffComponent>()) {
    (void)entity_id;
    buff.active = false;
    buff.source_commander_id = 0;
    buff.strength = 0.0F;
  }
}

auto fallen_host_name(const Game::Session::AmbientServices& services,
                      int owner_id) -> QString {
  if (services.nations != nullptr) {
    const auto* nation = services.nations->get_nation_for_player(owner_id);
    if (nation != nullptr && !nation->display_name.empty()) {
      return Game::Util::tr_asset(Game::Util::k_nations_context, nation->display_name);
    }
  }
  return QString::fromStdString(services.owners->get_owner_name(owner_id));
}

void collapse_nation_if_leaderless(Engine::Core::World& world, int owner_id) {
  if (NationCollapse::has_living_commander(world, owner_id)) {
    return;
  }
  if (!NationCollapse::collapse_owner(world, owner_id)) {
    return;
  }

  const auto& services = Game::Session::services_for(world);
  const QString name = fallen_host_name(services, owner_id);
  Engine::Core::MissionAnnouncementEvent announcement(
      name.isEmpty()
          ? QCoreApplication::translate(
                "CommanderSystem",
                "Their commander is dead. The host breaks and its camps stand empty.")
          : QCoreApplication::translate(
                "CommanderSystem",
                "%1 has lost its commander. The host breaks and its camps stand empty.")
                .arg(name));
  announcement.personal_owner_id = owner_id;
  announcement.personal_text = QCoreApplication::translate(
      "CommanderSystem",
      "Your commander has fallen. The host breaks and its camps stand empty.");
  services.events->publish(announcement);
}

void apply_commander_death_shock(Engine::Core::World* world,
                                 Engine::Core::Entity* commander_entity,
                                 Engine::Core::CommanderComponent& commander,
                                 const Engine::Core::UnitComponent& unit,
                                 const Engine::Core::TransformComponent& origin) {
  const float shock_radius_sq =
      commander.death_shock_radius * commander.death_shock_radius;
  const Engine::Core::EntityID commander_id = commander_entity->get_id();
  for (auto [candidate_id, candidate_unit_ref, candidate_transform] :
       world->view<const Engine::Core::UnitComponent,
                   const Engine::Core::TransformComponent>()) {
    if (candidate_id == commander_id) {
      continue;
    }
    const auto* candidate_unit = &candidate_unit_ref;
    if (!is_living_troop(candidate_unit) || candidate_unit->owner_id != unit.owner_id) {
      continue;
    }
    if (distance_sq(origin, candidate_transform) > shock_radius_sq) {
      continue;
    }
    if (auto* morale = morale_for(world, candidate_id)) {
      morale->morale -= commander.death_morale_shock;
      morale->shock_timer = std::max(morale->shock_timer, 4.0F);
      refresh_morale_state(*morale);
    }
  }
}

} // namespace

constexpr float k_posture_recovery_per_second = 18.0F;
constexpr float k_guarded_posture_recovery_per_second = 8.0F;
// The guard of a champion does not mend between two blows. Whoever keeps at it breaks
// it.
constexpr float k_champion_posture_share = 0.4F;

void CommanderSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  reset_commander_modified_stats(world);
  // The reset put every commander back on his body's own numbers; his weapons
  // go on top before auras and orders scale them.
  CommanderEquipment::ensure_loadouts(*world);
  CommanderEquipment::apply_attack_stats(*world);
  for (auto [entity_id, chilled, unit] :
       world->view<const Engine::Core::ChilledStatusComponent,
                   Engine::Core::UnitComponent>()) {
    (void)entity_id;
    unit.speed *= 1.0F - std::clamp(chilled.slow, 0.0F, 0.9F);
  }

  for (auto [entity_id, morale] : world->view<Engine::Core::MoraleComponent>()) {
    (void)entity_id;
    morale.commander_aura_bonus = 0.0F;
    morale.shock_timer = std::max(0.0F, morale.shock_timer - delta_time);
  }

  for (auto [commander_ref, commander_component, unit_ref, transform_ref] :
       world->entity_view<Engine::Core::CommanderComponent,
                          Engine::Core::UnitComponent,
                          const Engine::Core::TransformComponent>()) {
    Engine::Core::Entity* commander_entity = &commander_ref;
    auto* commander = &commander_component;
    auto* unit = &unit_ref;
    auto* transform = &transform_ref;

    auto* guard = world->try_get<Engine::Core::CommanderGuardComponent>(
        commander_entity->get_id());
    if (guard != nullptr) {
      guard->guard_break_remaining =
          std::max(0.0F, guard->guard_break_remaining - std::max(0.0F, delta_time));
    }
    for (auto const& ability : Engine::Core::k_commander_abilities) {
      float& left = commander->*ability.rest_left;
      left = std::max(0.0F, left - delta_time);
    }

    commander->punish_window_remaining =
        std::max(0.0F, commander->punish_window_remaining - delta_time);
    commander->riposte_window_remaining =
        std::max(0.0F, commander->riposte_window_remaining - delta_time);
    if (commander->riposte_window_remaining <= 0.0F) {
      commander->riposte_target_id = 0;
    }
    float const posture_recovery =
        ((guard != nullptr && guard->active) ? k_guarded_posture_recovery_per_second
                                             : k_posture_recovery_per_second) *
        (world->has<Engine::Core::DuellistComponent>(commander_entity->get_id())
             ? k_champion_posture_share
             : 1.0F) *
        Game::Systems::RpgCombat::wound_penalty(*commander_entity,
                                                Engine::Core::BodyRegion::Head);
    commander->posture =
        std::max(0.0F, commander->posture - posture_recovery * delta_time);

    commander->rally_cooldown_remaining =
        std::max(0.0F, commander->rally_cooldown_remaining - delta_time);
    commander->rally_feedback_time =
        std::max(0.0F, commander->rally_feedback_time - delta_time);
    commander->aura_ability_cooldown_remaining =
        std::max(0.0F, commander->aura_ability_cooldown_remaining - delta_time);

    commander->signature_cooldown_remaining =
        std::max(0.0F, commander->signature_cooldown_remaining - delta_time);
    commander->landing_left = std::max(0.0F, commander->landing_left - delta_time);
    CombatActions::advance_combo(
        *commander,
        commander_entity->get_component<Engine::Core::RpgCommanderActionComponent>(),
        delta_time);

    auto const& registry = *commander_entity->registry();
    auto const id = commander_entity->get_id();
    if (!commander->fpv_controlled &&
        !registry.has<Engine::Core::WallWalkerComponent>(id) &&
        !registry.has<Engine::Core::CommanderClimbComponent>(id)) {
      auto const& at = transform->position;
      auto& feet = commander->jump_height_offset;
      float const floor = LedGround::building_elevation(at.x, at.z, feet);
      if (!commander->jump_active) {
        if (feet <= floor + LedGround::k_step_height) {
          feet = floor;
        } else if (Engine::Core::own_feet(registry, id) ||
                   is_movement_point_allowed({at.x, 0.0F, at.z}, *commander_entity)) {
          // A roof has no RTS path. Let recovery reach the edge before
          // starting a fall, since flight suspends the ground motor.
          Game::Commander::begin_flight(*commander, 0.0F);
        }
      }
      if (commander->jump_active) {
        feet = Game::Commander::fly(*commander, feet, floor, delta_time);
      }
    }

    if (commander->aura_ability_active) {
      commander->aura_ability_remaining -= delta_time;
      if (commander->aura_ability_remaining <= 0.0F) {
        commander->aura_ability_active = false;
        commander->aura_ability_remaining = 0.0F;
        commander->aura_ability_cooldown_remaining = commander->aura_ability_cooldown;
      }
    }

    if (commander->aura_ability_requested) {
      commander->aura_ability_requested = false;
      if (!commander->aura_ability_active &&
          commander->aura_ability_cooldown_remaining <= 0.0F) {
        commander->aura_ability_active = true;
        commander->aura_ability_remaining = commander->aura_ability_duration;
        Engine::Core::EventManager::instance().publish(
            Engine::Core::ContextActionsChangedEvent{});
      }
    }

    if (unit->health <= 0) {
      if (!commander->wounded) {
        commander->wounded = true;
        commander->aura_active = false;
        commander->aura_ability_active = false;
        commander->aura_ability_remaining = 0.0F;
        apply_commander_death_shock(
            world, commander_entity, *commander, *unit, *transform);
        collapse_nation_if_leaderless(*world, unit->owner_id);
      }
      if (commander->flag_rally_in_progress || commander->flag_rally_flag_active ||
          commander->flag_rally_issue_commands) {
        commander->cancel_flag_rally();
      }
      continue;
    }

    if (commander->wounded || !commander->aura_active) {
      continue;
    }

    if (commander->rally_requested) {
      commander->rally_requested = false;
      (void)try_trigger_rally(world, commander_entity, *commander, *unit, *transform);
    }

    if (commander->flag_rally_in_progress &&
        is_flag_rally_interrupted(*commander_entity, *commander, *transform)) {
      commander->cancel_flag_rally();
    }

    bool started_flag_planting = false;
    if (commander->flag_rally_in_progress && !commander->flag_rally_at_position) {
      const float dx = transform->position.x - commander->flag_rally_pending_x;
      const float dz = transform->position.z - commander->flag_rally_pending_z;
      if ((dx * dx + dz * dz) <= k_flag_rally_arrival_threshold_sq) {
        commander->flag_rally_at_position = true;
        commander->flag_rally_animation_timer = commander->flag_rally_cost;
        halt_rally_movement(
            commander_entity->get_component<Engine::Core::MovementComponent>());
        started_flag_planting = true;
      }
    }

    if (commander->is_flag_rally_planting() && !started_flag_planting) {
      commander->flag_rally_animation_timer =
          std::max(0.0F, commander->flag_rally_animation_timer - delta_time);
      if (commander->flag_rally_animation_timer <= 0.0F) {
        commander->complete_flag_rally();
      }
    }

    if (commander->flag_rally_issue_commands) {
      commander->flag_rally_issue_commands = false;
      Engine::Core::EventManager::instance().publish(
          Engine::Core::AudioCueEvent::for_owner(unit->owner_id,
                                                 "order.commander_rally"));
      const QVector3D rally_pos(
          commander->flag_rally_flag_x, 0.0F, commander->flag_rally_flag_z);
      std::vector<Engine::Core::EntityID> rallied_units;

      for (auto [candidate_id, candidate_unit_ref] :
           world->view<Engine::Core::UnitComponent>()) {
        if (candidate_id == commander_entity->get_id()) {
          continue;
        }
        const auto* candidate_unit = &candidate_unit_ref;
        if (candidate_unit->owner_id != unit->owner_id ||
            !is_living_troop(candidate_unit)) {
          continue;
        }
        rallied_units.push_back(candidate_id);
      }

      if (!rallied_units.empty()) {
        for (auto const unit_id : rallied_units) {
          if (auto* stamina = world->try_get<Engine::Core::StaminaComponent>(unit_id)) {
            stamina->run_requested = false;
            stamina->is_running = false;
          }
        }
        CommandService::send_company(
            *world, rallied_units, rally_pos, MoveOrderKind::PlayerMove);
      }
    }

    const float aura_radius_sq = commander->aura_radius * commander->aura_radius;
    const float rally_radius_sq = commander->rally_range * commander->rally_range;
    bool rallied_this_tick = false;
    for (auto [candidate_ref, candidate_unit_ref, candidate_transform_ref] :
         world->entity_view<Engine::Core::UnitComponent,
                            const Engine::Core::TransformComponent>()) {
      Engine::Core::Entity* candidate = &candidate_ref;
      auto* candidate_unit = &candidate_unit_ref;
      const auto* candidate_transform = &candidate_transform_ref;
      if (candidate->get_id() == commander_entity->get_id() ||
          candidate_unit->owner_id != unit->owner_id) {
        continue;
      }

      const float dist_sq = distance_sq(*transform, *candidate_transform);
      const bool candidate_is_troop = is_living_troop(candidate_unit);
      if (dist_sq <= aura_radius_sq && commander->aura_ability_active) {
        if (candidate_is_troop) {
          auto* morale = morale_for(world, candidate->get_id());
          if (morale != nullptr) {
            morale->commander_aura_bonus =
                std::max(morale->commander_aura_bonus, commander->aura_morale_bonus);
            morale->morale += commander->aura_morale_bonus * delta_time * 0.05F;
            refresh_morale_state(*morale);
          }

          auto* buff =
              candidate->get_component<Engine::Core::CommanderAuraBuffComponent>();
          if (buff == nullptr) {
            buff = candidate->add_component<Engine::Core::CommanderAuraBuffComponent>();
          }
          if (buff != nullptr) {
            buff->active = true;
            buff->source_commander_id = commander_entity->get_id();
            buff->strength = std::max(buff->strength, commander->aura_bonus_value);
          }
        }

        const float affinity =
            candidate_is_troop
                ? aura_affinity_factor(commander->aura_affinity_spawn_type,
                                       candidate_unit->spawn_type)
                : 1.0F;
        const float aura_value = commander->aura_bonus_value * affinity;

        if (candidate_is_troop && commander->bonus_type == "health_regen" &&
            !Game::Units::is_mended_by_builders(candidate_unit->spawn_type)) {
          auto* buff =
              candidate->get_component<Engine::Core::CommanderAuraBuffComponent>();
          if (buff != nullptr) {
            buff->health_regen_accumulator += std::max(0.0F, aura_value) * delta_time;
            const int restored =
                static_cast<int>(std::floor(buff->health_regen_accumulator));
            if (restored > 0) {
              restore_health(candidate_unit->owner_id,
                             candidate->get_id(),
                             *candidate_unit,
                             restored,
                             HealingRules::maximum_recoverable_health(*candidate));
              buff->health_regen_accumulator -= static_cast<float>(restored);
            }
          }
        } else if (candidate_is_troop && commander->bonus_type == "attack_boost") {
          if (auto* attack =
                  candidate->get_component<Engine::Core::AttackComponent>()) {
            const float factor = 1.0F + aura_value;
            attack->damage =
                std::max(1, static_cast<int>(std::round(attack->damage * factor)));
            attack->melee_damage = std::max(
                1, static_cast<int>(std::round(attack->melee_damage * factor)));
          }
        } else if (candidate_is_troop && commander->bonus_type == "speed_boost") {
          candidate_unit->speed *= (1.0F + aura_value);
        } else if (commander->bonus_type == "production_haste") {
          if (auto* production =
                  candidate->get_component<Engine::Core::ProductionComponent>()) {
            if (production->in_progress) {
              const float haste = std::max(0.0F, commander->aura_bonus_value);
              production->time_remaining =
                  std::max(0.0F, production->time_remaining - delta_time * haste);
            }
          }
        }
      }

      if (!commander->rally_requires_manual_trigger && !rallied_this_tick &&
          commander->rally_cooldown_remaining <= 0.0F && candidate_is_troop &&
          dist_sq <= rally_radius_sq) {
        if (auto* morale = candidate->get_component<Engine::Core::MoraleComponent>();
            morale != nullptr && (morale->wavering || morale->routing)) {
          morale->morale += commander->rally_morale_restore;
          morale->shock_timer = 0.0F;
          refresh_morale_state(*morale);
          commander->rally_cooldown_remaining = commander->rally_cooldown;
          commander->rally_feedback_time = 1.5F;
          rallied_this_tick = true;
        }
      }
    }
  }
}

auto CommanderSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;

  return SystemAccess::declare(Reads<TransformComponent,
                                     ProductionComponent,
                                     CombatStateComponent,
                                     RpgCommanderActionComponent,
                                     BuilderProductionComponent,
                                     BuildingComponent,
                                     PendingRemovalComponent,
                                     ChilledStatusComponent>{},
                               Writes<UnitComponent,
                                      CommanderEquipmentComponent,
                                      CommanderGuardComponent,
                                      CommanderComponent,
                                      CommanderAuraBuffComponent,
                                      MoraleComponent,
                                      MovementComponent,
                                      AttackComponent,
                                      AttackTargetComponent,
                                      StaminaComponent>{});
}

} // namespace Game::Systems
