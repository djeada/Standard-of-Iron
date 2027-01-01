#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <vector>

#include "../core/arena_entrant.h"
#include "../core/commander_climb.h"
#include "../core/commander_ride.h"
#include "../core/component.h"
#include "../core/duellist.h"
#include "../core/entity.h"
#include "../core/own_strength.h"
#include "../core/rampager.h"
#include "../core/scrambler.h"
#include "../util/checkpoint_values.h"
#include "component_fields.h"
#include "entity_codec.h"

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

void commander_identity(auto field, auto& commander) {
  if constexpr (decltype(field)::reading) {
    commander.progression.restore(field.json.value("experience").toInt(),
                                  field.json.value("learned_skills").toInt());
  } else if (commander.progression.experience() > 0) {
    field.json["experience"] = commander.progression.experience();
    field.json["learned_skills"] = commander.progression.learned_mask();
  }
  field("posture_max", commander.posture_max);
  field.text("commander_id", commander.commander_id);
  field.text("display_name", commander.display_name);
  field.text("strategic_identity", commander.strategic_identity);
  field.text("passive_aura", commander.passive_aura);
  field.text("bonus_type", commander.bonus_type);
  field.text("bonus_summary", commander.bonus_summary);
  field.text("rally_ability", commander.rally_ability);
  field.text("death_consequence", commander.death_consequence);
  field("bodyguard_count", commander.bodyguard_count);
  field("wounded", commander.wounded);
  field.bounded("wagon_pace", commander.wagon_pace, static_cast<int>(WagonPace::Hurry));
  field("fpv_controlled", commander.fpv_controlled, false);
}

void commander_aura(auto field, auto& commander) {
  field("aura_radius", commander.aura_radius);
  field("aura_morale_bonus", commander.aura_morale_bonus);
  field("aura_bonus_value", commander.aura_bonus_value);
  field("aura_active", commander.aura_active);
  field("aura_ability_active", commander.aura_ability_active, false);
  field("aura_ability_requested", commander.aura_ability_requested, false);
  field("aura_ability_duration", commander.aura_ability_duration);
  field("aura_ability_remaining", commander.aura_ability_remaining, 0.0F);
  field("aura_ability_cooldown", commander.aura_ability_cooldown);
  field("aura_ability_cooldown_remaining",
        commander.aura_ability_cooldown_remaining,
        0.0F);

  // Early saves used the ordinal, current saves use the spawn name.
  auto& type = commander.aura_affinity_spawn_type;
  constexpr auto key = "aura_affinity_spawn_type";
  if constexpr (decltype(field)::reading) {
    const auto affinity = field.json.value(key);
    if (affinity.isString()) {
      Game::Units::try_parse_spawn_type(affinity.toString(), type);
    } else if (affinity.isDouble()) {
      const int ordinal = affinity.toInt(static_cast<int>(type));
      if (ordinal >= 0 && ordinal <= static_cast<int>(Game::Units::SpawnType::Farm)) {
        type = static_cast<Game::Units::SpawnType>(ordinal);
      }
    }
  } else {
    field.json[key] = Game::Units::spawn_typeToQString(type);
  }
}

void commander_rally(auto field, auto& commander) {
  field("rally_range", commander.rally_range);
  field("rally_cooldown", commander.rally_cooldown);
  field("rally_morale_restore", commander.rally_morale_restore);
  field("rally_cooldown_remaining", commander.rally_cooldown_remaining);
  field("rally_feedback_time", commander.rally_feedback_time);
  field("death_shock_radius", commander.death_shock_radius);
  field("death_morale_shock", commander.death_morale_shock);
  field("rally_requested", commander.rally_requested, false);
  field("rally_requires_manual_trigger", commander.rally_requires_manual_trigger, true);
  field("flag_rally_cost", commander.flag_rally_cost);
  field("flag_rally_pending_x", commander.flag_rally_pending_x);
  field("flag_rally_pending_z", commander.flag_rally_pending_z);
  field("flag_rally_animation_timer", commander.flag_rally_animation_timer);
  field("flag_rally_in_progress", commander.flag_rally_in_progress, false);
  field("flag_rally_at_position", commander.flag_rally_at_position, false);
  field("flag_rally_flag_x", commander.flag_rally_flag_x);
  field("flag_rally_flag_z", commander.flag_rally_flag_z);
  field("flag_rally_flag_active", commander.flag_rally_flag_active, false);
  field("flag_rally_issue_commands", commander.flag_rally_issue_commands, false);
}

