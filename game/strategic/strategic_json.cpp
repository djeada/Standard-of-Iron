#include "strategic_json.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <cmath>
#include <type_traits>

#include "strategic_json_fields.h"

namespace Game::Strategic {

namespace {

using Json::Reader;
using Json::Writer;

constexpr int k_coordinate_decimals = 4;

auto round_to(double value, int decimals) -> double {
  const double scale = std::pow(10.0, decimals);
  return std::round(value * scale) / scale;
}

auto lonlat_to_json(const LonLat& point) -> QJsonArray {
  return QJsonArray{round_to(point.lon, k_coordinate_decimals),
                    round_to(point.lat, k_coordinate_decimals)};
}

auto lonlat_from_json(const QJsonValue& value) -> std::optional<LonLat> {
  const QJsonArray pair = value.toArray();
  if (pair.size() != 2 || !pair.at(0).isDouble() || !pair.at(1).isDouble()) {
    return std::nullopt;
  }
  return LonLat{pair.at(0).toDouble(), pair.at(1).toDouble()};
}

auto lonlats_to_json(const QVector<LonLat>& points) -> QJsonArray {
  QJsonArray out;
  for (const auto& point : points) {
    out.append(lonlat_to_json(point));
  }
  return out;
}

auto resources_from_json(const QJsonObject& obj,
                         const QString& entity,
                         QVector<LoadIssue>* issues) -> ResourceProfile {
  ResourceProfile profile;
  for (auto it = obj.begin(); it != obj.end(); ++it) {
    const auto resource = resource_from_string(it.key());
    if (!resource.has_value()) {
      if (issues != nullptr) {
        issues->append({entity, QStringLiteral("unknown resource '%1'").arg(it.key())});
      }
      continue;
    }
    profile.set(*resource, it.value().toInt());
  }
  return profile;
}

auto resources_to_json(const ResourceProfile& profile) -> QJsonObject {
  QJsonObject obj;
  for (const Resource resource : k_all_resources) {
    if (profile.get(resource) != 0) {
      obj.insert(to_string(resource), profile.get(resource));
    }
  }
  return obj;
}

void points(Reader in,
            const char* key,
            QVector<LonLat>& list,
            const QString& id,
            const QString& error) {
  for (const auto raw : in.object.value(QLatin1String(key)).toArray()) {
    if (const auto point = lonlat_from_json(raw)) {
      list.append(*point);
    } else {
      in.issue(id, error);
    }
  }
}

void points(Writer out,
            const char* key,
            const QVector<LonLat>& list,
            const QString&,
            const QString&) {
  out.field(key, lonlats_to_json(list));
}

constexpr auto battlefield = [](auto io, auto& link) {
  io.optional("map", link.map);
  io.optional("mission", link.mission);
  io.optional("preset", link.preset);
};

constexpr auto region_fields = [](auto io, auto& region) {
  io.field("id", region.id);
  io.field("name", region.name);
  io.optional("historical_name", region.historical_name);
  io.named("terrain", region.terrain, terrain_from_string, region.id);
  io.field("importance", region.importance);
  io.strings("adjacent", region.adjacent);
  io.strings("tags", region.tags);
  const auto district_fields = [](auto fields, auto& district) {
    fields.field("id", district.id);
    fields.field("name", district.name);
    points(fields,
           "outline",
           district.outline,
           district.id,
           QStringLiteral("malformed outline point"));
  };
  io.rows("districts", region.districts, district_fields, !region.districts.isEmpty());
};

void site_position(Reader in, Site& site) {
  if (const auto point = lonlat_from_json(in.object.value(QStringLiteral("lonlat")))) {
    site.position = *point;
  } else {
    in.issue(site.id, QStringLiteral("missing or malformed 'lonlat'"));
  }
}

void site_position(Writer out, const Site& site) {
  out.field("lonlat", lonlat_to_json(site.position));
}

void resources(Reader in, Site& site) {
  site.resources = resources_from_json(
      in.object.value(QStringLiteral("resources")).toObject(), site.id, in.issues);
}

void resources(Writer out, const Site& site) {
  const auto values = resources_to_json(site.resources);
  out.optional("resources", values, !values.isEmpty());
}

constexpr auto site_fields = [](auto io, auto& site) {
  io.field("id", site.id);
  io.field("name", site.name);
  io.optional("latin", site.latin_name);
  io.field("region", site.region);
  io.optional("district", site.district);
  io.named("kind", site.kind, site_kind_from_string, site.id);
  site_position(io, site);
  io.named("population", site.population, population_from_string, site.id);
  io.field("fortification", site.fortification);
  resources(io, site);
  io.named("port", site.port, port_class_from_string, site.id, site.has_port());
  io.named("terrain", site.terrain, terrain_from_string, site.id);
  io.strings("tags", site.tags);
  io.child("battlefield", site.battlefield, battlefield, !site.battlefield.empty());
};

void route_geometry(Reader in, Route& route) {
  in.field("length_km", route.length_km);
  points(in,
         "waypoints",
         route.waypoints,
         route.id,
         QStringLiteral("malformed waypoint"));
}

void route_geometry(Writer out, const Route& route) {
  if (route.length_km > 0) {
    out.field("length_km", round_to(route.length_km, 1));
  }
  if (!route.waypoints.isEmpty()) {
    out.field("waypoints", lonlats_to_json(route.waypoints));
  }
}

constexpr auto route_fields = [](auto io, auto& route) {
  io.field("id", route.id);
  io.optional("name", route.name);
  io.field("from", route.from);
  io.field("to", route.to);
  io.named("kind", route.kind, route_kind_from_string, route.id);
  io.field("throughput", route.throughput);
  io.optional("chokepoint", route.chokepoint, route.chokepoint);
  route_geometry(io, route);
  io.strings("tags", route.tags);
  io.child("battlefield", route.battlefield, battlefield, !route.battlefield.empty());
};

void effects(Reader in, WorldEvent& event) {
  const auto list = in.object.value(QStringLiteral("effects")).toArray();
  for (qsizetype i = 0; i < list.size(); ++i) {
    QString error;
    if (const auto effect = effect_from_json(list.at(i).toObject(), &error)) {
      event.effects.append(*effect);
    } else {
      in.issue(event.id, QStringLiteral("effect %1: %2").arg(i).arg(error));
    }
  }
}

void effects(Writer out, const WorldEvent& event) {
  QJsonArray rows;
  for (const auto& effect : event.effects) {
    rows.append(effect_to_json(effect));
  }
  out.field("effects", rows);
}

constexpr auto event_fields = [](auto io, auto& event) {
  io.field("id", event.id);
  io.field("name", event.name);
  io.field("year", event.year);
  io.named("season", event.season, season_from_string, event.id);
  io.optional("mission", event.mission);
  io.optional("site", event.site);
  io.optional("summary", event.summary);
  effects(io, event);
};

void definition_header(auto io, auto& def) {
  io.field("id", def.id);
  io.field("name", def.name);
  io.optional("campaign", def.campaign);
  io.optional("start_label", def.start_label);
  io.optional("player_faction", def.player_faction);
  io.optional("geometry", def.geometry_source);
  io.child("projection", def.projection, [](auto fields, auto& bounds) {
    fields.field("lon_min", bounds.lon_min);
    fields.field("lon_max", bounds.lon_max);
    fields.field("lat_min", bounds.lat_min);
    fields.field("lat_max", bounds.lat_max);
  });
}

// These collections and the header alone define compatibility between saves.
void definition_records(auto io, auto& def) {
  io.rows("factions", def.factions, [](auto fields, auto& faction) {
    fields.field("id", faction.id);
    fields.field("name", faction.name);
    fields.optional("color", faction.color);
    fields.optional("capital", faction.capital);
    fields.strings("allies", faction.allies);
  });
  io.rows("regions", def.regions, region_fields);
  io.rows("sites", def.sites, site_fields);
  io.rows("routes", def.routes, route_fields);
  io.rows("commanders", def.commanders, [](auto fields, auto& commander) {
    fields.field("id", commander.id);
    fields.field("name", commander.name);
    fields.field("faction", commander.faction);
    fields.optional("catalog_id", commander.catalog_id);
    fields.optional("title", commander.title);
  });
}

auto definition_base(const WorldDefinition& def) -> QJsonObject {
  QJsonObject root;
  Writer out{root};
  out.field("schema_version", def.schema_version);
  definition_header(out, def);
  definition_records(out, def);
  return root;
}

void effect_fields(auto io, auto& effect) {
  io.optional("target", effect.target);
  io.optional("faction", effect.faction);
  io.optional("to", effect.to);
  io.optional("commander", effect.commander);
  io.optional("army", effect.army);
  io.optional("name", effect.name);
  io.optional("value", effect.value);
  io.optional("enabled", effect.enabled);
  io.optional("level", effect.level);
  io.optional("infantry", effect.infantry);
  io.optional("cavalry", effect.cavalry);
  io.optional("elephants", effect.elephants);
  io.optional("factor", effect.factor);
}

void status_field(Reader in, RouteState& route, const QString& id) {
  const auto text = in.object.value(QStringLiteral("status")).toString();
  if (const auto parsed = route_status_from_string(text)) {
    route.status = *parsed;
  } else {
    in.issue(id, QStringLiteral("unknown route status '%1'").arg(text));
  }
}

void status_field(Reader in, CommanderState& commander, const QString& id) {
  const auto text =
      in.object.value(QStringLiteral("status")).toString(QStringLiteral("active"));
  if (const auto parsed = commander_status_from_string(text)) {
    commander.status = *parsed;
  } else {
    in.issue(id, QStringLiteral("unknown commander status '%1'").arg(text));
  }
}

void status_field(Writer out, const auto& record, const QString&) {
  using Record = std::remove_cvref_t<decltype(record)>;
  if (record.status != Record{}.status) {
    out.field("status", to_string(record.status));
  }
}

void state_fields(auto io, auto& state) {
  io.strings("applied_events", state.applied_events);
  const auto region_overrides = [](auto fields, auto& region, const QString&) {
    fields.optional("controller", region.controller);
    fields.optional("contested", region.contested, region.contested);
  };
  io.overrides("regions", state.regions, region_overrides, true);
  io.overrides("sites", state.sites, [](auto fields, auto& site, const QString&) {
    fields.optional("controller", site.controller);
    fields.optional("fortification", site.fortification, site.fortification >= 0);
    fields.optional("port_open", site.port_open, !site.port_open);
    fields.optional("garrison", site.garrison, site.garrison != 0);
  });
  io.overrides("routes", state.routes, [](auto fields, auto& route, const auto& id) {
    status_field(fields, route, id);
  });
  const auto commander_fields = [](auto fields, auto& commander, const auto& id) {
    status_field(fields, commander, id);
    fields.optional("faction", commander.faction);
  };
  io.overrides("commanders", state.commanders, commander_fields);
  io.rows("armies", state.armies, [](auto fields, auto& army) {
    fields.field("id", army.id);
    fields.optional("name", army.name);
    fields.field("faction", army.faction);
    fields.optional("commander", army.commander);
    fields.field("location", army.location);
    fields.optional("objective", army.objective);
    fields.field("infantry", army.infantry);
    fields.field("cavalry", army.cavalry);
    fields.optional("elephants", army.elephants, army.elephants != 0);
    fields.strings("flags", army.flags);
  });
}

} // namespace

auto effect_to_json(const Effect& effect) -> QJsonObject {
  QJsonObject obj;
  obj.insert(QStringLiteral("op"), to_string(effect.op));
  effect_fields(Writer{obj}, effect);
  if (effect.route_status.has_value()) {
    obj.insert(QStringLiteral("status"), to_string(*effect.route_status));
  }
  if (effect.commander_status.has_value()) {
    obj.insert(QStringLiteral("status"), to_string(*effect.commander_status));
  }
  return obj;
}

auto effect_from_json(const QJsonObject& json,
                      QString* error) -> std::optional<Effect> {
  const QString op_text = json.value(QStringLiteral("op")).toString();
  const auto op = effect_op_from_string(op_text);
  if (!op.has_value()) {
    if (error != nullptr) {
      *error = QStringLiteral("unknown effect op '%1'").arg(op_text);
    }
    return std::nullopt;
  }
  Effect effect;
  effect.op = *op;
  effect_fields(Reader{json, nullptr}, effect);
  if (json.contains(QStringLiteral("status"))) {
    const QString status = json.value(QStringLiteral("status")).toString();
    if (effect.op == EffectOp::SetRouteStatus) {
      effect.route_status = route_status_from_string(status);
    } else if (effect.op == EffectOp::SetCommander) {
      effect.commander_status = commander_status_from_string(status);
    }
    if (!effect.route_status.has_value() && !effect.commander_status.has_value()) {
      if (error != nullptr) {
        *error = QStringLiteral("unknown status '%1' for %2").arg(status, op_text);
      }
      return std::nullopt;
    }
  }
  return effect;
}

auto state_body_from_json(const QJsonObject& body,
                          QVector<LoadIssue>* issues) -> WorldState {
  WorldState state;
  state_fields(Reader{body, issues}, state);
  const QJsonObject flags = body.value(QStringLiteral("flags")).toObject();
  for (auto it = flags.begin(); it != flags.end(); ++it) {
    state.flags[it.key()] = it.value().toVariant().toString();
  }
  return state;
}

auto state_body_to_json(const WorldState& state) -> QJsonObject {
  QJsonObject body;
  state_fields(Writer{body}, state);
  if (!state.flags.empty()) {
    QJsonObject flags;
    for (const auto& [key, value] : state.flags) {
      flags.insert(key, value);
    }
    body.insert(QStringLiteral("flags"), flags);
  }
  return body;
}

auto definition_from_json(const QByteArray& json,
                          QString* error) -> std::optional<WorldDefinition> {
  QJsonParseError parse_error{};
  const QJsonDocument document = QJsonDocument::fromJson(json, &parse_error);
  if (parse_error.error != QJsonParseError::NoError) {
    if (error != nullptr) {
      *error = QStringLiteral("JSON parse error at offset %1: %2")
                   .arg(parse_error.offset)
                   .arg(parse_error.errorString());
    }
    return std::nullopt;
  }
  if (!document.isObject()) {
    if (error != nullptr) {
      *error = QStringLiteral("world file must be a JSON object");
    }
    return std::nullopt;
  }
  const QJsonObject root = document.object();
  WorldDefinition def;
  def.schema_version = root.value(QStringLiteral("schema_version")).toInt(0);
  if (def.schema_version != k_definition_schema_version) {
    if (error != nullptr) {
      *error = QStringLiteral("unsupported schema_version %1 (expected %2)")
                   .arg(def.schema_version)
                   .arg(k_definition_schema_version);
    }
    return std::nullopt;
  }
  Reader in{root, &def.load_issues};
  definition_header(in, def);
  if (def.projection.lon_max <= def.projection.lon_min ||
      def.projection.lat_max <= def.projection.lat_min) {
    if (error != nullptr) {
      *error = QStringLiteral("projection bounds are empty or inverted");
    }
    return std::nullopt;
  }

  definition_records(in, def);
  in.rows("events", def.events, event_fields);
  def.initial_state = state_body_from_json(
      root.value(QStringLiteral("initial_state")).toObject(), &def.load_issues);
  def.initial_state.world_id = def.id;
  def.initial_state.applied_events.clear();
  return def;
}

auto load_definition_file(const QString& path,
                          QString* error) -> std::optional<WorldDefinition> {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    if (error != nullptr) {
      *error = QStringLiteral("cannot open %1: %2").arg(path, file.errorString());
    }
    return std::nullopt;
  }
  return definition_from_json(file.readAll(), error);
}

