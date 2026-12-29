#include "app/commander/commander_status_builder.h"

#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "app/audio/city_soundscape.h"
#include "app/commander/champion_foe.h"
#include "app/commander/commander_bearings.h"
#include "app/world/unit_queries.h"
#include "game/commander/commander_heading.h"
#include "game/commander/commander_riding.h"
#include "game/core/commander_ability.h"
#include "game/core/commander_climb.h"
#include "game/core/commander_flight.h"
#include "game/core/commander_ride.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"
#include "game/systems/combat_actions/commander_combo.h"
#include "game/systems/owner_registry.h"
#include "game/systems/rpg_combat_system/body_wounds.h"
#include "game/systems/rpg_combat_system/rpg_bow_aim.h"
#include "game/systems/rpg_combat_system/rpg_commander_damage.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/util/asset_text.h"

namespace App::Core {

namespace {

namespace Actions = Game::Systems::CombatActions;

auto followup_name(const Actions::CombatActionDefinition& move) -> QString {
  using Role = Actions::CommanderActionRole;
  if (move.sweeps_around_wielder()) {
    return QStringLiteral("sweep");
  }
  switch (move.role) {
  case Role::Finisher:
    return QStringLiteral("finish");
  case Role::Launcher:
    return QStringLiteral("launch");
  case Role::Aerial:
    return QStringLiteral("air");
  case Role::Dive:
    return QStringLiteral("dive");
  default:
    return move.attack_direction == Engine::Core::AttackDirection::Thrust
               ? QStringLiteral("thrust")
               : QStringLiteral("cut");
  }
}

void write_champion(QVariantMap& result, const std::optional<ChampionFoe>& foe) {
  result["champion_present"] = foe.has_value();
  if (!foe) {
    return;
  }
  result["champion_id"] = static_cast<int>(foe->id);
  result["champion_name"] = foe->name;
  result["champion_epithet"] = foe->epithet;
  result["champion_nation"] = foe->nation;
  result["champion_hp"] = foe->health;
  result["champion_max_hp"] = foe->max_health;
  result["champion_hp_ratio"] =
      static_cast<double>(foe->health) / static_cast<double>(foe->max_health);
  result["champion_poise"] = static_cast<double>(foe->poise);
  result["champion_staggered"] = foe->staggered;
  result["champion_guard_broken"] = foe->guard_broken;
}

void write_combo(QVariantMap& result,
                 const Engine::Core::Entity& fighter,
                 const Engine::Core::CommanderComponent& commander) {
  using Intent = Engine::Core::CommanderCombatIntentType;
  auto const* action =
      fighter.get_component<Engine::Core::RpgCommanderActionComponent>();
  // While a blow is on its way he is shown what it opens if it lands.
  auto landed = commander;
  if (Actions::running_blow(action) != nullptr) {
    landed.combo_window_remaining = landed.k_combo_window_seconds;
  }
  auto const* source = Actions::combo_source(landed, action);
  result["combo_step"] = Actions::confirmed_hits(commander);
  if (source == nullptr ||
      commander.jump_active !=
          (source->locomotion == Actions::ActionLocomotionRequirement::Airborne)) {
    return;
  }
  auto const* stamina = fighter.get_component<Engine::Core::StaminaComponent>();
  auto const* weapon = Engine::Core::melee_weapon_effect(&fighter);
  auto const preview = [&](Intent intent) -> QString {
    auto const blow =
        Actions::plan_commander_blow(landed, action, source->weapon_family, intent);
    if (blow.step == 0) {
      return {};
    }
    auto const* move = Actions::find_combat_action_definition(blow.id);
    if (move == nullptr) {
      return {};
    }
    float const jump_cost =
        intent == Intent::Jump ? Engine::Core::CombatStateComponent::k_stamina_cost_jump
                               : 0.0F;
    float const cost =
        Actions::attack_stamina_cost(*move, weapon, blow.heavy) + jump_cost;
    return stamina != nullptr && stamina->stamina < cost ? QString{}
                                                         : followup_name(*move);
  };
  auto const light = preview(Intent::Light);
  auto const heavy = preview(Intent::Heavy);
  auto const jump = preview(Intent::Jump);
  auto const special = preview(Intent::Special);
  if (light.isEmpty() && heavy.isEmpty() && jump.isEmpty() && special.isEmpty()) {
    return;
  }
  result["combo_light"] = light;
  result["combo_heavy"] = heavy;
  result["combo_jump"] = jump;
  result["combo_special"] = special;
  result["combo_remaining"] = commander.combo_window_remaining /
                              Engine::Core::CommanderComponent::k_combo_window_seconds;
  result["finisher_ready"] =
      commander.has_combo_contact() &&
      (light == QStringLiteral("finish") || heavy == QStringLiteral("finish"));
}

// How rested he is for each of the things he can do besides his blows, and whether he
// can do it where he is.
void write_abilities(QVariantMap& result,
                     const Engine::Core::CommanderComponent& commander,
                     const std::optional<Engine::Core::Mount>& mount) {
  struct Named {
    QString name;
    const Engine::Core::CommanderAbility& ability;
  };
  std::array const named{
      Named{QStringLiteral("shield_bash"), Engine::Core::k_shield_bash},
      Named{QStringLiteral("vanguard_rush"), Engine::Core::k_vanguard_rush},
      Named{QStringLiteral("second_wind"), Engine::Core::k_second_wind}};
  for (auto const& [name, ability] : named) {
    float const left = commander.*ability.rest_left;
    result[name + "_cooldown"] = static_cast<double>(ability.cooldown_seconds);
    result[name + "_cooldown_remaining"] = static_cast<double>(left);
    result[name + "_ready"] =
        left <= 0.0F && Engine::Core::has_room_for(ability, mount);
  }
}

auto mount_name(const std::optional<Engine::Core::Mount>& mount) -> QString {
  if (!mount) {
    return {};
  }
  switch (mount->kind) {
  case Engine::Core::MountKind::Elephant:
    return QStringLiteral("elephant");
  case Engine::Core::MountKind::Boat:
    return QStringLiteral("boat");
  case Engine::Core::MountKind::Horse:
    break;
  }
  return QStringLiteral("horse");
}

// The animal under him and how it fares, or the one he could get on from where he is.
void write_ride(QVariantMap& result,
                Engine::Core::World& world,
                const Engine::Core::Entity& commander) {
  auto const mount = Engine::Core::mount_under(commander);
  result["mount"] = mount_name(mount);
  result["mount_id"] = static_cast<int>(mount ? mount->id : 0);
  result["mount_health_ratio"] =
      mount
          ? static_cast<double>(Engine::Core::mount_health(world.registry(), mount->id))
          : 1.0;
  result["ride_offered"] =
      mount_name(Game::Commander::Riding::animal_in_reach(world, commander));
}

} // namespace

auto battle_commander_marks(Engine::Core::World* world,
                            int local_owner) -> QVariantList {
  using namespace Engine::Core;
  QVariantList marks;
  if (world == nullptr) {
    return marks;
  }
  auto& session = Game::Session::session_for(*world);
  auto const& visibility = session.visibility();
  for (auto [id, commander, unit, transform] :
       world->view<const CommanderComponent,
                   const UnitComponent,
                   const TransformComponent>()) {
    if (unit.health <= 0 || world->has<PendingRemovalComponent>(id)) {
      continue;
    }
    auto const* action = world->try_get<RpgCommanderActionComponent>(id);
    auto const* attack = world->try_get<AttackComponent>(id);
    int const hits = Actions::confirmed_hits(commander);
    if (hits == 0 && (action == nullptr || !action->action_running) &&
        (attack == nullptr || !attack->in_melee_lock)) {
      continue;
    }
    auto const& pos = transform.position;
    auto const* cover = world->try_get<ForestCoverComponent>(id);
    if (unit.owner_id != local_owner &&
        ((cover != nullptr && cover->hidden_from(local_owner)) ||
         (visibility.is_initialized() && !visibility.is_visible_world(pos.x, pos.z)))) {
      continue;
    }
    marks.append(
        QVariantMap{{QStringLiteral("x"), pos.x},
                    {QStringLiteral("y"),
                     Game::Commander::feet_height(&commander, transform) +
                         2.15F * transform.scale.y},
                    {QStringLiteral("z"), pos.z},
                    {QStringLiteral("enemy"),
                     session.owners().are_enemies(local_owner, unit.owner_id)},
                    {QStringLiteral("health"),
                     static_cast<float>(unit.health) / std::max(1, unit.max_health)},
                    {QStringLiteral("hits"), hits}});
  }
  return marks;
}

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
  result["hit_confirm_sequence"] = 0;
  result["recent_hit_killed"] = false;
  result["recent_hit_blocked"] = false;
  result["recent_hit_critical"] = false;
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
  result["incoming_tell_bearing"] = 0.0;
  result["incoming_unblockable"] = false;
  result["punish_window_duration"] = Game::Systems::RpgCombat::k_riposte_window_seconds;
  result["last_input_outcome"] = 0;
  result["last_input_outcome_age"] = 0.0;
  result["refusal_sequence"] = static_cast<int>(input.refusal_sequence);
  result["refusal_action"] = QString::fromLatin1(input.refusal_action);
  result["combat_phase"] = 0;
  result["attack_direction"] = 0;
  result["is_attacking"] = false;
  result["dodge_active"] = false;

