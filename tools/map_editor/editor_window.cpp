#include "editor_window.h"

#include <QAction>
#include <QButtonGroup>
#include <QComboBox>
#include <QFont>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <memory>
#include <utility>

#include "campaign_workspace.h"
#include "element_edit_json.h"
#include "environment_panel.h"
#include "generator_client.h"
#include "generator_panel.h"
#include "json_edit_dialog.h"
#include "json_schema.h"
#include "resize_dialog.h"
#include "tool_catalog.h"
#include "ui/theme.h"
#include "world_document.h"

namespace MapEditor {

namespace {

auto scroll_panel(QWidget* content, QWidget* parent) -> QScrollArea* {
  auto* scroll = new QScrollArea(parent);
  scroll->setWidget(content);
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  return scroll;
}

auto createGuideSection(const QString& title,
                        const QString& body,
                        QWidget* parent) -> QGroupBox* {
  auto* group = new QGroupBox(title, parent);
  auto* layout = new QVBoxLayout(group);
  layout->setSpacing(4);

  auto* label = new QLabel(body, group);
  label->setObjectName("panelHint");
  label->setWordWrap(true);
  label->setTextFormat(Qt::PlainText);
  layout->addWidget(label);
  return group;
}

auto createGuidePanel(QWidget* parent) -> QWidget* {
  auto* panel = new QWidget(parent);
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(8);

  auto* title = new QLabel("Editor Guide", panel);
  title->setObjectName("panelTitle");
  layout->addWidget(title);

  layout->addWidget(createGuideSection(
      "Editing",
      "Choose a placement tool and click the map. Paths take two clicks. "
      "For a ford, click one bank and then the opposite bank.\n\n"
      "Click an element to select it. Drag its move handle to reposition it. "
      "Use the endpoint squares on selected paths. Press Esc to cancel a move.\n\n"
      "Double-click a selected element or choose Edit properties to edit it. "
      "Hills include a grid for painting the footprint and entrances.",
      panel));

  layout->addWidget(createGuideSection(
      "Generator",
      "The optional Generator tab requires the developer scripts and Python. "
      "It builds a whole battlefield from a preset and a seed. "
      "Generate opens a preview with a validation report; Accept replaces the "
      "map in one undo step. Lock the stages you want to keep and press Reroll "
      "Unlocked to regenerate the rest. Moving or editing a generated element "
      "makes it authored, so later rerolls leave it alone.",
      panel));

  layout->addWidget(createGuideSection(
      "Navigation and selection",
      "Drag to pan. Middle-drag, Space + drag, and Ctrl + drag also pan. "
      "Scroll to zoom at the pointer.\n\n"
      "In Select, Shift + click toggles an element and Shift + drag "
      "draws a selection box. Hold Shift when placing or moving to "
      "work without snapping.\n\n"
      "Right-click in Select to open the context menu. With a placement "
      "tool active, right-click or Esc cancels the current action.",
      panel));

  layout->addWidget(createGuideSection("Keyboard Shortcuts",
                                       "Ctrl+N: New map\n"
                                       "Ctrl+O: Open map\n"
                                       "Ctrl+S: Save\n"
                                       "Ctrl+Shift+S: Save As\n"
                                       "Ctrl+Z / Ctrl+Y: Undo / Redo\n"
                                       "Ctrl+A: Select all on visible layers\n"
                                       "Ctrl+D: Duplicate selected\n"
                                       "Ctrl+C / Ctrl+V: Copy / paste at cursor\n"
                                       "Arrows: Nudge selected one cell\n"
                                       "Shift+Arrows: Nudge by a quarter cell\n"
                                       "Ctrl+0: Zoom to fit    F: Frame selection\n"
                                       "Del / Backspace: Delete selected\n"
                                       "Escape: Cancel or return to Select",
                                       panel));

  layout->addWidget(createGuideSection(
      "Map views",
      "Painted previews terrain and scenery. Blueprint shows map elements "
      "as you edit. Switch with the view buttons or F6.\n\n"
      "While the painted terrain refreshes, you can still pan and zoom. "
      "Switch to Blueprint to keep editing. Use Layers to reveal or hide "
      "paths, forests, and other elements.",
      panel));

  layout->addWidget(createGuideSection(
      "Inspect Path",
      "Choose Test → Inspect Path, pick a movement class and click the start "
      "and destination. Drag to pan. Escape returns to editing. Toggle the "
      "overlay with Ctrl+Shift+W. A red slash marks a risky troop spawn.",
      panel));
  layout->addStretch(1);
  return panel;
}

} // namespace

EditorWindow::EditorWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_map_data(new MapData(this))
    , m_mission_data(new MissionData(this)) {

  setup_ui();
  setup_playtest();
  setup_problems();
  setup_objects();
  setup_menus();

  connect(
      m_map_data, &MapData::modified_changed, this, &EditorWindow::on_modified_changed);
  connect(m_map_data,
          &MapData::undo_redo_changed,
          this,
          &EditorWindow::on_undo_redo_changed);
  connect(
      m_map_data, &MapData::data_changed, this, &EditorWindow::update_dimensions_label);
  connect(
      m_map_data, &MapData::data_changed, this, &EditorWindow::schedule_json_preview);
  connect(
      m_map_data, &MapData::command_applied, this, [this](const QString& description) {
        if (!description.isEmpty()) {
          show_action_feedback(QStringLiteral("Applied · %1").arg(description));
        }
      });
  connect(m_mission_data,
          &MissionData::modified_changed,
          this,
          &EditorWindow::on_modified_changed);
  connect(m_mission_data,
          &MissionData::data_changed,
          this,
          &EditorWindow::schedule_json_preview);

  resize(1600, 960);

  reset_to_new_map();
}

EditorWindow::~EditorWindow() = default;

void EditorWindow::setup_ui() {
  auto* shell = new QWidget(this);
  setCentralWidget(shell);
  auto* shell_layout = new QVBoxLayout(shell);
  shell_layout->setContentsMargins(0, 0, 0, 0);
  shell_layout->setSpacing(0);
  auto* workspace_row = addToolBar(QStringLiteral("Workspaces"));
  workspace_row->setObjectName(QStringLiteral("workspace_row"));
  workspace_row->setMovable(false);
  workspace_row->setFloatable(false);
  workspace_row->setContextMenuPolicy(Qt::PreventContextMenu);
  workspace_row->setStyleSheet(
      QStringLiteral("QToolBar{border:none;padding:0;margin:0;spacing:0;}"));
  workspace_row->addWidget(build_workspace_bar());
  addToolBarBreak();
  m_stack = new QStackedWidget(shell);
  shell_layout->addWidget(m_stack, 1);

  auto* central_widget = new QWidget(m_stack);
  m_battlefield_page = central_widget;
  m_stack->addWidget(central_widget);

  auto* main_layout = new QHBoxLayout(central_widget);
  main_layout->setContentsMargins(0, 0, 0, 0);
  main_layout->setSpacing(0);

  auto* splitter = new QSplitter(Qt::Horizontal, central_widget);
  splitter->setChildrenCollapsible(false);
  splitter->setHandleWidth(4);
  auto* viewport = build_viewport(splitter);
  connect(m_canvas,
          &MapCanvas::preview_changed,
          this,
          &EditorWindow::refresh_preview_state);
  connect(m_canvas,
          &MapCanvas::element_double_clicked,
          this,
          &EditorWindow::on_element_double_clicked);
  connect(m_canvas, &MapCanvas::resize_requested, this, &EditorWindow::resize_map);
  connect(m_canvas, &MapCanvas::tool_cleared, this, &EditorWindow::on_tool_cleared);
  connect(m_canvas, &MapCanvas::status_hint_changed, this, [this](const QString& hint) {
    m_canvas_hint = hint;
    refresh_status_label();
  });
  connect(m_canvas, &MapCanvas::zoom_changed, this, [this](float zoom) {
    m_zoom_label->setText(QStringLiteral("%1%").arg(qRound(zoom * 100)));
  });
  connect(
      m_canvas, &MapCanvas::action_feedback, this, &EditorWindow::show_action_feedback);
  connect(m_canvas,
          &MapCanvas::selection_changed,
          this,
          &EditorWindow::on_selection_changed);
  connect(m_canvas, &MapCanvas::cursor_moved, this, [this](int gx, int gz) {
    if (m_cursor_label != nullptr) {
      m_cursor_label->setText(QStringLiteral("X %1   Z %2").arg(gx).arg(gz));
    }
  });
  connect(
      m_map_data, &MapData::data_changed, this, &EditorWindow::update_selection_info);

  auto* sidebar = new QWidget(splitter);
  sidebar->setMinimumWidth(324);
  sidebar->setMaximumWidth(520);
  auto* sidebar_layout = new QVBoxLayout(sidebar);
  sidebar_layout->setContentsMargins(0, 0, 0, 0);
  sidebar_layout->setSpacing(0);

  m_sidebar_tabs = new QTabWidget(sidebar);
  m_sidebar_tabs->setObjectName(QStringLiteral("battlefieldSidebar"));
  m_sidebar_tabs->setDocumentMode(true);
  m_sidebar_tabs->tabBar()->setExpanding(true);
  m_sidebar_tabs->setElideMode(Qt::ElideRight);
  m_sidebar_tabs->setStyleSheet(
      QStringLiteral(
          "#battlefieldSidebar::pane{border:0;}"
          "#battlefieldSidebar QTabBar::tab{margin:0;border-width:0 0 2px;"
          "min-width:0;padding:8px 10px;color:%1;}"
          "#battlefieldSidebar QTabBar::tab:selected{color:%2;border-color:%3;}")
          .arg(Theme::textSecondary().name(),
               Theme::textPrimary().name(),
               Theme::accent().name()));
  sidebar_layout->addWidget(m_sidebar_tabs, 1);

  m_tool_panel = new ToolPanel(m_sidebar_tabs);
  connect(
      m_tool_panel, &ToolPanel::tool_selected, this, &EditorWindow::on_tool_selected);
  connect(m_tool_panel,
          &ToolPanel::player_id_changed,
          m_canvas,
          &MapCanvas::set_current_player_id);
  connect(m_tool_panel,
          &ToolPanel::nation_changed,
          m_canvas,
          &MapCanvas::set_current_nation);

  m_sidebar_tabs->addTab(m_tool_panel, QStringLiteral("Tools"));

  m_mission_panel = new MissionPanel(m_mission_data, m_map_data, m_sidebar_tabs);
  m_mission_panel->set_arena_available(
      !tool_executable(QStringLiteral("arena_app")).isEmpty());
  connect(m_mission_panel,
          &MissionPanel::map_path_changed,
          this,
          &EditorWindow::on_mission_map_path_changed);
  connect(m_mission_panel,
          &MissionPanel::validate_requested,
          this,
          &EditorWindow::validate_mission);
  connect(m_mission_panel,
          &MissionPanel::launch_game_requested,
          this,
          &EditorWindow::launch_mission_game);
  connect(m_mission_panel,
          &MissionPanel::launch_arena_requested,
          this,
          &EditorWindow::launch_mission_arena);
  m_mission_scroll = scroll_panel(m_mission_panel, m_sidebar_tabs);
  m_sidebar_tabs->addTab(m_mission_scroll, QStringLiteral("Mission"));

  m_environment_scroll = scroll_panel(
      create_environment_panel(m_map_data, m_sidebar_tabs), m_sidebar_tabs);
  m_sidebar_tabs->addTab(m_environment_scroll, QStringLiteral("Environment"));

  m_generator_panel = new GeneratorPanel(m_map_data, m_sidebar_tabs);
  m_generator_panel->set_repository_root(repository_root());
  connect(m_generator_panel,
          &GeneratorPanel::feedback,
          this,
          [this](const QString& message, bool success) {
            show_action_feedback(message, success);
          });
  connect(m_generator_panel, &GeneratorPanel::document_replaced, this, [this]() {
    m_canvas->clear_tool();
    m_canvas->clear_selection();
    m_canvas->zoom_to_fit();
    update_dimensions_label();
  });
  if (!Generator::script_path(repository_root()).isEmpty()) {
    m_sidebar_tabs->addTab(scroll_panel(m_generator_panel, m_sidebar_tabs),
                           QStringLiteral("Generator"));
  } else {
    m_generator_panel->hide();
  }

  auto* details = new QWidget(m_sidebar_tabs);
  auto* details_layout = new QVBoxLayout(details);
  const int details_margin = Theme::spacingSmall();
  details_layout->setContentsMargins(
      details_margin, details_margin, details_margin, details_margin);
  m_details_picker = new QComboBox(details);
  m_details_picker->setAccessibleName(QStringLiteral("Details panel"));
  details_layout->addWidget(m_details_picker);
  m_details_stack = new QStackedWidget(details);
  details_layout->addWidget(m_details_stack, 1);
  m_sidebar_tabs->addTab(details, QStringLiteral("Details"));

  m_details_picker->addItem(QStringLiteral("Guide"));
  m_details_stack->addWidget(
      scroll_panel(createGuidePanel(m_details_stack), m_details_stack));

  m_details_picker->addItem(QStringLiteral("Campaign context"),
                            QStringLiteral("Campaign"));
  m_campaign_context = new QTextBrowser(m_details_stack);
  m_campaign_context->setObjectName(QStringLiteral("campaignContext"));
  m_campaign_context->setOpenLinks(false);
  m_campaign_context->document()->setDefaultStyleSheet(
      QStringLiteral("body{color:#F4E7C8;} a{color:#E8C98B;text-decoration:none;} "
                     "h2{margin:0;font-size:14pt;}"
                     "h4{margin:10px 0 3px 0;color:#C7A66D;font-size:9pt;} "
                     ".dim{color:#9C8158;} td{padding:1px 8px 1px 0;}"));
  connect(
      m_campaign_context, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        const QString link = url.toString();
        if (link.startsWith(QStringLiteral("site:"))) {
          set_workspace(Workspace::Campaign);
          m_campaign->select_entity(link.mid(5));
        }
      });
  m_details_stack->addWidget(m_campaign_context);

