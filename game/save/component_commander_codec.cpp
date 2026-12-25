#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <qglobal.h>
#include <qjsonarray.h>
#include <qjsonobject.h>
#include <qjsonvalue.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <vector>

#include "../core/commander_climb.h"
#include "../core/commander_ride.h"
#include "../core/component.h"
#include "../core/entity.h"
#include "../util/checkpoint_values.h"
#include "entity_codec.h"
#include "serialization.h"

namespace Engine::Core::EntityCodec {

namespace {

auto climb_fields(CommanderClimbComponent& climb) {
  return std::tie(climb.from[0],
                  climb.from[1],
                  climb.from[2],
                  climb.arrival[0],
                  climb.arrival[1],
                  climb.arrival[2],
                  climb.lip[0],
                  climb.lip[1],
                  climb.lip[2],
                  climb.into[0],
                  climb.into[1],
                  climb.into[2],
                  climb.to[0],
                  climb.to[1],
                  climb.to[2],
                  climb.elapsed);
}

auto ride_fields(CommanderRideComponent& ride) {
  return std::tie(ride.mount,
                  ride.stage,
                  ride.ground[0],
                  ride.ground[1],
                  ride.ground[2],
                  ride.elapsed);
}

void write_traversal(const Entity& entity,
                     const CommanderComponent& body,
                     QJsonObject& out,
                     bool replay_checkpoint) {
  // A replay's direct_control tuple already includes flight. Ordinary saves
  // also need the lift of a grounded player standing on a roof.
  bool const raised =
      body.jump_active ? body.fpv_controlled : body.jump_height_offset > 0.0F;
  if (!replay_checkpoint && raised) {
    out["flight"] = Game::CheckpointValues::write(body.jump_active,
                                                  body.air_clearance,
                                                  body.jump_height_offset,
                                                  body.airborne_velocity);
  }
  if (const auto* climb =
          entity.registry()->try_get<const CommanderClimbComponent>(entity.get_id())) {
    auto held = *climb;
    out["climb"] = Game::CheckpointValues::write_tuple(climb_fields(held));
  }
  if (const auto* ride =
          entity.registry()->try_get<const CommanderRideComponent>(entity.get_id())) {
    auto kept = *ride;
    out["ride"] = Game::CheckpointValues::write_tuple(ride_fields(kept));
  }
}

// He goes on only where the save has him, to an edge he could have reached. From
// any other hold he lets go and drops.
auto holds_on(const CommanderClimbComponent& climb,
              const TransformComponent& pose) -> bool {
  using Climb = CommanderClimbComponent;
  constexpr float k_near = 0.10F;
  constexpr float k_unit = 0.01F;
  auto const across = [](const QVector3D& way) {
    return std::hypot(way.x(), way.z());
  };
  QVector3D const here(pose.position.x, 0.0F, pose.position.z);
  return climb.elapsed >= 0.0F && std::abs(climb.into.length() - 1.0F) < k_unit &&
         climb.lip.y() - climb.from.y() <= Climb::k_max_climb &&
         across(climb.to - climb.from) <= Climb::k_max_leap + Climb::k_max_span &&
         across(climb_moment(climb, pose.scale.y).feet - here) < k_near;
}

void read_traversal(Entity& entity, CommanderComponent& body, const QJsonObject& in) {
  if (in.contains("flight") && !Game::CheckpointValues::read(in["flight"],
                                                             body.jump_active,
                                                             body.air_clearance,
                                                             body.jump_height_offset,
                                                             body.airborne_velocity)) {
    body.jump_active = false;
    body.air_clearance = body.jump_height_offset = body.airborne_velocity = 0.0F;
    return;
  }
  auto const* pose =
      entity.registry()->try_get<const TransformComponent>(entity.get_id());
  CommanderClimbComponent climb;
  if (body.fpv_controlled && pose != nullptr &&
      Game::CheckpointValues::read_tuple(in["climb"], climb_fields(climb)) &&
      holds_on(climb, *pose)) {
    entity.registry()->emplace<CommanderClimbComponent>(entity.get_id(), climb);
  }
  // Whether the animal is still there shows once all of the world is.
  CommanderRideComponent ride;
  if (body.fpv_controlled &&
      Game::CheckpointValues::read_tuple(in["ride"], ride_fields(ride)) &&
      ride.stage <= CommanderRideComponent::Stage::GettingOff) {
    entity.registry()->emplace<CommanderRideComponent>(entity.get_id(), ride);
  }
}

void write_commander_profile(const Entity* entity,
                             QJsonObject& entity_obj,
                             bool replay_checkpoint) {
  if (const auto* commander = entity->get_component<CommanderComponent>()) {
    QJsonObject commander_obj;
    if (commander->progression.experience() > 0) {
      commander_obj["experience"] = commander->progression.experience();
      commander_obj["learned_skills"] = commander->progression.learned_mask();
    }
    commander_obj["posture_max"] = static_cast<double>(commander->posture_max);
    commander_obj["commander_id"] = QString::fromStdString(commander->commander_id);
    commander_obj["display_name"] = QString::fromStdString(commander->display_name);
    commander_obj["strategic_identity"] =
        QString::fromStdString(commander->strategic_identity);
    commander_obj["passive_aura"] = QString::fromStdString(commander->passive_aura);
    commander_obj["bonus_type"] = QString::fromStdString(commander->bonus_type);
    commander_obj["bonus_summary"] = QString::fromStdString(commander->bonus_summary);
    commander_obj["rally_ability"] = QString::fromStdString(commander->rally_ability);
    commander_obj["death_consequence"] =
        QString::fromStdString(commander->death_consequence);
    commander_obj["bodyguard_count"] = commander->bodyguard_count;
    commander_obj["aura_radius"] = commander->aura_radius;
    commander_obj["aura_morale_bonus"] = commander->aura_morale_bonus;
    commander_obj["aura_bonus_value"] = commander->aura_bonus_value;
    commander_obj["rally_range"] = commander->rally_range;
    commander_obj["rally_cooldown"] = commander->rally_cooldown;
    commander_obj["rally_morale_restore"] = commander->rally_morale_restore;
    commander_obj["rally_cooldown_remaining"] = commander->rally_cooldown_remaining;
    commander_obj["rally_feedback_time"] = commander->rally_feedback_time;
    commander_obj["death_shock_radius"] = commander->death_shock_radius;
    commander_obj["death_morale_shock"] = commander->death_morale_shock;
    commander_obj["aura_active"] = commander->aura_active;
    commander_obj["aura_ability_active"] = commander->aura_ability_active;
    commander_obj["aura_ability_requested"] = commander->aura_ability_requested;
    commander_obj["aura_ability_duration"] = commander->aura_ability_duration;
    commander_obj["aura_ability_remaining"] = commander->aura_ability_remaining;
    commander_obj["aura_ability_cooldown"] = commander->aura_ability_cooldown;
    commander_obj["aura_ability_cooldown_remaining"] =
        commander->aura_ability_cooldown_remaining;
    commander_obj["aura_affinity_spawn_type"] =
        Game::Units::spawn_typeToQString(commander->aura_affinity_spawn_type);
    commander_obj["wounded"] = commander->wounded;
    commander_obj["wagon_pace"] = static_cast<int>(commander->wagon_pace);
    commander_obj["rally_requested"] = commander->rally_requested;
    commander_obj["rally_requires_manual_trigger"] =
        commander->rally_requires_manual_trigger;
    commander_obj["fpv_controlled"] = commander->fpv_controlled;
    write_traversal(*entity, *commander, commander_obj, replay_checkpoint);
    commander_obj["flag_rally_cost"] = commander->flag_rally_cost;
    commander_obj["flag_rally_pending_x"] = commander->flag_rally_pending_x;
    commander_obj["flag_rally_pending_z"] = commander->flag_rally_pending_z;
    commander_obj["flag_rally_animation_timer"] = commander->flag_rally_animation_timer;
    commander_obj["flag_rally_in_progress"] = commander->flag_rally_in_progress;
    commander_obj["flag_rally_at_position"] = commander->flag_rally_at_position;
    commander_obj["flag_rally_flag_x"] = commander->flag_rally_flag_x;
    commander_obj["flag_rally_flag_z"] = commander->flag_rally_flag_z;
    commander_obj["flag_rally_flag_active"] = commander->flag_rally_flag_active;
    commander_obj["flag_rally_issue_commands"] = commander->flag_rally_issue_commands;
    entity_obj["commander"] = commander_obj;
  }
}

void read_commander_identity(CommanderComponent* commander,
                             const QJsonObject& commander_obj) {
  commander->progression.restore(commander_obj["experience"].toInt(),
                                 commander_obj["learned_skills"].toInt());
  commander->posture_max = static_cast<float>(commander_obj["posture_max"].toDouble(
      static_cast<double>(commander->posture_max)));
  commander->commander_id = commander_obj["commander_id"].toString().toStdString();
  commander->display_name = commander_obj["display_name"].toString().toStdString();
  commander->strategic_identity =
      commander_obj["strategic_identity"].toString().toStdString();
  commander->passive_aura = commander_obj["passive_aura"].toString().toStdString();
  commander->bonus_type = commander_obj["bonus_type"].toString().toStdString();
  commander->bonus_summary = commander_obj["bonus_summary"].toString().toStdString();
  commander->rally_ability = commander_obj["rally_ability"].toString().toStdString();
  commander->death_consequence =
      commander_obj["death_consequence"].toString().toStdString();
  commander->bodyguard_count =
      commander_obj["bodyguard_count"].toInt(commander->bodyguard_count);
  commander->wounded = commander_obj["wounded"].toBool(commander->wounded);
  commander->wagon_pace = static_cast<WagonPace>(std::clamp(
      commander_obj["wagon_pace"].toInt(), 0, static_cast<int>(WagonPace::Hurry)));
  commander->fpv_controlled = commander_obj["fpv_controlled"].toBool(false);
}

void read_commander_aura(CommanderComponent* commander,
                         const QJsonObject& commander_obj) {
  commander->aura_radius =
      static_cast<float>(commander_obj["aura_radius"].toDouble(commander->aura_radius));
  commander->aura_morale_bonus = static_cast<float>(
      commander_obj["aura_morale_bonus"].toDouble(commander->aura_morale_bonus));
  commander->aura_bonus_value = static_cast<float>(
      commander_obj["aura_bonus_value"].toDouble(commander->aura_bonus_value));
  commander->aura_active = commander_obj["aura_active"].toBool(commander->aura_active);
  commander->aura_ability_active = commander_obj["aura_ability_active"].toBool(false);
  commander->aura_ability_requested =
      commander_obj["aura_ability_requested"].toBool(false);
  commander->aura_ability_duration =
      static_cast<float>(commander_obj["aura_ability_duration"].toDouble(
          commander->aura_ability_duration));
  commander->aura_ability_remaining =
      static_cast<float>(commander_obj["aura_ability_remaining"].toDouble(0.0));
  commander->aura_ability_cooldown =
      static_cast<float>(commander_obj["aura_ability_cooldown"].toDouble(
          commander->aura_ability_cooldown));
  commander->aura_ability_cooldown_remaining = static_cast<float>(
      commander_obj["aura_ability_cooldown_remaining"].toDouble(0.0));
  const QJsonValue affinity = commander_obj["aura_affinity_spawn_type"];
  if (affinity.isString()) {
    Game::Units::try_parse_spawn_type(affinity.toString(),
                                      commander->aura_affinity_spawn_type);
  } else if (affinity.isDouble()) {
    const int ordinal =
        affinity.toInt(static_cast<int>(commander->aura_affinity_spawn_type));
    if (ordinal >= 0 && ordinal <= static_cast<int>(Game::Units::SpawnType::Farm)) {
      commander->aura_affinity_spawn_type =
          static_cast<Game::Units::SpawnType>(ordinal);
    }
  }
}

void read_commander_rally(CommanderComponent* commander,
                          const QJsonObject& commander_obj) {
  commander->rally_range =
      static_cast<float>(commander_obj["rally_range"].toDouble(commander->rally_range));
  commander->rally_cooldown = static_cast<float>(
      commander_obj["rally_cooldown"].toDouble(commander->rally_cooldown));
  commander->rally_morale_restore = static_cast<float>(
      commander_obj["rally_morale_restore"].toDouble(commander->rally_morale_restore));
  commander->rally_cooldown_remaining =
      static_cast<float>(commander_obj["rally_cooldown_remaining"].toDouble(
          commander->rally_cooldown_remaining));
  commander->rally_feedback_time = static_cast<float>(
      commander_obj["rally_feedback_time"].toDouble(commander->rally_feedback_time));
  commander->death_shock_radius = static_cast<float>(
      commander_obj["death_shock_radius"].toDouble(commander->death_shock_radius));
  commander->death_morale_shock = static_cast<float>(
      commander_obj["death_morale_shock"].toDouble(commander->death_morale_shock));
  commander->rally_requested = commander_obj["rally_requested"].toBool(false);
  commander->rally_requires_manual_trigger =
      commander_obj["rally_requires_manual_trigger"].toBool(true);
  commander->flag_rally_cost = static_cast<float>(
      commander_obj["flag_rally_cost"].toDouble(commander->flag_rally_cost));
  commander->flag_rally_pending_x = static_cast<float>(
      commander_obj["flag_rally_pending_x"].toDouble(commander->flag_rally_pending_x));
  commander->flag_rally_pending_z = static_cast<float>(
      commander_obj["flag_rally_pending_z"].toDouble(commander->flag_rally_pending_z));
  commander->flag_rally_animation_timer =
      static_cast<float>(commander_obj["flag_rally_animation_timer"].toDouble(
          commander->flag_rally_animation_timer));
  commander->flag_rally_in_progress =
      commander_obj["flag_rally_in_progress"].toBool(false);
  commander->flag_rally_at_position =
      commander_obj["flag_rally_at_position"].toBool(false);
  commander->flag_rally_flag_x = static_cast<float>(
      commander_obj["flag_rally_flag_x"].toDouble(commander->flag_rally_flag_x));
  commander->flag_rally_flag_z = static_cast<float>(
      commander_obj["flag_rally_flag_z"].toDouble(commander->flag_rally_flag_z));
  commander->flag_rally_flag_active =
      commander_obj["flag_rally_flag_active"].toBool(false);
  commander->flag_rally_issue_commands =
      commander_obj["flag_rally_issue_commands"].toBool(false);
}

void read_commander_profile(Entity* entity, const QJsonObject& json) {
  if (json.contains("commander")) {
    const auto commander_obj = json["commander"].toObject();
    auto* commander = entity->add_component<CommanderComponent>();
    read_commander_identity(commander, commander_obj);
    read_traversal(*entity, *commander, commander_obj);
    read_commander_aura(commander, commander_obj);
    read_commander_rally(commander, commander_obj);
  }
}

void write_rpg_health(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* rpg = entity->get_component<RpgHealthComponent>()) {
    QJsonObject rpg_obj;
    rpg_obj["incoming_damage_scale"] = static_cast<double>(rpg->incoming_damage_scale);
    rpg_obj["armor"] = static_cast<double>(rpg->armor);
    QJsonArray region_damage;
    for (float const soaked : rpg->region_damage) {
      region_damage.append(static_cast<double>(soaked));
    }
    rpg_obj["region_damage"] = region_damage;

    entity_obj["rpg_health"] = rpg_obj;
  }
}

void read_rpg_health(Entity* entity, const QJsonObject& json) {
  if (json.contains("rpg_health")) {
    const auto rpg_obj = json["rpg_health"].toObject();
    auto* rpg = entity->add_component<RpgHealthComponent>();
    rpg->incoming_damage_scale = static_cast<float>(
        rpg_obj["incoming_damage_scale"].toDouble(rpg->incoming_damage_scale));
    rpg->armor = static_cast<float>(rpg_obj["armor"].toDouble(rpg->armor));
    const auto region_damage = rpg_obj["region_damage"].toArray();
    for (qsizetype region = 0;
         region < std::min<qsizetype>(region_damage.size(), rpg->region_damage.size());
         ++region) {
      rpg->region_damage[static_cast<std::size_t>(region)] =
          static_cast<float>(region_damage.at(region).toDouble());
    }
    rpg->active = false;
  }
}

void write_morale(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* morale = entity->get_component<MoraleComponent>()) {
    QJsonObject morale_obj;
    morale_obj["morale"] = morale->morale;
    morale_obj["commander_aura_bonus"] = morale->commander_aura_bonus;
    morale_obj["shock_timer"] = morale->shock_timer;
    morale_obj["wavering"] = morale->wavering;
    morale_obj["routing"] = morale->routing;
    entity_obj["morale"] = morale_obj;
  }
}

