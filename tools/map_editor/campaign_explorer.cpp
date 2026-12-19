#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <tuple>
#include <utility>

#include "campaign_ui.h"
#include "campaign_workspace.h"
#include "game/strategic/strategic_graph.h"
#include "game/strategic/strategic_supply.h"
#include "world_canvas.h"
#include "world_document.h"

namespace MapEditor {

namespace S = Game::Strategic;

using CampaignUi::k_id_role;
using CampaignUi::make_browser;
using CampaignUi::no_insert_combo;
using CampaignUi::plural;
using CampaignUi::title_case;

void CampaignWorkspace::build_explorer() {
  auto* dock = new QDockWidget(QStringLiteral("Explorer"), this);
  dock->setObjectName(QStringLiteral("campaign_explorer"));
  dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
  auto* tabs = new QTabWidget(dock);
  tabs->setDocumentMode(true);
  m_explorer_tabs = tabs;

  auto* outline_page = new QWidget(tabs);
  auto* outline_layout = new QVBoxLayout(outline_page);
  outline_layout->setContentsMargins(6, 6, 6, 6);
  m_outline_filter = new QLineEdit(outline_page);
  m_outline_filter->setPlaceholderText(QStringLiteral("Filter sites, routes, armies…"));
  m_outline_filter->setClearButtonEnabled(true);
  outline_layout->addWidget(m_outline_filter);
  m_outline = new QTreeWidget(outline_page);
  m_outline->setHeaderHidden(true);
  m_outline->setUniformRowHeights(true);
  m_outline->setExpandsOnDoubleClick(false);
  outline_layout->addWidget(m_outline, 1);
  connect(m_outline_filter,
          &QLineEdit::textChanged,
          this,
          &CampaignWorkspace::apply_outline_filter);
  connect(m_outline, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item) {
    const QString id = item->data(0, k_id_role).toString();
    if (id.startsWith(QStringLiteral("event:"))) {
      set_timeline(id.mid(6));
    } else if (!id.isEmpty()) {
      select_entity(id);
    }
  });
  tabs->addTab(outline_page, QStringLiteral("Outline"));

