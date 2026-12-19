#include "game/commander/commander_abilities.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_heading.h"
#include "game/commander/commander_primary_scan.h"
#include "game/commander/commander_targeting.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/combat_system/damage_application.h"
#include "game/systems/combat_system/mounted_charge_processor.h"
#include "game/systems/combat_system/target_rules.h"
#include "game/systems/owner_registry.h"
#include "game/systems/rpg_combat_system/commander_sight.h"
#include "game/systems/rpg_combat_system/rpg_commander_damage.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/units/spawn_type.h"

namespace Game::Commander {
namespace {

constexpr float k_bash_range = 2.5F;
constexpr float k_bash_stagger_duration = 0.5F;
constexpr float k_bash_cooldown = 3.0F;
constexpr float k_bash_punish_window = 0.75F;

constexpr float k_rush_cooldown = 4.5F;
constexpr float k_rush_max_range = 8.0F;
constexpr float k_rush_stop_distance = 1.35F;
constexpr float k_rush_default_distance = 3.6F;
constexpr int k_rush_damage = 18;
constexpr float k_rush_stagger_duration = 0.35F;
constexpr float k_rush_contact_range = 2.35F;
constexpr float k_rush_punish_window = 0.85F;
constexpr float k_rush_launch_speed = 8.0F;
constexpr float k_rush_average_speed = 9.0F;
constexpr float k_rush_min_duration = 0.12F;

constexpr float k_second_wind_cooldown = 8.0F;
constexpr float k_second_wind_posture_restore = 55.0F;
constexpr float k_second_wind_stamina_restore = 35.0F;
constexpr float k_second_wind_guard_window = 0.35F;

auto rush_target(const CommanderAbilityContext& context,
                 const QVector3D& origin,
                 const QVector3D& forward)
    -> std::optional<Game::Systems::RpgCombat::SoldierTarget> {
  PrimaryScan const scan{*context.world,
                         context.commander,
                         context.local_owner_id,
                         origin,
                         forward,
                         k_rush_max_range};
  if (auto const* focus = context.targeting;
      focus != nullptr && focus->locked_id() != 0) {
    return scan.choose_sample(focus->locked_id(), focus->locked_slot(), 0.0F, true);
  }
  // With no lock a rush goes where the player is looking. Assist only
  // against a fighter nearly in line with the charge.
  return scan.best_in_world(0.94F);
}

auto rush_progress(float phase) -> float {
  // Start at speed, push off and come to rest at contact. Integrating a
  // distance curve keeps the same reach at different simulation rates.
  return phase + phase * phase * (1.0F - phase);
}

void open_punish_window(Engine::Core::Entity& entity, float duration) {
  if (auto* commander = entity.get_component<Engine::Core::CommanderComponent>()) {
    commander->punish_window_remaining =
        std::max(commander->punish_window_remaining, duration);
  }
}

auto is_idle_for_ability(const Engine::Core::Entity& commander) -> bool {
  auto const* combat_state =
      commander.get_component<Engine::Core::CombatStateComponent>();
  return combat_state == nullptr ||
         combat_state->animation_state == Engine::Core::CombatAnimationState::Idle;
}

constexpr const char* k_special_action = "commander.special_action";
constexpr const char* k_vanguard_rush_action = "commander.ability_vanguard_rush";
constexpr const char* k_second_wind_action = "commander.ability_second_wind";

} // namespace

void CommanderAbilities::refuse(const char* action, int owner) {
  publish_cue(owner, Game::Audio::Cue::k_combat_ability_refused);
  m_last_refusal.action = action;
  ++m_last_refusal.sequence;
}

void CommanderAbilities::activate(const CommanderAbilityRequest& request,
                                  const CommanderAbilityContext& context) {
  if (context.world == nullptr || context.commander == nullptr) {
    return;
  }
  if (request.shield_bash) {
    try_shield_bash(context);
  }
  if (request.vanguard_rush) {
    try_vanguard_rush(context);
  }
  if (request.second_wind) {
    try_second_wind(context);
  }
}

auto CommanderAbilities::try_shield_bash(const CommanderAbilityContext& context)
    -> bool {
  auto& world = *context.world;
  auto& commander = *context.commander;

  auto* guard = commander.get_component<Engine::Core::CommanderGuardComponent>();
  auto* cmd_comp = commander.get_component<Engine::Core::CommanderComponent>();
  if (guard == nullptr || !guard->active || cmd_comp == nullptr ||
      cmd_comp->shield_bash_cooldown_remaining > 0.0F || context.airborne ||
      rushing()) {
    refuse(k_special_action, context.local_owner_id);
    return false;
  }

  auto* transform = commander.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr) {
    return false;
  }