void read_morale(Entity* entity, const QJsonObject& json) {
  if (json.contains("morale")) {
    const auto morale_obj = json["morale"].toObject();
    auto* morale = entity->add_component<MoraleComponent>();
    morale->morale = static_cast<float>(morale_obj["morale"].toDouble(morale->morale));
    morale->commander_aura_bonus = static_cast<float>(
        morale_obj["commander_aura_bonus"].toDouble(morale->commander_aura_bonus));
    morale->shock_timer =
        static_cast<float>(morale_obj["shock_timer"].toDouble(morale->shock_timer));
    morale->wavering = morale_obj["wavering"].toBool(morale->wavering);
    morale->routing = morale_obj["routing"].toBool(morale->routing);
  }
}

void write_commander_guard(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* commander_guard = entity->get_component<CommanderGuardComponent>()) {
    QJsonObject guard_obj;
    guard_obj["active"] = commander_guard->active;
    guard_obj["frontal_arc_dot"] =
        static_cast<double>(commander_guard->frontal_arc_dot);
    guard_obj["damage_multiplier"] =
        static_cast<double>(commander_guard->damage_multiplier);
    entity_obj["commander_guard"] = guard_obj;
  }
}

void read_commander_guard(Entity* entity, const QJsonObject& json) {
  if (json.contains("commander_guard")) {
    const auto guard_obj = json["commander_guard"].toObject();
    auto* commander_guard = entity->add_component<CommanderGuardComponent>();
    commander_guard->active = guard_obj["active"].toBool(false);
    commander_guard->frontal_arc_dot =
        static_cast<float>(guard_obj["frontal_arc_dot"].toDouble(0.15));
    commander_guard->damage_multiplier =
        static_cast<float>(guard_obj["damage_multiplier"].toDouble(0.45));
  }
}

