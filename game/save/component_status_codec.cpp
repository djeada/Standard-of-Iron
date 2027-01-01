#include "../core/commander_ride.h"
#include "../core/component.h"
#include "../core/vessel.h"
#include "component_fields.h"
#include "entity_codec.h"

namespace Engine::Core::EntityCodec {
namespace {

// Early saves nested the panic timer in elephant. Restore only one timer,
// preferring the separate record when both are present.
void elephant_panic(ComponentReader archive) {
  const auto panic = archive.json.value("elephant_panic");
  const auto elephant = archive.json.value("elephant").toObject();
  if (panic.isUndefined() && !elephant.value("is_panicked").toBool()) {
    return;
  }
  const auto duration = panic.isUndefined() ? elephant.value("panic_duration")
                                            : panic.toObject().value("duration");
  auto* state = get_or_add_component<ElephantPanicComponent>(archive.entity);
  if (state != nullptr) {
    state->duration = static_cast<float>(duration.toDouble());
  }
}

void elephant_panic(ComponentWriter archive) {
  component<ElephantPanicComponent>(
      archive, "elephant_panic", [](auto field, auto& panic) {
        field("duration", panic.duration);
      });
}

void write_elephant_stomp_impacts(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* stomp_impact =
          entity->get_component<ElephantStompImpactComponent>()) {
    QJsonArray impacts_array;
    for (const auto& impact : stomp_impact->impacts) {
      QJsonObject impact_obj;
      impact_obj["x"] = static_cast<double>(impact.x);
      impact_obj["z"] = static_cast<double>(impact.z);
      impact_obj["time"] = static_cast<double>(impact.time);
      impacts_array.append(impact_obj);
    }
    entity_obj["elephant_stomp_impacts"] = impacts_array;
  }
}

void read_elephant_stomp_impacts(Entity* entity, const QJsonObject& json) {
  if (json.contains("elephant_stomp_impacts")) {
    const auto impacts_array = json["elephant_stomp_impacts"].toArray();
    auto* stomp_impact = entity->add_component<ElephantStompImpactComponent>();
    stomp_impact->impacts.clear();
    stomp_impact->impacts.reserve(impacts_array.size());
    for (const auto value : impacts_array) {
      const auto impact_obj = value.toObject();
      ElephantStompImpactComponent::ImpactRecord impact{};
      impact.x = static_cast<float>(impact_obj["x"].toDouble(0.0));
      impact.z = static_cast<float>(impact_obj["z"].toDouble(0.0));
      impact.time = static_cast<float>(impact_obj["time"].toDouble(0.0));
      stomp_impact->impacts.push_back(impact);
    }
  }
}

void write_saddle_horse(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* horse =
          entity->registry()->try_get<const SaddleHorseComponent>(entity->get_id())) {
    entity_obj["saddle_horse"] =
        QJsonObject{{"nation", Game::Systems::nation_id_to_qstring(horse->nation)},
                    {"health", horse->health},
                    {"pace", static_cast<double>(horse->pace)}};
  }
}

void read_saddle_horse(Entity* entity, const QJsonObject& json) {
  if (!json.contains("saddle_horse")) {
    return;
  }
  const auto in = json["saddle_horse"].toObject();
  SaddleHorseComponent horse;
  Game::Systems::try_parse_nation_id(in["nation"].toString(), horse.nation);
  horse.health = in["health"].toInt(horse.health);
  horse.pace = static_cast<float>(in["pace"].toDouble());
  entity->registry()->emplace<SaddleHorseComponent>(entity->get_id(), horse);
}

void write_vessel(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* vessel =
          entity->registry()->try_get<const VesselComponent>(entity->get_id())) {
    entity_obj["vessel"] =
        QJsonObject{{"kind", static_cast<int>(vessel->kind)},
                    {"nation", Game::Systems::nation_id_to_qstring(vessel->nation)},
                    {"owner_id", vessel->owner_id},
                    {"moored", vessel->moored},
                    {"pace", static_cast<double>(vessel->pace)},
                    {"rowed", static_cast<double>(vessel->rowed)},
                    {"effort", static_cast<double>(vessel->effort)}};
  }
}

void read_vessel(Entity* entity, const QJsonObject& json) {
  using Game::Visuals::Vessels::k_kinds;
  if (!json.contains("vessel")) {
    return;
  }
  const auto in = json["vessel"].toObject();
  VesselComponent vessel;
  const auto kind = static_cast<std::size_t>(in["kind"].toInt());
  vessel.kind = kind < k_kinds.size() ? k_kinds[kind] : vessel.kind;
  Game::Systems::try_parse_nation_id(in["nation"].toString(), vessel.nation);
  vessel.owner_id = in["owner_id"].toInt();
  vessel.moored = in["moored"].toBool(true);
  vessel.pace = static_cast<float>(in["pace"].toDouble());
  vessel.rowed = static_cast<float>(in["rowed"].toDouble());
  vessel.effort = static_cast<float>(in["effort"].toDouble());
  entity->registry()->emplace<VesselComponent>(entity->get_id(), vessel);
}

void duration_fields(auto field, auto& effect) {
  field("duration", effect.duration);
  field("remaining_duration", effect.remaining_duration);
}

void damage_fields(auto field, auto& effect) {
  duration_fields(field, effect);
  field("tick_interval", effect.tick_interval);
  field("tick_accumulator", effect.tick_accumulator);
  field("damage_per_tick", effect.damage_per_tick);
  field.legacy_id("attacker_id", effect.attacker_id);
}