  m_details_picker->addItem(QStringLiteral("JSON"));
  m_json_preview = new QPlainTextEdit(m_details_stack);
  m_json_preview->setObjectName(QStringLiteral("mapJsonPreview"));
  m_json_preview->setReadOnly(true);
  m_json_preview->setLineWrapMode(QPlainTextEdit::NoWrap);
  QFont mono_font("Monospace");
  mono_font.setStyleHint(QFont::TypeWriter);
  mono_font.setPointSize(9);
  m_json_preview->setFont(mono_font);
  m_json_preview->setPlaceholderText("JSON preview will appear here…");
  m_details_stack->addWidget(m_json_preview);
  connect(m_details_picker,
          &QComboBox::currentIndexChanged,
          m_details_stack,
          &QStackedWidget::setCurrentIndex);
  m_json_preview_timer.setSingleShot(true);
  m_json_preview_timer.setInterval(120);
  connect(&m_json_preview_timer,
          &QTimer::timeout,
          this,
          &EditorWindow::refresh_json_preview);
  const auto reveal_details = [this]() {
    refresh_json_preview();
    refresh_campaign_context();
  };
  connect(m_sidebar_tabs, &QTabWidget::currentChanged, this, reveal_details);
  connect(m_details_stack, &QStackedWidget::currentChanged, this, reveal_details);

