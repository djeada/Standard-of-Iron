#include "strategic_validation.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <map>

#include "strategic_checks.h"
#include "strategic_supply.h"

namespace Game::Strategic {
namespace {

struct DefinitionChecks : Validation::Checks {
  void check_load_issues() {
    for (const auto& issue : def.load_issues) {
      error(QStringLiteral("load_issue"), issue.entity, issue.message);
    }
  }

  void check_ids() {
    static const QRegularExpression k_id_pattern(QStringLiteral("^[a-z][a-z0-9_]*$"));
    std::map<QString, QString> owners;
    const auto claim = [&](const QString& id, const QString& kind) {
      if (id.isEmpty()) {
        error(QStringLiteral("missing_id"),
              {},
              QStringLiteral("a %1 has no id").arg(kind));
        return;
      }
      if (!k_id_pattern.match(id).hasMatch()) {
        warning(QStringLiteral("id_format"),
                id,
                QStringLiteral("%1 id '%2' should be lower_snake_case").arg(kind, id));
      }
      const auto [it, inserted] = owners.emplace(id, kind);
      if (!inserted) {
        error(QStringLiteral("duplicate_id"),
              id,
              QStringLiteral("id '%1' is used by a %2 and a %3")
                  .arg(id, it->second, kind));
      }
    };
    if (def.id.isEmpty()) {
      error(QStringLiteral("missing_id"), {}, QStringLiteral("the world has no id"));
    }
    QSet<QString> faction_ids;
    for (const auto& faction : def.factions) {
      if (faction.id.isEmpty()) {
        error(QStringLiteral("missing_id"), {}, QStringLiteral("a faction has no id"));
      } else if (faction_ids.contains(faction.id)) {
        error(QStringLiteral("duplicate_id"),
              faction.id,
              QStringLiteral("faction '%1' is declared twice").arg(faction.id));
      }
      faction_ids.insert(faction.id);
    }
    for (const auto& region : def.regions) {
      claim(region.id, QStringLiteral("region"));
      for (const auto& district : region.districts) {
        claim(district.id, QStringLiteral("district"));
      }
    }
    for (const auto& site : def.sites) {
      claim(site.id, QStringLiteral("site"));
    }
    for (const auto& route : def.routes) {
      claim(route.id, QStringLiteral("route"));
    }
    for (const auto& commander : def.commanders) {
      claim(commander.id, QStringLiteral("commander"));
    }
    for (const auto& army : def.initial_state.armies) {
      claim(army.id, QStringLiteral("army"));
    }
    for (const auto& event : def.events) {
      claim(event.id, QStringLiteral("event"));
      for (const auto& effect : event.effects) {
        if (effect.op == EffectOp::CreateArmy) {
          claim(effect.target, QStringLiteral("army"));
        }
      }
    }
  }

  void check_factions() {
    if (def.factions.isEmpty()) {
      error(QStringLiteral("no_factions"),
            def.id,
            QStringLiteral("the world declares no factions"));
    }
    if (!def.player_faction.isEmpty() && def.faction(def.player_faction) == nullptr) {
      error(QStringLiteral("unknown_faction"),
            def.id,
            QStringLiteral("player_faction '%1' is not declared")
                .arg(def.player_faction));
    }
    for (const auto& faction : def.factions) {
      if (faction.id == QLatin1String(k_neutral_faction)) {
        error(QStringLiteral("reserved_faction"),
              faction.id,
              QStringLiteral("'neutral' is implicit and must not be declared"));
      }
      if (!faction.capital.isEmpty() && def.site(faction.capital) == nullptr) {
        error(QStringLiteral("faction_capital_unknown"),
              faction.id,
              QStringLiteral("capital '%1' is not a site").arg(faction.capital));
      }
      for (const auto& ally : faction.allies) {
        if (def.faction(ally) == nullptr) {
          error(QStringLiteral("unknown_faction"),
                faction.id,
                QStringLiteral("ally '%1' is not declared").arg(ally));
        }
      }
      static const QRegularExpression k_colour(QStringLiteral("^#[0-9a-fA-F]{6}$"));
      if (!faction.color.isEmpty() && !k_colour.match(faction.color).hasMatch()) {
        warning(QStringLiteral("faction_color_invalid"),
                faction.id,
                QStringLiteral("colour '%1' is not #rrggbb").arg(faction.color));
      }
    }
  }

  void check_commanders() {
    for (const auto& commander : def.commanders) {
      if (!def.known_faction(commander.faction)) {
        error(QStringLiteral("unknown_faction"),
              commander.id,
              QStringLiteral("%1 serves unknown faction '%2'")
                  .arg(commander.name, commander.faction));
      }
      if (!commander.catalog_id.isEmpty() && ctx.commander_catalog_ids.has_value() &&
          !ctx.commander_catalog_ids->contains(commander.catalog_id)) {
        error(QStringLiteral("commander_catalog_unknown"),
              commander.id,
              QStringLiteral(
                  "%1 links battlefield commander '%2', which is not in the catalogue")
                  .arg(commander.name, commander.catalog_id));
      }
    }
  }