  m_layers = new QListWidget(tabs);
  m_layers->setFrameShape(QFrame::NoFrame);
  const QVector<std::tuple<WorldCanvas::Layer, QString, QString>> layers = {
      {WorldCanvas::Relief,
       QStringLiteral("Relief"),
       QStringLiteral("Hill shading from the heightmap")},
      {WorldCanvas::Control,
       QStringLiteral("Faction control"),
       QStringLiteral("Region colours; hatched when contested")},
      {WorldCanvas::Borders, QStringLiteral("Region borders"), QString()},
      {WorldCanvas::Districts,
       QStringLiteral("Districts"),
       QStringLiteral("Apulia, Campania, Samnium, the Alps")},
      {WorldCanvas::Routes, QStringLiteral("Roads & sea lanes"), QString()},
      {WorldCanvas::Sites, QStringLiteral("Settlements & sites"), QString()},
      {WorldCanvas::Ports,
       QStringLiteral("Ports"),
       QStringLiteral("Anchor marks on harbours")},
      {WorldCanvas::Labels, QStringLiteral("Labels"), QString()},
      {WorldCanvas::Armies,
       QStringLiteral("Armies"),
       QStringLiteral("Banners with strength and supply")},
      {WorldCanvas::Movements,
       QStringLiteral("Campaign movements"),
       QStringLiteral("Marches made in the current event")},
      {WorldCanvas::Supply,
       QStringLiteral("Supply lines"),
       QStringLiteral("Each army's line to its depot")},
      {WorldCanvas::Resources,
       QStringLiteral("Resources"),
       QStringLiteral("Food, manpower, timber, stone, iron")},
      {WorldCanvas::Chokepoints,
       QStringLiteral("Chokepoints"),
       QStringLiteral("Sites and routes whose loss splits the network")},
      {WorldCanvas::Objectives,
       QStringLiteral("Objectives"),
       QStringLiteral("Where armies are marching")},
      {WorldCanvas::Issues,
       QStringLiteral("Problems"),
       QStringLiteral("Rings and dashes on invalid data")},
      {WorldCanvas::Legend,
       QStringLiteral("Legend"),
       QStringLiteral("Faction and route key")},
  };
  for (const auto& [layer, name, tip] : layers) {
    auto* item = new QListWidgetItem(name, m_layers);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
    item->setCheckState((m_canvas->layers() & layer) != 0U ? Qt::Checked
                                                           : Qt::Unchecked);
    item->setData(k_id_role, static_cast<unsigned>(layer));
    item->setToolTip(tip);
  }
  connect(m_layers, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
    if (!m_rebuilding) {
      m_canvas->set_layer(
          static_cast<WorldCanvas::Layer>(item->data(k_id_role).toUInt()),
          item->checkState() == Qt::Checked);
    }
  });
  tabs->addTab(m_layers, QStringLiteral("Layers"));

  auto* analysis = new QWidget(tabs);
  auto* layout = new QVBoxLayout(analysis);
  layout->setContentsMargins(6, 6, 6, 6);
  auto* form = new QFormLayout();
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  m_query_from = no_insert_combo(analysis);
  m_query_to = no_insert_combo(analysis);
  m_query_faction = new QComboBox(analysis);
  m_query_safe = new QCheckBox(QStringLiteral("Avoid hostile ground"), analysis);
  m_query_sea = new QCheckBox(QStringLiteral("Allow sea lanes"), analysis);
  m_query_sea->setChecked(true);
  m_query_days = new QDoubleSpinBox(analysis);
  m_query_days->setRange(0.5, 120.0);
  m_query_days->setValue(7.0);
  m_query_days->setSuffix(QStringLiteral(" days"));
  form->addRow(QStringLiteral("From"), m_query_from);
  form->addRow(QStringLiteral("To"), m_query_to);
  form->addRow(QStringLiteral("Marching as"), m_query_faction);
  form->addRow(QString(), m_query_safe);
  form->addRow(QString(), m_query_sea);
  form->addRow(QStringLiteral("Within"), m_query_days);
  layout->addLayout(form);
  auto* row = new QHBoxLayout();
  auto* path = new QPushButton(QStringLiteral("March"), analysis);
  path->setToolTip(QStringLiteral("Cheapest march from → to"));
  auto* routes = new QPushButton(QStringLiteral("Alternatives"), analysis);
  routes->setToolTip(QStringLiteral("How many independent routes join from and to"));
  auto* reach = new QPushButton(QStringLiteral("Reach"), analysis);
  reach->setToolTip(
      QStringLiteral("Every site reachable from 'From' within the day budget"));
  row->addWidget(path);
  row->addWidget(routes);
  row->addWidget(reach);
  layout->addLayout(row);
  auto* network =
      new QPushButton(QStringLiteral("Isolation, threats && chokepoints"), analysis);
  layout->addWidget(network);
  connect(path, &QPushButton::clicked, this, &CampaignWorkspace::run_path_query);
  connect(
      routes, &QPushButton::clicked, this, &CampaignWorkspace::run_route_count_query);
  connect(reach, &QPushButton::clicked, this, [this]() { run_reach_query(); });
  connect(network, &QPushButton::clicked, this, &CampaignWorkspace::run_network_report);
  m_query_result = make_browser(analysis);
  connect(m_query_result,
          &QTextBrowser::anchorClicked,
          this,
          &CampaignWorkspace::handle_link);
  layout->addWidget(m_query_result, 1);
  tabs->addTab(analysis, QStringLiteral("Analysis"));

  dock->setWidget(tabs);
  dock->setMinimumWidth(260);
  addDockWidget(Qt::LeftDockWidgetArea, dock);
  resizeDocks({dock}, {290}, Qt::Horizontal);
}