  sidebar_layout->addWidget(build_inspector(sidebar));

  splitter->addWidget(viewport);
  splitter->addWidget(sidebar);
  splitter->setStretchFactor(0, 1);
  splitter->setStretchFactor(1, 0);
  splitter->setSizes({1220, 380});
  main_layout->addWidget(splitter);

  m_feedback_label = new QLabel(QStringLiteral("Ready"), this);
  m_feedback_label->setTextFormat(Qt::PlainText);
  m_feedback_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
  m_feedback_label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  m_feedback_label->setContentsMargins(8, 0, 0, 0);
  m_dimensions_label = new QLabel(this);
  m_dimensions_label->setToolTip(QStringLiteral("Map dimensions"));
  m_dimensions_label->setContentsMargins(12, 0, 8, 0);
  m_cursor_label = new QLabel(this);
  m_cursor_label->setToolTip(QStringLiteral("Cursor position on the map"));
  m_cursor_label->setMinimumWidth(100);
  m_cursor_label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

  statusBar()->setSizeGripEnabled(false);
  statusBar()->addWidget(m_feedback_label, 1);
  statusBar()->addPermanentWidget(m_cursor_label);
  statusBar()->addPermanentWidget(m_dimensions_label);
  m_canvas->set_map_data(m_map_data);
  set_mission_mode(false);
  refresh_preview_state();
}