  result["jump_offered"] = false;
  result["mount"] = QString();
  result["mount_id"] = 0;
  result["mount_health_ratio"] = 1.0;
  result["ride_offered"] = QString();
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
  result["bow_hold_remaining"] = 1.0;
  result["bow_relaxed"] = false;
  result["bow_shot_sequence"] = 0U;
  result["camera_fov_degrees"] = 68.0;
  result["camera_mode"] = QStringLiteral("Chase");
  write_abilities(result, {}, std::nullopt);

  auto const self_id = input.controlled_commander_id;
  if (world == nullptr || self_id == 0) {
    return result;
  }

  auto* entity = world->get_entity(self_id);
  auto const* unit = world->try_get<Engine::Core::UnitComponent>(self_id);
  auto const* commander = world->try_get<Engine::Core::CommanderComponent>(self_id);
  if (entity == nullptr || unit == nullptr || commander == nullptr) {
    return result;
  }

  App::World::UnitDescription described;
  if (!App::World::describe_unit(world, self_id, described)) {
    return result;
  }
  bool const riding = world->has<Engine::Core::CommanderRideComponent>(self_id);
  result["jump_offered"] = commander->jump_offered && !riding;
  write_ride(result, *world, *entity);
  QString name = described.name;
  const int health = described.health;
  const int max_health = described.max_health;