  const QVector3D cmd_pos(
      transform->position.x, transform->position.y, transform->position.z);
  float const yaw = context.view_yaw * k_degrees_to_radians;
  PrimaryScan const scan{world,
                         &commander,
                         context.local_owner_id,
                         cmd_pos,
                         QVector3D(std::sin(yaw), 0.0F, std::cos(yaw)),
                         k_bash_range};
  auto& spatial = world.spatial_index();
  spatial.refresh(world);
  std::vector<Engine::Core::EntityID> candidates;
  spatial.for_each_in_radius(cmd_pos.x(),
                             cmd_pos.z(),
                             k_bash_range + k_formation_reach,
                             [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
                               if (entry.id != context.commander_id) {
                                 candidates.push_back(entry.id);
                               }
                             });
  for (auto const id : candidates) {
    auto const target = scan.choose_sample(id, CommanderTargeting::k_no_slot, 0.0F);
    if (!target || (target->position - cmd_pos).length() > k_bash_range) {
      continue;
    }
    Game::Systems::Combat::add_or_extend_stagger(
        target->entity,
        k_bash_stagger_duration,
        Engine::Core::StaggerTier::HeavyStagger);
    open_punish_window(*target->entity, k_bash_punish_window);
  }

  cmd_comp->shield_bash_cooldown_remaining = k_bash_cooldown;
  publish_cue(commander, Game::Audio::Cue::k_combat_shield_bash);
  return true;
}

auto CommanderAbilities::try_vanguard_rush(const CommanderAbilityContext& context)
    -> bool {
  auto& commander = *context.commander;

  auto* cmd_comp = commander.get_component<Engine::Core::CommanderComponent>();
  if (cmd_comp == nullptr || cmd_comp->vanguard_rush_cooldown_remaining > 0.0F ||
      context.dodging || context.airborne) {
    refuse(k_vanguard_rush_action, context.local_owner_id);
    return false;
  }

  auto* transform = commander.get_component<Engine::Core::TransformComponent>();
  auto* unit = commander.get_component<Engine::Core::UnitComponent>();
  auto* movement = commander.get_component<Engine::Core::MovementComponent>();
  if (transform == nullptr || unit == nullptr) {
    return false;
  }
  auto const* stagger = commander.get_component<Engine::Core::StaggerComponent>();
  if (rushing() || !is_idle_for_ability(commander) ||
      (stagger != nullptr && stagger->remaining > 0.0F)) {
    refuse(k_vanguard_rush_action, context.local_owner_id);
    return false;
  }

  const QVector3D start(
      transform->position.x, transform->position.y, transform->position.z);
  const float yaw_rad = context.view_yaw * k_degrees_to_radians;
  QVector3D rush_direction(std::sin(yaw_rad), 0.0F, std::cos(yaw_rad));
  float rush_distance = k_rush_default_distance;

  if (Game::Units::is_cavalry(unit->spawn_type) && movement != nullptr) {
    movement->set_manual_velocity(rush_direction.x() * k_rush_launch_speed,
                                  rush_direction.z() * k_rush_launch_speed);
    if (!Game::Systems::Combat::request_mounted_charge(
            commander, Engine::Core::MountedChargeIntentSource::Player)) {
      return false;
    }
    cmd_comp->break_combo();
    cmd_comp->vanguard_rush_cooldown_remaining = k_rush_cooldown;
    publish_cue(commander, Game::Audio::Cue::k_combat_vanguard_rush);
    return true;
  }

  const auto target = rush_target(context, start, rush_direction);
  if (target) {
    QVector3D toward = target->position - start;
    toward.setY(0.0F);
    const float distance = toward.length();
    if (distance > 0.0001F) {
      rush_direction = toward / distance;
    }
    rush_distance = std::clamp(
        distance - k_rush_stop_distance, 0.0F, k_rush_default_distance + 0.4F);
  }

  m_rush = {};
  m_rush.travel = rush_direction * rush_distance;
  m_rush.duration = std::max(k_rush_min_duration, rush_distance / k_rush_average_speed);
  if (target) {
    m_rush.target_id = target->entity_id;
    m_rush.target_slot = target->soldier_slot;
  }
  cmd_comp->break_combo();
  cmd_comp->vanguard_rush_cooldown_remaining = k_rush_cooldown;
  publish_cue(commander, Game::Audio::Cue::k_combat_vanguard_rush);
  return true;
}

