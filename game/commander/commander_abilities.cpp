#include "game/commander/commander_abilities.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_heading.h"
#include "game/commander/commander_locomotion.h"
#include "game/commander/commander_primary_scan.h"
#include "game/commander/commander_targeting.h"
#include "game/core/commander_ability.h"
#include "game/core/commander_ride.h"
#include "game/core/component_gameplay.h"
#include "game/core/fighter_cue.h"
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
#include "game/util/planar_math.h"

namespace Game::Commander {
namespace {

constexpr float k_bash_range = 2.5F;
constexpr float k_bash_stagger_duration = 0.5F;
constexpr float k_bash_punish_window = 0.75F;
// The step he puts behind the shield, and how it goes through the lens.
constexpr float k_bash_step = 0.35F;
constexpr float k_bash_step_seconds = 0.12F;
constexpr float k_bash_camera_push = 1.4F;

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
constexpr float k_horse_rush_duration = 0.9F;

constexpr float k_second_wind_posture_restore = 55.0F;
constexpr float k_second_wind_stamina_restore = 35.0F;
constexpr float k_second_wind_guard_window = 0.35F;

auto rush_target(const CommanderAbilityContext& context,
                 const QVector3D& origin,
                 const QVector3D& forward)
    -> std::optional<Game::Systems::RpgCombat::SoldierTarget> {
  PrimaryScan const scan{context.world,
                         &context.body.entity,
                         context.owner,
                         origin,
                         forward,
                         k_rush_max_range};
  if (auto const& focus = context.targeting; focus.locked_id() != 0) {
    return scan.choose_sample(focus.locked_id(), focus.locked_slot(), 0.0F, true);
  }
  // With no lock a rush goes where the player is looking. Assist only
  // against a fighter nearly in line with the charge.
  return scan.best_in_world(0.94F);
}

auto rush_progress(float phase) -> float {
  // He sets off as fast as he runs, pushes and comes to rest at contact. Integrating
  // a distance curve keeps the same reach at different simulation rates.
  constexpr float k_set_off = 0.6F;
  float const left = 1.0F - phase;
  return (k_set_off * phase * left * left) + (phase * phase * (3.0F - 2.0F * phase));
}

auto looking(float view_yaw) -> QVector3D {
  auto const [x, z] = Game::Systems::direction_from_yaw_degrees(view_yaw);
  return {x, 0.0F, z};
}

auto on_the_level(const QVector3D& way) -> QVector3D {
  return {way.x(), 0.0F, way.z()};
}

// Thrown back from where the commander stands, and open to a blow.
void knock_back(const Game::Systems::RpgCombat::SoldierTarget& target,
                const QVector3D& from,
                float stagger_seconds,
                float punish_seconds) {
  auto const way = on_the_level(target.position - from).normalized();
  if (auto* feedback =
          Engine::Core::get_or_add_component<Engine::Core::HitFeedbackComponent>(
              target.entity)) {
    feedback->hit_direction_x = way.x();
    feedback->hit_direction_z = way.z();
    feedback->hit_twist = 0.0F;
  }
  Game::Systems::Combat::add_or_extend_stagger(
      target.entity, stagger_seconds, Engine::Core::StaggerTier::Knockback);
  if (auto* commander =
          target.entity->get_component<Engine::Core::CommanderComponent>()) {
    commander->punish_window_remaining =
        std::max(commander->punish_window_remaining, punish_seconds);
  }
}

} // namespace

void CommanderAbilities::refuse(const char* action, int owner) {
  Engine::Core::EventManager::instance().publish(Engine::Core::AudioCueEvent::for_owner(
      owner, Game::Audio::Cue::k_combat_ability_refused));
  m_last_refusal.action = action;
  ++m_last_refusal.sequence;
}

auto CommanderAbilities::activate(const CommanderAbilityRequest& request,
                                  const CommanderAbilityContext& context)
    -> CommanderAbilityOutcome {
  namespace Cue = Game::Audio::Cue;
  struct Entry {
    bool CommanderAbilityRequest::*asked;
    const Engine::Core::CommanderAbility& ability;
    Deed (CommanderAbilities::*act)(const CommanderAbilityContext&);
    const char* action;
    decltype(Cue::k_combat_shield_bash) cue;
  };
  static const std::array k_entries{Entry{&CommanderAbilityRequest::shield_bash,
                                          Engine::Core::k_shield_bash,
                                          &CommanderAbilities::shield_bash,
                                          "commander.special_action",
                                          Cue::k_combat_shield_bash},
                                    Entry{&CommanderAbilityRequest::vanguard_rush,
                                          Engine::Core::k_vanguard_rush,
                                          &CommanderAbilities::vanguard_rush,
                                          "commander.ability_vanguard_rush",
                                          Cue::k_combat_vanguard_rush},
                                    Entry{&CommanderAbilityRequest::second_wind,
                                          Engine::Core::k_second_wind,
                                          &CommanderAbilities::second_wind,
                                          "commander.ability_second_wind",
                                          Cue::k_combat_second_wind}};

  CommanderAbilityOutcome outcome;
  auto* commander = context.body.commander_data;
  for (auto const& entry : k_entries) {
    if (commander == nullptr || !(request.*entry.asked)) {
      continue;
    }
    float const wait =
        std::max(context.busy_seconds, commander->*entry.ability.rest_left);
    if (worth_waiting_for(wait)) {
      outcome.waiting.*entry.asked = true;
      continue;
    }
    auto const push = wait > 0.0F ? Deed{} : (this->*entry.act)(context);
    if (!push) {
      refuse(entry.action, context.owner);
      continue;
    }
    outcome.camera_push += *push;
    entry.ability.spend(*commander);
    publish_cue(context.body.entity, entry.cue);
  }
  return outcome;
}

auto CommanderAbilities::shield_bash(const CommanderAbilityContext& context) -> Deed {
  auto& world = context.world;
  auto& commander = context.body.entity;
  auto const* guard = commander.get_component<Engine::Core::CommanderGuardComponent>();
  if (guard == nullptr || !guard->active ||
      !Engine::Core::has_room_for(Engine::Core::k_shield_bash,
                                  Engine::Core::mount_under(commander))) {
    return std::nullopt;
  }

  QVector3D const stands = feet_of(context.body.commander_data, context.body.transform);
  QVector3D const way = looking(context.view_yaw);
  PrimaryScan const scan{world, &commander, context.owner, stands, way, k_bash_range};
  auto& spatial = world.spatial_index();
  spatial.refresh(world);
  std::vector<Engine::Core::EntityID> candidates;
  spatial.for_each_in_radius(stands.x(),
                             stands.z(),
                             k_bash_range + k_formation_reach,
                             [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
                               if (entry.id != context.commander_id) {
                                 candidates.push_back(entry.id);
                               }
                             });
  float room = k_bash_step + k_rush_stop_distance;
  bool struck = false;
  for (auto const id : candidates) {
    auto const target = scan.choose_sample(id, CommanderTargeting::k_no_slot, 0.0F);
    float const distance = target ? (target->position - stands).length() : 0.0F;
    if (!target || distance > k_bash_range) {
      continue;
    }
    knock_back(*target, stands, k_bash_stagger_duration, k_bash_punish_window);
    room = std::min(room, distance);
    struck = true;
  }
  m_rush = {.travel = way * std::max(0.0F, room - k_rush_stop_distance),
            .duration = k_bash_step_seconds};
  return struck ? way * k_bash_camera_push : QVector3D();
}

auto CommanderAbilities::vanguard_rush(const CommanderAbilityContext& context) -> Deed {
  auto& commander = context.body.entity;
  auto* data = context.body.commander_data;
  QVector3D const start = feet_of(data, context.body.transform);
  QVector3D way = looking(context.view_yaw);

  if (Game::Units::is_cavalry(context.body.unit.spawn_type) &&
      context.body.movement != nullptr) {
    context.body.movement->set_manual_velocity(way.x() * k_rush_launch_speed,
                                               way.z() * k_rush_launch_speed);
    if (!Game::Systems::Combat::request_mounted_charge(
            commander, Engine::Core::MountedChargeIntentSource::Player)) {
      return std::nullopt;
    }
    data->break_combo();
    return QVector3D();
  }

  if (auto const mount = Engine::Core::mount_under(commander)) {
    if (!Engine::Core::has_room_for(Engine::Core::k_vanguard_rush, mount)) {
      return std::nullopt;
    }
    m_rush = {.duration = k_horse_rush_duration};
    data->break_combo();
    return QVector3D();
  }

  float reach = k_rush_default_distance;
  const auto target = rush_target(context, start, way);
  if (target) {
    QVector3D const toward = on_the_level(target->position - start);
    way = toward.isNull() ? way : toward.normalized();
    reach = std::clamp(
        toward.length() - k_rush_stop_distance, 0.0F, k_rush_default_distance + 0.4F);
  }

  m_rush = {.travel = way * reach,
            .duration = std::max(k_rush_min_duration, reach / k_rush_average_speed)};
  if (target) {
    m_rush.target_id = target->entity_id;
    m_rush.target_slot = target->soldier_slot;
  }
  data->break_combo();
  return QVector3D();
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

auto CommanderAbilities::horse_rushes(float dt) -> bool {
  m_rush.elapsed += dt;
  if (rush_remaining() <= 0.0F) {
    reset();
  }
  return rushing();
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
  QVector3D const resolved = feet_of(body.commander_data, body.transform);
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
    knock_back(*target, resolved, k_rush_stagger_duration, k_rush_punish_window);
  }
}

auto CommanderAbilities::second_wind(const CommanderAbilityContext& context) -> Deed {
  auto& commander = context.body.entity;
  auto* data = context.body.commander_data;
  data->posture = std::max(0.0F, data->posture - k_second_wind_posture_restore);
  if (auto* stamina = commander.get_component<Engine::Core::StaminaComponent>()) {
    const float extra =
        data->fpv_controlled && data->progression.knows(Skill::Endurance) ? 20.0F
                                                                          : 0.0F;
    stamina->refund(k_second_wind_stamina_restore + extra);
  }
  auto* guard =
      Engine::Core::get_or_add_component<Engine::Core::CommanderGuardComponent>(
          &commander);
  if (guard != nullptr && guard->guard_break_remaining <= 0.0F) {
    guard->perfect_guard_remaining =
        std::max(guard->perfect_guard_remaining, k_second_wind_guard_window);
  }
  return QVector3D();
}

} // namespace Game::Commander