auto write_equipment_slot(const CommanderEquipmentComponent::Slot& slot)
    -> QJsonObject {
  QJsonObject out;
  out["item"] = QString::fromStdString(slot.item);
  out["key"] = QString::fromStdString(slot.key);
  out["visual"] = QString::fromStdString(slot.visual);
  out["damage"] = static_cast<double>(slot.effect.damage);
  out["reach"] = static_cast<double>(slot.effect.reach);
  out["range"] = static_cast<double>(slot.effect.range);
  out["speed"] = static_cast<double>(slot.effect.speed);
  out["stamina"] = static_cast<double>(slot.effect.stamina);
  out["finisher"] = static_cast<double>(slot.effect.finisher);
  out["posture"] = static_cast<double>(slot.effect.posture);
  out["steadiness"] = static_cast<double>(slot.effect.steadiness);
  out["magic"] = static_cast<int>(slot.effect.magic);
  out["magic_duration"] = static_cast<double>(slot.effect.magic_duration);
  out["magic_tick"] = static_cast<double>(slot.effect.magic_tick);
  out["magic_power"] = static_cast<double>(slot.effect.magic_power);
  out["family"] = static_cast<int>(slot.effect.family);
  return out;
}

void read_equipment_slot(const QJsonObject& in,
                         CommanderEquipmentComponent::Slot& slot) {
  slot.item = in["item"].toString().toStdString();
  slot.key = in["key"].toString().toStdString();
  slot.visual = in["visual"].toString().toStdString();
  const auto number = [&in](const char* key, float fallback) {
    return static_cast<float>(in[QLatin1String(key)].toDouble(fallback));
  };
  slot.effect.damage = number("damage", 1.0F);
  slot.effect.reach = number("reach", 0.0F);
  slot.effect.range = number("range", 0.0F);
  slot.effect.speed = number("speed", 1.0F);
  slot.effect.stamina = number("stamina", 1.0F);
  slot.effect.finisher = number("finisher", 0.0F);
  slot.effect.posture = number("posture", 1.0F);
  slot.effect.steadiness = number("steadiness", 1.0F);
  slot.effect.magic = static_cast<WeaponMagic>(
      std::clamp(in["magic"].toInt(0), 0, static_cast<int>(WeaponMagic::Poison)));
  slot.effect.magic_duration = number("magic_duration", 0.0F);
  slot.effect.magic_tick = number("magic_tick", 0.0F);
  slot.effect.magic_power = number("magic_power", 0.0F);
  slot.effect.family = static_cast<CombatAttackFamily>(
      std::clamp(in["family"].toInt(0), 0, static_cast<int>(CombatAttackFamily::Bow)));
}

