#include "strategic_checks.h"

#include <QSet>

#include <algorithm>
#include <limits>
#include <utility>

#include "strategic_event_walk.h"
#include "strategic_graph.h"

namespace Game::Strategic {
namespace {

struct CampaignChecks : Validation::Checks {
  using Catalogue = QHash<QString, const CommanderRecord*>;

  void check_mission_commander(const WorldEvent& event,
                               const WorldState& before,
                               const MissionSideRef& side,
                               const QString& catalog_id,
                               const CommanderRecord* record) {
    if (record == nullptr) {
      warning(QStringLiteral("mission_commander_unmodelled"),
              event.id,
              QStringLiteral(
                  "mission %1 fields %2, who is not a commander in the world")
                  .arg(event.mission, catalog_id));
      return;
    }
    const QString faction = commander_faction(def, before, record->id);
    if (!side.faction.isEmpty() && faction != side.faction &&
        !are_friendly(def, faction, side.faction)) {
      error(QStringLiteral("mission_commander_side"),
            event.id,
            QStringLiteral("mission %1 puts %2 on the %3 side (%4), but in the "
                           "world he serves %5 at %6")
                .arg(event.mission,
                     record->name,
                     side.side,
                     side.faction,
                     faction,
                     event.date_label()),
            record->id);
    }
    const CommanderStatus status = commander_status(before, record->id);
    if (commander_absent(status)) {
      error(QStringLiteral("mission_commander_absent"),
            event.id,
            QStringLiteral("mission %1 fields %2, who is %3 by %4")
                .arg(event.mission,
                     record->name,
                     to_string(status),
                     event.date_label()),
            record->id);
    }
  }

  void check_mission(const WorldEvent& event,
                     const WorldState& before,
                     const Catalogue& catalogue) {
    const auto facts = ctx.mission_facts.constFind(event.mission);
    if (event.mission.isEmpty() || facts == ctx.mission_facts.cend()) {
      return;
    }
    const auto [first, last] = std::minmax(facts->first_year, facts->last_year);
    if (facts->first_year != 0 && (event.year < first || event.year > last)) {
      warning(QStringLiteral("mission_date_mismatch"),
              event.id,
              QStringLiteral("mission %1 is dated %2 but its world event is %3")
                  .arg(event.mission,
                       format_year(facts->first_year),
                       event.date_label()));
    }
    for (const auto& side : facts->sides) {
      for (const auto& id : side.commanders) {
        check_mission_commander(event, before, side, id, catalogue.value(id));
      }
    }
  }

  void check_movement(const WorldEvent& event,
                      const WorldState& state,
                      const Effect& effect) {
    if (effect.op != EffectOp::MoveArmy) {
      return;
    }
    const auto* army = state.army(effect.target);
    if (army == nullptr || def.site(effect.to) == nullptr ||
        def.site(army->location) == nullptr) {
      return;
    }
    const StrategicGraph graph(def, state);
    const auto path =
        graph.shortest_path(army->location, effect.to, TraversalRules::anything());
    if (!path.found) {
      error(QStringLiteral("event_army_teleports"),
            event.id,
            QStringLiteral("%1 moves %2 from %3 to %4, but no route joins them")
                .arg(event.name,
                     def.display_name(army->id),
                     def.display_name(army->location),
                     def.display_name(effect.to)),
            effect.target);
    }
  }

  void advance(const WorldEvent& event, WorldState& state) {
    const auto before = [&](const Effect& effect) {
      check_movement(event, state, effect);
    };
    const auto failure = [&](int index, const QString& message) {
      error(QStringLiteral("event_effect_failed"),
            event.id,
            QStringLiteral("%1, effect %2: %3")
                .arg(event.name)
                .arg(index)
                .arg(message));
    };
    (void)Detail::walk_event(def, state, event, before, failure);
  }

  void check_timeline(CampaignChecks& missions) {
    Catalogue catalogue;
    for (const auto& commander : def.commanders) {
      catalogue.insert(commander.catalog_id, &commander);
    }
    WorldState state = def.initial_state;
    QSet<std::pair<QString, QString>> reported;
    for (const auto& issue : report.issues) {
      reported.insert({issue.code, issue.entity});
    }
    for (const auto& event : def.events) {
      missions.check_mission(event, state, catalogue);
      if (state.applied_events.contains(event.id)) {
        continue;
      }
      advance(event, state);
      const auto after = validate_state(def, state, event.name);
      for (const auto& issue : after.issues) {
        const auto key = std::make_pair(issue.code, issue.entity);
        if (!reported.contains(key)) {
          reported.insert(key);
          report.issues.append(issue);
        }
      }
    }
  }