  App::World::UnitStamina stamina;
  (void)App::World::describe_unit_stamina(world, self_id, stamina);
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
                                     .commander_id = self_id,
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
  result["id"] = static_cast<int>(self_id);
  auto const* own_transform = world->try_get<Engine::Core::TransformComponent>(self_id);
  if (own_transform != nullptr) {
    result["district"] = Game::Audio::CitySoundscape::instance().district_at(
        own_transform->position.x, own_transform->position.z);
    result["self_valid"] = true;
    result["self_x"] = static_cast<double>(own_transform->position.x);
    result["self_y"] = static_cast<double>(own_transform->position.y);
    result["self_z"] = static_cast<double>(own_transform->position.z);
  }
  auto const screen_bearing = [&](float angle_from_body) {
    float const heading = own_transform != nullptr ? own_transform->rotation.y : 0.0F;
    return Game::Commander::rightward_look_delta(heading + angle_from_body,
                                                 input.view_yaw);
  };
  result["name"] = name;
  result["nation"] = described.nation;
  result["alive"] = described.alive;

  if (auto const* intents =
          world->try_get<Engine::Core::CombatIntentQueueComponent>(self_id)) {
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
  // The flag is planted on foot.
  result["rally_ready"] = commander->rally_cooldown_remaining <= 0.0F && !riding &&
                          !commander->flag_rally_in_progress && !input.rally_placing;
  result["aura_active"] = commander->aura_ability_active;
  result["aura_available"] = commander->aura_active && !commander->wounded;
  result["aura_duration"] = commander->aura_ability_duration;
  result["aura_remaining"] = commander->aura_ability_remaining;
  result["aura_cooldown"] = commander->aura_ability_cooldown;
  result["aura_cooldown_remaining"] = commander->aura_ability_cooldown_remaining;
  result["aura_ready"] = commander->can_activate_aura_ability();
  if (auto const* rpg = world->try_get<Engine::Core::RpgHealthComponent>(self_id)) {
    auto const& blow = rpg->last_blow;
    result["blow_sequence"] = static_cast<int>(blow.sequence);
    result["blow_outcome"] = static_cast<int>(blow.outcome);
    result["blow_region"] = static_cast<int>(blow.region);
    // The record is kept against the way the body faced; the screen needs it
    // against the way the camera looks.
    result["blow_screen_bearing"] =
        static_cast<double>(screen_bearing(blow.bearing_degrees));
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

  result["exposed_window_remaining"] =
      static_cast<double>(commander->punish_window_remaining);
  write_combo(result, *entity, *commander);
  result["fight_context"] = QStringLiteral("none");
  result["threat_left"] = false;
  result["threat_right"] = false;
  if (auto const* engagement =
          world->try_get<Engine::Core::RpgEngagementComponent>(self_id)) {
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
    using Engine::Core::TelegraphCue;
    namespace Combat = Game::Systems::RpgCombat;
    auto const& visibility = Game::Session::session_for(*world).visibility();
    bool threat_left = false;
    bool threat_right = false;
    float loudest_tell = 0.0F;
    auto loudest_cue = TelegraphCue::None;
    for (auto const& slot : engagement->engagement_slots) {
      if (slot.pressing) {
        float const angle = screen_bearing(slot.signed_angle_degrees);
        threat_left |= angle < -20.0F;
        threat_right |= angle > 20.0F;
      }
      auto* attacker = world->get_entity(slot.entity_id);
      auto const* state =
          world->try_get<Engine::Core::CombatStateComponent>(slot.entity_id);
      if (attacker == nullptr || state == nullptr || own_transform == nullptr ||
          (state->telegraph_cue != TelegraphCue::Warning &&
           state->telegraph_cue != TelegraphCue::Flash) ||
          state->telegraph_intensity <= loudest_tell) {
        continue;
      }
      auto const strike = Combat::incoming_strike(*attacker, self_id);
      if (!strike) {
        continue;
      }
      auto const& origin = strike->source.position;
      auto const& here = own_transform->position;
      float const dx = origin.x() - here.x;
      float const dz = origin.z() - here.z;
      if (std::hypot(dx, dz) > Combat::k_telegraph_range ||
          (visibility.is_initialized() &&
           !visibility.is_visible_world(origin.x(), origin.z()))) {
        continue;
      }
      loudest_tell = state->telegraph_intensity;
      loudest_cue = state->telegraph_cue;
      result["incoming_unblockable"] = strike->unblockable;
      result["incoming_tell_bearing"] =
          static_cast<double>(Game::Commander::rightward_look_delta(
              std::atan2(dx, dz) * Game::Commander::k_radians_to_degrees,
              input.view_yaw));
    }
    result["threat_left"] = threat_left;
    result["threat_right"] = threat_right;
    result["incoming_tell"] = static_cast<int>(loudest_cue);
    result["incoming_tell_intensity"] = static_cast<double>(loudest_tell);
  }
  result["camera_mode"] =
      commander->close_camera_mode ? QStringLiteral("Close") : QStringLiteral("Chase");

  write_abilities(result, *commander, Engine::Core::mount_under(*entity));

  if (auto* guard = world->try_get<Engine::Core::CommanderGuardComponent>(self_id)) {
    result["perfect_guard_remaining"] =
        static_cast<double>(guard->perfect_guard_remaining);
    result["perfect_guard_active"] =
        guard->active && guard->perfect_guard_remaining > 0.0F;
    result["guard_break_remaining"] = static_cast<double>(guard->guard_break_remaining);
    result["guard_broken"] = guard->guard_break_remaining > 0.0F;
    result["guard_active"] = guard->active;
  }

  if (auto* combat_state =
          world->try_get<Engine::Core::CombatStateComponent>(self_id)) {
    result["combat_phase"] = static_cast<int>(combat_state->animation_state);
    result["attack_direction"] = static_cast<int>(combat_state->attack_direction());
    result["is_attacking"] =
        combat_state->animation_state != Engine::Core::CombatAnimationState::Idle;
  }

  result["dodge_active"] = input.dodge_active;

  {
    auto const* aim = world->try_get<Engine::Core::RpgCommanderAimComponent>(self_id);
    auto const effective_stance =
        (aim != nullptr && aim->stance_resolved)
            ? aim->stance
            : Game::Systems::RpgCombat::default_weapon_stance(*entity);
    bool const bow = effective_stance == Engine::Core::FpvWeaponStance::Bow;
    result["weapon_stance"] = bow ? QStringLiteral("bow") : QStringLiteral("melee");
    if (aim != nullptr) {
      result["bow_drawing"] = bow && aim->is_drawing();
      result["bow_draw_progress"] =
          bow && aim->is_drawing() ? static_cast<double>(aim->draw_progress) : 0.0;
      result["bow_full_draw"] =
          bow && aim->draw_stage == Engine::Core::BowDrawStage::FullDraw;
      result["bow_spread_degrees"] =
          static_cast<double>(commander->progression.bow_spread(aim->spread_degrees));
      result["bow_hold_seconds"] = static_cast<double>(aim->full_draw_hold);
      using Aim = Engine::Core::RpgCommanderAimComponent;
      result["bow_hold_strained"] = aim->full_draw_hold >= Aim::k_steady_hold_seconds;
      result["bow_hold_remaining"] = static_cast<double>(
          std::clamp((Aim::k_max_hold_seconds - aim->full_draw_hold) /
                         (Aim::k_max_hold_seconds - Aim::k_steady_hold_seconds),
                     0.0F,
                     1.0F));
      result["bow_relaxed"] = bow && aim->relaxed_from_overhold;
      result["bow_shot_sequence"] = aim->shot_sequence;
      result["camera_fov_degrees"] = static_cast<double>(aim->camera_fov_degrees);
    }
  }
  if (auto* attack = world->try_get<Engine::Core::AttackComponent>(self_id)) {
    result["can_switch_weapon"] = attack->can_ranged && attack->can_melee;
  }

  result["locked_target_name"] = QString();
  result["locked_target_hp"] = 0;
  result["locked_target_max_hp"] = 0;
  result["locked_target_hp_ratio"] = 0.0;
  result["locked_target_staggered"] = false;
  result["locked_target_guard_broken"] = false;

  result["focus_target_name"] = QString();
  result["focus_target_nation"] = QString();
  result["focus_target_hp"] = 0;
  result["focus_target_max_hp"] = 0;
  result["focus_target_hp_ratio"] = 0.0;
  result["focus_target_staggered"] = false;
  result["focus_target_guard_broken"] = false;

  result["focus_target_id"] = 0;
  result["champion_present"] = false;

  result["focus_marker_valid"] = false;
  result["focus_marker_locked"] = false;
  result["focus_marker_x"] = 0.0;
  result["focus_marker_y"] = 0.0;
  result["focus_marker_z"] = 0.0;
  result["focus_marker_height"] = 0.0;
  result["focus_distance"] = 0.0;
  result["focus_in_reach"] = false;

  Engine::Core::EntityID locked_id = input.locked_target_id;
  std::uint16_t locked_slot =
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
  Engine::Core::EntityID aim_id = 0;
  std::uint16_t aim_slot = Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
  if (auto* rpg_targets =
          world->try_get<Engine::Core::RpgCommanderTargetComponent>(self_id)) {
    result["hit_confirm_sequence"] =
        static_cast<int>(rpg_targets->hit_confirm_sequence);
    result["recent_hit_killed"] = rpg_targets->recent_hit_killed;
    result["recent_hit_blocked"] = rpg_targets->recent_hit_blocked;
    result["recent_hit_critical"] = rpg_targets->recent_hit_critical;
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
    if (commander->riposte_window_remaining > 0.0F &&
        (focus_id == 0 || focus_id == commander->riposte_target_id)) {
      result["punish_window_remaining"] =
          static_cast<double>(commander->riposte_window_remaining);
      result["punish_active"] = true;
    }
    auto* focus_entity = focus_id != 0 ? world->get_entity(focus_id) : nullptr;
    auto const* focus_unit =
        focus_id != 0 ? world->try_get<Engine::Core::UnitComponent>(focus_id) : nullptr;
    if (focus_entity != nullptr && focus_unit != nullptr && focus_unit->health > 0) {
      if (auto const sample = Game::Systems::RpgCombat::resolve_soldier_target(
              *focus_entity, focus_slot)) {
        if (own_transform != nullptr) {
          result["focus_distance"] = static_cast<double>(
              std::hypot(sample->position.x() - own_transform->position.x,
                         sample->position.z() - own_transform->position.z));
        }
        result["focus_marker_valid"] = true;
        result["focus_marker_locked"] = prefer_lock;
        result["focus_in_reach"] =
            aim_id == focus_id && aim_slot == sample->soldier_slot;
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
        } else if (auto const* foe =
                       world->try_get<Engine::Core::PersonalFoeComponent>(focus_id)) {
          focus_name = Game::Util::tr_asset(Game::Util::k_missions_context, foe->name);
        }
        result["focus_target_id"] = static_cast<int>(focus_id);
        result["focus_target_name"] = focus_name;
        result["focus_target_nation"] = focus.nation;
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
          focus_stagger != nullptr && focus_stagger->off_balance();
      auto const* focus_guard =
          world->try_get<Engine::Core::CommanderGuardComponent>(focus_id);
      result["focus_target_guard_broken"] =
          focus_guard != nullptr && focus_guard->guard_break_remaining > 0.0F;
    }
  }
  write_champion(result, find_champion_foe(*world, self_id));
  // The strategic commander panel reads the same locked fighter.
  if (locked_id != 0) {
    result["locked_target_name"] = result.value("focus_target_name");
    result["locked_target_hp"] = result.value("focus_target_hp");
    result["locked_target_max_hp"] = result.value("focus_target_max_hp");
    result["locked_target_hp_ratio"] = result.value("focus_target_hp_ratio");
    result["locked_target_staggered"] = result.value("focus_target_staggered");
    result["locked_target_guard_broken"] = result.value("focus_target_guard_broken");
  }

  return result;
}

} // namespace App::Core
