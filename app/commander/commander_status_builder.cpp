#include "app/commander/commander_status_builder.h"

#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>

#include "app/commander/commander_bearings.h"
#include "app/world/unit_queries.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/rpg_combat_system/body_wounds.h"
#include "game/systems/rpg_combat_system/rpg_bow_aim.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/util/asset_text.h"

namespace App::Core {

auto build_controlled_commander_status(const CommanderStatusInput& input)
    -> QVariantMap {
  auto* world = const_cast<Engine::Core::World*>(input.world);
  QVariantMap result;
  result["has_commander"] = false;
  result["bearings"] = QVariantList{};
  result["self_valid"] = false;
  result["view_yaw"] = static_cast<double>(input.view_yaw);
  result["id"] = 0;
  result["name"] = QString();
  result["nation"] = QString();
  result["alive"] = false;
  result["health"] = 0;
  result["max_health"] = 0;
  result["health_ratio"] = 0.0;
  result["stamina_ratio"] = 1.0;
  result["is_running"] = false;
  result["winded"] = false;
  result["can_run"] = false;
  result["rally_cooldown"] = 0.0;
  result["rally_cooldown_remaining"] = 0.0;
  result["rally_feedback_time"] = 0.0;
  result["rally_ready"] = false;
  result["rally_placing"] = false;
  result["rally_in_progress"] = false;
  result["rally_is_planting"] = false;
  result["rally_has_flag"] = false;
  result["rally_action_progress"] = 0.0;
  result["aura_active"] = false;
  result["aura_available"] = false;
  result["aura_duration"] = 0.0;
  result["aura_remaining"] = 0.0;
  result["aura_cooldown"] = 0.0;
  result["aura_cooldown_remaining"] = 0.0;
  result["aura_ready"] = false;
  result["posture"] = 0.0;
  result["blow_sequence"] = 0;
  result["blow_outcome"] = 0;
  result["blow_region"] = 1;
  result["blow_screen_bearing"] = 0.0;
  result["blow_severity"] = 0.0;
  result["wounds"] = QVariantList{0.0, 0.0, 0.0, 0.0};
  result["posture_max"] = 100.0;
  result["posture_ratio"] = 0.0;
  result["punish_window_remaining"] = 0.0;
  result["punish_active"] = false;
  result["exposed_window_remaining"] = 0.0;
  result["perfect_guard_remaining"] = 0.0;
  result["perfect_guard_active"] = false;
  result["guard_break_remaining"] = 0.0;
  result["guard_broken"] = false;
  result["guard_active"] = false;
  result["incoming_tell"] = 0;
  result["incoming_tell_intensity"] = 0.0;
  result["last_input_outcome"] = 0;
  result["last_input_outcome_age"] = 0.0;
  result["refusal_sequence"] = static_cast<int>(input.refusal_sequence);
  result["refusal_action"] = QString::fromLatin1(input.refusal_action);
  result["combat_phase"] = 0;
  result["attack_direction"] = 0;
  result["is_attacking"] = false;
  result["dodge_active"] = false;
  result["aim_candidate_in_range"] = false;
  result["finisher_ready"] = false;
  result["weapon_stance"] = QStringLiteral("melee");
  result["can_switch_weapon"] = false;
  result["bow_drawing"] = false;
  result["bow_draw_progress"] = 0.0;
  result["bow_full_draw"] = false;
  result["bow_spread_degrees"] = 0.0;
  result["bow_hold_seconds"] = 0.0;
  result["bow_hold_strained"] = false;
  result["camera_fov_degrees"] = 68.0;
  result["camera_mode"] = QStringLiteral("Chase");
  result["shield_bash_cooldown"] = 3.0;
  result["shield_bash_cooldown_remaining"] = 0.0;
  result["shield_bash_ready"] = true;
  result["vanguard_rush_cooldown"] = 4.5;
  result["vanguard_rush_cooldown_remaining"] = 0.0;
  result["vanguard_rush_ready"] = true;
  result["second_wind_cooldown"] = 8.0;
  result["second_wind_cooldown_remaining"] = 0.0;
  result["second_wind_ready"] = true;

  if (world == nullptr || input.controlled_commander_id == 0) {
    return result;
  }

  auto* entity = world->get_entity(input.controlled_commander_id);
  auto* unit = entity != nullptr ? entity->get_component<Engine::Core::UnitComponent>()
                                 : nullptr;
  auto* commander = entity != nullptr
                        ? entity->get_component<Engine::Core::CommanderComponent>()
                        : nullptr;
  if (entity == nullptr || unit == nullptr || commander == nullptr) {
    return result;
  }

  App::World::UnitDescription described;
  if (!App::World::describe_unit(world, input.controlled_commander_id, described)) {
    return result;
  }
  QString name = described.name;
  const int health = described.health;
  const int max_health = described.max_health;

  App::World::UnitStamina stamina;
  (void)App::World::describe_unit_stamina(
      world, input.controlled_commander_id, stamina);
  const float stamina_ratio = stamina.ratio;
  const bool is_running = stamina.is_running;
  const bool can_run = stamina.can_run;

  if (!commander->display_name.empty()) {
    name =
        Game::Util::tr_asset(Game::Util::k_commanders_context, commander->display_name);
  }

  result["has_commander"] = true;
  {
    auto& session = Game::Session::session_for(*world);
    QVariantList bearings;
    for (auto const& bearing :
         collect_commander_bearings({.world = world,
                                     .commander_id = input.controlled_commander_id,
                                     .local_owner_id = unit->owner_id,
                                     .view_yaw_degrees = input.view_yaw,
                                     .owners = &session.owners(),
                                     .visibility = &session.visibility()})) {
      bearings.push_back(QVariantMap{
          {QStringLiteral("kind"),
           QString::fromLatin1(commander_bearing_kind_name(bearing.kind))},
          {QStringLiteral("bearing"), static_cast<double>(bearing.right_degrees)},
          {QStringLiteral("distance"), static_cast<double>(bearing.distance)},
          {QStringLiteral("label"), bearing.label}});
    }
    result["bearings"] = bearings;
  }
  result["id"] = static_cast<int>(input.controlled_commander_id);
  if (auto const* own_transform = world->try_get<Engine::Core::TransformComponent>(
          input.controlled_commander_id)) {
    result["self_valid"] = true;
    result["self_x"] = static_cast<double>(own_transform->position.x);
    result["self_y"] = static_cast<double>(own_transform->position.y);
    result["self_z"] = static_cast<double>(own_transform->position.z);
  }
  result["name"] = name;
  result["nation"] = described.nation;
  result["alive"] = described.alive;

  auto* commander_entity = world->get_entity(input.controlled_commander_id);

  if (auto const* intents =
          commander_entity != nullptr
              ? commander_entity
                    ->get_component<Engine::Core::CombatIntentQueueComponent>()
              : nullptr;
      intents != nullptr) {
    result["last_input_outcome"] = static_cast<int>(intents->last_outcome);
    result["last_input_outcome_age"] = static_cast<double>(intents->last_outcome_age);
  }

  result["health"] = health;
  result["max_health"] = max_health;
  result["health_ratio"] =
      max_health > 0 ? static_cast<double>(health) / static_cast<double>(max_health)
                     : 0.0;
  result["stamina_ratio"] = stamina_ratio;
  result["is_running"] = is_running;
  result["winded"] = stamina.winded;
  result["can_run"] = can_run;
  result["rally_cooldown"] = commander->rally_cooldown;
  result["rally_cooldown_remaining"] = commander->rally_cooldown_remaining;
  result["rally_feedback_time"] = commander->rally_feedback_time;
  result["rally_placing"] = input.rally_placing;
  result["rally_in_progress"] = commander->flag_rally_in_progress;
  result["rally_is_planting"] = commander->is_flag_rally_planting();
  result["rally_has_flag"] = commander->flag_rally_flag_active;
  result["rally_action_progress"] =
      commander->is_flag_rally_planting() && commander->flag_rally_cost > 0.0F
          ? std::clamp(
                static_cast<double>(1.0F - (commander->flag_rally_animation_timer /
                                            commander->flag_rally_cost)),
                0.0,
                1.0)
          : (commander->flag_rally_flag_active ? 1.0 : 0.0);
  result["rally_ready"] = commander->rally_cooldown_remaining <= 0.0F &&
                          !commander->flag_rally_in_progress && !input.rally_placing;
  result["aura_active"] = commander->aura_ability_active;
  result["aura_available"] = commander->aura_active && !commander->wounded;
  result["aura_duration"] = commander->aura_ability_duration;
  result["aura_remaining"] = commander->aura_ability_remaining;
  result["aura_cooldown"] = commander->aura_ability_cooldown;
  result["aura_cooldown_remaining"] = commander->aura_ability_cooldown_remaining;
  result["aura_ready"] = commander->can_activate_aura_ability();
  if (auto const* rpg = world->try_get<Engine::Core::RpgHealthComponent>(
          input.controlled_commander_id)) {
    auto const& blow = rpg->last_blow;
    auto const* body =
        world->try_get<Engine::Core::TransformComponent>(input.controlled_commander_id);
    result["blow_sequence"] = static_cast<int>(blow.sequence);
    result["blow_outcome"] = static_cast<int>(blow.outcome);
    result["blow_region"] = static_cast<int>(blow.region);
    // The record is kept against the way the body faced; the screen needs it
    // against the way the camera looks.
    result["blow_screen_bearing"] = static_cast<double>(
        blow.bearing_degrees + (body != nullptr ? body->rotation.y : 0.0F) -
        input.view_yaw);
    result["blow_severity"] = static_cast<double>(blow.severity);
    QVariantList wounds;
    for (std::size_t region = 0; region < Engine::Core::k_body_region_count; ++region) {
      wounds.append(static_cast<double>(
          Game::Systems::RpgCombat::wound_share(
              *entity, static_cast<Engine::Core::BodyRegion>(region)) /
          Game::Systems::RpgCombat::k_wound_threshold));
    }
    result["wounds"] = wounds;
  }
  result["posture"] = static_cast<double>(commander->posture);
  result["posture_max"] = static_cast<double>(commander->posture_max);
  result["posture_ratio"] =
      commander->posture_max > 0.0F
          ? static_cast<double>(commander->posture / commander->posture_max)
          : 0.0;

  result["punish_window_remaining"] =
      static_cast<double>(commander->riposte_window_remaining);
  result["punish_active"] = commander->riposte_window_remaining > 0.0F;
  result["exposed_window_remaining"] =
      static_cast<double>(commander->punish_window_remaining);
  result["finisher_ready"] = commander->combo_step >= 3;
  result["fight_context"] = QStringLiteral("none");
  result["threat_left"] = false;
  result["threat_right"] = false;
  if (auto const* engagement =
          commander_entity != nullptr
              ? commander_entity->get_component<Engine::Core::RpgEngagementComponent>()
              : nullptr) {
    switch (engagement->fight_context) {
    case Engine::Core::FightContext::Duel:
      result["fight_context"] = QStringLiteral("duel");
      break;
    case Engine::Core::FightContext::Skirmish:
      result["fight_context"] = QStringLiteral("skirmish");
      break;
    case Engine::Core::FightContext::None:
      break;
    }
    bool threat_left = false;
    bool threat_right = false;
    for (auto const& slot : engagement->engagement_slots) {
      if (!slot.pressing) {
        continue;
      }

      if (slot.signed_angle_degrees > 20.0F) {
        threat_left = true;
      } else if (slot.signed_angle_degrees < -20.0F) {
        threat_right = true;
      }
    }
    result["threat_left"] = threat_left;
    result["threat_right"] = threat_right;

    float loudest_tell = 0.0F;
    auto loudest_cue = Engine::Core::TelegraphCue::None;
    for (auto const& slot : engagement->engagement_slots) {
      auto const* attacker = world->get_entity(slot.entity_id);
      auto const* attacker_state =
          attacker != nullptr
              ? attacker->get_component<Engine::Core::CombatStateComponent>()
              : nullptr;
      if (attacker_state == nullptr ||
          attacker_state->telegraph_intensity <= loudest_tell) {
        continue;
      }
      loudest_tell = attacker_state->telegraph_intensity;
      loudest_cue = attacker_state->telegraph_cue;
    }
    result["incoming_tell"] = static_cast<int>(loudest_cue);
    result["incoming_tell_intensity"] = static_cast<double>(loudest_tell);
  }
  result["camera_mode"] =
      commander->close_camera_mode ? QStringLiteral("Close") : QStringLiteral("Chase");

  result["combo_step"] = commander->combo_step;
  result["shield_bash_cooldown"] = 3.0;
  result["shield_bash_cooldown_remaining"] =
      static_cast<double>(commander->shield_bash_cooldown_remaining);
  result["shield_bash_ready"] = commander->shield_bash_cooldown_remaining <= 0.0F;
  result["vanguard_rush_cooldown"] = 4.5;
  result["vanguard_rush_cooldown_remaining"] =
      static_cast<double>(commander->vanguard_rush_cooldown_remaining);
  result["vanguard_rush_ready"] = commander->vanguard_rush_cooldown_remaining <= 0.0F;
  result["second_wind_cooldown"] = 8.0;
  result["second_wind_cooldown_remaining"] =
      static_cast<double>(commander->second_wind_cooldown_remaining);
  result["second_wind_ready"] = commander->second_wind_cooldown_remaining <= 0.0F;

  if (auto* guard =
          commander_entity != nullptr
              ? commander_entity->get_component<Engine::Core::CommanderGuardComponent>()
              : nullptr) {
    result["perfect_guard_remaining"] =
        static_cast<double>(guard->perfect_guard_remaining);
    result["perfect_guard_active"] = guard->perfect_guard_remaining > 0.0F;
    result["guard_break_remaining"] = static_cast<double>(guard->guard_break_remaining);
    result["guard_broken"] = guard->guard_break_remaining > 0.0F;
    result["guard_active"] = guard->active;
  }

  if (auto* combat_state =
          commander_entity != nullptr
              ? commander_entity->get_component<Engine::Core::CombatStateComponent>()
              : nullptr) {
    result["combat_phase"] = static_cast<int>(combat_state->animation_state);
    result["attack_direction"] = static_cast<int>(combat_state->attack_direction());
    result["is_attacking"] =
        combat_state->animation_state != Engine::Core::CombatAnimationState::Idle;
  }

  result["dodge_active"] = input.dodge_active;

  if (commander_entity != nullptr) {
    auto const* aim =
        commander_entity->get_component<Engine::Core::RpgCommanderAimComponent>();
    auto const effective_stance =
        (aim != nullptr && aim->stance_resolved)
            ? aim->stance
            : Game::Systems::RpgCombat::default_weapon_stance(*commander_entity);
    bool const bow = effective_stance == Engine::Core::FpvWeaponStance::Bow;
    result["weapon_stance"] = bow ? QStringLiteral("bow") : QStringLiteral("melee");
    if (aim != nullptr) {
      result["bow_drawing"] = bow && aim->is_drawing();
      result["bow_draw_progress"] = static_cast<double>(aim->draw_progress);
      result["bow_full_draw"] =
          bow && aim->draw_stage == Engine::Core::BowDrawStage::FullDraw;
      result["bow_spread_degrees"] = static_cast<double>(aim->spread_degrees);
      result["bow_hold_seconds"] = static_cast<double>(aim->full_draw_hold);
      result["bow_hold_strained"] =
          aim->full_draw_hold >=
          Engine::Core::RpgCommanderAimComponent::k_steady_hold_seconds;
      result["camera_fov_degrees"] = static_cast<double>(aim->camera_fov_degrees);
    }
  }
  if (auto* attack =
          commander_entity != nullptr
              ? commander_entity->get_component<Engine::Core::AttackComponent>()
              : nullptr) {
    result["can_switch_weapon"] = attack->can_ranged && attack->can_melee;
  }

  result["locked_target_name"] = QString();
  result["locked_target_hp"] = 0;
  result["locked_target_max_hp"] = 0;
  result["locked_target_hp_ratio"] = 0.0;
  result["locked_target_staggered"] = false;
  result["locked_target_guard_broken"] = false;

  result["focus_target_name"] = QString();
  result["focus_target_hp"] = 0;
  result["focus_target_max_hp"] = 0;
  result["focus_target_hp_ratio"] = 0.0;
  result["focus_target_staggered"] = false;
  result["focus_target_guard_broken"] = false;

  result["focus_marker_valid"] = false;
  result["focus_marker_locked"] = false;
  result["focus_marker_x"] = 0.0;
  result["focus_marker_y"] = 0.0;
  result["focus_marker_z"] = 0.0;
  result["focus_marker_height"] = 0.0;

  Engine::Core::EntityID locked_id = input.locked_target_id;
  std::uint16_t locked_slot =
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
  Engine::Core::EntityID aim_id = 0;
  std::uint16_t aim_slot = Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
  if (auto* rpg_targets =
          commander_entity != nullptr
              ? commander_entity
                    ->get_component<Engine::Core::RpgCommanderTargetComponent>()
              : nullptr) {
    locked_id = rpg_targets->explicit_lock_target_id;
    locked_slot = rpg_targets->explicit_lock_soldier_slot;
    result["aim_candidate_in_range"] =
        rpg_targets->aim_candidate_in_range && rpg_targets->aim_candidate_id != 0;
    if (rpg_targets->aim_candidate_in_range) {
      aim_id = rpg_targets->aim_candidate_id;
      aim_slot = rpg_targets->aim_candidate_soldier_slot;
    }
  }

  {
    const bool prefer_lock = locked_id != 0;
    const Engine::Core::EntityID focus_id = prefer_lock ? locked_id : aim_id;
    const std::uint16_t focus_slot = prefer_lock ? locked_slot : aim_slot;
    auto* focus_entity = focus_id != 0 ? world->get_entity(focus_id) : nullptr;
    auto const* focus_unit =
        focus_id != 0 ? world->try_get<Engine::Core::UnitComponent>(focus_id) : nullptr;
    if (focus_entity != nullptr && focus_unit != nullptr && focus_unit->health > 0) {
      if (auto const sample = Game::Systems::RpgCombat::resolve_soldier_target(
              *focus_entity, focus_slot)) {
        result["focus_marker_valid"] = true;
        result["focus_marker_locked"] = prefer_lock;
        result["focus_marker_x"] = static_cast<double>(sample->position.x());
        result["focus_marker_y"] = static_cast<double>(sample->position.y());
        result["focus_marker_z"] = static_cast<double>(sample->position.z());
        result["focus_marker_height"] = static_cast<double>(
            sample->scale * Game::Systems::RpgCombat::k_aim_body_height);
      }

      App::World::UnitDescription focus;
      if (App::World::describe_unit(world, focus_id, focus)) {
        QString focus_name = focus.name;
        const int focus_hp = focus.health;
        const int focus_max_hp = focus.max_health;
        if (auto const* focus_commander =
                world->try_get<Engine::Core::CommanderComponent>(focus_id);
            focus_commander != nullptr && !focus_commander->display_name.empty()) {
          focus_name = Game::Util::tr_asset(Game::Util::k_commanders_context,
                                            focus_commander->display_name);
        }
        result["focus_target_name"] = focus_name;
        result["focus_target_hp"] = focus_hp;
        result["focus_target_max_hp"] = focus_max_hp;
        result["focus_target_hp_ratio"] =
            focus_max_hp > 0
                ? static_cast<double>(focus_hp) / static_cast<double>(focus_max_hp)
                : 0.0;
      }
      auto const* focus_stagger =
          world->try_get<Engine::Core::StaggerComponent>(focus_id);
      result["focus_target_staggered"] =
          focus_stagger != nullptr && focus_stagger->remaining > 0.0F;
      auto const* focus_guard =
          world->try_get<Engine::Core::CommanderGuardComponent>(focus_id);
      result["focus_target_guard_broken"] =
          focus_guard != nullptr && focus_guard->guard_break_remaining > 0.0F;
    }
  }
  if (locked_id != 0 && world != nullptr) {
    {
      auto const* locked_unit = world->try_get<Engine::Core::UnitComponent>(locked_id);
      auto const* locked_cmd =
          world->try_get<Engine::Core::CommanderComponent>(locked_id);
      if (locked_unit != nullptr && locked_unit->health > 0) {
        App::World::UnitDescription locked;
        if (App::World::describe_unit(world, locked_id, locked)) {
          QString lname = locked.name;
          const int lhp = locked.health;
          const int lmax = locked.max_health;
          if (locked_cmd != nullptr && !locked_cmd->display_name.empty()) {
            lname = Game::Util::tr_asset(Game::Util::k_commanders_context,
                                         locked_cmd->display_name);
          }
          result["locked_target_name"] = lname;
          result["locked_target_hp"] = lhp;
          result["locked_target_max_hp"] = lmax;
          result["locked_target_hp_ratio"] =
              lmax > 0 ? static_cast<double>(lhp) / static_cast<double>(lmax) : 0.0;
        }

        auto const* locked_stagger =
            world->try_get<Engine::Core::StaggerComponent>(locked_id);
        result["locked_target_staggered"] =
            locked_stagger != nullptr && locked_stagger->remaining > 0.0F;
        auto const* locked_guard =
            world->try_get<Engine::Core::CommanderGuardComponent>(locked_id);
        result["locked_target_guard_broken"] =
            locked_guard != nullptr && locked_guard->guard_break_remaining > 0.0F;
      }
    }
  }

  return result;
}

} // namespace App::Core
