#include <QAction>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenuBar>
#include <QSignalBlocker>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>
#include <functional>
#include <utility>

#include "campaign_workspace.h"
#include "editor_window.h"
#include "world_document.h"

namespace MapEditor {

void EditorWindow::setup_menus() {

  auto* file_menu = menuBar()->addMenu("&File");

  auto* new_action = new QAction("&New", this);
  new_action->setShortcut(QKeySequence::New);
  new_action->setToolTip("Create a new map (Ctrl+N)");
  connect(new_action, &QAction::triggered, this, &EditorWindow::new_map);
  file_menu->addAction(new_action);

  auto* new_mission_action = new QAction("New &Mission", this);
  new_mission_action->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_N));
  new_mission_action->setToolTip("Create a complete mission definition");
  connect(new_mission_action, &QAction::triggered, this, &EditorWindow::new_mission);
  file_menu->addAction(new_mission_action);

  auto* open_action = new QAction("&Open...", this);
  open_action->setShortcut(QKeySequence::Open);
  open_action->setToolTip("Open an existing map (Ctrl+O)");
  connect(open_action, &QAction::triggered, this, &EditorWindow::open_map);
  file_menu->addAction(open_action);

  auto* open_world_action = new QAction("Open Campaign &World…", this);
  open_world_action->setToolTip(
      "Open a strategic world file in the Campaign workspace");
  connect(open_world_action, &QAction::triggered, this, [this]() {
    ensure_campaign();
    if (!m_campaign->maybe_save()) {
      return;
    }
    const QString path =
        QFileDialog::getOpenFileName(this,
                                     "Open Campaign World",
                                     QDir(repository_root()).filePath("assets/world"),
                                     "Campaign world (*.json)");
    if (!path.isEmpty()) {
      open_campaign(path);
    }
  });
  file_menu->addAction(open_world_action);

  file_menu->addSeparator();

  auto* save_action = new QAction("&Save", this);
  m_save_action = save_action;
  save_action->setShortcut(QKeySequence::Save);
  save_action->setToolTip("Save the current map (Ctrl+S)");
  connect(save_action, &QAction::triggered, this, &EditorWindow::save_map);
  file_menu->addAction(save_action);

  auto* save_as_action = new QAction("Save &As...", this);
  save_as_action->setShortcut(QKeySequence::SaveAs);
  save_as_action->setToolTip("Save the map to a new file (Ctrl+Shift+S)");
  connect(save_as_action, &QAction::triggered, this, &EditorWindow::save_map_as);
  file_menu->addAction(save_as_action);
  auto* export_action = new QAction(tr("&Export to My Maps…"), this);
  export_action->setObjectName(QStringLiteral("exportPlayerMap"));
  export_action->setToolTip(tr("Validate and copy this battlefield to Skirmish"));
  connect(export_action, &QAction::triggered, this, &EditorWindow::export_player_map);
  file_menu->addAction(export_action);

  file_menu->addSeparator();

  auto* exit_action = new QAction("E&xit", this);
  exit_action->setShortcut(QKeySequence::Quit);
  connect(exit_action, &QAction::triggered, this, &QWidget::close);
  file_menu->addAction(exit_action);

  auto* edit_menu = menuBar()->addMenu("&Edit");

  m_undo_action = new QAction("&Undo", this);
  m_undo_action->setIconText(QStringLiteral("Undo"));
  m_undo_action->setShortcut(QKeySequence::Undo);
  m_undo_action->setEnabled(false);
  m_undo_action->setToolTip("Undo the last change (Ctrl+Z)");
  connect(m_undo_action, &QAction::triggered, this, &EditorWindow::undo);
  edit_menu->addAction(m_undo_action);

  m_redo_action = new QAction("&Redo", this);
  m_redo_action->setIconText(QStringLiteral("Redo"));
  m_redo_action->setShortcut(QKeySequence::Redo);
  m_redo_action->setEnabled(false);
  m_redo_action->setToolTip("Redo the last undone change (Ctrl+Y)");
  connect(m_redo_action, &QAction::triggered, this, &EditorWindow::redo);
  edit_menu->addAction(m_redo_action);

  edit_menu->addSeparator();

  auto* resize_action = new QAction("&Resize Map...", this);
  resize_action->setToolTip("Resize the grid dimensions");
  connect(resize_action, &QAction::triggered, this, &EditorWindow::resize_map);
  edit_menu->addAction(resize_action);

  auto* biome_action = new QAction("Edit &Biome JSON...", this);
  biome_action->setToolTip("Edit ground and biome rendering settings");
  connect(biome_action, &QAction::triggered, this, &EditorWindow::edit_biome);
  edit_menu->addAction(biome_action);

  edit_menu->addSeparator();

  auto* duplicate_action = new QAction("&Duplicate Selection", this);
  duplicate_action->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
  duplicate_action->setToolTip("Duplicate the selected element one cell away (Ctrl+D)");
  connect(
      duplicate_action, &QAction::triggered, m_canvas, &MapCanvas::duplicate_selection);
  edit_menu->addAction(duplicate_action);

  auto* copy_action = new QAction("&Copy Selection", this);
  copy_action->setShortcut(QKeySequence::Copy);
  copy_action->setToolTip("Copy the selected element (Ctrl+C)");
  connect(copy_action, &QAction::triggered, m_canvas, &MapCanvas::copy_selection);
  edit_menu->addAction(copy_action);

  auto* paste_action = new QAction("&Paste At Cursor", this);
  paste_action->setShortcut(QKeySequence::Paste);
  paste_action->setToolTip("Paste the copied element at the cursor (Ctrl+V)");
  connect(paste_action, &QAction::triggered, m_canvas, &MapCanvas::paste_at_cursor);
  edit_menu->addAction(paste_action);

  auto* select_all_action = new QAction("Select &All", this);
  select_all_action->setShortcut(QKeySequence::SelectAll);
  select_all_action->setToolTip("Select every element on the visible layers (Ctrl+A)");
  connect(select_all_action, &QAction::triggered, m_canvas, &MapCanvas::select_all);
  edit_menu->addAction(select_all_action);
  m_battlefield_edit_actions = {
      resize_action, biome_action, duplicate_action, paste_action};

  auto* view_menu = menuBar()->addMenu("&View");

  auto* zoom_in_action = new QAction("Zoom &In", this);
  zoom_in_action->setShortcut(QKeySequence::ZoomIn);
  connect(zoom_in_action, &QAction::triggered, m_canvas, &MapCanvas::zoom_in);
  view_menu->addAction(zoom_in_action);

  auto* zoom_out_action = new QAction("Zoom &Out", this);
  zoom_out_action->setShortcut(QKeySequence::ZoomOut);
  connect(zoom_out_action, &QAction::triggered, m_canvas, &MapCanvas::zoom_out);
  view_menu->addAction(zoom_out_action);

  auto* zoom_fit_action = new QAction("Zoom To &Fit", this);
  zoom_fit_action->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
  zoom_fit_action->setToolTip("Fit the whole map in the canvas (Ctrl+0)");
  connect(zoom_fit_action, &QAction::triggered, m_canvas, &MapCanvas::zoom_to_fit);
  view_menu->addAction(zoom_fit_action);

  auto* frame_action = new QAction("F&rame Selection\tF", this);
  frame_action->setToolTip("Centre the view on the selected element (F)");
  connect(frame_action, &QAction::triggered, m_canvas, &MapCanvas::frame_selection);
  view_menu->addAction(frame_action);

  view_menu->addSeparator();

  auto* bring_front_action = new QAction("&Bring Selection To Front", this);
  bring_front_action->setToolTip(
      "Draw the selection above everything else (view only)");
  connect(bring_front_action,
          &QAction::triggered,
          m_canvas,
          &MapCanvas::bring_selection_to_front);
  view_menu->addAction(bring_front_action);

  auto* send_back_action = new QAction("Se&nd Selection To Back", this);
  send_back_action->setToolTip("Draw the selection below everything else (view only)");
  connect(send_back_action,
          &QAction::triggered,
          m_canvas,
          &MapCanvas::send_selection_to_back);
  view_menu->addAction(send_back_action);

  auto* reset_order_action = new QAction("Reset &Draw Order", this);
  connect(
      reset_order_action, &QAction::triggered, m_canvas, &MapCanvas::reset_draw_order);
  view_menu->addAction(reset_order_action);

  view_menu->addSeparator();

  auto* world_view_action = new QAction("&Painted World", this);
  world_view_action->setCheckable(true);
  world_view_action->setChecked(m_canvas->world_view());
  world_view_action->setShortcut(QKeySequence(Qt::Key_F6));
  world_view_action->setToolTip("Paint the map as the land it becomes in the game; "
                                "turn off for the blueprint (F6)");
  connect(world_view_action, &QAction::toggled, m_canvas, &MapCanvas::set_world_view);
  connect(m_canvas,
          &MapCanvas::preview_changed,
          world_view_action,
          [this, world_view_action]() {
            const QSignalBlocker block(world_view_action);
            world_view_action->setChecked(m_canvas->world_view());
          });
  view_menu->addAction(world_view_action);

  auto* living_world_action = new QAction("Drifting &Cloud Shadows", this);
  living_world_action->setCheckable(true);
  living_world_action->setChecked(m_canvas->living_world());
  connect(
      living_world_action, &QAction::toggled, m_canvas, &MapCanvas::set_living_world);
  view_menu->addAction(living_world_action);

  view_menu->addSeparator();

  auto* layers_menu = view_menu->addMenu("&Layers");
  for (int layer = 0; layer < MapCanvas::LayerCount; ++layer) {
    auto* action = new QAction(MapCanvas::layer_label(layer).replace(
                                   QStringLiteral("&"), QStringLiteral("&&")),
                               this);
    action->setCheckable(true);
    action->setChecked(m_canvas->layer_visible(layer));
    connect(action, &QAction::toggled, this, [this, layer](bool visible) {
      m_canvas->set_layer_visible(layer, visible);
    });
    connect(m_canvas, &MapCanvas::layers_changed, action, [this, action, layer]() {
      const QSignalBlocker block(action);
      action->setChecked(m_canvas->layer_visible(layer));
    });
    layers_menu->addAction(action);
  }
  m_layers_button->setMenu(layers_menu);
  // These remain usable during a terrain refresh, but never target a hidden map.
  m_battlefield_view_actions = {copy_action,
                                select_all_action,
                                zoom_in_action,
                                zoom_out_action,
                                zoom_fit_action,
                                frame_action,
                                bring_front_action,
                                send_back_action,
                                reset_order_action,
                                world_view_action,
                                living_world_action,
                                layers_menu->menuAction(),
                                m_problems_action,
                                m_objects_action};

  auto* panels_menu = view_menu->addMenu(QStringLiteral("&Panels"));
  for (const QString& name : {QStringLiteral("Guide"),
                              QStringLiteral("Campaign context"),
                              QStringLiteral("JSON")}) {
    connect(panels_menu->addAction(name), &QAction::triggered, this, [this, name]() {
      if (m_workspace == Workspace::Campaign) {
        set_workspace(Workspace::Battlefield);
      }
      select_sidebar_tab(name);
    });
  }
  panels_menu->addAction(m_problems_action);
  panels_menu->addAction(m_objects_action);
  view_menu->addAction(m_walkability_action);

  auto* toolbar = addToolBar(QStringLiteral("Document"));
  m_main_toolbar = toolbar;
  toolbar->setObjectName(QStringLiteral("battlefieldDocument"));
  toolbar->setMovable(false);
  toolbar->setFloatable(false);
  toolbar->setContextMenuPolicy(Qt::PreventContextMenu);
  toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
  open_action->setIconText(QStringLiteral("Open"));
  toolbar->addAction(new_action);
  toolbar->addAction(open_action);
  toolbar->addAction(save_action);
  toolbar->addAction(export_action);
  toolbar->addSeparator();
  toolbar->addAction(m_undo_action);
  toolbar->addAction(m_redo_action);
  toolbar->addSeparator();
  auto* playtest_action = new QAction(QStringLiteral("Playtest"), this);
  playtest_action->setShortcut(QKeySequence(Qt::Key_F5));
  playtest_action->setToolTip(
      QStringLiteral("Open this map, unsaved changes and all, in a new game window "
                     "(F5). Nothing is saved over your files."));
  connect(playtest_action, &QAction::triggered, this, &EditorWindow::playtest);
  toolbar->addAction(playtest_action);
  toolbar->addAction(m_objects_action);
  toolbar->addAction(m_problems_action);
  toolbar->addAction(m_inspect_path_action);

  auto* go_menu = menuBar()->addMenu("&Go");
  const auto add_go = [&](const QString& text, const QKeySequence& key, auto&& slot) {
    auto* action = new QAction(text, this);
    action->setShortcut(key);
    action->setShortcutContext(Qt::ApplicationShortcut);
    connect(action, &QAction::triggered, this, slot);
    go_menu->addAction(action);
    return action;
  };
  add_go("&Campaign", QKeySequence(Qt::CTRL | Qt::Key_1), [this]() {
    set_workspace(Workspace::Campaign);
  });
  add_go("&Battlefield", QKeySequence(Qt::CTRL | Qt::Key_2), [this]() {
    set_workspace(Workspace::Battlefield);
  });
  add_go("&Mission", QKeySequence(Qt::CTRL | Qt::Key_3), [this]() {
    set_workspace(Workspace::Mission);
  });
  go_menu->addSeparator();
  add_go("Command &Palette…", QKeySequence(Qt::CTRL | Qt::Key_K), [this]() {
    open_command_palette();
  });
  add_go("Back to Campaign &Site", QKeySequence(Qt::ALT | Qt::Key_Left), [this]() {
    set_workspace(Workspace::Campaign);
    if (!m_anchor_site.isEmpty() && m_campaign != nullptr) {
      m_campaign->select_entity(m_anchor_site);
    }
  });

  auto* test_menu = menuBar()->addMenu("&Test");
  test_menu->addAction(playtest_action);
  auto* playtest_as_action = new QAction("Playtest &As…", this);
  playtest_as_action->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F5));
  playtest_as_action->setToolTip("Choose which side to command, then playtest");
  connect(playtest_as_action, &QAction::triggered, this, &EditorWindow::playtest_as);
  test_menu->addAction(playtest_as_action);
  test_menu->addSeparator();
  auto* roads_action = new QAction("Check &Roads and Rivers…", this);
  roads_action->setToolTip("Find roads that lead nowhere or do not join the network, "
                           "rivers that stop inside the map and roads that run into "
                           "water, and snap near misses closed");
  connect(roads_action, &QAction::triggered, this, &EditorWindow::check_road_network);
  test_menu->addAction(roads_action);
  auto* problems_action = new QAction("Show &Problems", this);
  problems_action->setToolTip("Check the map as it is now and list what is wrong");
  connect(problems_action, &QAction::triggered, this, &EditorWindow::show_problems);
  test_menu->addAction(problems_action);
  test_menu->addAction(m_inspect_path_action);
  auto* route_action = new QAction("Check R&oute Between Selection", this);
  route_action->setToolTip("Can troops walk from the first selected element to the "
                           "second, by the game's navigation rules?");
  connect(route_action,
          &QAction::triggered,
          this,
          &EditorWindow::check_route_between_selection);
  test_menu->addAction(route_action);
  test_menu->addSeparator();
  auto* validate_action = new QAction("&Validate Mission", this);
  connect(validate_action, &QAction::triggered, this, &EditorWindow::validate_mission);
  test_menu->addAction(validate_action);
  auto* launch_game_action = new QAction("Validate && Launch &Game", this);
  connect(launch_game_action,
          &QAction::triggered,
          this,
          &EditorWindow::launch_mission_game);
  test_menu->addAction(launch_game_action);
  if (!tool_executable(QStringLiteral("arena_app")).isEmpty()) {
    auto* launch_arena_action = new QAction("Validate && Launch &Arena", this);
    connect(launch_arena_action,
            &QAction::triggered,
            this,
            &EditorWindow::launch_mission_arena);
    test_menu->addAction(launch_arena_action);
  }

  auto* help_menu = menuBar()->addMenu(tr("&Help"));
  auto* guide = new QAction(tr("Make a &Skirmish Map"), this);
  guide->setShortcut(QKeySequence::HelpContents);
  connect(guide, &QAction::triggered, this, &EditorWindow::show_player_guide);
  help_menu->addAction(guide);
}

