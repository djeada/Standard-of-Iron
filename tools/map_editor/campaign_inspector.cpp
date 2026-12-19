#include <QLocale>

#include "campaign_ui.h"
#include "game/strategic/strategic_encounter.h"
#include "game/strategic/strategic_graph.h"
#include "game/strategic/strategic_supply.h"
#include "world_document.h"

namespace MapEditor::CampaignUi {

namespace S = Game::Strategic;

namespace {

auto meter(int value) -> QString {
  QString out;
  for (int i = 0; i < S::k_resource_max; ++i) {
    out += i < value ? QStringLiteral("●") : QStringLiteral("○");
  }
  return out;
}

auto number(int value) -> QString {
  return QLocale(QLocale::English).toString(value);
}

// Generates rich text from a read-only world. Navigation and editing stay in
// the workspace, so rendering a summary cannot change selection or undo state.
class Inspector {
public:
  explicit Inspector(const WorldDocument& document)
      : m_document(document) {}

  [[nodiscard]] auto inspector_html(const QString& id) const -> QString;

private:
  [[nodiscard]] auto link(const QString& id) const -> QString {
    return entity_link(m_document, id);
  }

  [[nodiscard]] auto overview_html() const -> QString;
  [[nodiscard]] auto site_html(const QString& id) const -> QString;
  [[nodiscard]] auto route_html(const QString& id) const -> QString;
  [[nodiscard]] auto army_html(const QString& id) const -> QString;
  [[nodiscard]] auto region_html(const QString& id) const -> QString;
  [[nodiscard]] auto issues_html(const QString& id) const -> QString;