auto EditorWindow::build_viewport(QWidget* parent) -> QWidget* {
  auto* viewport = new QWidget(parent);
  auto* layout = new QVBoxLayout(viewport);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  const auto strip = [viewport, layout](const QString& name) {
    auto* widget = new QFrame(viewport);
    widget->setObjectName(name);
    widget->setStyleSheet(
        QStringLiteral(
            "#%1{background:%2;}"
            "#%1 QToolButton{min-height:22px;padding:2px 8px;}"
            "#%1 QToolButton:checked{background:%3;border-color:%4;font-weight:700;}")
            .arg(name,
                 Theme::panelLeather().name(),
                 Theme::infoBg().name(),
                 Theme::accent().name()));
    auto* row = new QHBoxLayout(widget);
    row->setContentsMargins(Theme::spacingSmall(),
                            Theme::spacingTiny(),
                            Theme::spacingSmall(),
                            Theme::spacingTiny());
    row->setSpacing(Theme::spacingTiny());
    layout->addWidget(widget);
    return row;
  };

  auto* view_controls = strip(QStringLiteral("battlefieldView"));
  auto* modes = new QButtonGroup(viewport);
  const auto view_mode = [&](const QString& name, const QString& tip, bool painted) {
    auto* button = new QToolButton(viewport);
    button->setText(name);
    button->setToolTip(tip);
    button->setCheckable(true);
    modes->addButton(button);
    view_controls->addWidget(button);
    connect(button, &QToolButton::clicked, this, [this, painted]() {
      m_canvas->set_world_view(painted);
      m_canvas->setFocus();
    });
    return button;
  };
  m_painted_button = view_mode(QStringLiteral("Painted"),
                               QStringLiteral("Preview the terrain and scenery (F6)"),
                               true);
  m_blueprint_button = view_mode(QStringLiteral("Blueprint"),
                                 QStringLiteral("Edit with a live schematic view (F6)"),
                                 false);
  view_controls->addStretch();
  m_preview_progress = new QProgressBar(viewport);
  m_preview_progress->setRange(0, 0);
  m_preview_progress->setTextVisible(false);
  m_preview_progress->setFixedSize(52, 6);
  m_preview_progress->setAccessibleName(QStringLiteral("Updating the painted preview"));
  m_preview_label = new QLabel(viewport);
  m_preview_label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  m_preview_label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  view_controls->addWidget(m_preview_label, 2);
  view_controls->addWidget(m_preview_progress);

  m_layers_button = new QToolButton(viewport);
  m_layers_button->setText(QStringLiteral("Layers"));
  m_layers_button->setToolTip(QStringLiteral("Show or hide map layers"));
  m_layers_button->setPopupMode(QToolButton::InstantPopup);
  view_controls->addWidget(m_layers_button);

  m_canvas = new MapCanvas(viewport);
  m_canvas->setObjectName(QStringLiteral("battlefieldCanvas"));
  layout->addWidget(build_walkability_panel(viewport));
  layout->addWidget(m_canvas, 1);

  auto* footer = strip(QStringLiteral("battlefieldNavigation"));
  m_view_hint = new QLabel(viewport);
  m_view_hint->setTextFormat(Qt::PlainText);
  m_view_hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  footer->addWidget(m_view_hint, 1);
  const auto zoom_button =
      [this, viewport, footer](const QString& name, const QString& tip, auto slot) {
        auto* button = new QToolButton(viewport);
        button->setText(name);
        button->setToolTip(tip);
        button->setAccessibleName(tip);
        connect(button, &QToolButton::clicked, m_canvas, slot);
        footer->addWidget(button);
      };
  zoom_button(QStringLiteral("−"), QStringLiteral("Zoom out"), &MapCanvas::zoom_out);
  m_zoom_label = new QLabel(QStringLiteral("100%"), viewport);
  m_zoom_label->setAlignment(Qt::AlignCenter);
  m_zoom_label->setMinimumWidth(46);
  footer->addWidget(m_zoom_label);
  zoom_button(QStringLiteral("+"), QStringLiteral("Zoom in"), &MapCanvas::zoom_in);
  zoom_button(QStringLiteral("Fit"),
              QStringLiteral("Fit map (Ctrl+0)"),
              &MapCanvas::zoom_to_fit);
  return viewport;
}