template <typename Archive>
void status_fields(Archive archive) {
  component<UndeadComponent>(archive, "undead", [](auto field, auto& undead) {
    field("morale_immune", undead.morale_immune);
    field("fire_damage_multiplier", undead.fire_damage_multiplier);
    field("priest_damage_multiplier", undead.priest_damage_multiplier);
    field("cavalry_charge_damage_multiplier", undead.cavalry_charge_damage_multiplier);
    field("counts_for_economy", undead.counts_for_economy);
    if (field.reading || undead.warden_phase != 0) {
      field.bounded("warden_phase", undead.warden_phase, 3);
    }
    if (field.reading || undead.raised_by_priest) {
      field("raised_by_priest", undead.raised_by_priest, false);
    }
    if (field.reading || undead.next_raising_at > 0.0F) {
      field("next_raising_at", undead.next_raising_at, 0.0F);
    }
    if (field.reading || undead.raising_target != NULL_ENTITY) {
      field.integer_id("raising_target", undead.raising_target);
    }
    if (field.reading || undead.bridge_rush.waiting) {
      field("waiting_for_bridge", undead.bridge_rush.waiting, false);
    }
    if (field.reading || undead.bridge_rush.remaining > 0.0F) {
      field("bridge_rush_remaining", undead.bridge_rush.remaining, 0.0F);
    }
  });

  component<CursedStatusComponent>(
      archive, "cursed_status", [](auto field, auto& curse) {
        duration_fields(field, curse);
        field("morale_penalty_per_hit", curse.morale_penalty_per_hit);
        field("stacks", curse.stacks);
      });

  component<BurningStatusComponent>(
      archive, "burning_status", [](auto field, auto& burn) {
        damage_fields(field, burn);
        field("ignition_elapsed", burn.ignition_elapsed);
        field("fire_bonus_multiplier", burn.fire_bonus_multiplier);
        if (decltype(field)::reading || burn.fire_owner_id != 0) {
          field("fire_owner_id", burn.fire_owner_id, 0);
        }
      });

  component<PoisonedStatusComponent>(
      archive, "poisoned_status", [](auto field, auto& poison) {
        damage_fields(field, poison);
      });

  component<ChilledStatusComponent>(
      archive, "chilled_status", [](auto field, auto& chill) {
        duration_fields(field, chill);
        field("slow", chill.slow);
        if (decltype(field)::reading || chill.snared) {
          field("snared", chill.snared, false);
        }
      });

  component<ElephantComponent>(archive, "elephant", [](auto field, auto& elephant) {
    field("charge_state", elephant.charge_state, ElephantComponent::ChargeState::Idle);
    field("charge_speed_multiplier", elephant.charge_speed_multiplier, 1.8F);
    field("charge_duration", elephant.charge_duration, 0.0F);
    field("charge_cooldown", elephant.charge_cooldown, 0.0F);
    field("trample_radius", elephant.trample_radius, 2.5F);
    field("trample_damage", elephant.trample_damage, 40);
    field("trample_damage_accumulator", elephant.trample_damage_accumulator, 0.0F);
  });

  elephant_panic(archive);
  if constexpr (std::is_same_v<Archive, ComponentReader>) {
    read_elephant_stomp_impacts(&archive.entity, archive.json);
  } else {
    write_elephant_stomp_impacts(&archive.entity, archive.json);
  }

  component<WildlifeComponent>(archive, "wildlife", [](auto field, auto& wildlife) {
    if constexpr (decltype(field)::reading) {
      auto species = Game::Wildlife::Species::Sheep;
      auto behavior = Game::Wildlife::Behavior::Graze;
      const auto species_key = field.json.value("species").toString().toStdString();
      const auto behavior_key = field.json.value("behavior").toString().toStdString();
      if (Game::Wildlife::try_parse_species(species_key, species)) {
        wildlife.species = species;
      }
      if (Game::Wildlife::try_parse_behavior(behavior_key, behavior)) {
        wildlife.behavior = behavior;
      }
    } else {
      field.json["species"] =
          QString::fromUtf8(Game::Wildlife::species_name(wildlife.species).data());
      field.json["behavior"] =
          QString::fromUtf8(Game::Wildlife::behavior_name(wildlife.behavior).data());
    }
    field("group_id", wildlife.group_id, 0);
    field("home_x", wildlife.home_x, 0.0F);
    field("home_z", wildlife.home_z, 0.0F);
    field("roam_radius", wildlife.roam_radius, 14.0F);
    field("anchor_assigned", wildlife.anchor_assigned, false);
    field("target_x", wildlife.target_x, 0.0F);
    field("target_z", wildlife.target_z, 0.0F);
    field("think_cooldown", wildlife.think_cooldown, 0.0F);
    field("state_timer", wildlife.state_timer, 0.0F);
    field("alarm_timer", wildlife.alarm_timer, 0.0F);
    field("hostile_timer", wildlife.hostile_timer, 0.0F);
    field("bite_timer", wildlife.bite_timer, 0.0F);
    field.legacy_id("bite_target_id", wildlife.bite_target_id);
    field("bite_impact_pending", wildlife.bite_impact_pending, false);
    field.legacy_id("focus_id", wildlife.focus_id);
    field.legacy_id("aggressor_id", wildlife.aggressor_id);
    field.legacy_id("rng_state", wildlife.rng_state);
  });

  if constexpr (std::is_same_v<Archive, ComponentReader>) {
    read_saddle_horse(&archive.entity, archive.json);
    read_vessel(&archive.entity, archive.json);
  } else {
    write_saddle_horse(&archive.entity, archive.json);
    write_vessel(&archive.entity, archive.json);
  }
}

} // namespace

void write_status(const Entity* entity, QJsonObject& entity_obj) {
  status_fields(ComponentWriter{*entity, entity_obj});
}

void read_status(Entity* entity, const QJsonObject& json) {
  status_fields(ComponentReader{*entity, json});
}

} // namespace Engine::Core::EntityCodec