auto definition_to_json(const WorldDefinition& def) -> QJsonObject {
  QJsonObject root = definition_base(def);
  Writer{root}.rows("events", def.events, event_fields);
  auto initial = state_body_to_json(def.initial_state);
  initial.remove(QStringLiteral("applied_events"));
  root.insert(QStringLiteral("initial_state"), initial);
  return root;
}

auto definition_to_bytes(const WorldDefinition& def) -> QByteArray {
  return pretty_json(definition_to_json(def)) + "\n";
}

auto definition_fingerprint(const WorldDefinition& def) -> QString {
  const QJsonObject root = definition_base(def);
  const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
  return QString::fromLatin1(
      QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(16));
}

auto save_state(const WorldDefinition& def, const WorldState& state) -> QByteArray {
  QJsonObject root = state_body_to_json(state);
  root.insert(QStringLiteral("format"), QString::fromLatin1(k_state_format_tag));
  root.insert(QStringLiteral("version"), k_state_format_version);
  root.insert(QStringLiteral("world"), def.id);
  root.insert(QStringLiteral("fingerprint"), definition_fingerprint(def));
  root.insert(QStringLiteral("applied_events"),
              QJsonArray::fromStringList(state.applied_events));
  return pretty_json(root) + "\n";
}

auto load_state(const WorldDefinition& def,
                const QByteArray& json,
                QString* error) -> std::optional<WorldState> {
  QJsonParseError parse_error{};
  const QJsonDocument document = QJsonDocument::fromJson(json, &parse_error);
  if (parse_error.error != QJsonParseError::NoError || !document.isObject()) {
    if (error != nullptr) {
      *error = QStringLiteral("state is not a JSON object: %1")
                   .arg(parse_error.errorString());
    }
    return std::nullopt;
  }
  const QJsonObject root = document.object();
  if (root.value(QStringLiteral("format")).toString() !=
      QLatin1String(k_state_format_tag)) {
    if (error != nullptr) {
      *error = QStringLiteral("not a strategic state file");
    }
    return std::nullopt;
  }
  const int version = root.value(QStringLiteral("version")).toInt(0);
  if (version < 1 || version > k_state_format_version) {
    if (error != nullptr) {
      *error = QStringLiteral("unsupported state version %1").arg(version);
    }
    return std::nullopt;
  }
  const QString world = root.value(QStringLiteral("world")).toString();
  if (world != def.id) {
    if (error != nullptr) {
      *error =
          QStringLiteral("state belongs to world '%1', not '%2'").arg(world, def.id);
    }
    return std::nullopt;
  }
  QVector<LoadIssue> issues;
  WorldState state = state_body_from_json(root, &issues);
  if (!issues.isEmpty()) {
    if (error != nullptr) {
      *error =
          QStringLiteral("%1: %2").arg(issues.first().entity, issues.first().message);
    }
    return std::nullopt;
  }
  state.world_id = world;
  return state;
}

} // namespace Game::Strategic