auto EditorWindow::palette_entries() -> QVector<PaletteEntry> {
  QVector<PaletteEntry> entries;
  const auto command =
      [&](const QString& title, const QString& detail, std::function<void()> run) {
        entries.append({title, detail, QStringLiteral("Command"), std::move(run)});
      };
  command(QStringLiteral("Go to Campaign"), QStringLiteral("Ctrl+1"), [this]() {
    set_workspace(Workspace::Campaign);
  });
  command(QStringLiteral("Go to Battlefield"), QStringLiteral("Ctrl+2"), [this]() {
    set_workspace(Workspace::Battlefield);
  });
  if (m_mission_mode) {
    command(QStringLiteral("Go to Mission"), QStringLiteral("Ctrl+3"), [this]() {
      set_workspace(Workspace::Mission);
    });
  }
  command(QStringLiteral("Save"), QStringLiteral("Ctrl+S"), [this]() { save_map(); });
  if (!m_mission_mode && m_workspace == Workspace::Battlefield) {
    command(tr("Export to My Maps"), tr("Skirmish"), [this]() { export_player_map(); });
  }
  command(QStringLiteral("New Map"), QStringLiteral("Battlefield"), [this]() {
    new_map();
  });
  command(QStringLiteral("New Mission"), QStringLiteral("Mission"), [this]() {
    new_mission();
  });
  command(QStringLiteral("Check Roads and Rivers"),
          QStringLiteral("Battlefield roads, rivers, bridges and fords"),
          [this]() {
            set_workspace(Workspace::Battlefield);
            check_road_network();
          });
  command(QStringLiteral("Walkability Overlay"),
          QStringLiteral(
              "Colour the map by what the game lets troops walk on (Ctrl+Shift+W)"),
          [this]() { m_walkability_action->toggle(); });
  command(
      QStringLiteral("Inspect Path"),
      QStringLiteral("Choose a movement class, then click the start and destination"),
      [this]() { m_inspect_path_action->toggle(); });
  command(QStringLiteral("Check Route Between Selection"),
          QStringLiteral("Walk from the first selected element to the second"),
          [this]() { check_route_between_selection(); });
  command(QStringLiteral("Find Objects"),
          QStringLiteral(
              "Search the map's elements by type, owner or stage (Ctrl+Shift+O)"),
          [this]() { show_objects(); });
  command(QStringLiteral("Show Problems"),
          QStringLiteral("Everything wrong with the map as it is now (Ctrl+Shift+M)"),
          [this]() { show_problems(); });
  command(QStringLiteral("Playtest"),
          QStringLiteral("Open the unsaved map in a new game window (F5)"),
          [this]() { playtest(); });
  command(QStringLiteral("Playtest As…"),
          QStringLiteral("Choose the side to command, then playtest"),
          [this]() { playtest_as(); });
  command(QStringLiteral("Validate Mission"), QStringLiteral("Mission"), [this]() {
    validate_mission();
  });
  command(QStringLiteral("Validate Campaign"),
          QStringLiteral("Every strategic check"),
          [this]() {
            open_campaign();
            m_campaign->validate_now();
          });
  command(QStringLiteral("Complete Road Network"),
          QStringLiteral("Campaign: connect every site"),
          [this]() {
            open_campaign();
            m_campaign->complete_network();
          });
  const QDir root(repository_root());
  QHash<QString, int> campaign_order;
  {
    QFile campaign(
        root.filePath(QStringLiteral("assets/campaigns/second_punic_war.json")));
    if (campaign.open(QIODevice::ReadOnly)) {
      for (const auto value : QJsonDocument::fromJson(campaign.readAll())
                                  .object()
                                  .value(QStringLiteral("missions"))
                                  .toArray()) {
        const QJsonObject mission = value.toObject();
        campaign_order.insert(mission.value(QStringLiteral("mission_id")).toString(),
                              mission.value(QStringLiteral("order_index")).toInt());
      }
    }
  }
  static const QStringList k_numerals = {QStringLiteral("I"),
                                         QStringLiteral("II"),
                                         QStringLiteral("III"),
                                         QStringLiteral("IV"),
                                         QStringLiteral("V"),
                                         QStringLiteral("VI"),
                                         QStringLiteral("VII"),
                                         QStringLiteral("VIII"),
                                         QStringLiteral("IX"),
                                         QStringLiteral("X")};
  QStringList mission_files = QDir(root.filePath(QStringLiteral("assets/missions")))
                                  .entryList({QStringLiteral("*.json")}, QDir::Files);
  std::sort(mission_files.begin(),
            mission_files.end(),
            [&](const QString& a, const QString& b) {
              const int oa = campaign_order.value(QFileInfo(a).baseName(), 1000);
              const int ob = campaign_order.value(QFileInfo(b).baseName(), 1000);
              return oa != ob ? oa < ob : a < b;
            });
  for (const auto& file_name : mission_files) {
    const QString path =
        root.filePath(QStringLiteral("assets/missions/%1").arg(file_name));
    QFile file(path);
    QString title = QFileInfo(path).baseName();
    if (file.open(QIODevice::ReadOnly)) {
      const QString read = QJsonDocument::fromJson(file.readAll())
                               .object()
                               .value(QStringLiteral("title"))
                               .toString();
      if (!read.isEmpty()) {
        title = read;
      }
    }
    const QString id = QFileInfo(path).baseName();
    const int order = campaign_order.value(id, -1);
    const QString detail =
        order >= 0 && order < k_numerals.size()
            ? QStringLiteral("campaign %1 · %2").arg(k_numerals[order], file_name)
            : QStringLiteral("standalone · %1").arg(file_name);
    entries.append({QStringLiteral("Mission: %1").arg(title),
                    detail,
                    QStringLiteral("Mission"),
                    [this, path]() {
                      if (maybe_save()) {
                        load_file(path);
                      }
                    }});
  }
  QDirIterator maps(root.filePath(QStringLiteral("assets/maps")),
                    {QStringLiteral("*.json")},
                    QDir::Files);
  while (maps.hasNext()) {
    const QString path = maps.next();
    entries.append({QStringLiteral("Map: %1").arg(
                        QFileInfo(path)
                            .baseName()
                            .remove(QStringLiteral("map_"))
                            .replace(QLatin1Char('_'), QLatin1Char(' '))),
                    QFileInfo(path).fileName(),
                    QStringLiteral("Map"),
                    [this, path]() {
                      if (maybe_save()) {
                        load_file(path);
                      }
                    }});
  }
  if (m_campaign != nullptr && m_campaign->has_world()) {
    const auto& def = m_campaign->document()->definition();
    for (const auto& site : def.sites) {
      entries.append(
          {site.name,
           QStringLiteral("%1 in %2%3")
               .arg(Game::Strategic::to_string(site.kind),
                    def.display_name(site.region),
                    site.battlefield.empty() ? QString()
                                             : QStringLiteral(" · battlefield")),
           QStringLiteral("Site"),
           [this, id = site.id]() {
             set_workspace(Workspace::Campaign);
             m_campaign->select_entity(id);
           }});
    }
    for (const auto& region : def.regions) {
      entries.append({region.name,
                      QStringLiteral("region"),
                      QStringLiteral("Region"),
                      [this, id = region.id]() {
                        set_workspace(Workspace::Campaign);
                        m_campaign->select_entity(id);
                      }});
    }
    for (const auto& route : def.routes) {
      if (route.name.isEmpty()) {
        continue;
      }
      entries.append({route.name,
                      Game::Strategic::to_string(route.kind),
                      QStringLiteral("Route"),
                      [this, id = route.id]() {
                        set_workspace(Workspace::Campaign);
                        m_campaign->select_entity(id);
                      }});
    }
    for (const auto& army : m_campaign->document()->state().armies) {
      entries.append({army.name,
                      QStringLiteral("army at %1").arg(def.display_name(army.location)),
                      QStringLiteral("Army"),
                      [this, id = army.id]() {
                        set_workspace(Workspace::Campaign);
                        m_campaign->select_entity(id);
                      }});
    }
    for (const auto& event : def.events) {
      entries.append({event.name,
                      event.date_label(),
                      QStringLiteral("Event"),
                      [this, id = event.id]() {
                        set_workspace(Workspace::Campaign);
                        m_campaign->set_timeline(id);
                      }});
    }
  }
  return entries;
}

void EditorWindow::open_command_palette() {
  m_palette->set_entries(palette_entries());
  m_palette->open_with();
}

} // namespace MapEditor