auto EditorWindow::build_inspector(QWidget* parent) -> QWidget* {
  auto* inspector = new QFrame(parent);
  inspector->setObjectName(QStringLiteral("battlefieldInspector"));
  inspector->setStyleSheet(
      QStringLiteral(
          "#battlefieldInspector{background:%1;border-top:1px solid %2;}"
          "#battlefieldInspector QToolButton{min-height:22px;padding:2px 8px;}"
          "#battlefieldInspector QLabel#selectionTitle{font-size:%3px;font-weight:700;}"
          "#battlefieldInspector QLabel#selectionHint{color:%4;}")
          .arg(Theme::panelLeather().name(), Theme::borderSubtle().name())
          .arg(Theme::scaled(14))
          .arg(Theme::textSecondary().name()));
  auto* layout = new QVBoxLayout(inspector);
  const int margin = Theme::spacingMedium();
  layout->setContentsMargins(margin, margin, margin, margin);
  layout->setSpacing(Theme::spacingTiny());
  auto* heading = new QLabel(QStringLiteral("Selection"), inspector);
  heading->setObjectName(QStringLiteral("selectionHint"));
  layout->addWidget(heading);
  m_inspector_title = new QLabel(QStringLiteral("No selection"), inspector);
  m_inspector_title->setObjectName(QStringLiteral("selectionTitle"));
  m_inspector_title->setTextFormat(Qt::PlainText);
  m_inspector_title->setWordWrap(true);
  layout->addWidget(m_inspector_title);
  m_inspector_detail = new QLabel(inspector);
  m_inspector_detail->setTextFormat(Qt::PlainText);
  m_inspector_detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
  m_inspector_detail->setWordWrap(true);
  layout->addWidget(m_inspector_detail);

  m_inspector_hint = new QLabel(inspector);
  m_inspector_hint->setObjectName(QStringLiteral("selectionHint"));
  m_inspector_hint->setWordWrap(true);
  layout->addWidget(m_inspector_hint);

  auto* actions = new QHBoxLayout;
  actions->setSpacing(Theme::spacingSmall());
  m_edit_properties_button = new QToolButton(inspector);
  m_edit_properties_button->setText(QStringLiteral("Edit properties…"));
  connect(m_edit_properties_button, &QToolButton::clicked, this, [this]() {
    on_element_double_clicked(m_canvas->selected_element_type(),
                              m_canvas->selected_element_index());
  });
  actions->addWidget(m_edit_properties_button);
  m_frame_button = new QToolButton(inspector);
  m_frame_button->setText(QStringLiteral("Frame"));
  m_frame_button->setToolTip(QStringLiteral("Focus on the selected element (F)"));
  connect(m_frame_button, &QToolButton::clicked, this, [this]() {
    m_canvas->frame_selection();
    m_canvas->setFocus();
  });
  actions->addWidget(m_frame_button);
  actions->addStretch();
  layout->addLayout(actions);
  return inspector;
}