void equipment_slot(auto field, auto& slot) {
  field.text("item", slot.item);
  field.text("key", slot.key);
  field.text("visual", slot.visual);
  auto& effect = slot.effect;
  field("damage", effect.damage, 1.0F);
  field("reach", effect.reach, 0.0F);
  field("range", effect.range, 0.0F);
  field("speed", effect.speed, 1.0F);
  field("stamina", effect.stamina, 1.0F);
  field("finisher", effect.finisher, 0.0F);
  field("posture", effect.posture, 1.0F);
  field("steadiness", effect.steadiness, 1.0F);
  field.bounded("magic", effect.magic, static_cast<int>(WeaponMagic::Poison));
  field("magic_duration", effect.magic_duration, 0.0F);
  field("magic_tick", effect.magic_tick, 0.0F);
  field("magic_power", effect.magic_power, 0.0F);
  field.bounded("family", effect.family, static_cast<int>(CombatAttackFamily::Bow));
}

template <typename Archive>
void commander_fields(Archive archive, bool replay_checkpoint = false) {
  component<CommanderComponent>(archive, "commander", [&](auto field, auto& commander) {
    commander_identity(field, commander);
    if constexpr (decltype(field)::reading) {
      read_traversal(archive.entity, commander, field.json);
    } else {
      write_traversal(archive.entity, commander, field.json, replay_checkpoint);
    }
    commander_aura(field, commander);
    commander_rally(field, commander);
  });

  component<RpgHealthComponent>(archive, "rpg_health", [](auto field, auto& rpg) {
    field("incoming_damage_scale", rpg.incoming_damage_scale);
    field("armor", rpg.armor);
    if constexpr (decltype(field)::reading) {
      const auto damage = field.json.value("region_damage").toArray();
      const auto count = std::min<qsizetype>(damage.size(), rpg.region_damage.size());
      for (qsizetype i = 0; i < count; ++i) {
        rpg.region_damage[static_cast<std::size_t>(i)] =
            static_cast<float>(damage.at(i).toDouble());
      }
      rpg.active = false;
    } else {
      QJsonArray damage;
      for (const float value : rpg.region_damage) {
        damage.append(static_cast<double>(value));
      }
      field.json["region_damage"] = damage;
    }
  });

  component<MoraleComponent>(archive, "morale", [](auto field, auto& morale) {
    field("morale", morale.morale);
    field("commander_aura_bonus", morale.commander_aura_bonus);
    field("shock_timer", morale.shock_timer);
    field("wavering", morale.wavering);
    field("routing", morale.routing);
  });

  component<CommanderGuardComponent>(
      archive, "commander_guard", [](auto field, auto& commander_guard) {
        field("active", commander_guard.active, false);
        field("frontal_arc_dot", commander_guard.frontal_arc_dot, 0.15F);
        field("damage_multiplier", commander_guard.damage_multiplier, 0.45F);
      });

  component<DuellistComponent>(archive, "duellist", [](auto field, auto& duellist) {
    field.bounded("stance", duellist.stance, static_cast<int>(DuelStance::Triumph));
    field("stance_left", duellist.stance_left);
    field("beat", duellist.beat);
    field("mark_x", duellist.mark_x);
    field("mark_z", duellist.mark_z);
    field("stroke_seen", duellist.stroke_seen);
    field.bounded("answer", duellist.answer, static_cast<int>(DuelAnswer::Leap));
    field("pressed", duellist.pressed);
  });

  component<ArenaEntrantComponent>(
      archive, "arena_entrant", [](auto field, auto& entrant) {
        field("mark_x", entrant.mark_x);
        field("mark_z", entrant.mark_z);
      });

  component<OwnStrengthComponent>(archive, "own_strength", [](auto field, auto& own) {
    field("damage", own.damage);
  });

  component<RampagerComponent>(archive, "rampager", [](auto field, auto& rage) {
    field("blows", rage.blows);
    field("on_the_way_to", rage.on_the_way_to);
    field("x", rage.x);
    field("y", rage.y);
    field("z", rage.z);
  });

  component<ScramblerComponent>(archive, "scrambler", [](auto field, auto& scrambler) {
    field("goal_x", scrambler.goal_x);
    field("goal_z", scrambler.goal_z);
    field("close_enough", scrambler.close_enough);
    field("sent_for", scrambler.sent_for);
    field("height", scrambler.height);
    field("fall_speed", scrambler.fall_speed);
    field("held_up", scrambler.held_up);
    field("detour", scrambler.detour);
    field("detours", scrambler.detours);
  });

  // Omit absent equipment so the equipment system can supply starting weapons.
  component<CommanderEquipmentComponent>(
      archive, "commander_equipment", [](auto field, auto& equipment) {
        field.object("melee",
                     [&](auto slot) { equipment_slot(slot, equipment.melee); });
        field.object("ranged",
                     [&](auto slot) { equipment_slot(slot, equipment.ranged); });
        field("dropped", equipment.dropped, false);
      });
}

} // namespace

void write_commander(const Entity* entity,
                     QJsonObject& entity_obj,
                     bool replay_checkpoint) {
  commander_fields(ComponentWriter{*entity, entity_obj}, replay_checkpoint);
}

void read_commander(Entity* entity, const QJsonObject& json) {
  commander_fields(ComponentReader{*entity, json});
}

} // namespace Engine::Core::EntityCodec