  void check_event_headers() {
    int previous_key = std::numeric_limits<int>::min();
    QString previous_id;
    for (const auto& event : def.events) {
      if (event.effects.isEmpty()) {
        warning(QStringLiteral("event_without_effects"),
                event.id,
                QStringLiteral("%1 changes nothing in the world").arg(event.name));
      }
      if (event.chronological_key() < previous_key) {
        error(QStringLiteral("event_out_of_order"),
              event.id,
              QStringLiteral("%1 (%2) is listed after a later event")
                  .arg(event.name, event.date_label()),
              previous_id);
      }
      previous_key = event.chronological_key();
      previous_id = event.id;
      if (!event.site.isEmpty() && def.site(event.site) == nullptr) {
        error(QStringLiteral("event_site_unknown"),
              event.id,
              QStringLiteral("%1 happens at '%2', which is not a site")
                  .arg(event.name, event.site));
      }
      if (!event.mission.isEmpty() && ctx.mission_ids.has_value() &&
          !ctx.mission_ids->contains(event.mission)) {
        error(QStringLiteral("event_mission_unknown"),
              event.id,
              QStringLiteral("%1 links mission '%2', which does not exist")
                  .arg(event.name, event.mission));
      }
    }
  }

  void check_mission_sites() {
    const ArmyState* player_army = nullptr;
    for (const auto& army : def.initial_state.armies) {
      if (army.faction == def.player_faction) {
        player_army = &army;
        break;
      }
    }
    const StrategicGraph graph(def, def.initial_state);
    for (const auto& mission : ctx.campaign_missions) {
      const Region* region = def.resolve_campaign_region(mission.world_region_id);
      if (region == nullptr) {
        error(QStringLiteral("campaign_region_unknown"),
              mission.mission_id,
              QStringLiteral(
                  "campaign mission %1 names world_region_id '%2', which is neither a "
                  "region nor a district")
                  .arg(mission.mission_id, mission.world_region_id));
      }
      const Site* site = def.site_for_mission(mission.mission_id);
      if (site == nullptr) {
        error(QStringLiteral("campaign_mission_unplaced"),
              mission.mission_id,
              QStringLiteral("campaign mission %1 has no site in the strategic world")
                  .arg(mission.mission_id));
        continue;
      }
      if (region != nullptr && site->region != region->id) {
        error(QStringLiteral("campaign_region_mismatch"),
              site->id,
              QStringLiteral("%1 is in %2 but campaign mission %3 says %4")
                  .arg(site->name,
                       site->region,
                       mission.mission_id,
                       mission.world_region_id));
      } else if (region != nullptr && mission.world_region_id != region->id &&
                 site->district != mission.world_region_id) {
        error(QStringLiteral("campaign_region_mismatch"),
              site->id,
              QStringLiteral("%1 is not in district %2 named by campaign mission %3")
                  .arg(site->name, mission.world_region_id, mission.mission_id));
      }
      if (player_army != nullptr) {
        const Path path = graph.shortest_path(
            player_army->location, site->id, TraversalRules::anything());
        if (!path.found) {
          error(QStringLiteral("campaign_site_unreachable"),
                site->id,
                QStringLiteral("%1 (mission %2) cannot be reached from %3")
                    .arg(site->name,
                         mission.mission_id,
                         def.display_name(player_army->location)));
        }
      }
      if (events_for_mission(def, mission.mission_id).isEmpty()) {
        warning(
            QStringLiteral("mission_without_event"),
            mission.mission_id,
            QStringLiteral(
                "campaign mission %1 has no world event, so its result changes nothing")
                .arg(mission.mission_id));
      }
    }
  }

  void check_province_mapping() {
    for (auto it = ctx.mission_provinces.cbegin(); it != ctx.mission_provinces.cend();
         ++it) {
      const Site* site = def.site_for_mission(it.key());
      if (site != nullptr && site->region != it.value()) {
        error(QStringLiteral("province_mapping_mismatch"),
              site->id,
              QStringLiteral("valid_provinces.json places mission %1 in %2, but its "
                             "site %3 lies in %4")
                  .arg(it.key(), it.value(), site->name, site->region));
      }
    }
  }

};

} // namespace

void Validation::check_campaign(Checks checks) {
  CampaignChecks campaign{checks};
  campaign.check_event_headers();
  // Keep the existing diagnostic order while observing mission facts in
  // the single timeline walk, before the corresponding event is applied.
  ValidationReport mission_report;
  CampaignChecks missions{{checks.def, checks.ctx, mission_report}};
  campaign.check_timeline(missions);
  campaign.check_mission_sites();
  campaign.check_province_mapping();
  checks.report.issues.append(mission_report.issues);
}

} // namespace Game::Strategic