void EditorWindow::resize_map() {
  if (m_canvas->edits_paused() || m_workspace == Workspace::Campaign) {
    return;
  }
  const GridSettings& grid = m_map_data->grid();
  ResizeDialog dialog(grid.width, grid.height, this);

  if (dialog.exec() == QDialog::Accepted) {
    GridSettings new_grid = grid;
    new_grid.width = dialog.new_width();
    new_grid.height = dialog.new_height();
    m_map_data->execute_command(
        std::make_unique<ResizeMapCmd>(m_map_data, grid, new_grid));
    m_canvas->update();
    show_action_feedback(
        QString("Resized map to %1 x %2").arg(new_grid.width).arg(new_grid.height));
  }
}

void EditorWindow::edit_biome() {
  if (m_canvas->edits_paused() || m_workspace == Workspace::Campaign) {
    return;
  }
  const QJsonObject before = m_map_data->biome();
  JsonEditDialog dialog("Edit Biome", before, false, schema_for_biome(), this);
  if (dialog.exec() == QDialog::Accepted && dialog.is_valid()) {
    m_map_data->execute_command(
        std::make_unique<UpdateBiomeCmd>(m_map_data, before, dialog.get_json()));
    show_action_feedback("Biome settings updated.");
  }
}

void EditorWindow::undo() {
  if (m_workspace == Workspace::Campaign && m_campaign != nullptr) {
    m_campaign->undo();
    return;
  }
  if (m_canvas->edits_paused() || !m_map_data->can_undo()) {
    return;
  }
  const QString desc = m_map_data->undo_description();
  m_map_data->undo();
  m_canvas->clear_selection();
  show_action_feedback(desc.isEmpty() ? "Undo complete." : "Undid: " + desc);
}

void EditorWindow::redo() {
  if (m_workspace == Workspace::Campaign && m_campaign != nullptr) {
    m_campaign->redo();
    return;
  }
  if (m_canvas->edits_paused() || !m_map_data->can_redo()) {
    return;
  }
  const QString desc = m_map_data->redo_description();
  m_map_data->redo();
  m_canvas->clear_selection();
  show_action_feedback(desc.isEmpty() ? "Redo complete." : "Redid: " + desc);
}

void EditorWindow::on_tool_selected(ToolType tool) {
  m_canvas->set_current_tool(tool);
  m_canvas->setFocus();
  update_selection_info();
}

void EditorWindow::on_tool_cleared() {
  m_tool_panel->clear_selection(false);
  update_selection_info();
}

