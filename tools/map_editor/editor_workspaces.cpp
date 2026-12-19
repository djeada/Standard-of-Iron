#include <QAction>
#include <QButtonGroup>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextBrowser>
#include <QToolBar>
#include <QToolButton>

#include "campaign_workspace.h"
#include "editor_window.h"
#include "game/strategic/strategic_assets.h"
#include "game/strategic/strategic_encounter.h"
#include "game/strategic/strategic_events.h"
#include "generator_panel.h"
#include "ui/theme.h"
#include "world_canvas.h"
#include "world_document.h"

namespace MapEditor {

auto EditorWindow::build_workspace_bar() -> QWidget* {
  auto* bar = new QWidget(this);
  bar->setObjectName(QStringLiteral("workspace_bar"));
  bar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  bar->setStyleSheet(QStringLiteral(
      "#workspace_bar{background:#1A140F;border-bottom:1px solid #4A3820;}"
      "#workspace_bar QToolButton[workspace='true']{padding:6px 16px;border:none;"
      "border-bottom:2px solid "
      "transparent;color:#C7A66D;font-weight:600;background:transparent;}"
      "#workspace_bar "
      "QToolButton[workspace='true']:checked{color:#F4E7C8;border-bottom:2px solid "
      "#D4A15A;}"
      "#workspace_bar QToolButton[workspace='true']:disabled{color:#5A4630;}"
      "#workspace_bar QToolButton[workspace='true']:hover{color:#F4E7C8;}"
      "#workspace_bar QLabel{color:#9C8158;}"
      "#workspace_bar QLabel a{color:#E8C98B;}"
      "#workspace_search{background:#231B14;border:1px solid "
      "#4A3820;border-radius:12px;"
      "padding:4px 12px;color:#8D7146;text-align:left;}"
      "#workspace_search:hover{border-color:#A7814A;color:#C7A66D;}"));
  auto* layout = new QHBoxLayout(bar);
  layout->setContentsMargins(8, 2, 8, 0);
  layout->setSpacing(2);
  auto* group = new QButtonGroup(bar);
  group->setExclusive(true);
  const auto tab = [&](const QString& text, const QString& tip, Workspace workspace) {
    auto* button = new QToolButton(bar);
    button->setText(text);
    button->setToolTip(tip);
    button->setCheckable(true);
    button->setProperty("workspace", true);
    group->addButton(button);
    connect(button, &QToolButton::clicked, this, [this, workspace]() {
      set_workspace(workspace);
    });
    layout->addWidget(button);
    return button;
  };
  m_campaign_tab = tab(QStringLiteral("Campaign"),
                       QStringLiteral("The strategic world: regions, roads, armies, "
                                      "supply and the war's timeline (Ctrl+1)"),
                       Workspace::Campaign);
  m_battlefield_tab =
      tab(QStringLiteral("Battlefield"),
          QStringLiteral(
              "Edit the battle map: terrain, roads, settlements, spawns (Ctrl+2)"),
          Workspace::Battlefield);
  m_mission_tab =
      tab(QStringLiteral("Mission"),
          QStringLiteral(
              "Objectives, forces, waves and dialogue on top of the map (Ctrl+3)"),
          Workspace::Mission);
  layout->addSpacing(Theme::spacingSmall());
  m_breadcrumb = new QLabel(bar);
  m_breadcrumb->setTextFormat(Qt::RichText);
  m_breadcrumb->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  connect(m_breadcrumb, &QLabel::linkActivated, this, [this](const QString& link) {
    if (link == QLatin1String("campaign")) {
      set_workspace(Workspace::Campaign);
    } else if (link.startsWith(QStringLiteral("site:"))) {
      set_workspace(Workspace::Campaign);
      m_campaign->select_entity(link.mid(5));
    } else if (link == QLatin1String("battlefield")) {
      set_workspace(Workspace::Battlefield);
    }
  });
  layout->addWidget(m_breadcrumb, 1);
  m_problem_badge = new QToolButton(bar);
  m_problem_badge->setAutoRaise(true);
  m_problem_badge->setToolTip(QStringLiteral("Campaign problems — click to review"));
  connect(m_problem_badge, &QToolButton::clicked, this, [this]() {
    set_workspace(Workspace::Campaign);
    m_campaign->show_problems();
  });
  layout->addWidget(m_problem_badge);
  auto* search = new QToolButton(bar);
  search->setObjectName(QStringLiteral("workspace_search"));
  search->setText(QStringLiteral("Commands  ·  Ctrl+K"));
  search->setToolTip(QStringLiteral("Search commands, battlefields and missions"));
  connect(search, &QToolButton::clicked, this, [this]() { open_command_palette(); });
  layout->addWidget(search);
  m_palette = new CommandPalette(this);
  return bar;
}

void EditorWindow::ensure_campaign() {
  if (m_campaign != nullptr) {
    return;
  }
  m_campaign = new CampaignWorkspace(m_stack);
  m_campaign->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  m_stack->addWidget(m_campaign);
  connect(m_campaign,
          &CampaignWorkspace::feedback,
          this,
          [this](const QString& message, bool success) {
            show_action_feedback(message, success);
          });
  connect(
      m_campaign, &CampaignWorkspace::cursor_text, this, [this](const QString& text) {
        if (m_cursor_label != nullptr && m_workspace == Workspace::Campaign) {
          m_cursor_label->setText(text);
        }
      });
  connect(m_campaign->document(), &WorldDocument::changed, this, [this]() {
    m_context_dirty = true;
    refresh_campaign_context();
  });
  connect(m_campaign, &CampaignWorkspace::summary_changed, this, [this]() {
    on_undo_redo_changed();
    update_window_title();
  });
  connect(m_campaign,
          &CampaignWorkspace::open_battlefield_requested,
          this,
          &EditorWindow::open_battlefield_from_campaign);
  watch_campaign_for_recovery();
  connect(
      m_campaign,
      &CampaignWorkspace::generate_battlefield_requested,
      this,
      [this](const QJsonObject& request, const QString& title, const QString& site) {
        if (!maybe_save()) {
          return;
        }
        reset_to_new_map();
        m_anchor_site = site;
        set_workspace(Workspace::Battlefield);
        select_sidebar_tab(QStringLiteral("Generator"));
        m_generator_panel->prefill_from(request);
        show_action_feedback(
            QStringLiteral(
                "Generator prefilled for %1. Press Generate to build the battlefield.")
                .arg(title));
      });
}

auto EditorWindow::open_campaign(const QString& path) -> CampaignWorkspace* {
  ensure_campaign();
  const QString target =
      path.isEmpty()
          ? QDir(repository_root())
                .filePath(QString::fromLatin1(Game::Strategic::k_default_world_path))
          : path;
  if (m_campaign->document()->path() != target) {
    m_campaign->open_world(target);
  }
  set_workspace(Workspace::Campaign);
  return m_campaign;
}

void EditorWindow::open_battlefield_from_campaign(const QString& map_path,
                                                  const QString& mission_id,
                                                  const QString& site_id) {
  const QString mission_path =
      mission_id.isEmpty()
          ? QString()
          : QDir(repository_root())
                .filePath(QStringLiteral("assets/missions/%1.json").arg(mission_id));
  const QString target = !mission_path.isEmpty() && QFileInfo::exists(mission_path)
                             ? mission_path
                             : map_path;
  if (target.isEmpty()) {
    show_action_feedback(QStringLiteral("That site links no battlefield file."), false);
    return;
  }
  if (QFileInfo(target).absoluteFilePath() != m_current_file_path) {
    if (!maybe_save() || !load_file(target)) {
      return;
    }
  }
  m_anchor_site = site_id;
  set_workspace(m_mission_mode ? Workspace::Mission : Workspace::Battlefield);
}

void EditorWindow::ensure_campaign_context_world() {
  ensure_campaign();
  if (m_campaign->has_world()) {
    return;
  }
  const QString path =
      QDir(repository_root())
          .filePath(QString::fromLatin1(Game::Strategic::k_default_world_path));
  if (QFileInfo::exists(path)) {
    QString error;
    (void)m_campaign->document()->load(path, &error);
  }
}

void EditorWindow::set_workspace(Workspace workspace) {
  if (workspace == Workspace::Campaign && m_campaign == nullptr) {
    open_campaign();
    return;
  }
  if (workspace == Workspace::Mission && !m_mission_mode) {
    m_palette->set_entries(palette_entries());
    m_palette->open_with(QStringLiteral("mission "));
    return;
  }
  m_workspace = workspace;
  const bool campaign = workspace == Workspace::Campaign;
  if (campaign && m_walkability_action != nullptr) {
    m_walkability_action->setChecked(false);
  }
  if (m_problems_dock != nullptr) {
    // The Problems dock belongs to the battlefield; it steps aside for the
    // campaign and comes back with the battlefield.
    if (campaign && m_problems_dock->isVisible()) {
      m_problems_open_before_campaign = true;
      m_problems_dock->hide();
    } else if (!campaign && m_problems_open_before_campaign) {
      m_problems_open_before_campaign = false;
      m_problems_dock->show();
    }
  }
  if (m_objects_dock != nullptr) {
    if (campaign && m_objects_dock->isVisible()) {
      m_objects_open_before_campaign = true;
      m_objects_dock->hide();
    } else if (!campaign && m_objects_open_before_campaign) {
      m_objects_open_before_campaign = false;
      m_objects_dock->show();
    }
  }
  if (m_campaign != nullptr) {
    const auto policy = campaign ? QSizePolicy::Expanding : QSizePolicy::Ignored;
    m_campaign->setSizePolicy(policy, policy);
  }
  m_stack->setCurrentWidget(campaign ? static_cast<QWidget*>(m_campaign)
                                     : m_battlefield_page);
  if (m_main_toolbar != nullptr) {
    m_main_toolbar->setVisible(!campaign);
  }
  if (m_cursor_label != nullptr) {
    m_cursor_label->clear();
  }
  m_dimensions_label->setVisible(!campaign);
  if (!campaign && m_sidebar_tabs != nullptr) {
    if (workspace == Workspace::Mission && m_mission_scroll != nullptr) {
      m_sidebar_tabs->setCurrentWidget(m_mission_scroll);
    } else if (m_sidebar_tabs->currentWidget() == m_mission_scroll) {
      m_sidebar_tabs->setCurrentIndex(0);
    }
  }
  if (campaign) {
    m_campaign->canvas()->setFocus();
  } else {
    m_canvas->setFocus();
  }
  refresh_preview_state();
  refresh_json_preview();
  update_window_title();
}

void EditorWindow::refresh_workspace_bar() {
  if (m_campaign_tab == nullptr) {
    return;
  }
  m_campaign_tab->setChecked(m_workspace == Workspace::Campaign);
  m_battlefield_tab->setChecked(m_workspace == Workspace::Battlefield);
  m_mission_tab->setChecked(m_workspace == Workspace::Mission);
  m_mission_tab->setText(m_mission_mode ? QStringLiteral("Mission")
                                        : QStringLiteral("Mission…"));
  QStringList crumbs;
  const QString link_style = QStringLiteral("color:#E8C98B;text-decoration:none");
  const QString campaign_name =
      m_campaign != nullptr && m_campaign->has_world()
          ? m_campaign->document()->definition().name.section(QLatin1Char(':'), 0, 0)
          : QStringLiteral("Campaign");
  if (m_workspace == Workspace::Campaign) {
    crumbs.append(QStringLiteral("<b style='color:#F4E7C8'>%1</b>")
                      .arg(campaign_name.toHtmlEscaped()));
    if (m_campaign != nullptr) {
      const auto& doc = *m_campaign->document();
      if (const auto* event = doc.current_event()) {
        crumbs.append(event->date_label());
      } else {
        crumbs.append(doc.definition().start_label);
      }
      if (!doc.selection().isEmpty()) {
        crumbs.append(
            QStringLiteral("<span style='color:#E8C98B'>%1</span>")
                .arg(doc.definition().display_name(doc.selection()).toHtmlEscaped()));
      }
    }
  } else {
    QString site = m_anchor_site;
    if (site.isEmpty() && m_campaign != nullptr) {
      site = m_campaign->site_for_battlefield(
          m_mission_mode ? m_linked_map_file_path : m_current_file_path,
          m_mission_mode ? m_mission_data->id() : QString());
    }
    crumbs.append(QStringLiteral("<a href='campaign' style='%2'>%1</a>")
                      .arg(campaign_name.toHtmlEscaped(), link_style));
    if (!site.isEmpty() && m_campaign != nullptr) {
      crumbs.append(QStringLiteral("<a href='site:%1' style='%3'>%2</a>")
                        .arg(site,
                             m_campaign->document()
                                 ->definition()
                                 .display_name(site)
                                 .toHtmlEscaped(),
                             link_style));
    }
    if (m_context_site != site) {
      m_context_site = site;
      m_context_dirty = true;
    }
    refresh_campaign_context();
    const QString map_file =
        QFileInfo(m_mission_mode ? m_linked_map_file_path : m_current_file_path)
            .fileName();
    const QString map_label = map_file.isEmpty() ? m_map_data->name() : map_file;
    crumbs.append(m_workspace == Workspace::Mission
                      ? QStringLiteral("<a href='battlefield' style='%2'>%1</a>")
                            .arg(map_label.toHtmlEscaped(), link_style)
                      : QStringLiteral("<b style='color:#F4E7C8'>%1</b>")
                            .arg(map_label.toHtmlEscaped()));
    if (m_workspace == Workspace::Mission) {
      crumbs.append(QStringLiteral("<b style='color:#F4E7C8'>%1</b>")
                        .arg(m_mission_data->title().toHtmlEscaped()));
    }
  }
  m_breadcrumb->setText(
      crumbs.join(QStringLiteral("  <span style='color:#5A4630'>›</span>  ")));
  m_breadcrumb->setToolTip(m_workspace == Workspace::Campaign ? QString{}
                                                              : m_current_file_path);
  if (m_campaign != nullptr && m_campaign->has_world()) {
    const auto& report = m_campaign->document()->report();
    m_problem_badge->setVisible(m_workspace == Workspace::Campaign ||
                                report.errors() > 0 || report.warnings() > 0);
    m_problem_badge->setText(
        report.errors() + report.warnings() == 0
            ? QStringLiteral("✔ Campaign valid")
            : QStringLiteral("✖ %1  ⚠ %2").arg(report.errors()).arg(report.warnings()));
  } else {
    m_problem_badge->setVisible(false);
  }
}

void EditorWindow::refresh_campaign_context() {
  namespace S = Game::Strategic;
  // Replaying the world and laying out rich text belongs to this details
  // page, never to an unrelated battlefield edit or title change.
  if (!m_context_dirty || m_workspace == Workspace::Campaign ||
      m_campaign_context == nullptr ||
      m_sidebar_tabs->currentWidget() != m_details_stack->parentWidget() ||
      m_details_stack->currentWidget() != m_campaign_context) {
    return;
  }
  m_context_dirty = false;
  const auto& site_id = m_context_site;
  if (m_campaign == nullptr || !m_campaign->has_world() || site_id.isEmpty()) {
    m_campaign_context->setHtml(
        QStringLiteral("<h2>Campaign</h2><p class='dim'>This battlefield is not linked "
                       "to a campaign site. Link "
                       "one from the Campaign workspace (a site's <i>Battlefield "
                       "map</i> and <i>Mission</i> "
                       "fields), or open it from the campaign map.</p>"));
    return;
  }
  const auto& def = m_campaign->document()->definition();
  const auto* site = def.site(site_id);
  if (site == nullptr) {
    m_campaign_context->clear();
    return;
  }
  int index = static_cast<int>(def.events.size());
  QString event_label;
  for (int i = 0; i < def.events.size(); ++i) {
    if (!site->battlefield.mission.isEmpty() &&
        def.events[i].mission == site->battlefield.mission) {
      index = i;
      event_label =
          def.events[i].name + QStringLiteral(" · ") + def.events[i].date_label();
      break;
    }
  }
  const S::WorldState state = S::state_after(def, index);
  const S::Season season =
      index < def.events.size() ? def.events[index].season : S::Season::Spring;
  const S::Encounter encounter = S::encounter_at(def, state, site_id);
  const S::EncounterContext context =
      S::encounter_context(def, state, encounter, season);
  const auto name = [&def](const QString& id) {
    return def.display_name(id).toHtmlEscaped();
  };
  QString html = QStringLiteral("<h2>%1</h2><div class='dim'>%2 · %3 · <a "
                                "href='site:%4'>show on the campaign map</a></div>")
                     .arg(site->name.toHtmlEscaped(),
                          name(site->region),
                          S::to_string(site->terrain),
                          site_id);
  if (!event_label.isEmpty()) {
    html += QStringLiteral("<h4>THE SITUATION BEFORE</h4>%1")
                .arg(event_label.toHtmlEscaped());
  }
  QStringList combatants;
  if (index < def.events.size()) {
    for (const auto& effect : def.events[index].effects) {
      const bool army_effect = effect.op == S::EffectOp::MoveArmy ||
                               effect.op == S::EffectOp::SetArmyStrength ||
                               effect.op == S::EffectOp::ScaleArmy ||
                               effect.op == S::EffectOp::DisbandArmy;
      if (army_effect && state.army(effect.target) != nullptr &&
          !combatants.contains(effect.target)) {
        combatants.append(effect.target);
      }
    }
  }
  html += QStringLiteral("<table>");
  html += QStringLiteral("<tr><td>Held by</td><td><b>%1</b></td></tr>")
              .arg(name(context.controller));
  if (!combatants.isEmpty()) {
    for (const auto& id : combatants) {
      const auto* army = state.army(id);
      html +=
          QStringLiteral("<tr><td>%1</td><td><b>%2</b> — %3 foot, %4 horse%5</td></tr>")
              .arg(name(army->faction), name(id))
              .arg(army->infantry)
              .arg(army->cavalry)
              .arg(army->elephants == 1 ? QStringLiteral(", 1 elephant")
                   : army->elephants > 1
                       ? QStringLiteral(", %1 elephants").arg(army->elephants)
                       : QString());
    }
  } else {
    html += QStringLiteral("<tr><td>Attacker</td><td><b>%1</b>%2</td></tr>")
                .arg(name(context.attacker),
                     encounter.attacker_army.isEmpty()
                         ? QString()
                         : QStringLiteral(" — %1, %2 men")
                               .arg(name(encounter.attacker_army))
                               .arg(context.attacker_soldiers));
    html += QStringLiteral("<tr><td>Defender</td><td><b>%1</b>%2</td></tr>")
                .arg(name(context.defender),
                     encounter.defender_army.isEmpty()
                         ? QString()
                         : QStringLiteral(" — %1, %2 men")
                               .arg(name(encounter.defender_army))
                               .arg(context.defender_soldiers));
  }
  html +=
      QStringLiteral("<tr><td>Season</td><td>%1</td></tr>").arg(S::to_string(season));
  html +=
      QStringLiteral("<tr><td>Walls</td><td>%1</td></tr>").arg(context.fortification);
  html += QStringLiteral("</table>");
  html += QStringLiteral("<h4>ROADS THAT SHOULD ENTER THIS MAP</h4>");
  for (const auto* route : def.routes_at(site_id)) {
    html += QStringLiteral(
                "%1 <span class='dim'>from</span> %2 <span class='dim'>(%3)</span><br>")
                .arg(name(route->id),
                     name(route->other_end(site_id)),
                     S::to_string(route->kind));
  }
  html += QStringLiteral("<h4>WHAT THE GENERATOR WOULD BUILD</h4>%1 · preset <b>%2</b> "
                         "· biome <b>%3</b>%4")
              .arg(context.kind,
                   context.preset,
                   context.biome,
                   context.coastal ? QStringLiteral(" · coast") : QString());
  m_campaign_context->setHtml(html);
}

void EditorWindow::set_mission_mode(bool enabled) {
  m_mission_mode = enabled;
  if (m_canvas != nullptr) {
    m_canvas->set_mission_data(enabled ? m_mission_data : nullptr);
  }
  if (m_sidebar_tabs != nullptr && m_mission_scroll != nullptr) {
    const int index = m_sidebar_tabs->indexOf(m_mission_scroll);
    if (index >= 0) {
      m_sidebar_tabs->setTabVisible(index, enabled);
    }
  }
  schedule_json_preview();
  update_window_title();
}

void EditorWindow::update_window_title() {
  QString title;
  if (m_workspace == Workspace::Campaign && m_campaign != nullptr) {
    const auto* doc = m_campaign->document();
    title = QStringLiteral("%1%2 — Campaign — Standard of Iron Editor")
                .arg(doc->path().isEmpty() ? doc->definition().name
                                           : QFileInfo(doc->path()).fileName(),
                     doc->is_modified() ? QStringLiteral(" •") : QString());
  } else {
    const QString name =
        !m_current_file_path.isEmpty()
            ? QFileInfo(m_current_file_path).fileName()
            : (m_mission_mode ? m_mission_data->title() : m_map_data->name());
    const bool modified =
        m_map_data->is_modified() || (m_mission_mode && m_mission_data->is_modified());
    title = QStringLiteral("%1%2 — %3 — Standard of Iron Editor")
                .arg(name,
                     modified ? QStringLiteral(" •") : QString(),
                     m_workspace == Workspace::Mission ? QStringLiteral("Mission")
                                                       : QStringLiteral("Battlefield"));
  }
  setWindowTitle(title);
  refresh_workspace_bar();
}

} // namespace MapEditor