  const WorldDocument& m_document;
};

auto Inspector::issues_html(const QString& id) const -> QString {
  QString out;
  for (const auto& issue : m_document.report().for_entity(id)) {
    if (issue.severity == S::Severity::Info && issue.entity != id) {
      continue;
    }
    out += QStringLiteral("<div class='%1'>%2 %3</div>")
               .arg(issue.severity == S::Severity::Error     ? QStringLiteral("bad")
                    : issue.severity == S::Severity::Warning ? QStringLiteral("warn")
                                                             : QStringLiteral("dim"),
                    issue.severity == S::Severity::Error ? QStringLiteral("✖")
                                                         : QStringLiteral("⚠"),
                    issue.message.toHtmlEscaped());
  }
  return out.isEmpty() ? QString() : QStringLiteral("<h4>Problems</h4>") + out;
}

auto Inspector::site_html(const QString& id) const -> QString {
  const auto& def = m_document.definition();
  const auto& state = m_document.state();
  const auto* site = def.site(id);
  const QString owner = S::site_controller(def, state, id);
  QString html =
      QStringLiteral(
          "<h2>%1</h2><div class='dim'>%2%3 in %4%5 · held by <b>%6</b></div>")
          .arg(site->name.toHtmlEscaped(),
               site->latin_name.isEmpty() || site->latin_name == site->name
                   ? QString()
                   : QStringLiteral("<i>%1</i> · ")
                         .arg(site->latin_name.toHtmlEscaped()),
               title_case(S::to_string(site->kind)),
               link(site->region),
               site->district.isEmpty()
                   ? QString()
                   : QStringLiteral(" (%1)").arg(title_case(site->district)),
               def.display_name(owner).toHtmlEscaped());
  if (!site->battlefield.empty()) {
    html += QStringLiteral("<p><a href='open:%1'>⚔ Open battlefield%2 →</a></p>")
                .arg(id,
                     site->battlefield.mission.isEmpty()
                         ? QString()
                         : QStringLiteral(" and mission <i>%1</i>")
                               .arg(site->battlefield.mission));
  }
  html += QStringLiteral("<table><tr>");
  html += QStringLiteral("<td valign='top'><h4>Economy</h4><table>");
  for (const S::Resource resource : S::k_all_resources) {
    html += QStringLiteral("<tr><td>%1</td><td style='color:#E8C98B'>%2</td></tr>")
                .arg(title_case(S::to_string(resource)),
                     meter(site->resources.get(resource)));
  }
  html += QStringLiteral("</table></td><td valign='top'><h4>Military</h4><table>");
  const auto site_state = state.sites.find(id);
  html += QStringLiteral("<tr><td>Walls</td><td>%1</td></tr>")
              .arg(meter(S::site_fortification(def, state, id))
                       .left(S::k_fortification_max));
  html += QStringLiteral("<tr><td>People</td><td>%1</td></tr>")
              .arg(title_case(S::to_string(site->population)));
  html += QStringLiteral("<tr><td>Port</td><td>%1%2</td></tr>")
              .arg(title_case(S::to_string(site->port)),
                   site->has_port() && !S::port_usable(def, state, id)
                       ? QStringLiteral(" <span class='bad'>closed</span>")
                       : QString());
  if (site_state != state.sites.end() && site_state->second.garrison > 0) {
    html += QStringLiteral("<tr><td>Garrison</td><td>%1</td></tr>")
                .arg(number(site_state->second.garrison));
  }
  html += QStringLiteral("</table></td></tr></table>");
  html += QStringLiteral("<h4>Roads</h4>");
  for (const auto* route : def.routes_at(id)) {
    const S::RouteStatus status = S::route_status(state, route->id);
    html +=
        QStringLiteral(
            "%1 <span class='dim'>by</span> %2 <span class='dim'>· %3 d%4</span><br>")
            .arg(link(route->other_end(id)), link(route->id))
            .arg(def.route_days(*route), 0, 'f', 1)
            .arg(status == S::RouteStatus::Open
                     ? QString()
                     : QStringLiteral(" · <span class='warn'>%1</span>")
                           .arg(S::to_string(status)));
  }
  if (def.routes_at(id).isEmpty()) {
    html += QStringLiteral("<span class='bad'>No roads — use Add Route (R).</span>");
  }
  const auto here = state.armies_at(id);
  if (!here.isEmpty()) {
    html += QStringLiteral("<h4>Armies here</h4>");
    for (const auto* army : here) {
      html += QStringLiteral("%1 <span class='dim'>%2</span><br>")
                  .arg(link(army->id), number(army->soldiers()));
    }
  }
  const QStringList supplied = S::armies_supplied_by(def, state, id);
  if (!supplied.isEmpty()) {
    html += QStringLiteral("<h4>Feeds</h4>");
    for (const auto& army : supplied) {
      html += link(army) + QStringLiteral("<br>");
    }
  }
  const S::StrategicGraph graph(def, state);
  QString nearest;
  double nearest_days = 1e9;
  for (const auto& army : state.armies) {
    if (!S::are_hostile(def, army.faction, owner)) {
      continue;
    }
    const S::Path path =
        graph.shortest_path(army.location, id, S::TraversalRules::march(army.faction));
    if (path.found && path.days < nearest_days) {
      nearest_days = path.days;
      nearest = army.id;
    }
  }
  if (!nearest.isEmpty()) {
    html += QStringLiteral("<h4>Threat</h4>%1 can arrive in <b>%2 days</b> · <a "
                           "href='path:%3|%4'>show march</a>")
                .arg(link(nearest))
                .arg(nearest_days, 0, 'f', 1)
                .arg(state.army(nearest)->location, id);
  }
  QStringList events;
  for (const auto& event : def.events) {
    if (event.site == id) {
      events.append(
          QStringLiteral("<a href='event:%1'>%2</a> <span class='dim'>%3</span>")
              .arg(event.id, event.name.toHtmlEscaped(), event.date_label()));
    }
  }
  if (!events.isEmpty()) {
    html += QStringLiteral("<h4>History</h4>") + events.join(QStringLiteral("<br>"));
  }
  return html + issues_html(id);
}

auto Inspector::route_html(const QString& id) const -> QString {
  const auto& def = m_document.definition();
  const auto* route = def.route(id);
  const S::StrategicGraph graph(def, m_document.state());
  S::TraversalRules without = S::TraversalRules::anything();
  without.excluded_routes = {id};
  const int stranded =
      graph.cut_off_by(without) - graph.cut_off_by(S::TraversalRules::anything());
  const int alternatives = graph.route_count(route->from, route->to, without);
  QString html = QStringLiteral("<h2>%1</h2><div class='dim'>%2 · %3 → %4</div>")
                     .arg(def.display_name(id).toHtmlEscaped(),
                          title_case(S::to_string(route->kind)),
                          link(route->from),
                          link(route->to));
  html += QStringLiteral("<h4>March</h4><b>%1 days</b> · %2 km on the road (%3 km as "
                         "the crow flies) · "
                         "carries %4/5")
              .arg(def.route_days(*route), 0, 'f', 1)
              .arg(def.route_length_km(*route), 0, 'f', 0)
              .arg(def.route_geodesic_km(*route), 0, 'f', 0)
              .arg(route->throughput);
  html +=
      QStringLiteral("<h4>Status</h4>%1%2")
          .arg(title_case(S::to_string(S::route_status(m_document.state(), id))),
               route->chokepoint ? QStringLiteral(" · <b>chokepoint</b>") : QString());
  html +=
      QStringLiteral("<h4>Network</h4>%1<br>%2")
          .arg(stranded > 0
                   ? QStringLiteral("<span class='warn'>Cutting it strands %1.</span>")
                         .arg(plural(
                             stranded, QStringLiteral("site"), QStringLiteral("sites")))
                   : QStringLiteral("Cutting it strands nothing."),
               alternatives == 0
                   ? QStringLiteral("No other way between its ends.")
                   : QStringLiteral("%1 between its ends.")
                         .arg(plural(alternatives,
                                     QStringLiteral("other route"),
                                     QStringLiteral("other independent routes"))));
  if (!route->waypoints.isEmpty()) {
    html +=
        QStringLiteral("<p class='dim'>%1 — drag to move, double-click to remove.</p>")
            .arg(plural(static_cast<int>(route->waypoints.size()),
                        QStringLiteral("bend"),
                        QStringLiteral("bends")));
  }
  return html + issues_html(id);
}

auto Inspector::army_html(const QString& id) const -> QString {
  const auto& def = m_document.definition();
  const auto& state = m_document.state();
  const auto* army = state.army(id);
  const auto* commander = def.commander(army->commander);
  QString html =
      QStringLiteral("<h2>%1</h2><div class='dim'>%2 · led by %3 · at %4</div>")
          .arg(army->name.toHtmlEscaped(),
               def.display_name(army->faction),
               commander != nullptr ? commander->name.toHtmlEscaped()
                                    : QStringLiteral("nobody"),
               link(army->location));
  html += QStringLiteral("<h4>Strength</h4><b>%1</b> foot · <b>%2</b> horse%3 <span "
                         "class='dim'>(%4)</span>")
              .arg(number(army->infantry),
                   number(army->cavalry),
                   army->elephants > 0
                       ? QStringLiteral(" · <b>%1</b> %2")
                             .arg(army->elephants)
                             .arg(army->elephants == 1 ? QStringLiteral("elephant")
                                                       : QStringLiteral("elephants"))
                       : QString(),
                   S::to_string(army->band()));
  if (const auto* supply = m_document.supply_for(id)) {
    const QString css =
        supply->level == S::SupplyLevel::Supplied ? QStringLiteral("good")
        : supply->level == S::SupplyLevel::CutOff ? QStringLiteral("bad")
                                                  : QStringLiteral("warn");
    html += QStringLiteral("<h4>Supply</h4><span class='%1'><b>%2</b></span> — %3")
                .arg(css,
                     title_case(S::to_string(supply->level)),
                     supply->reason.toHtmlEscaped());
    if (supply->path.sites.size() > 1) {
      QStringList stops;
      for (const auto& stop : supply->path.sites) {
        stops.append(link(stop));
      }
      html += QStringLiteral("<br>") + stops.join(QStringLiteral(" → "));
    }
  }
  if (!army->objective.isEmpty()) {
    const S::Path path = S::StrategicGraph(def, state)
                             .shortest_path(army->location,
                                            army->objective,
                                            S::TraversalRules::march(army->faction));
    html +=
        QStringLiteral("<h4>Objective</h4>%1 — %2")
            .arg(link(army->objective),
                 path.found ? QStringLiteral("<a href='path:%1|%2'>%3 days away</a>")
                                  .arg(army->location, army->objective)
                                  .arg(path.days, 0, 'f', 1)
                            : QStringLiteral("<span class='bad'>unreachable</span>"));
  }
  const auto reach =
      S::StrategicGraph(def, state)
          .reachable(army->location, S::TraversalRules::march(army->faction), 7.0);
  html += QStringLiteral("<h4>Within a week</h4>%1 · <a href='reach:%2'>show</a>")
              .arg(plural(static_cast<int>(reach.size()) - 1,
                          QStringLiteral("site"),
                          QStringLiteral("sites")),
                   army->location);
  return html + issues_html(id);
}

auto Inspector::region_html(const QString& id) const -> QString {
  const auto& def = m_document.definition();
  const auto& state = m_document.state();
  const auto* region = def.region(id);
  QString html =
      QStringLiteral("<h2>%1</h2><div class='dim'>%2 · %3 · importance %4/5</div>")
          .arg(region->name.toHtmlEscaped(),
               region->historical_name.toHtmlEscaped(),
               S::to_string(region->terrain))
          .arg(region->importance);
  html += QStringLiteral("<h4>Control</h4>Held by <b>%1</b>%2")
              .arg(def.display_name(S::region_controller(def, state, id)),
                   S::region_is_contested(def, state, id)
                       ? QStringLiteral(" · <span class='bad'>contested</span>")
                       : QString());
  S::ResourceProfile total;
  html += QStringLiteral("<h4>Sites</h4>");
  for (const auto* site : def.sites_in(id)) {
    for (const S::Resource resource : S::k_all_resources) {
      total.set(resource, total.get(resource) + site->resources.get(resource));
    }
    html += QStringLiteral("%1 <span class='dim'>%2</span><br>")
                .arg(link(site->id),
                     def.display_name(S::site_controller(def, state, site->id)));
  }
  QStringList parts;
  for (const S::Resource resource : S::k_all_resources) {
    parts.append(QStringLiteral("%1 %2")
                     .arg(title_case(S::to_string(resource)))
                     .arg(total.get(resource)));
  }
  html += QStringLiteral("<h4>Output</h4>") + parts.join(QStringLiteral(" · "));
  if (!region->adjacent.isEmpty()) {
    QStringList neighbours;
    for (const auto& other : region->adjacent) {
      neighbours.append(link(other));
    }
    html += QStringLiteral("<h4>Borders</h4>") + neighbours.join(QStringLiteral(", "));
  }
  return html + issues_html(id);
}

auto Inspector::overview_html() const -> QString {
  const auto& def = m_document.definition();
  const auto& state = m_document.state();
  if (def.id.isEmpty()) {
    return QStringLiteral(
        "<h2>No campaign world</h2><p>Open one from File ▸ Open Campaign World.</p>");
  }
  QString html = QStringLiteral("<h2>%1</h2><div class='dim'>%2</div>")
                     .arg(def.name.toHtmlEscaped(),
                          m_document.current_event() != nullptr
                              ? m_document.current_event()->date_label()
                              : def.start_label);
  html += QStringLiteral("<h4>Armies</h4><table>");
  for (const auto& army : state.armies) {
    const auto* supply = m_document.supply_for(army.id);
    html += QStringLiteral("<tr><td>%1</td><td>%2</td><td class='dim'>%3</td></tr>")
                .arg(link(army.id),
                     number(army.soldiers()),
                     supply != nullptr ? S::to_string(supply->level) : QString());
  }
  html += QStringLiteral("</table>");
  const auto isolated = S::isolated_sites(def, state);
  if (!isolated.isEmpty()) {
    html += QStringLiteral("<h4>Cut off from home</h4>");
    for (const auto& entry : isolated) {
      html += QStringLiteral("%1 <span class='dim'>cannot reach</span> %2<br>")
                  .arg(link(entry.site), link(entry.capital));
    }
  }
  const auto encounters = S::suggest_encounters(def, state);
  if (!encounters.isEmpty()) {
    html += QStringLiteral("<h4>Likely battles</h4>");
    for (const auto& encounter : encounters.mid(0, 6)) {
      html += QStringLiteral("%1 — %2 vs %3<br>")
                  .arg(link(encounter.site),
                       link(encounter.attacker_army),
                       link(encounter.defender_army));
    }
  }
  html += QStringLiteral(
      "<p class='dim'>Click anything on the map. Right-click for actions; "
      "double-click a ⚔ site to edit its battlefield.</p>");
  return html;
}

auto Inspector::inspector_html(const QString& id) const -> QString {
  const auto& def = m_document.definition();
  if (def.site(id) != nullptr) {
    return site_html(id);
  }
  if (def.route(id) != nullptr) {
    return route_html(id);
  }
  if (m_document.state().army(id) != nullptr) {
    return army_html(id);
  }
  if (def.region(id) != nullptr) {
    return region_html(id);
  }
  return overview_html();
}

} // namespace

auto inspector_html(const WorldDocument& document, const QString& id) -> QString {
  return Inspector(document).inspector_html(id);
}

} // namespace MapEditor::CampaignUi