void EditorWindow::on_undo_redo_changed() {
  if (m_undo_action == nullptr) {
    return;
  }
  if (m_workspace == Workspace::Campaign && m_campaign != nullptr) {
    m_undo_action->setEnabled(m_campaign->document()->can_undo());
    m_redo_action->setEnabled(m_campaign->document()->can_redo());
    m_undo_action->setText("&Undo");
    m_redo_action->setText("&Redo");
    return;
  }
  const bool can_undo = m_map_data->can_undo() && !m_canvas->edits_paused();
  const bool can_redo = m_map_data->can_redo() && !m_canvas->edits_paused();

  m_undo_action->setEnabled(can_undo);
  m_redo_action->setEnabled(can_redo);

  const QString undo_desc = m_map_data->undo_description();
  m_undo_action->setText(undo_desc.isEmpty() ? "&Undo" : "&Undo " + undo_desc);

  const QString redo_desc = m_map_data->redo_description();
  m_redo_action->setText(redo_desc.isEmpty() ? "&Redo" : "&Redo " + redo_desc);
}

void EditorWindow::update_dimensions_label() {
  const GridSettings& grid = m_map_data->grid();
  m_dimensions_label->setText(
      QStringLiteral("%1 × %2 cells").arg(grid.width).arg(grid.height));
}

void EditorWindow::on_element_double_clicked(int element_type, int index) {
  if (m_canvas->edits_paused()) {
    return;
  }
  const ElementSnapshot before = ElementOps::snapshot(*m_map_data, element_type, index);
  const auto document = ElementEditJson::to_document(before);
  if (!document.has_value()) {
    return;
  }

  const auto map_context = HillProjection::map_context(*m_map_data);
  JsonEditDialog dialog(document->title,
                        document->json,
                        document->hill_projection,
                        schema_for_element(element_type, document->schema_sub_type),
                        this,
                        map_context);
  if (dialog.exec() != QDialog::Accepted || !dialog.is_valid()) {
    return;
  }

  const ElementEditJson::EditResult result = ElementEditJson::from_json(
      before, dialog.get_json(), m_map_data->linear_elements(), map_context);
  for (const QString& note : result.notes) {
    show_action_feedback(note, false);
  }
  if (auto command = ElementOps::make_update(
          *m_map_data, index, before, result.element, result.description)) {
    m_map_data->execute_command(std::move(command));
    if (ElementOps::is_generated(before)) {
      show_action_feedback(QStringLiteral(
          "Converted the generated element to authored; a reroll will keep it."));
    }
  }
}

void EditorWindow::select_sidebar_tab(const QString& title) {
  for (int index = 0; index < m_sidebar_tabs->count(); ++index) {
    if (m_sidebar_tabs->tabText(index).compare(title, Qt::CaseInsensitive) == 0) {
      m_sidebar_tabs->setCurrentIndex(index);
      return;
    }
  }
  for (int index = 0; index < m_details_picker->count(); ++index) {
    if (m_details_picker->itemText(index).compare(title, Qt::CaseInsensitive) == 0 ||
        m_details_picker->itemData(index).toString().compare(
            title, Qt::CaseInsensitive) == 0) {
      m_details_picker->setCurrentIndex(index);
      m_sidebar_tabs->setCurrentWidget(m_details_stack->parentWidget());
      return;
    }
  }
}

void EditorWindow::on_modified_changed(bool modified) {
  Q_UNUSED(modified)
  update_window_title();
}

void EditorWindow::show_action_feedback(const QString& message, bool success) {
  if (m_feedback_label == nullptr) {
    return;
  }

  m_feedback_label->setText(message);
  const auto status = success ? QStringLiteral("success") : QStringLiteral("error");
  if (m_feedback_label->property("status").toString() != status) {
    m_feedback_label->setProperty("status", status);
    m_feedback_label->style()->unpolish(m_feedback_label);
    m_feedback_label->style()->polish(m_feedback_label);
  }
  m_feedback_label->setToolTip(message);
}

