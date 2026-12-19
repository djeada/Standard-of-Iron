#include <QAction>
#include <QActionGroup>
#include <QComboBox>
#include <QFont>
#include <QMenu>
#include <QToolBar>

#include <algorithm>

#include "campaign_ui.h"
#include "campaign_workspace.h"
#include "game/strategic/strategic_assets.h"
#include "game/strategic/strategic_encounter.h"
#include "game/strategic/strategic_supply.h"
#include "world_canvas.h"
#include "world_document.h"

namespace MapEditor {

namespace S = Game::Strategic;

using CampaignUi::plural;
using CampaignUi::title_case;

void CampaignWorkspace::build_toolbar() {
  auto* bar = addToolBar(QStringLiteral("Campaign tools"));
  bar->setObjectName(QStringLiteral("campaign_tools"));
  bar->setMovable(false);
  bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
  m_tools = new QActionGroup(this);
  const auto add_tool = [&](const QString& text,
                            WorldCanvas::Tool tool,
                            const QString& key,
                            const QString& tip) {
    auto* action = bar->addAction(text);
    action->setCheckable(true);
    action->setShortcut(QKeySequence(key));
    action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    action->setToolTip(
        QStringLiteral("<b>%1</b> <span style='color:#9C8158'>%2</span><br>%3")
            .arg(text, key, tip));
    m_tools->addAction(action);
    addAction(action);
    connect(action, &QAction::triggered, this, [this, tool]() {
      m_canvas->set_tool(tool);
    });
    return action;
  };
  add_tool(
      QStringLiteral("Select"),
      WorldCanvas::Tool::Select,
      QStringLiteral("S"),
      QStringLiteral("Click to select. Drag to pan. Drag a selected site's move handle "
                     "or a route's bend square to edit it."))
      ->setChecked(true);
  bar->addSeparator();
  add_tool(QStringLiteral("Add Site"),
           WorldCanvas::Tool::AddSite,
           QStringLiteral("N"),
           QStringLiteral("Click the map to place a site of the chosen kind. Hold "
                          "Shift to place several."));
  m_site_kind = new QComboBox(this);
  m_site_kind->setToolTip(QStringLiteral("Kind of site to place"));
  for (const auto& kind : S::all_site_kind_names()) {
    m_site_kind->addItem(title_case(kind), kind);
  }
  m_site_kind->setCurrentIndex(1);
  connect(m_site_kind, &QComboBox::currentIndexChanged, this, [this]() {
    m_canvas->set_new_site_kind(
        *S::site_kind_from_string(m_site_kind->currentData().toString()));
    m_tools->actions().at(1)->trigger();
  });
  bar->addWidget(m_site_kind);
  bar->addSeparator();
  add_tool(
      QStringLiteral("Add Route"),
      WorldCanvas::Tool::AddRoute,
      QStringLiteral("R"),
      QStringLiteral("Click two sites to join them; keep clicking to chain a road."));
  m_route_kind = new QComboBox(this);
  m_route_kind->setToolTip(QStringLiteral("Kind of route to lay"));
  for (const auto& kind : S::all_route_kind_names()) {
    m_route_kind->addItem(title_case(kind), kind);
  }
  m_route_kind->setCurrentIndex(1);
  connect(m_route_kind, &QComboBox::currentIndexChanged, this, [this]() {
    m_canvas->set_new_route_kind(
        *S::route_kind_from_string(m_route_kind->currentData().toString()));
    m_tools->actions().at(2)->trigger();
  });
  bar->addWidget(m_route_kind);
  add_tool(QStringLiteral("Bend"),
           WorldCanvas::Tool::Waypoint,
           QStringLiteral("B"),
           QStringLiteral(
               "Click the map to bend the selected route. Drag a bend to move it; "
               "double-click it to remove it."));
  bar->addSeparator();
  add_tool(QStringLiteral("Measure March"),
           WorldCanvas::Tool::PathQuery,
           QStringLiteral("M"),
           QStringLiteral("Click two sites to see the cheapest march between them."));
  bar->addSeparator();
  auto* complete = bar->addAction(QStringLiteral("Complete Network"));
  complete->setToolTip(QStringLiteral("Give every unconnected site a road and join "
                                      "every stranded group of sites to the main "
                                      "network. New routes are tagged 'auto'."));
  connect(complete, &QAction::triggered, this, &CampaignWorkspace::complete_network);
  auto* fit = bar->addAction(QStringLiteral("Fit"));
  fit->setShortcut(QKeySequence(QStringLiteral("Home")));
  fit->setShortcutContext(Qt::WidgetWithChildrenShortcut);
  addAction(fit);
  connect(fit, &QAction::triggered, m_canvas, &WorldCanvas::fit_all);
}

void CampaignWorkspace::open_battlefield_for(const QString& id) {
  const auto* site = m_document->definition().site(id);
  if (site == nullptr || site->battlefield.empty()) {
    emit feedback(
        QStringLiteral("This site has no battlefield yet — use Generate Battlefield."),
        false);
    return;
  }
  const QString map =
      site->battlefield.map.isEmpty()
          ? QString()
          : S::resolve_asset_path(m_document->root(), site->battlefield.map);
  emit open_battlefield_requested(map, site->battlefield.mission, id);
}

void CampaignWorkspace::generate_battlefield_for(const QString& id) {
  const auto& def = m_document->definition();
  const auto& state = m_document->state();
  if (def.site(id) == nullptr) {
    return;
  }
  const S::Encounter encounter = S::encounter_at(def, state, id);
  const S::EncounterContext context =
      S::encounter_context(def, state, encounter, S::current_season(def, state));
  emit generate_battlefield_requested(S::generation_request(def, state, context),
                                      QStringLiteral("%1 — %2, %3 attacking %4")
                                          .arg(context.site_name,
                                               context.kind,
                                               def.display_name(context.attacker),
                                               def.display_name(context.defender)),
                                      id);
}

void CampaignWorkspace::show_supply_for(const QString& id) {
  const auto& def = m_document->definition();
  QStringList armies;
  if (m_document->state().army(id) != nullptr) {
    armies = {id};
  } else if (def.site(id) != nullptr) {
    armies = S::armies_supplied_by(def, m_document->state(), id);
  }
  m_canvas->set_layer(WorldCanvas::Supply, true);
  if (armies.size() == 1) {
    if (const auto* report = m_document->supply_for(armies.first());
        report != nullptr && report->path.found) {
      m_canvas->set_highlight_path(report->path);
    }
  }
}

void CampaignWorkspace::delete_entity(const QString& id) {
  const auto& def = m_document->definition();
  const QString name = def.display_name(id);
  const S::EntityKind kind = def.kind_of(id);
  if (kind != S::EntityKind::Site && kind != S::EntityKind::Route) {
    if (!id.isEmpty()) {
      emit feedback(QStringLiteral("Only sites and routes can be deleted here."),
                    false);
    }
    return;
  }
  const int roads =
      kind == S::EntityKind::Site ? static_cast<int>(def.routes_at(id).size()) : 0;
  if (m_document->remove(id)) {
    emit feedback(
        roads > 0
            ? QStringLiteral("Deleted %1 and its %2. Ctrl+Z restores them.")
                  .arg(name,
                       plural(roads, QStringLiteral("road"), QStringLiteral("roads")))
            : QStringLiteral("Deleted %1. Ctrl+Z restores it.").arg(name),
        true);
  }
}

void CampaignWorkspace::show_context_menu(const QString& id,
                                          const S::LonLat& position,
                                          const QPoint& global) {
  const auto& def = m_document->definition();
  QMenu menu(this);
  const auto* site = def.site(id);
  const auto* route = def.route(id);
  const auto* army = m_document->state().army(id);
  const auto* region = def.region(id);
  if (site != nullptr) {
    menu.addSection(site->name);
    if (!site->battlefield.empty()) {
      auto* open = menu.addAction(QStringLiteral("Open Battlefield"),
                                  this,
                                  [this, id]() { open_battlefield_for(id); });
      QFont bold = open->font();
      bold.setBold(true);
      open->setFont(bold);
    }
    menu.addAction(QStringLiteral("Generate Battlefield"), this, [this, id]() {
      generate_battlefield_for(id);
    });
    menu.addSeparator();
    menu.addAction(QStringLiteral("March From Here…"), this, [this, id]() {
      m_query_from->setCurrentIndex(std::max(0, m_query_from->findData(id)));
      m_canvas->set_tool(WorldCanvas::Tool::PathQuery);
      m_tools->actions().at(4)->setChecked(true);
      emit feedback(QStringLiteral("Now click the destination."), true);
    });
    menu.addAction(QStringLiteral("Reach in 7 Days"), this, [this, id]() {
      run_reach_query(id, 7.0);
    });
    menu.addAction(
        QStringLiteral("Show Supply"), this, [this, id]() { show_supply_for(id); });
    menu.addSeparator();
    menu.addAction(QStringLiteral("Connect With a Road…"), this, [this]() {
      m_tools->actions().at(2)->trigger();
      emit feedback(QStringLiteral("Click this site, then the site to connect."), true);
    });
    if (m_document->at_start()) {
      auto* owner = menu.addMenu(QStringLiteral("Held at the Start By"));
      owner->addAction(QStringLiteral("Region's Controller"), this, [this, id]() {
        m_document->set_initial_controller(id, {});
      });
      owner->addAction(QStringLiteral("Neutral"), this, [this, id]() {
        m_document->set_initial_controller(id,
                                           QString::fromLatin1(S::k_neutral_faction));
      });
      for (const auto& faction : def.factions) {
        owner->addAction(faction.name, this, [this, id, f = faction.id]() {
          m_document->set_initial_controller(id, f);
        });
      }
    }
    menu.addSeparator();
    menu.addAction(
        QStringLiteral("Delete Site"), this, [this, id]() { delete_entity(id); });
  } else if (route != nullptr) {
    menu.addSection(def.display_name(id));
    menu.addAction(QStringLiteral("Add a Bend Here"), this, [this, id, position]() {
      m_document->add_waypoint(id, position);
    });
    if (!route->waypoints.isEmpty()) {
      menu.addAction(QStringLiteral("Straighten"), this, [this, id]() {
        m_document->clear_waypoints(id);
      });
    }
    auto* choke = menu.addAction(QStringLiteral("Chokepoint"));
    choke->setCheckable(true);
    choke->setChecked(route->chokepoint);
    connect(choke, &QAction::toggled, this, [this, id](bool on) {
      S::Route copy = *m_document->definition().route(id);
      copy.chokepoint = on;
      m_document->update_route(copy);
    });
    if (m_document->at_start()) {
      auto* status = menu.addMenu(QStringLiteral("Opening Status"));
      for (const auto value :
           {S::RouteStatus::Open, S::RouteStatus::Contested, S::RouteStatus::Blocked}) {
        auto* action = status->addAction(
            title_case(S::to_string(value)), this, [this, id, value]() {
              m_document->set_initial_route_status(id, value);
            });
        action->setCheckable(true);
        action->setChecked(S::route_status(def.initial_state, id) == value);
      }
    }
    menu.addSeparator();
    menu.addAction(
        QStringLiteral("Delete Route"), this, [this, id]() { delete_entity(id); });
  } else if (army != nullptr) {
    menu.addSection(army->name);
    menu.addAction(
        QStringLiteral("Show Supply"), this, [this, id]() { show_supply_for(id); });
    if (!army->objective.isEmpty()) {
      menu.addAction(QStringLiteral("Show March to Objective"),
                     this,
                     [this, from = army->location, to = army->objective]() {
                       show_path(from, to);
                     });
    }
    menu.addAction(QStringLiteral("Reach in 7 Days"),
                   this,
                   [this, from = army->location]() { run_reach_query(from, 7.0); });
  } else {
    if (region != nullptr) {
      menu.addSection(region->name);
      if (m_document->at_start()) {
        auto* owner = menu.addMenu(QStringLiteral("Held at the Start By"));
        owner->addAction(QStringLiteral("Neutral"), this, [this, id]() {
          m_document->set_initial_controller(id,
                                             QString::fromLatin1(S::k_neutral_faction));
        });
        for (const auto& faction : def.factions) {
          owner->addAction(faction.name, this, [this, id, f = faction.id]() {
            m_document->set_initial_controller(id, f);
          });
        }
      }
    }
    auto* add = menu.addMenu(QStringLiteral("Add Site Here"));
    for (const auto& kind : S::all_site_kind_names()) {
      add->addAction(title_case(kind), this, [this, kind, position]() {
        m_document->add_site(position, *S::site_kind_from_string(kind));
      });
    }
    menu.addSeparator();
    menu.addAction(QStringLiteral("Fit Map"), m_canvas, &WorldCanvas::fit_all);
  }
  menu.exec(global);
}

} // namespace MapEditor
