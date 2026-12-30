#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <qglobal.h>
#include <qjsonarray.h>
#include <qjsonobject.h>
#include <qjsonvalue.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "../command/json_u64.h"
#include "../core/component.h"
#include "../core/death_sequence.h"
#include "../core/entity.h"
#include "../systems/nation_id.h"
#include "../units/spawn_type.h"
#include "../units/troop_type.h"
#include "../util/checkpoint_values.h"
#include "component_fields.h"
#include "entity_codec.h"
#include "serialization.h"

namespace Engine::Core::EntityCodec {

namespace {

void spatial_fields(auto archive) {
  component<TransformComponent>(archive, "transform", [](auto field, auto& transform) {
    field("pos_x", transform.position.x, 0.0F);
    field("pos_y", transform.position.y, 0.0F);
    field("pos_z", transform.position.z, 0.0F);
    field("rot_x", transform.rotation.x, 0.0F);
    field("rot_y", transform.rotation.y, 0.0F);
    field("rot_z", transform.rotation.z, 0.0F);
    field("scale_x", transform.scale.x, 0.0F);
    field("scale_y", transform.scale.y, 0.0F);
    field("scale_z", transform.scale.z, 0.0F);
    field("has_desired_yaw", transform.has_desired_yaw, false);
    field("desired_yaw", transform.desired_yaw, 0.0F);
  });

  component<RenderableComponent>(
      archive, "renderable", [](auto field, auto& renderable) {
        if (field.reading || !renderable.renderer_id.empty()) {
          field.text("renderer_id", renderable.renderer_id);
        }
        field("visible", renderable.visible, true);
        if (field.reading || renderable.uniform_owner_id != 0) {
          field("uniform_owner_id", renderable.uniform_owner_id, 0);
        }
        if (field.reading || !renderable.structure_foundation_visible) {
          field("structure_foundation_visible",
                renderable.structure_foundation_visible,
                true);
        }
      });
}

void unit_identity(ComponentWriter archive,
                   FieldWriter field,
                   const UnitComponent& unit) {
  field.json["unit_type"] = Game::Units::spawn_typeToQString(unit.spawn_type);
  field.json["nation_id"] = Game::Systems::nation_id_to_qstring(unit.nation_id);
  field("uses_nation_formation_profile", unit.uses_nation_formation_profile);
  const auto& entity = archive.entity;
  if (const auto* variant =
          entity.registry()->try_get<const ModTroopComponent>(entity.get_id())) {
    field.text("mod_troop_id", variant->id);
  }
}

void unit_identity(ComponentReader archive, FieldReader field, UnitComponent& unit) {
  const auto type = field.json.value("unit_type").toString();
  if (!Game::Units::try_parse_spawn_type(type, unit.spawn_type)) {
    qWarning() << "Unknown spawn type in save file:" << type
               << "- defaulting to Archer";
    unit.spawn_type = Game::Units::SpawnType::Archer;
  }
  const auto variant = field.json.value("mod_troop_id").toString();
  if (!variant.isEmpty()) {
    auto& entity = archive.entity;
    entity.registry()->emplace<ModTroopComponent>(
        entity.get_id(), ModTroopComponent{.id = variant.toStdString()});
  }
  const auto nation = field.json.value("nation_id");
  if (!nation.isUndefined() &&
      !Game::Systems::try_parse_nation_id(nation.toString(), unit.nation_id)) {
    qWarning() << "Unknown nation ID in save file:" << nation.toString()
               << "- using default";
    unit.nation_id = Game::Systems::NationID::RomanRepublic;
  }
  const auto profile = field.json.value("uses_nation_formation_profile");
  unit.uses_nation_formation_profile =
      profile.isUndefined()
          ? Game::Units::spawn_typeToTroopType(unit.spawn_type).has_value()
          : profile.toBool();
}

void unit_fields(auto archive) {
  component<UnitComponent>(archive, "unit", [&](auto field, auto& unit) {
    field("health", unit.health, Defaults::k_unit_default_health);
    field("max_health", unit.max_health, Defaults::k_unit_default_health);
    field("speed", unit.speed, 0.0F);
    field("vision_range", unit.vision_range, Defaults::k_unit_default_vision_range);
    unit_identity(archive, field, unit);
    field("owner_id", unit.owner_id, 0);
    field("render_individuals_per_unit_override",
          unit.render_individuals_per_unit_override,
          0);
    field("squad_strength", unit.squad_strength, 0);
    field("render_rider", unit.render_rider, true);
    if (field.reading || unit.building_upgraded) {
      field("building_upgraded", unit.building_upgraded, false);
    }
    if (field.reading || unit.battles_survived > 0 || unit.rank > 0) {
      field.bounded("battles_survived", unit.battles_survived, 255);
      field.bounded("rank", unit.rank, 255);
    }
    if (field.reading || unit.combat_xp > 0) {
      field.bounded("combat_xp", unit.combat_xp, UnitComponent::k_veteran_xp);
    }
  });
}

void write_player_order_intent(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* intent = entity->get_component<PlayerOrderIntentComponent>()) {
    QJsonObject intent_obj;
    intent_obj["kind"] = static_cast<int>(intent->kind);
    if (intent->destination) {
      intent_obj["destination"] =
          QJsonObject{{"x", static_cast<double>(intent->destination->x)},
                      {"z", static_cast<double>(intent->destination->z)},
                      {"shared", intent->destination->shared}};
    }
    entity_obj["player_order_intent"] = intent_obj;
  }
}

void read_player_order_intent(Entity* entity, const QJsonObject& json) {
  if (json.contains("player_order_intent")) {
    const auto intent_obj = json["player_order_intent"].toObject();
    auto* intent = entity->add_component<PlayerOrderIntentComponent>();
    intent->kind = static_cast<PlayerOrderIntentKind>(
        intent_obj["kind"].toInt(static_cast<int>(PlayerOrderIntentKind::None)));
    if (intent_obj.contains("destination")) {
      const auto destination = intent_obj["destination"].toObject();
      intent->destination = {.x = static_cast<float>(destination["x"].toDouble()),
                             .z = static_cast<float>(destination["z"].toDouble()),
                             .shared = destination["shared"].toBool()};
    }
  }
}

void write_patrol(const Entity* entity, QJsonObject& entity_obj) {
  if (const auto* patrol = entity->get_component<PatrolComponent>()) {
    QJsonObject patrol_obj;
    patrol_obj["current_waypoint"] = static_cast<int>(patrol->current_waypoint);
    patrol_obj["patrolling"] = patrol->patrolling;

    QJsonArray waypoints_array;
    for (const auto& waypoint : patrol->waypoints) {
      QJsonObject waypoint_obj;
      waypoint_obj["x"] = waypoint.first;
      waypoint_obj["y"] = waypoint.second;
      waypoints_array.append(waypoint_obj);
    }
    patrol_obj["waypoints"] = waypoints_array;
    entity_obj["patrol"] = patrol_obj;
  }
}

void read_patrol(Entity* entity, const QJsonObject& json) {
  if (json.contains("patrol")) {
    const auto patrol_obj = json["patrol"].toObject();
    auto* patrol = entity->add_component<PatrolComponent>();
    patrol->current_waypoint =
        static_cast<size_t>(std::max(0, patrol_obj["current_waypoint"].toInt()));
    patrol->patrolling = patrol_obj["patrolling"].toBool(false);

    patrol->waypoints.clear();
    const auto waypoints_array = patrol_obj["waypoints"].toArray();
    patrol->waypoints.reserve(waypoints_array.size());
    for (const auto value : waypoints_array) {
      const auto waypoint_obj = value.toObject();
      patrol->waypoints.emplace_back(static_cast<float>(waypoint_obj["x"].toDouble()),
                                     static_cast<float>(waypoint_obj["y"].toDouble()));
    }
  }
}

void write_queued_moves(const Entity* entity, QJsonObject& entity_obj) {
  auto const* registry = entity->registry();
  auto const* queued = registry != nullptr
                           ? registry->try_get<QueuedMovesComponent>(entity->get_id())
                           : nullptr;
  if (queued == nullptr || queued->legs.empty()) {
    return;
  }
  QJsonArray legs;
  for (const auto& leg : queued->legs) {
    QJsonObject leg_obj;
    leg_obj["x"] = leg.x;
    leg_obj["y"] = leg.y;
    leg_obj["z"] = leg.z;
    if (leg.attack_move) {
      leg_obj["attack_move"] = true;
    }
    if (leg.shared) {
      leg_obj["shared"] = true;
    }
    legs.append(leg_obj);
  }
  entity_obj["queued_moves"] = legs;
}

void read_queued_moves(Entity* entity, const QJsonObject& json) {
  if (!json.contains("queued_moves")) {
    return;
  }
  auto* registry = entity->registry();
  if (registry == nullptr) {
    return;
  }
  auto* queued = registry->try_get<QueuedMovesComponent>(entity->get_id());
  if (queued == nullptr) {
    queued = registry->emplace<QueuedMovesComponent>(entity->get_id());
  }
  if (queued == nullptr) {
    return;
  }
  queued->legs.clear();
  for (const auto value : json["queued_moves"].toArray()) {
    if (queued->legs.size() >= QueuedMovesComponent::k_max_legs) {
      break;
    }
    const auto leg_obj = value.toObject();
    queued->legs.push_back({.x = static_cast<float>(leg_obj["x"].toDouble()),
                            .y = static_cast<float>(leg_obj["y"].toDouble()),
                            .z = static_cast<float>(leg_obj["z"].toDouble()),
                            .attack_move = leg_obj["attack_move"].toBool(false),
                            .shared = leg_obj["shared"].toBool(false)});
  }
}

void write_ai_controlled(const Entity* entity,
                         QJsonObject& entity_obj,
                         bool replay_checkpoint) {
  if (const auto* ai = entity->get_component<AIControlledComponent>()) {
    if (!replay_checkpoint) {
      entity_obj["aiControlled"] = true;
      return;
    }
    entity_obj["aiControlled"] = QJsonObject{{"leash_x", ai->leash_x},
                                             {"leash_z", ai->leash_z},
                                             {"leash_half_x", ai->leash_half_x},
                                             {"leash_half_z", ai->leash_half_z},
                                             {"sallying", ai->sallying}};
  }
}

void read_ai_controlled(Entity* entity, const QJsonObject& json) {
  const auto value = json.value("aiControlled");
  if (value.isObject() || value.toBool()) {
    auto* ai = entity->add_component<AIControlledComponent>();
    const auto saved = value.toObject();
    ai->leash_x = static_cast<float>(saved.value("leash_x").toDouble());
    ai->leash_z = static_cast<float>(saved.value("leash_z").toDouble());
    ai->leash_half_x = static_cast<float>(saved.value("leash_half_x").toDouble());
    ai->leash_half_z = static_cast<float>(saved.value("leash_half_z").toDouble());
    ai->sallying = saved.value("sallying").toBool();
  }
}

void layout_fields(auto archive) {
  component<FormationModeComponent>(
      archive, "formation_mode", [](auto field, auto& formation) {
        field("active", formation.active, false);
      });

  component<UnitLayoutStateComponent>(
      archive, "unit_layout_state", [](auto field, auto& layout) {
        field("state", layout.state, 0);
        field("phase", layout.phase, 1);
        field("transition_progress", layout.transition_progress, 1.0F);
        field("transition_seconds", layout.transition_seconds, 0.0F);
        field("layout_id", layout.layout_id, 0xFFFF);
        field("requested_layout_id", layout.requested_layout_id, 0xFFFF);
        field("previous_layout_id", layout.previous_layout_id, 0xFFFF);
      });

  component<StaminaComponent>(archive, "stamina", [](auto field, auto& stamina) {
    field("stamina", stamina.stamina, StaminaComponent::k_default_max_stamina);
    field("max_stamina", stamina.max_stamina, StaminaComponent::k_default_max_stamina);
    field("regen_rate", stamina.regen_rate, StaminaComponent::k_default_regen_rate);
    field("depletion_rate",
          stamina.depletion_rate,
          StaminaComponent::k_default_depletion_rate);
    field("is_running", stamina.is_running, false);
    field("run_requested", stamina.run_requested, false);
    field("winded", stamina.winded, false);
  });
}

void write_wading(const Entity* entity, QJsonObject& entity_obj) {
  auto const* registry = entity->registry();
  auto const* wading = registry != nullptr
                           ? registry->try_get<WadingComponent>(entity->get_id())
                           : nullptr;
  if (wading == nullptr || wading->chill <= 0.0F) {
    return;
  }
  QJsonObject wading_obj;
  wading_obj["chill"] = static_cast<double>(wading->chill);
  wading_obj["cold"] = static_cast<double>(wading->cold);
  entity_obj["wading"] = wading_obj;
}

void read_wading(Entity* entity, const QJsonObject& json) {
  if (!json.contains("wading")) {
    return;
  }
  const auto wading_obj = json["wading"].toObject();
  auto* wading = entity->add_component<WadingComponent>();
  if (wading == nullptr) {
    return;
  }
  wading->chill =
      std::clamp(static_cast<float>(wading_obj["chill"].toDouble(0.0)), 0.0F, 1.0F);
  wading->cold =
      std::clamp(static_cast<float>(wading_obj["cold"].toDouble(0.0)), 0.0F, 1.0F);
}

void context_fields(auto archive) {
  component<PersonalFoeComponent>(archive, "personal_foe", [](auto field, auto& foe) {
    field.integer_id("quarry", foe.quarry);
    field.text("name", foe.name);
  });

  component<TerrainContextComponent>(
      archive, "terrain_context", [](auto field, auto& terrain_context) {
        field("is_on_bridge", terrain_context.is_on_bridge, false);
        field("is_at_hill_entrance", terrain_context.is_at_hill_entrance, false);
        field("audio_cooldown", terrain_context.audio_cooldown, 0.0F);
      });
}

template <typename Facts>
auto movement_progress_fields(Facts& facts) {
  auto& p = facts.progress;
  auto& stall = p.stall;
  auto& t = facts.traversal;
  return std::tie(facts.motor.blocked,
                  facts.motor.has_contact,
                  facts.motor.contact_nx,
                  facts.motor.contact_nz,
                  facts.last_accepted_speed,
                  p.state,
                  p.state_seconds,
                  p.order_seconds,
                  p.tracked_order,
                  p.remaining_arclength,
                  p.route_advance,
                  p.lateral_route_error,
                  p.stalled_seconds,
                  p.blocked_steps,
                  p.repath_count,
                  p.repath_reason,
                  p.arrived_short,
                  p.short_route_replans,
                  p.holding_seconds,
                  p.off_ground.seconds,
                  p.off_ground.seen_x,
                  p.off_ground.seen_z,
                  p.off_ground.sealed_in,
                  stall.objective_valid,
                  stall.objective_x,
                  stall.objective_z,
                  stall.rung,
                  stall.stuck_x,
                  stall.stuck_z,
                  stall.recovery_attempts,
                  stall.abandon_count,
                  t.mode,
                  t.target_mode,
                  t.portal_id,
                  t.normal_files,
                  t.current_files,
                  t.target_files,
                  t.corridor_half_width,
                  t.desired_half_width,
                  t.soldier_body_radius,
                  t.file_spacing,
                  t.lateral_scale,
                  t.transition_progress,
                  t.mode_dwell_seconds,
                  t.about_faced,
                  facts.steering.contact_push_x,
                  facts.steering.contact_push_z);
}

void write_movement_progress(const Entity* entity, QJsonObject& json) {
  if (const auto* facts =
          entity->registry()->try_get<const MovementFactsComponent>(entity->get_id())) {
    json["movement_progress"] =
        Game::CheckpointValues::write_tuple(movement_progress_fields(*facts));
  }
}

void read_movement_progress(Entity* entity, const QJsonObject& json) {
  MovementFactsComponent facts;
  if (Game::CheckpointValues::read_tuple(json.value("movement_progress").toArray(),
                                         movement_progress_fields(facts))) {
    entity->registry()->emplace<MovementFactsComponent>(entity->get_id(),
                                                        std::move(facts));
  }
}

} // namespace