  void check_initial_state() {
    report.issues.append(
        validate_state(def, def.initial_state, QStringLiteral("initial state")).issues);
    for (const auto& faction : def.factions) {
      if (!faction.capital.isEmpty() && def.site(faction.capital) != nullptr &&
          site_controller(def, def.initial_state, faction.capital) != faction.id) {
        warning(QStringLiteral("capital_not_held"),
                faction.id,
                QStringLiteral("%1 does not hold its own capital at the start")
                    .arg(faction.name),
                faction.capital);
      }
    }
    for (const auto& supply : evaluate_all_supply(def, def.initial_state)) {
      if (supply.level == SupplyLevel::CutOff) {
        warning(QStringLiteral("army_starts_cut_off"),
                supply.army,
                QStringLiteral("%1 starts the campaign cut off: %2")
                    .arg(def.display_name(supply.army), supply.reason));
      }
    }
  }
};

} // namespace

auto to_string(Severity severity) -> QString {
  switch (severity) {
  case Severity::Error:
    return QStringLiteral("error");
  case Severity::Warning:
    return QStringLiteral("warning");
  case Severity::Info:
    return QStringLiteral("info");
  }
  return {};
}

auto ValidationReport::errors() const -> int {
  return static_cast<int>(
      std::count_if(issues.begin(), issues.end(), [](const Issue& issue) {
        return issue.severity == Severity::Error;
      }));
}

auto ValidationReport::warnings() const -> int {
  return static_cast<int>(
      std::count_if(issues.begin(), issues.end(), [](const Issue& issue) {
        return issue.severity == Severity::Warning;
      }));
}

auto ValidationReport::has(const QString& code) const -> bool {
  return std::any_of(issues.begin(), issues.end(), [&code](const Issue& issue) {
    return issue.code == code;
  });
}

auto ValidationReport::for_entity(const QString& entity) const -> QVector<Issue> {
  QVector<Issue> out;
  for (const auto& issue : issues) {
    if (issue.entity == entity || issue.related == entity) {
      out.append(issue);
    }
  }
  return out;
}

auto ValidationReport::codes() const -> QStringList {
  QStringList out;
  for (const auto& issue : issues) {
    if (!out.contains(issue.code)) {
      out.append(issue.code);
    }
  }
  return out;
}

void ValidationReport::add(Severity severity,
                           const QString& code,
                           const QString& entity,
                           const QString& message,
                           const QString& related) {
  issues.append({severity, code, entity, message, related});
}

namespace {

struct StateChecks {
  const WorldDefinition& def;
  const WorldState& state;
  ValidationReport& report;
  const QString where;

  void check_reference(const QString& type,
                       const QString& id,
                       bool exists) const {
    if (!exists) {
      report.add(Severity::Error,
                 QStringLiteral("state_unknown_entity"),
                 id,
                 QStringLiteral("state names %1 '%2', which does not exist%3")
                     .arg(type, id, where));
    }
  }

  void check_controller(const QString& id, const QString& faction) const {
    if (!faction.isEmpty() && !def.known_faction(faction)) {
      report.add(Severity::Error,
                 QStringLiteral("unknown_faction"),
                 id,
                 QStringLiteral("%1 is held by unknown faction '%2'%3")
                     .arg(id, faction, where));
    }
  }

  void check_overrides() const {
    for (const auto& [id, region] : state.regions) {
      check_reference(QStringLiteral("region"), id, def.region(id) != nullptr);
      check_controller(id, region.controller);
    }
    for (const auto& [id, site] : state.sites) {
      check_reference(QStringLiteral("site"), id, def.site(id) != nullptr);
      check_controller(id, site.controller);
      if (site.fortification > k_fortification_max) {
        report.add(Severity::Error,
                   QStringLiteral("value_out_of_range"),
                   id,
                   QStringLiteral("fortification %1 is above %2%3")
                       .arg(site.fortification)
                       .arg(k_fortification_max)
                       .arg(where));
      }
    }
    for (const auto& [id, route] : state.routes) {
      check_reference(QStringLiteral("route"), id, def.route(id) != nullptr);
    }
    for (const auto& [id, commander] : state.commanders) {
      check_reference(QStringLiteral("commander"), id, def.commander(id) != nullptr);
      if (!commander.faction.isEmpty() && !def.known_faction(commander.faction)) {
        report.add(Severity::Error,
                   QStringLiteral("unknown_faction"),
                   id,
                   QStringLiteral("commander %1 serves unknown faction '%2'%3")
                       .arg(id, commander.faction, where));
      }
    }
  }

