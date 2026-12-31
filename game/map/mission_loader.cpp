#include "mission_loader.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>

#include <algorithm>
#include <array>
#include <cmath>
#include <ranges>
#include <utility>

#include "../systems/resource_json.h"
#include "commander_message_grammar.h"
#include "game/mods/mod_registry.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "mod_force.h"

namespace Game::Mission {

auto MissionLoader::parse_position(const QJsonObject& obj) -> Position {
  Position pos;
  pos.x = static_cast<float>(obj["x"].toDouble(0.0));
  pos.z = static_cast<float>(obj["z"].toDouble(0.0));
  return pos;
}

auto parse_unit_behavior(const QString& value) -> UnitBehavior {
  const QString lowered = value.trimmed().toLower();
  if (lowered == "guard" || lowered == "defend" || lowered == "defensive") {
    return UnitBehavior::Guard;
  }
  if (lowered == "hold" || lowered == "hold_position") {
    return UnitBehavior::Hold;
  }
  if (lowered == "patrol") {
    return UnitBehavior::Patrol;
  }
  if (lowered == "follow_commander") {
    return UnitBehavior::FollowCommander;
  }
  return UnitBehavior::Strategic;
}

namespace {

auto parse_unit_nation(const QJsonObject& obj, const QString& unit_type) -> QString {
  const QString nation = obj["nation"].toString().trimmed();
  Game::Systems::NationID parsed{};
  if (!nation.isEmpty() && !nation.contains(QLatin1Char('.')) &&
      !Game::Systems::try_parse_nation_id(nation, parsed)) {
    qWarning() << "MissionLoader: unknown nation" << nation << "on" << unit_type
               << "- it will fight under its owner's nation";
  }
  return nation;
}

} // namespace

auto MissionLoader::parse_unit_setup(const QJsonObject& obj) -> UnitSetup {
  UnitSetup unit;
  unit.type = obj["type"].toString();
  unit.count = obj["count"].toInt(1);
  unit.nation = parse_unit_nation(obj, unit.type);
  unit.position = parse_position(obj["position"].toObject());
  unit.behavior = parse_unit_behavior(obj["behavior"].toString());
  unit.guard_radius = static_cast<float>(obj["guard_radius"].toDouble(10.0));
  if (obj.contains("facing")) {
    unit.facing = static_cast<float>(obj["facing"].toDouble(0.0));
  }
  unit.difficulty_scaling = obj["difficulty_scaling"].toBool(true);

  const QJsonArray patrol_waypoints = obj["patrol_waypoints"].toArray();
  for (const auto waypoint_val : patrol_waypoints) {
    unit.patrol_waypoints.push_back(parse_position(waypoint_val.toObject()));
  }
  return unit;
}

auto MissionLoader::parse_building_setup(const QJsonObject& obj) -> BuildingSetup {
  BuildingSetup building;
  building.type = obj["type"].toString();
  building.position = parse_position(obj["position"].toObject());
  building.max_population = obj["max_population"].toInt(100);
  return building;
}

auto MissionLoader::parse_resources(const QJsonObject& obj) -> Resources {
  Resources res;
  Game::Systems::read_resource_overlay(obj).apply_to(res);
  return res;
}

namespace {

void warn_on_authored_commander(const QJsonObject& obj, const QString& force_label) {
  if (obj.contains("commander_troop")) {
    qWarning() << "MissionLoader: ignoring 'commander_troop' on" << force_label
               << "- commanders are authored in the map's spawns[]";
  }
}

auto read_historical_commanders(const QJsonObject& obj) -> QStringList {
  QStringList ids;
  for (const auto value : obj["historical_commanders"].toArray()) {
    const QString id = value.toString().trimmed();
    if (!id.isEmpty()) {
      ids.append(id);
    }
  }
  return ids;
}

} // namespace

auto MissionLoader::parse_player_setup(const QJsonObject& obj) -> PlayerSetup {
  PlayerSetup setup;
  setup.nation = obj["nation"].toString();
  setup.faction = obj["faction"].toString();
  setup.color = obj["color"].toString();
  if (obj.contains("team_id")) {
    setup.team_id = obj["team_id"].toInt();
  }
  warn_on_authored_commander(obj, QStringLiteral("player_setup"));

  const QJsonArray units = obj["starting_units"].toArray();
  for (const auto unit_val : units) {
    setup.starting_units.push_back(parse_unit_setup(unit_val.toObject()));
  }

  const QJsonArray buildings = obj["starting_buildings"].toArray();
  for (const auto building_val : buildings) {
    setup.starting_buildings.push_back(parse_building_setup(building_val.toObject()));
  }

  setup.starting_resources =
      Game::Systems::read_resource_overlay(obj["starting_resources"].toObject());
  setup.historical_commanders = read_historical_commanders(obj);
  for (const auto wave_val : obj["reinforcements"].toArray()) {
    setup.reinforcements.push_back(parse_wave(wave_val.toObject()));
  }

  return setup;
}

auto MissionLoader::parse_ai_personality(const QJsonObject& obj) -> AIPersonality {
  AIPersonality personality;
  personality.aggression = static_cast<float>(obj["aggression"].toDouble(0.5));
  personality.defense = static_cast<float>(obj["defense"].toDouble(0.5));
  personality.harassment = static_cast<float>(obj["harassment"].toDouble(0.5));
  return personality;
}

auto MissionLoader::parse_wave_composition(const QJsonObject& obj) -> WaveComposition {
  WaveComposition comp;
  comp.type = obj["type"].toString();
  comp.count = obj["count"].toInt(1);
  comp.nation = parse_unit_nation(obj, comp.type);
  comp.elite = obj["elite"].toBool(false);
  comp.lone = obj["lone"].toBool(false);
  comp.health = obj["health"].toInt(0);
  comp.damage = obj["damage"].toInt(0);
  comp.title = obj["title"].toString();
  return comp;
}

[[nodiscard]] auto is_a_bout(const Wave& wave) -> bool {
  if (!wave.archetype.isEmpty() || wave.composition.empty()) {
    return false;
  }
  return std::ranges::all_of(wave.composition, [&](const WaveComposition& group) {
    Game::Units::TroopType fighter{};
    if (!Game::Units::try_parse_troop_type(group.type, fighter)) {
      return false;
    }
    return !Game::Units::is_commander_troop(fighter) ||
           (group.count == 1 && &group == &wave.composition.front());
  });
}

auto parse_wave_trigger(const QString& value) -> WaveTriggerMode {
  const QString lowered = value.trimmed().toLower();
  if (lowered == "duel") {
    return WaveTriggerMode::Duel;
  }
  if (lowered == "after_previous_cleared" || lowered == "after_previous" ||
      lowered == "on_cleared" || lowered == "cleared") {
    return WaveTriggerMode::AfterPreviousCleared;
  }
  return WaveTriggerMode::Time;
}

auto MissionLoader::parse_wave(const QJsonObject& obj) -> Wave {
  Wave wave;
  wave.timing = static_cast<float>(obj["timing"].toDouble(0.0));
  wave.entry_point = parse_position(obj["entry_point"].toObject());

  const QJsonArray entry_points = obj["entry_points"].toArray();
  for (const auto point_val : entry_points) {
    wave.entry_points.push_back(parse_position(point_val.toObject()));
  }

  wave.trigger = parse_wave_trigger(obj["trigger"].toString());
  wave.grace_seconds =
      static_cast<float>(obj["grace_seconds"].toDouble(k_default_wave_grace_seconds));
  wave.warning_seconds = static_cast<float>(
      obj["warning_seconds"].toDouble(k_default_wave_warning_seconds));
  if (obj.contains("phase")) {
    wave.phase = obj["phase"].toInt();
  }
  wave.archetype = obj["archetype"].toString().trimmed().toLower();
  wave.label = obj["label"].toString();
  wave.convoy_checkpoint = obj["convoy_checkpoint"].toString().trimmed();
  if (obj.contains("camp")) {
    wave.camp = parse_position(obj["camp"].toObject());
  }
  wave.waits_for_horn = obj["waits_for_horn"].toBool();
  if (obj.contains("on_capture")) {
    wave.capture_site = parse_position(obj["on_capture"].toObject());
  }
  wave.cleared_zone = obj["on_zone_cleared"].toString().trimmed();
  if (obj.contains("clear_reward")) {
    wave.clear_reward = parse_resources(obj["clear_reward"].toObject());
  }

  const QJsonArray composition = obj["composition"].toArray();
  for (const auto comp_val : composition) {
    wave.composition.push_back(parse_wave_composition(comp_val.toObject()));
  }

  return wave;
}

auto MissionLoader::parse_ai_setup(const QJsonObject& obj) -> AISetup {
  AISetup setup;
  setup.id = obj["id"].toString();
  setup.nation = obj["nation"].toString();
  setup.faction = obj["faction"].toString();
  setup.color = obj["color"].toString();
  setup.difficulty = obj["difficulty"].toString();
  setup.difficulty_scaling = obj["difficulty_scaling"].toBool(true);
  warn_on_authored_commander(obj, setup.id);
  setup.historical_commanders = read_historical_commanders(obj);

  if (obj.contains("team_id")) {
    setup.team_id = obj["team_id"].toInt();
  }

  if (obj.contains("strategy")) {
    setup.strategy = obj["strategy"].toString();
  }

  if (obj.contains("posture")) {
    setup.posture = obj["posture"].toString();
  }

  setup.economy = obj["economy"].toBool();

  if (obj.contains("personality")) {
    setup.personality = parse_ai_personality(obj["personality"].toObject());
  }

  if (obj.contains("starting_units")) {
    const QJsonArray units = obj["starting_units"].toArray();
    for (const auto unit_val : units) {
      setup.starting_units.push_back(parse_unit_setup(unit_val.toObject()));
    }
  }

  if (obj.contains("starting_buildings")) {
    const QJsonArray buildings = obj["starting_buildings"].toArray();
    for (const auto building_val : buildings) {
      setup.starting_buildings.push_back(parse_building_setup(building_val.toObject()));
    }
  }

  if (obj.contains("waves")) {
    const QJsonArray waves = obj["waves"].toArray();
    for (const auto wave_val : waves) {
      setup.waves.push_back(parse_wave(wave_val.toObject()));
    }
  }

  return setup;
}

auto MissionLoader::parse_condition(const QJsonObject& obj) -> Condition {
  Condition cond;
  cond.type = obj["type"].toString();
  cond.description = obj["description"].toString();
  cond.protect_original = obj["protect_original"].toBool(false);

  if (obj.contains("duration")) {
    cond.duration = static_cast<float>(obj["duration"].toDouble());
  }

  if (obj.contains("structure_type")) {
    cond.structure_type = obj["structure_type"].toString();
  }

  if (obj.contains("zone_id")) {
    cond.zone_id = obj["zone_id"].toString();
  }

  if (obj.contains("structure_types") && obj["structure_types"].isArray()) {
    const QJsonArray types = obj["structure_types"].toArray();
    for (const auto type_val : types) {
      cond.structure_types.push_back(type_val.toString());
    }
  }

  if (obj.contains("min_count")) {
    cond.min_count = obj["min_count"].toInt();
  }

  if (obj.contains("wave_count")) {
    cond.wave_count = obj["wave_count"].toInt();
  }

  if (obj.contains("resources")) {
    cond.resources = parse_resources(obj["resources"].toObject());
  }

  return cond;
}

auto MissionLoader::parse_stage(const QJsonObject& obj) -> MissionStage {
  MissionStage stage;
  stage.id = obj["id"].toString();
  stage.title = obj["title"].toString();
  stage.description = obj["description"].toString();
  stage.hint = obj["hint"].toString();
  stage.type = obj["type"].toString();

  if (obj.contains("structure_types") && obj["structure_types"].isArray()) {
    const QJsonArray types = obj["structure_types"].toArray();
    for (const auto type_val : types) {
      stage.structure_types.push_back(type_val.toString());
    }
  } else if (obj.contains("structure_type")) {
    stage.structure_types.push_back(obj["structure_type"].toString());
  }

  if (obj.contains("required_count")) {
    stage.required_count = obj["required_count"].toInt();
  }

  if (obj.contains("duration")) {
    stage.duration = static_cast<float>(obj["duration"].toDouble());
  }

  if (obj.contains("wave_count")) {
    stage.wave_count = obj["wave_count"].toInt();
  }

  if (obj.contains("zone_id")) {
    stage.zone_id = obj["zone_id"].toString();
  }

  if (obj.contains("resources")) {
    stage.resources = parse_resources(obj["resources"].toObject());
  }

  if (obj.contains("target")) {
    stage.target = parse_position(obj["target"].toObject());
  }

  if (obj.contains("target_radius")) {
    stage.target_radius = static_cast<float>(obj["target_radius"].toDouble());
  }

  return stage;
}

auto MissionLoader::parse_event_trigger(const QJsonObject& obj) -> EventTrigger {
  EventTrigger trigger;
  trigger.type = obj["type"].toString();

  if (obj.contains("time")) {
    trigger.time = static_cast<float>(obj["time"].toDouble());
  }

  return trigger;
}

auto MissionLoader::parse_event_action(const QJsonObject& obj) -> EventAction {
  EventAction action;
  action.type = obj["type"].toString();

  if (obj.contains("text")) {
    action.text = obj["text"].toString();
  }
  if (obj.contains("trap")) {
    action.trap = obj["trap"].toString().trimmed();
  }

  return action;
}

auto MissionLoader::parse_game_event(const QJsonObject& obj) -> GameEvent {
  GameEvent event;
  event.trigger = parse_event_trigger(obj["trigger"].toObject());

  const QJsonArray actions = obj["actions"].toArray();
  for (const auto action_val : actions) {
    event.actions.push_back(parse_event_action(action_val.toObject()));
  }

  return event;
}

auto MissionLoader::parse_commander_message(const QJsonObject& obj)
    -> CommanderMessage {
  return Game::Mission::parse_commander_message(obj);
}

namespace {

auto resolve_mission_relative_path(const QString& map_path,
                                   const QString& mission_path) -> QString {
  if (map_path.isEmpty() || map_path.startsWith(QLatin1String(":/"))) {
    return map_path;
  }
  const QFileInfo declared(map_path);
  if (declared.isAbsolute() || declared.exists()) {
    return map_path;
  }
  const QFileInfo beside(QFileInfo(mission_path).absoluteDir(), map_path);
  if (beside.exists()) {
    return beside.absoluteFilePath();
  }
  return map_path;
}

} // namespace

auto MissionLoader::parse_errand(const QJsonObject& authored, QString* error_msg)
    -> std::optional<ErrandDefinition> {
  const auto words = [&authored](const char* key) {
    return authored[QLatin1String(key)].toString().trimmed();
  };
  ErrandDefinition errand{
      .id = words("id"),
      .name = words("name"),
      .brief = words("brief"),
      .started = words("started"),
      .late = words("late"),
      .done = words("done"),
      .height = static_cast<float>(authored["height"].toDouble()),
      .seconds = static_cast<float>(authored["seconds"].toDouble()),
      .thief = authored["thief"].toBool(),
      .gold = authored["gold"].toInt(),
      .weapon = words("weapon"),
  };
  for (const auto point : authored["route"].toArray()) {
    errand.route.push_back(parse_position(point.toObject()));
  }
  const bool described = !errand.id.isEmpty() && !errand.name.isEmpty() &&
                         !errand.brief.isEmpty() && !errand.done.isEmpty();
  const bool timed =
      errand.seconds > 0.0F && !errand.started.isEmpty() && !errand.late.isEmpty();
  const bool find = !errand.weapon.isEmpty() && errand.route.size() == 1;
  const bool run =
      errand.weapon.isEmpty() && errand.route.size() > 1 && timed && errand.gold > 0;
  if (described && (find || run)) {
    return errand;
  }
  if (error_msg != nullptr) {
    *error_msg = QStringLiteral("Invalid errand '%1': give it words, and "
                                "either a weapon and its place, or a route, a time "
                                "limit and gold")
                     .arg(errand.id);
  }
  return std::nullopt;
}

auto MissionLoader::parse_haunting(const QJsonObject& authored, QString* error_msg)
    -> std::optional<HauntingDefinition> {
  const auto words = [&authored](const char* key) {
    return authored[QLatin1String(key)].toString().trimmed();
  };
  const auto number = [&authored](const char* key) {
    return static_cast<float>(authored[QLatin1String(key)].toDouble());
  };
  HauntingDefinition haunting{
      .caller = words("caller"),
      .risen = words("risen"),
      .nation = words("nation"),
      .owner_id = authored["owner_id"].toInt(),
      .health = authored["health"].toInt(),
      .blow = authored["blow"].toInt(),
      .first_visit = number("first_visit"),
      .returns_after = number("returns_after"),
      .call_every = number("call_every"),
      .reach_seconds = number("reach_seconds"),
      .gold = authored["gold"].toInt(),
      .name = words("name"),
      .brief = words("brief"),
      .arrives = words("arrives"),
      .leaves = words("leaves"),
      .ends = words("ends"),
      .call_name = words("call_name"),
      .called = words("called"),
      .laid_to_rest = words("laid_to_rest"),
      .answers = words("answers"),
  };
  for (const auto share : authored["leaves_at"].toArray()) {
    haunting.leaves_at.push_back(static_cast<float>(share.toDouble()));
  }
  const auto falling = [&haunting] {
    float last = 1.0F;
    return std::ranges::all_of(haunting.leaves_at, [&last](float share) {
      const bool lower = share > 0.0F && share < last;
      last = share;
      return lower;
    });
  };
  const auto troop = [](const QString& name) {
    Game::Units::SpawnType type{};
    return Game::Units::try_parse_spawn_type(name, type) &&
           Game::Units::is_troop_spawn(type);
  };
  const bool walks = troop(haunting.caller) && troop(haunting.risen) &&
                     haunting.owner_id > 0 && haunting.health > 0 &&
                     haunting.blow > 0 && falling();
  const bool timed = haunting.first_visit > 0.0F && haunting.returns_after > 0.0F &&
                     haunting.call_every > haunting.reach_seconds &&
                     haunting.reach_seconds > 0.0F;
  const bool described =
      std::ranges::none_of(std::array{&haunting.name,
                                      &haunting.brief,
                                      &haunting.arrives,
                                      &haunting.leaves,
                                      &haunting.ends,
                                      &haunting.call_name,
                                      &haunting.called,
                                      &haunting.laid_to_rest,
                                      &haunting.answers},
                           [](const QString* text) { return text->isEmpty(); });
  if (walks && timed && described) {
    return haunting;
  }
  if (error_msg != nullptr) {
    *error_msg = QStringLiteral("Invalid haunting: give it a troop, an owner, health, "
                                "falling shares to leave at, times and words");
  }
  return std::nullopt;
}

auto MissionLoader::parse_convoy(const QJsonObject& authored,
                                 const MissionDefinition& mission,
                                 QString* error_msg)
    -> std::optional<ConvoyDefinition> {
  ConvoyDefinition convoy;
  convoy.delivery_report = authored["delivery_report"].toString().trimmed();
  convoy.speed = static_cast<float>(authored["speed"].toDouble(convoy.speed));
  convoy.wagon_spacing =
      static_cast<float>(authored["wagon_spacing"].toDouble(convoy.wagon_spacing));
  convoy.wagon_health = authored["wagon_health"].toInt(convoy.wagon_health);
  convoy.signal_seconds =
      static_cast<float>(authored["signal_seconds"].toDouble(convoy.signal_seconds));
  const auto invalid =
      [error_msg](const QString& message) -> std::optional<ConvoyDefinition> {
    if (error_msg != nullptr) {
      *error_msg = QStringLiteral("Invalid convoy: %1").arg(message);
    }
    return std::nullopt;
  };
  if (authored.contains("signal_seconds") && !authored["signal_seconds"].isDouble()) {
    return invalid(QStringLiteral("signal_seconds must be a positive number"));
  }
  QSet<QString> wagon_names;
  for (const auto value : authored["wagons"].toArray()) {
    const auto entry = value.toObject();
    const QString name =
        (value.isString() ? value.toString() : entry["name"].toString()).trimmed();
    if (name.isEmpty() || wagon_names.contains(name)) {
      return invalid(QStringLiteral("wagons need unique names"));
    }
    wagon_names.insert(name);
    const QString cargo = entry["cargo"].toString().trimmed();
    if ((entry.contains("cargo") && !entry["cargo"].isString()) ||
        (!cargo.isEmpty() && cargo != "grain" && cargo != "medicine" &&
         cargo != "tools")) {
      return invalid(QStringLiteral("unknown wagon cargo"));
    }
    const auto repair = static_cast<float>(entry["repair_fraction"].toDouble());
    if ((entry.contains("repair_fraction") && !entry["repair_fraction"].isDouble()) ||
        !std::isfinite(repair) || repair < 0.0F || repair > 1.0F) {
      return invalid(QStringLiteral("repair fraction must be between zero and one"));
    }
    convoy.wagons.push_back(
        {name, cargo, repair, entry["loss_report"].toString().trimmed()});
  }
  QSet<QString> checkpoints;
  for (const auto value : authored["route"].toArray()) {
    const auto point = value.toObject();
    const QString id = point["id"].toString().trimmed();
    const auto position = parse_position(point);
    if (!point["x"].isDouble() || !point["z"].isDouble() ||
        !std::isfinite(position.x) || !std::isfinite(position.z) ||
        (!id.isEmpty() && checkpoints.contains(id))) {
      return invalid(QStringLiteral("route points need coordinates and unique IDs"));
    }
    if (!id.isEmpty()) {
      checkpoints.insert(id);
    }
    std::optional<Position> signal;
    if (point.contains("signal")) {
      const auto site = point["signal"].toObject();
      signal = parse_position(site);
      if (id.isEmpty() || point["name"].toString().trimmed().isEmpty() ||
          !site["x"].isDouble() || !site["z"].isDouble() || !std::isfinite(signal->x) ||
          !std::isfinite(signal->z)) {
        return invalid(
            QStringLiteral("a signal needs a named checkpoint and coordinates"));
      }
    }
    convoy.route.push_back({.position = position,
                            .id = id,
                            .name = point["name"].toString().trimmed(),
                            .signal = signal});
  }
  if (convoy.wagons.empty() || convoy.route.size() < 2 ||
      !std::isfinite(convoy.signal_seconds) || !(convoy.signal_seconds > 0.0F) ||
      !std::isfinite(convoy.speed) || !(convoy.speed > 0.0F) ||
      !std::isfinite(convoy.wagon_spacing) || !(convoy.wagon_spacing > 0.0F) ||
      convoy.wagon_health < 1) {
    return invalid(QStringLiteral("provide wagons, a route and positive wagon stats"));
  }
  for (std::size_t i = 1; i < convoy.route.size(); ++i) {
    const auto& from = convoy.route[i - 1].position;
    const auto& to = convoy.route[i].position;
    if (from.x == to.x && from.z == to.z) {
      return invalid(QStringLiteral("consecutive route points must be distinct"));
    }
  }
  const auto wave_at_checkpoint = [&checkpoints](const Wave& wave) {
    return checkpoints.contains(wave.convoy_checkpoint) &&
           wave.trigger == WaveTriggerMode::Time;
  };
  for (const auto& ai : mission.ai_setups) {
    for (const auto& wave : ai.waves) {
      if ((wave.camp.has_value() || wave.waits_for_horn ||
           !wave.convoy_checkpoint.isEmpty()) &&
          !wave_at_checkpoint(wave)) {
        return invalid(QStringLiteral("an assault references an unknown checkpoint "
                                      "or combines checkpoint and clear triggers"));
      }
    }
  }
  for (const auto& point : convoy.route) {
    if (!point.signal) {
      continue;
    }
    const auto attacks = [&point](const auto& ai) {
      return std::ranges::any_of(ai.waves, [&point](const auto& wave) {
        return wave.convoy_checkpoint == point.id;
      });
    };
    if (!std::ranges::any_of(mission.ai_setups, attacks)) {
      return invalid(QStringLiteral("a signal needs an ambush at its checkpoint"));
    }
  }
  for (const auto value : authored["reinforcements"].toArray()) {
    const auto entry = value.toObject();
    auto wave = parse_wave(entry);
    if (!wave_at_checkpoint(wave) || wave.label.isEmpty() || wave.composition.empty() ||
        !(entry.contains("entry_point") || !wave.entry_points.empty())) {
      return invalid(QStringLiteral("relief waves need a checkpoint, label, entry "
                                    "point and composition"));
    }
    const auto preset = Game::Mods::registry().nation(mission.player_setup.nation);
    for (auto& comp : wave.composition) {
      if (!Game::Map::ModForce::resolve_troop(
              comp.type, comp.nation, preset, comp.mod_troop_id, error_msg)) {
        return std::nullopt;
      }
      Game::Units::SpawnType spawn{};
      if (!Game::Units::try_parse_spawn_type(comp.type, spawn) ||
          !Game::Units::is_troop_spawn(spawn) || comp.count < 1) {
        return invalid(QStringLiteral("relief waves must contain valid troops"));
      }
    }
    convoy.reinforcements.push_back(std::move(wave));
  }
  for (const auto* conditions : {&mission.victory_conditions,
                                 &mission.defeat_conditions,
                                 &mission.optional_objectives}) {
    for (const auto& condition : *conditions) {
      if ((condition.type == "escort_convoy" || condition.type == "lose_convoy") &&
          (condition.min_count.value_or(0) < 1 ||
           condition.min_count.value_or(0) > static_cast<int>(convoy.wagons.size()))) {
        return invalid(QStringLiteral("objective counts must fit the wagon roster"));
      }
    }
  }
  return convoy;
}

namespace {

auto resolve_mod_waves(std::vector<Wave>& waves,
                       const QJsonObject& preset,
                       QString* error) -> bool {
  for (auto& wave : waves) {
    for (auto& member : wave.composition) {
      if (!Game::Map::ModForce::resolve_troop(
              member.type, member.nation, preset, member.mod_troop_id, error)) {
        return false;
      }
    }
  }
  return true;
}

auto resolve_mod_force(auto& force, std::vector<Wave>& waves, QString* error) -> bool {
  QJsonObject preset;
  if (!Game::Map::ModForce::resolve_nation(force.nation, preset, error)) {
    return false;
  }
  force.mod_nation_name = preset.value("name").toString();
  for (auto& unit : force.starting_units) {
    if (!Game::Map::ModForce::resolve_troop(
            unit.type, unit.nation, preset, unit.mod_troop_id, error)) {
      return false;
    }
  }
  return resolve_mod_waves(waves, preset, error);
}

} // namespace

auto MissionLoader::load_from_json_file(const QString& file_path,
                                        MissionDefinition& out_mission,
                                        QString* error_msg) -> bool {
  QFile file(file_path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    if (error_msg != nullptr) {
      *error_msg = QString("Failed to open file: %1").arg(file_path);
    }
    return false;
  }

  QJsonParseError parse_error;
  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
  file.close();

  if (parse_error.error != QJsonParseError::NoError) {
    if (error_msg != nullptr) {
      *error_msg = QString("JSON parse error: %1").arg(parse_error.errorString());
    }
    return false;
  }

  if (!doc.isObject()) {
    if (error_msg != nullptr) {
      *error_msg = "JSON root is not an object";
    }
    return false;
  }

  const QJsonObject root = doc.object();

  out_mission.id = root["id"].toString();
  out_mission.title = root["title"].toString();
  out_mission.summary = root["summary"].toString();
  out_mission.map_path = Game::Mods::registry().mission_map(file_path);
  if (out_mission.map_path.isEmpty()) {
    out_mission.map_path =
        resolve_mission_relative_path(root["map_path"].toString(), file_path);
  }

  if (root.contains("teaching_goal")) {
    out_mission.teaching_goal = root["teaching_goal"].toString();
  }

  if (root.contains("narrative_intent")) {
    out_mission.narrative_intent = root["narrative_intent"].toString();
  }

  if (root.contains("historical_context")) {
    out_mission.historical_context = root["historical_context"].toString();
  }

  if (root.contains("terrain_type")) {
    out_mission.terrain_type = root["terrain_type"].toString();
  }

  if (root.contains("player_setup")) {
    out_mission.player_setup = parse_player_setup(root["player_setup"].toObject());
  }

  if (root.contains("ai_setups")) {
    const QJsonArray ai_setups = root["ai_setups"].toArray();
    for (const auto ai_val : ai_setups) {
      out_mission.ai_setups.push_back(parse_ai_setup(ai_val.toObject()));
    }
  }

  if (root.contains("victory_mode")) {
    out_mission.victory_mode = root["victory_mode"].toString().trimmed().toLower();
  }

  if (root.contains("victory_conditions")) {
    const QJsonArray victory = root["victory_conditions"].toArray();
    for (const auto cond_val : victory) {
      out_mission.victory_conditions.push_back(parse_condition(cond_val.toObject()));
    }
  }

  if (root.contains("defeat_conditions")) {
    const QJsonArray defeat = root["defeat_conditions"].toArray();
    for (const auto cond_val : defeat) {
      out_mission.defeat_conditions.push_back(parse_condition(cond_val.toObject()));
    }
  }

  if (root.contains("optional_objectives")) {
    const QJsonArray optional = root["optional_objectives"].toArray();
    for (const auto cond_val : optional) {
      out_mission.optional_objectives.push_back(parse_condition(cond_val.toObject()));
    }
  }

  if (root.contains("stages")) {
    const QJsonArray stages = root["stages"].toArray();
    for (const auto stage_val : stages) {
      out_mission.stages.push_back(parse_stage(stage_val.toObject()));
    }
  }

  if (root.contains("events")) {
    const QJsonArray events = root["events"].toArray();
    for (const auto event_val : events) {
      out_mission.events.push_back(parse_game_event(event_val.toObject()));
    }
  }

  if (root.contains("commander_messages")) {
    const QJsonArray messages = root["commander_messages"].toArray();
    for (const auto message_val : messages) {
      out_mission.commander_messages.push_back(
          parse_commander_message(message_val.toObject()));
    }
  }

  if (root.contains("commander_voices")) {
    out_mission.commander_voices =
        parse_commander_voices_policy(root["commander_voices"].toObject());
  }

  out_mission.start_in_commander_mode = root["start_in_commander_mode"].toBool();
  if (root.contains("evacuation")) {
    const auto authored = root["evacuation"].toObject();
    const auto gate = authored["gate"].toObject();
    const auto destination = authored["destination"].toObject();
    const auto points = authored["civilians"].toArray();
    const auto valid_place = [](const QJsonObject& point) {
      return point["x"].isDouble() && point["z"].isDouble();
    };
    EvacuationDefinition evacuation;
    evacuation.gate = parse_position(gate);
    evacuation.destination = parse_position(destination);
    evacuation.radius = static_cast<float>(authored["radius"].toDouble());
    evacuation.bonus = authored["bonus"].toInt();
    for (const auto point : points) {
      if (valid_place(point.toObject())) {
        evacuation.civilians.push_back(parse_position(point.toObject()));
      }
    }
    if (!valid_place(gate) || !valid_place(destination) ||
        !std::isfinite(evacuation.radius) || evacuation.radius <= 0.0F ||
        evacuation.bonus <= 0 || points.isEmpty() ||
        evacuation.civilians.size() != static_cast<std::size_t>(points.size())) {
      if (error_msg != nullptr) {
        *error_msg = QStringLiteral("Invalid evacuation gate, destination, radius, "
                                    "bonus or civilian positions.");
      }
      return false;
    }
    out_mission.evacuation = std::move(evacuation);
  }

  if (root.contains("convoy")) {
    out_mission.convoy =
        parse_convoy(root["convoy"].toObject(), out_mission, error_msg);
    if (!out_mission.convoy.has_value()) {
      return false;
    }
  }

  auto& player = out_mission.player_setup;
  if (!resolve_mod_force(player, player.reinforcements, error_msg)) {
    return false;
  }
  for (auto& ai : out_mission.ai_setups) {
    if (!resolve_mod_force(ai, ai.waves, error_msg)) {
      return false;
    }
    for (const auto& wave : ai.waves) {
      if (wave.trigger == WaveTriggerMode::Duel && !is_a_bout(wave)) {
        if (error_msg != nullptr) {
          *error_msg =
              QStringLiteral("A duel has one commander at most, and he comes first.");
        }
        return false;
      }
    }
  }

  for (const auto authored : root["errands"].toArray()) {
    auto errand = parse_errand(authored.toObject(), error_msg);
    if (!errand.has_value()) {
      return false;
    }
    out_mission.errands.push_back(std::move(*errand));
  }

  if (root.contains("haunting")) {
    out_mission.haunting = parse_haunting(root["haunting"].toObject(), error_msg);
    if (!out_mission.haunting.has_value()) {
      return false;
    }
  }

  out_mission.include_ambient_undead =
      root["include_ambient_undead"].toBool(out_mission.include_ambient_undead);
  out_mission.tutorial = root["tutorial"].toBool(out_mission.tutorial);
  out_mission.carries_armoury =
      root["campaign_armoury"].toBool(out_mission.carries_armoury);

  return true;
}

} // namespace Game::Mission