void write_core(const Entity* entity, QJsonObject& entity_obj, bool replay_checkpoint) {
  const ComponentWriter archive{*entity, entity_obj};
  spatial_fields(archive);
  unit_fields(archive);
  write_player_order_intent(entity, entity_obj);
  write_patrol(entity, entity_obj);
  write_queued_moves(entity, entity_obj);
  write_ai_controlled(entity, entity_obj, replay_checkpoint);
  layout_fields(archive);
  write_wading(entity, entity_obj);
  context_fields(archive);
  if (replay_checkpoint) {
    write_movement_progress(entity, entity_obj);
  }
}

void read_core(Entity* entity, const QJsonObject& json) {
  const ComponentReader archive{*entity, json};
  spatial_fields(archive);
  unit_fields(archive);
  read_player_order_intent(entity, json);
  read_patrol(entity, json);
  read_queued_moves(entity, json);
  read_ai_controlled(entity, json);
  layout_fields(archive);
  read_wading(entity, json);
  context_fields(archive);
  read_movement_progress(entity, json);
}

} // namespace Engine::Core::EntityCodec

namespace Engine::Core {

void Serialization::write_movement(const Entity* entity, QJsonObject& entity_obj) {
  using Game::CheckpointValues::write;
  const auto* movement = entity->get_component<MovementComponent>();
  if (movement == nullptr) {
    return;
  }
  QJsonArray corners;
  for (const auto& corner : movement->route.corners()) {
    corners.append(write(corner.at.x, corner.at.z));
  }
  QJsonObject json{
      {"road",
       QJsonObject{{"corners", corners},
                   {"travelled", movement->route.travelled()},
                   {"breaks_out", movement->route.is_breaking_out()}}},
      {"vx", movement->vx},
      {"vz", movement->vz},
      {"travelled", movement->travelled},
      {"navigation_clearance", movement->navigation_clearance},
      {"precise_arrival", movement->precise_arrival},
      {"issuer_retargets", movement->issuer_retargets},
      {"following_formation_slot", movement->following_formation_slot},
      {"declared_group_pace", movement->declared_group_pace},
      {"structure_approach_target_id",
       Game::Command::u64_to_json(movement->structure_approach_target_id)},
      {"order_sequence", Game::Command::u64_to_json(movement->order_sequence)}};
  if (const auto& sent_to = movement->sent_to) {
    json["sent_to"] = write(sent_to->x, sent_to->z);
  }
  entity_obj["movement"] = json;
}

namespace {

// A road is laid again as it was, corner by corner. One without two ends is none.
auto read_road(const QJsonObject& json) -> Route {
  using Game::CheckpointValues::read;
  std::vector<PlanarPoint> corners;
  for (const auto value : json["corners"].toArray()) {
    auto& corner = corners.emplace_back();
    if (!read(value, corner.x, corner.z)) {
      return {};
    }
  }
  Route road;
  if (corners.size() < 2U) {
    return road;
  }
  road.lay(corners[0],
           corners[1],
           json["breaks_out"].toBool() ? Route::FirstLeg::BreaksOut
                                       : Route::FirstLeg::Open);
  for (std::size_t next = 2; next < corners.size(); ++next) {
    road.go_on_to(corners[next]);
  }
  road.advance_to(static_cast<float>(json["travelled"].toDouble()));
  return road;
}

} // namespace

void Serialization::read_movement(Entity* entity, const QJsonObject& json) {
  if (!json.contains("movement")) {
    return;
  }
  const auto movement_obj = json["movement"].toObject();
  const auto number = [&movement_obj](const char* key, double otherwise = 0.0) {
    return static_cast<float>(
        movement_obj.value(QLatin1String(key)).toDouble(otherwise));
  };
  const auto id_field = [&movement_obj](const char* key) {
    return Game::Command::u64_from_json(movement_obj.value(QLatin1String(key)))
        .value_or(0);
  };
  auto* movement = entity->add_component<MovementComponent>();
  movement->route = read_road(movement_obj["road"].toObject());
  PlanarPoint sent_to;
  if (Game::CheckpointValues::read(
          movement_obj.value("sent_to"), sent_to.x, sent_to.z)) {
    movement->sent_to = sent_to;
  }
  movement->vx = number("vx");
  movement->vz = number("vz");
  movement->travelled = number("travelled");
  movement->set_navigation_clearance(number("navigation_clearance", 0.5));
  // The spawn type, not the save, says who may walk into a wood.
  const auto* unit = entity->registry()->try_get<const UnitComponent>(entity->get_id());
  movement->can_enter_forest =
      unit == nullptr || Game::Units::can_enter_forest(unit->spawn_type);
  movement->precise_arrival = movement_obj["precise_arrival"].toBool();
  movement->issuer_retargets = movement_obj["issuer_retargets"].toBool();
  movement->following_formation_slot =
      movement_obj["following_formation_slot"].toBool();
  movement->declared_group_pace = number("declared_group_pace");
  movement->structure_approach_target_id = id_field("structure_approach_target_id");
  movement->order_sequence = id_field("order_sequence");
}

} // namespace Engine::Core