auto CommanderAbilities::rush_step(Engine::Core::World& world,
                                   const CommanderHandles& body,
                                   float dt) -> std::optional<QVector3D> {
  if (!rushing()) {
    return std::nullopt;
  }
  float const before = rush_progress(m_rush.elapsed / m_rush.duration);
  m_rush.elapsed = std::min(m_rush.duration, m_rush.elapsed + std::max(dt, 0.0F));
  float const after = rush_progress(m_rush.elapsed / m_rush.duration);
  QVector3D step = m_rush.travel * (after - before);

  // The target may be meeting us halfway. Shorten this step without homing
  // around a corner or chasing a sidestep.
  if (auto* enemy = world.get_entity(m_rush.target_id)) {
    auto const soldier =
        Game::Systems::RpgCombat::resolve_soldier_target(*enemy, m_rush.target_slot);
    if (soldier && soldier->soldier_slot == m_rush.target_slot) {
      auto const& pos = body.transform.position;
      float const gap =
          std::hypot(soldier->position.x() - pos.x, soldier->position.z() - pos.z);
      float const space = std::max(0.0F, gap - k_rush_stop_distance);
      if (space <= step.length()) {
        step = step.normalized() * space;
        m_rush.elapsed = m_rush.duration;
      }
    }
  }
  return step;
}

void CommanderAbilities::resolve_rush(Engine::Core::World& world,
                                      const CommanderHandles& body,
                                      bool blocked) {
  if (!rushing() || (!blocked && rush_remaining() > 0.0F)) {
    return;
  }
  auto const rush = std::exchange(m_rush, {});
  auto* enemy = world.get_entity(rush.target_id);
  if (enemy == nullptr ||
      !Game::Systems::Combat::may_attack(Game::Session::session_for(world).owners(),
                                         body.unit.owner_id,
                                         enemy,
                                         {.allow_buildings = false})) {
    return;
  }
  auto const& pos = body.transform.position;
  QVector3D const resolved(pos.x, pos.y, pos.z);
  auto const target =
      Game::Systems::RpgCombat::resolve_soldier_target(*enemy, rush.target_slot);
  if (!target || target->soldier_slot != rush.target_slot ||
      (target->position - resolved).length() > k_rush_contact_range ||
      QVector3D::dotProduct(target->position - resolved, rush.travel) < 0.0F ||
      !has_clear_sight(world, resolved, target->position, rush.target_id)) {
    return;
  }
  auto const chest =
      resolved + QVector3D(0.0F,
                           body.transform.scale.y *
                               Game::Systems::RpgCombat::k_hurt_body_chest_height,
                           0.0F);
  auto const hit = Game::Systems::RpgCombat::deal_commander_attack_damage(
      &world,
      target->entity,
      k_rush_damage,
      body.entity.get_id(),
      {},
      target->soldier_slot,
      Game::Systems::RpgCombat::hurt_body_contact_point(*target, chest),
      k_rush_launch_speed);
  if (hit.effective_damage > 0 && !hit.blocked() && !hit.killed) {
    Game::Systems::Combat::add_or_extend_stagger(
        target->entity,
        k_rush_stagger_duration,
        Engine::Core::StaggerTier::HeavyStagger);
    open_punish_window(*target->entity, k_rush_punish_window);
  }
}

auto CommanderAbilities::try_second_wind(const CommanderAbilityContext& context)
    -> bool {
  auto& commander = *context.commander;

  auto* cmd_comp = commander.get_component<Engine::Core::CommanderComponent>();
  if (cmd_comp == nullptr || cmd_comp->second_wind_cooldown_remaining > 0.0F ||
      context.dodging || context.airborne) {
    refuse(k_second_wind_action, context.local_owner_id);
    return false;
  }
  if (!is_idle_for_ability(commander)) {
    refuse(k_second_wind_action, context.local_owner_id);
    return false;
  }

  cmd_comp->posture = std::max(0.0F, cmd_comp->posture - k_second_wind_posture_restore);
  if (auto* stamina = commander.get_component<Engine::Core::StaminaComponent>()) {
    const float extra =
        cmd_comp->fpv_controlled && cmd_comp->progression.knows(Skill::Endurance)
            ? 20.0F
            : 0.0F;
    stamina->refund(k_second_wind_stamina_restore + extra);
  }
  auto* guard = commander.get_component<Engine::Core::CommanderGuardComponent>();
  if (guard == nullptr) {
    guard = commander.add_component<Engine::Core::CommanderGuardComponent>();
  }
  if (guard != nullptr && guard->guard_break_remaining <= 0.0F) {
    guard->perfect_guard_remaining =
        std::max(guard->perfect_guard_remaining, k_second_wind_guard_window);
  }

  cmd_comp->second_wind_cooldown_remaining = k_second_wind_cooldown;
  publish_cue(commander, Game::Audio::Cue::k_combat_second_wind);
  return true;
}

} // namespace Game::Commander