  void check_army(const ArmyState& army) const {
    if (def.site(army.location) == nullptr) {
      report.add(Severity::Error,
                 QStringLiteral("army_location_unknown"),
                 army.id,
                 QStringLiteral("%1 stands at '%2', which is not a site%3")
                     .arg(army.name, army.location, where));
    }
    if (army.faction.isEmpty() || def.faction(army.faction) == nullptr ||
        army.faction == QLatin1String(k_neutral_faction)) {
      report.add(Severity::Error,
                 QStringLiteral("unknown_faction"),
                 army.id,
                 QStringLiteral("%1 belongs to unknown faction '%2'%3")
                     .arg(army.name, army.faction, where));
    }
    if (!army.objective.isEmpty() && def.site(army.objective) == nullptr) {
      report.add(Severity::Error,
                 QStringLiteral("army_objective_unknown"),
                 army.id,
                 QStringLiteral("%1 marches on '%2', which is not a site%3")
                     .arg(army.name, army.objective, where));
    }
    if (army.soldiers() <= 0) {
      report.add(Severity::Warning,
                 QStringLiteral("army_empty"),
                 army.id,
                 QStringLiteral("%1 has no soldiers%2").arg(army.name, where));
    }
  }

  void check_command(const ArmyState& army, QHash<QString, QString>& commanded) const {
    if (army.commander.isEmpty()) {
      return;
    }
    const CommanderRecord* record = def.commander(army.commander);
    if (record == nullptr) {
      report.add(Severity::Error,
                 QStringLiteral("army_commander_unknown"),
                 army.id,
                 QStringLiteral("%1 is led by unknown commander '%2'%3")
                     .arg(army.name, army.commander, where));
      return;
    }
    if (commanded.contains(army.commander)) {
      report.add(
          Severity::Error,
          QStringLiteral("commander_in_two_armies"),
          army.id,
          QStringLiteral("%1 leads both %2 and %3%4")
              .arg(record->name, commanded.value(army.commander), army.id, where),
          commanded.value(army.commander));
    }
    commanded.insert(army.commander, army.id);
    const QString faction = commander_faction(def, state, army.commander);
    if (faction != army.faction && !are_friendly(def, faction, army.faction)) {
      report.add(Severity::Warning,
                 QStringLiteral("army_commander_faction"),
                 army.id,
                 QStringLiteral("%1 (%2) leads %3 (%4)%5")
                     .arg(record->name, faction, army.name, army.faction, where));
    }
    const CommanderStatus status = commander_status(state, army.commander);
    if (commander_absent(status)) {
      report.add(Severity::Error,
                 QStringLiteral("army_led_by_absent_commander"),
                 army.id,
                 QStringLiteral("%1 is led by %2, who is %3%4")
                     .arg(army.name, record->name, to_string(status), where));
    }
  }
};

} // namespace

auto validate_state(const WorldDefinition& def,
                    const WorldState& state,
                    const QString& label) -> ValidationReport {
  ValidationReport report;
  const auto where = label.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(label);
  const StateChecks checks{def, state, report, where};
  checks.check_overrides();
  QHash<QString, QString> commanded;
  for (const auto& army : state.armies) {
    checks.check_army(army);
    checks.check_command(army, commanded);
  }
  return report;
}

auto validate_world(const WorldDefinition& def,
                    const ValidationContext& context) -> ValidationReport {
  ValidationReport report;
  DefinitionChecks checks{{def, context, report}};
  checks.check_load_issues();
  checks.check_ids();
  checks.check_factions();
  Validation::check_map(checks);
  checks.check_commanders();
  checks.check_initial_state();
  Validation::check_campaign(checks);
  return report;
}

auto validation_code_help(const QString& code) -> QString {
  static const QHash<QString, QString> k_help = {
      {QStringLiteral("site_unconnected"),
       QStringLiteral("Every site needs at least one route. Draw a road to its nearest "
                      "neighbour.")},
      {QStringLiteral("network_disconnected"),
       QStringLiteral("Part of the world cannot be reached from the rest. Add a road, "
                      "pass or sea lane.")},
      {QStringLiteral("adjacent_without_route"),
       QStringLiteral("Bordering regions should be joined by at least one route so "
                      "armies and supply can cross.")},
      {QStringLiteral("route_crosses_sea"),
       QStringLiteral("An overland route leaves the land. Add waypoints along the "
                      "coast or change it to a sea lane.")},
      {QStringLiteral("site_outside_region"),
       QStringLiteral("The site's coordinates fall in another province on the campaign "
                      "map. Move it or change its region.")},
      {QStringLiteral("sea_lane_without_port"),
       QStringLiteral(
           "Sea lanes join ports. Give both ends a port class or use a coastal road.")},
      {QStringLiteral("campaign_mission_unplaced"),
       QStringLiteral(
           "Each campaign mission needs a site whose battlefield links that mission.")},
      {QStringLiteral("campaign_region_unknown"),
       QStringLiteral(
           "The campaign's world_region_id must name a region or a district of one.")},
      {QStringLiteral("event_army_teleports"),
       QStringLiteral("A move_army effect has no route between where the army stands "
                      "and where it goes.")},
      {QStringLiteral("unmarked_chokepoint"),
       QStringLiteral("Cutting this route splits the network. Mark it as a chokepoint "
                      "so campaign logic treats it as one.")},
      {QStringLiteral("battlefield_map_mismatch"),
       QStringLiteral("The site's battlefield map differs from the map its mission "
                      "actually loads.")},
  };
  return k_help.value(code);
}

} // namespace Game::Strategic