void CampaignWorkspace::refresh_outline() {
  const auto& def = m_document->definition();
  m_rebuilding = true;
  m_outline_items.clear();
  m_outline->clear();
  const auto index_item = [this](QTreeWidgetItem* item, const QString& id) {
    item->setData(0, k_id_role, id);
    m_outline_items.insert(id, item);
  };
  const auto group = [this](const QString& title, int count) {
    auto* item = new QTreeWidgetItem(
        m_outline, {QStringLiteral("%1  (%2)").arg(title).arg(count)});
    QFont font = item->font(0);
    font.setBold(true);
    item->setFont(0, font);
    item->setFlags(Qt::ItemIsEnabled);
    return item;
  };
  auto* regions =
      group(QStringLiteral("Regions"), static_cast<int>(def.regions.size()));
  for (const auto& region : def.regions) {
    auto* item = new QTreeWidgetItem(regions, {region.name});
    index_item(item, region.id);
    item->setToolTip(0, region.historical_name);
    for (const auto* site : def.sites_in(region.id)) {
      auto* child = new QTreeWidgetItem(
          item,
          {QStringLiteral("%1%2").arg(
              site->name,
              site->battlefield.empty() ? QString() : QStringLiteral("  ⚔"))});
      index_item(child, site->id);
      child->setToolTip(0,
                        QStringLiteral("%1 · %2").arg(
                            title_case(S::to_string(site->kind)), site->id));
    }
  }
  auto* routes = group(QStringLiteral("Routes"), static_cast<int>(def.routes.size()));
  for (const auto& route : def.routes) {
    auto* item = new QTreeWidgetItem(routes, {def.display_name(route.id)});
    index_item(item, route.id);
    item->setToolTip(0, title_case(S::to_string(route.kind)));
  }
  auto* armies = group(QStringLiteral("Armies"),
                       static_cast<int>(m_document->state().armies.size()));
  for (const auto& army : m_document->state().armies) {
    auto* item = new QTreeWidgetItem(armies, {army.name});
    index_item(item, army.id);
  }
  auto* events = group(QStringLiteral("Events"), static_cast<int>(def.events.size()));
  for (const auto& event : def.events) {
    auto* item = new QTreeWidgetItem(
        events, {QStringLiteral("%1 — %2").arg(event.date_label(), event.name)});
    index_item(item, QStringLiteral("event:%1").arg(event.id));
  }
  regions->setExpanded(true);
  m_rebuilding = false;
  apply_outline_filter(m_outline_filter->text());
  refresh_outline_selection();
}

void CampaignWorkspace::apply_outline_filter(const QString& text) {
  const QString needle = text.trimmed();
  std::function<bool(QTreeWidgetItem*)> visit = [&](QTreeWidgetItem* item) -> bool {
    bool any_child = false;
    for (int i = 0; i < item->childCount(); ++i) {
      any_child = visit(item->child(i)) || any_child;
    }
    const bool self =
        needle.isEmpty() || item->text(0).contains(needle, Qt::CaseInsensitive) ||
        item->data(0, k_id_role).toString().contains(needle, Qt::CaseInsensitive);
    const bool show = self || any_child;
    item->setHidden(!show);
    if (!needle.isEmpty() && any_child) {
      item->setExpanded(true);
    }
    return show;
  };
  for (int i = 0; i < m_outline->topLevelItemCount(); ++i) {
    visit(m_outline->topLevelItem(i));
  }
}

void CampaignWorkspace::refresh_outline_selection() {
  const QString id = m_document->selection();
  const QSignalBlocker blocker(m_outline);
  m_outline->clearSelection();
  if (auto* item = m_outline_items.value(id, nullptr); item != nullptr) {
    item->setSelected(true);
    m_outline->scrollToItem(item);
  }
}