// A save made before commanders carried named weapons has no such block. The
// component is then left off, and the equipment system hands the commander the
// weapons he is known for the first time it sees him.
void write_commander_equipment(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* equipment =
          entity->registry()->try_get<const CommanderEquipmentComponent>(
              entity->get_id())) {
    QJsonObject out;
    out["melee"] = write_equipment_slot(equipment->melee);
    out["ranged"] = write_equipment_slot(equipment->ranged);
    out["dropped"] = equipment->dropped;
    entity_obj["commander_equipment"] = out;
  }
}

void read_commander_equipment(Entity* entity, const QJsonObject& json) {
  if (!json.contains("commander_equipment")) {
    return;
  }
  const auto in = json["commander_equipment"].toObject();
  auto* equipment =
      entity->registry()->emplace<CommanderEquipmentComponent>(entity->get_id());
  if (equipment == nullptr) {
    return;
  }
  read_equipment_slot(in["melee"].toObject(), equipment->melee);
  read_equipment_slot(in["ranged"].toObject(), equipment->ranged);
  equipment->dropped = in["dropped"].toBool(false);
}

} // namespace

void write_commander(const Entity* entity,
                     QJsonObject& entity_obj,
                     bool replay_checkpoint) {
  write_commander_profile(entity, entity_obj, replay_checkpoint);
  write_rpg_health(entity, entity_obj);
  write_morale(entity, entity_obj);
  write_commander_guard(entity, entity_obj);
  write_commander_equipment(entity, entity_obj);
}

void read_commander(Entity* entity, const QJsonObject& json) {
  read_commander_profile(entity, json);
  read_rpg_health(entity, json);
  read_morale(entity, json);
  read_commander_guard(entity, json);
  read_commander_equipment(entity, json);
}

} // namespace Engine::Core::EntityCodec