void EditorWindow::on_selection_changed(int element_type, int index) {
  const ElementSnapshot snap = ElementOps::snapshot(*m_map_data, element_type, index);
  const auto pos = ElementOps::position(snap);
  const int count = pos.has_value() ? m_canvas->selection_count() : 0;
  const auto* line = std::get_if<LinearElement>(&snap);
  const auto coordinates = [](const QPointF& at) {
    return QStringLiteral("%1, %2").arg(at.x(), 0, 'f', 1).arg(at.y(), 0, 'f', 1);
  };
  QString detail;
  if (line != nullptr && !is_ring_river(*line)) {
    detail = QStringLiteral("%1  →  %2")
                 .arg(coordinates(line->start.toPointF()),
                      coordinates(line->end.toPointF()));
  } else if (pos.has_value()) {
    detail = QStringLiteral("X, Z   %1").arg(coordinates(*pos));
  }
  if (ElementOps::supports_player_id(snap)) {
    const int player = ElementOps::player_id(snap);
    detail += player > 0 ? QStringLiteral("  ·  Player %1").arg(player)
                         : QStringLiteral("  ·  Neutral");
  }
  m_inspector_title->setText(
      count > 1 ? QStringLiteral("%1 elements selected").arg(count)
      : count == 1
          ? ElementEditJson::prettify_identifier(ElementOps::display_name(snap))
          : QStringLiteral("No selection"));
  m_inspector_detail->setText(detail);
  m_inspector_detail->setToolTip(ElementOps::summary(snap));
  m_inspector_detail->setVisible(count == 1);
  const bool can_move = count > 0 && m_tool_panel->current_tool() == ToolType::Select &&
                        !m_canvas->edits_paused();
  m_inspector_hint->setText(
      count == 1 && line != nullptr && !is_ring_river(*line)
          ? QStringLiteral("Drag the move handle or an endpoint square.")
          : QStringLiteral("Drag the move handle to reposition the selection."));
  m_inspector_hint->setVisible(can_move);
  m_edit_properties_button->setEnabled(count == 1 && !m_canvas->edits_paused());
  m_frame_button->setEnabled(count > 0);
}

void EditorWindow::update_selection_info() {
  on_selection_changed(m_canvas->selected_element_type(),
                       m_canvas->selected_element_index());
}

void EditorWindow::refresh_status_label() {
  QString hint = m_canvas_hint;
  if (m_canvas->edits_paused()) {
    hint = QStringLiteral("Editing paused · Switch to Blueprint to continue");
  } else if (hint.isEmpty()) {
    const ToolType tool = m_tool_panel->current_tool();
    switch (tool) {
    case ToolType::Select:
      hint = QStringLiteral("Click to select  ·  Drag to pan  ·  Scroll to zoom");
      break;
    case ToolType::Eraser:
      hint = QStringLiteral("Eraser · Click an element to remove it · Esc to exit");
      break;
    case ToolType::Ford:
      hint = QStringLiteral("Ford · Click the first bank · Esc to exit");
      break;
    default:
      hint = is_linear_tool(tool)
                 ? QStringLiteral("%1 · Click the start point · Esc to exit")
                       .arg(tool_name(tool))
                 : QStringLiteral("%1 · Click to place · Esc to exit")
                       .arg(tool_name(tool));
      break;
    }
  }
  m_view_hint->setText(hint);
  m_view_hint->setToolTip(hint);
}

void EditorWindow::refresh_preview_state() {
  const bool pending = m_canvas->preview_pending();
  const bool paused = m_canvas->edits_paused();
  const QString error = m_canvas->preview_error();
  m_painted_button->setChecked(m_canvas->world_view());
  m_blueprint_button->setChecked(!m_canvas->world_view());
  m_preview_progress->setVisible(pending);
  m_preview_label->setVisible(pending || !error.isEmpty());
  const QString status =
      pending ? QStringLiteral("Updating painted preview…")
              : QStringLiteral("Using Blueprint · Painted preview unavailable");
  m_preview_label->setText(status);
  m_preview_label->setToolTip(error.isEmpty() ? status : error);
  m_tool_panel->setEnabled(!paused);
  m_environment_scroll->setEnabled(!paused);
  m_mission_scroll->setEnabled(!paused);
  m_generator_panel->setEnabled(!paused);
  for (QAction* action : m_battlefield_edit_actions) {
    action->setEnabled(!paused && m_workspace != Workspace::Campaign);
  }
  update_selection_info();
  refresh_status_label();
  on_undo_redo_changed();
}

bool EditorWindow::json_preview_active() const {
  return m_workspace != Workspace::Campaign &&
         m_sidebar_tabs->currentWidget() == m_details_stack->parentWidget() &&
         m_details_stack->currentWidget() == m_json_preview;
}

void EditorWindow::schedule_json_preview() {
  m_json_preview_dirty = true;
  if (json_preview_active()) {
    m_json_preview_timer.start();
  }
}

void EditorWindow::refresh_json_preview() {
  if (!m_json_preview_dirty || !json_preview_active()) {
    return;
  }
  m_json_preview_timer.stop();
  m_json_preview_dirty = false;
  const QString json =
      m_mission_mode ? m_mission_data->to_json_string() : m_map_data->to_json_string();
  const int scroll_pos = m_json_preview->verticalScrollBar()->value();
  m_json_preview->setPlainText(json);
  m_json_preview->verticalScrollBar()->setValue(scroll_pos);
}

} // namespace MapEditor