void CampaignWorkspace::refresh_query_sites() {
  const auto& def = m_document->definition();
  QVector<const S::Site*> sorted;
  for (const auto& site : def.sites) {
    sorted.append(&site);
  }
  std::sort(sorted.begin(), sorted.end(), [](const S::Site* a, const S::Site* b) {
    return a->name < b->name;
  });
  for (auto* box : {m_query_from, m_query_to}) {
    const QString current = box->currentData().toString();
    const QSignalBlocker blocker(box);
    box->clear();
    for (const auto* site : sorted) {
      box->addItem(site->name, site->id);
    }
    box->setCurrentIndex(std::max(0, box->findData(current)));
  }
  const QString faction = m_query_faction->currentData().toString();
  m_query_faction->clear();
  m_query_faction->addItem(QStringLiteral("Anyone"), QString());
  for (const auto& entry : def.factions) {
    m_query_faction->addItem(entry.name, entry.id);
  }
  m_query_faction->setCurrentIndex(std::max(0, m_query_faction->findData(faction)));
}

void CampaignWorkspace::show_path(const QString& from, const QString& to) {
  m_query_from->setCurrentIndex(std::max(0, m_query_from->findData(from)));
  m_query_to->setCurrentIndex(std::max(0, m_query_to->findData(to)));
  if (auto* tabs = qobject_cast<QTabWidget*>(m_explorer_tabs)) {
    tabs->setCurrentIndex(2);
  }
  run_path_query();
}

void CampaignWorkspace::run_path_query() {
  const auto& def = m_document->definition();
  S::TraversalRules rules;
  rules.faction = m_query_faction->currentData().toString();
  rules.avoid_hostile = m_query_safe->isChecked();
  rules.allow_sea = m_query_sea->isChecked();
  const QString from = m_query_from->currentData().toString();
  const QString to = m_query_to->currentData().toString();
  const S::Path path =
      S::StrategicGraph(def, m_document->state()).shortest_path(from, to, rules);
  m_canvas->clear_reach();
  if (!path.found) {
    m_canvas->clear_highlight_path();
    m_query_result->setHtml(
        QStringLiteral("<span class='bad'><b>No route</b></span> from %1 to %2 "
                       "under these rules.")
            .arg(link(from), link(to)));
    return;
  }
  m_canvas->set_highlight_path(path);
  QString html =
      QStringLiteral("<h2>%1 days</h2><div class='dim'>%2 km · %3 · narrowest road "
                     "carries %4/5</div><ol>")
          .arg(path.days, 0, 'f', 1)
          .arg(path.km, 0, 'f', 0)
          .arg(plural(static_cast<int>(path.routes.size()),
                      QStringLiteral("leg"),
                      QStringLiteral("legs")) +
               (path.sea_legs > 0 ? QStringLiteral(", %1 by sea").arg(path.sea_legs)
                                  : QString()))
          .arg(path.min_throughput);
  for (int i = 0; i < path.routes.size(); ++i) {
    html += QStringLiteral("<li>%1 <span class='dim'>by</span> %2</li>")
                .arg(link(path.sites[i + 1]), link(path.routes[i]));
  }
  m_query_result->setHtml(html + QStringLiteral("</ol>"));
  emit feedback(QStringLiteral("March from %1 to %2: %3 days. Esc clears.")
                    .arg(def.display_name(from), def.display_name(to))
                    .arg(path.days, 0, 'f', 1),
                true);
}

void CampaignWorkspace::run_route_count_query() {
  S::TraversalRules rules;
  rules.faction = m_query_faction->currentData().toString();
  rules.avoid_hostile = m_query_safe->isChecked();
  rules.allow_sea = m_query_sea->isChecked();
  const QString from = m_query_from->currentData().toString();
  const QString to = m_query_to->currentData().toString();
  const int count = S::StrategicGraph(m_document->definition(), m_document->state())
                        .route_count(from, to, rules);
  m_query_result->setHtml(
      QStringLiteral("<h2>%1</h2><div class='dim'>independent routes from %2 to %3. "
                     "An enemy must cut %1 to separate them.</div>")
          .arg(count)
          .arg(link(from), link(to)));
}

void CampaignWorkspace::run_reach_query(const QString& from_override,
                                        double days_override) {
  const auto& def = m_document->definition();
  S::TraversalRules rules;
  rules.faction = m_query_faction->currentData().toString();
  rules.avoid_hostile = m_query_safe->isChecked();
  rules.allow_sea = m_query_sea->isChecked();
  const QString from =
      from_override.isEmpty() ? m_query_from->currentData().toString() : from_override;
  const double days = days_override > 0 ? days_override : m_query_days->value();
  const auto reach =
      S::StrategicGraph(def, m_document->state()).reachable(from, rules, days);
  m_canvas->clear_highlight_path();
  m_canvas->set_reach(reach, days);
  QVector<std::pair<double, QString>> sorted;
  for (const auto& [site, d] : reach) {
    sorted.append({d, site});
  }
  std::sort(sorted.begin(), sorted.end());
  QString html =
      QStringLiteral("<h2>%1</h2><div class='dim'>within %2 days of %3</div><table>")
          .arg(plural(static_cast<int>(reach.size()),
                      QStringLiteral("site"),
                      QStringLiteral("sites")))
          .arg(days)
          .arg(link(from));
  for (const auto& [d, site] : sorted) {
    html += QStringLiteral("<tr><td>%1</td><td class='dim'>%2 d</td></tr>")
                .arg(link(site))
                .arg(d, 0, 'f', 1);
  }
  m_query_result->setHtml(html + QStringLiteral("</table>"));
  if (auto* tabs = qobject_cast<QTabWidget*>(m_explorer_tabs)) {
    tabs->setCurrentIndex(2);
  }
}

void CampaignWorkspace::run_network_report() {
  const auto& def = m_document->definition();
  const auto& state = m_document->state();
  const S::StrategicGraph graph(def, state);
  QString html = QStringLiteral("<h4>Cut off from home</h4>");
  const auto isolated = S::isolated_sites(def, state);
  if (isolated.isEmpty()) {
    html += QStringLiteral(
        "<span class='dim'>None — every settlement can reach its capital.</span>");
  }
  for (const auto& entry : isolated) {
    html += QStringLiteral("%1 <span class='dim'>cannot reach</span> %2<br>")
                .arg(link(entry.site), link(entry.capital));
  }
  html += QStringLiteral("<h4>Threatened routes</h4>");
  const auto threats = S::threatened_routes(def, state, m_query_days->value());
  if (threats.isEmpty()) {
    html += QStringLiteral("<span class='dim'>None within %1 days.</span>")
                .arg(m_query_days->value());
  }
  for (const auto& threat : threats.mid(0, 14)) {
    html += QStringLiteral("%1 <span class='dim'>— %2 in %3 d</span><br>")
                .arg(link(threat.route), link(threat.army))
                .arg(threat.days, 0, 'f', 1);
  }
  html += QStringLiteral("<h4>Chokepoints</h4>");
  QStringList sites;
  for (const auto& site : graph.chokepoint_sites(S::TraversalRules::anything())) {
    sites.append(link(site));
  }
  html += sites.join(QStringLiteral(", "));
  html += QStringLiteral("<h4>Overland chokepoints</h4>");
  QStringList land;
  for (const auto& site : graph.chokepoint_sites(S::TraversalRules::land_only())) {
    land.append(link(site));
  }
  html += land.join(QStringLiteral(", "));
  m_query_result->setHtml(html);
  if (auto* tabs = qobject_cast<QTabWidget*>(m_explorer_tabs)) {
    tabs->setCurrentIndex(2);
  }
}

} // namespace MapEditor
