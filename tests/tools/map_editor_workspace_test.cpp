#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>

#include <gtest/gtest.h>
#include <memory>

#include "campaign_ui.h"
#include "campaign_workspace.h"
#include "document_files.h"
#include "editor_window.h"
#include "environment_panel.h"
#include "map_json_keys.h"
#include "objects_panel.h"
#include "tests/strategic/strategic_test_world.h"
#include "world_document.h"

namespace {

using namespace MapEditor;

auto action_for(EditorWindow& window, const QKeySequence& shortcut) -> QAction* {
  for (auto* action :
       window.findChildren<QAction*>(QString(), Qt::FindDirectChildrenOnly)) {
    if (action->shortcut() == shortcut) {
      return action;
    }
  }
  return nullptr;
}

TEST(EditorFiles, RejectsInvalidEnvelopesBeforeChangingModels) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString path = directory.filePath(QStringLiteral("level.json"));
  QString error;
  EXPECT_FALSE(EditorFiles::document_kind(path, error));
  EXPECT_FALSE(error.isEmpty());

  for (const QByteArray& data : {QByteArray("{"), QByteArray("[]")}) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_EQ(file.write(data), data.size());
    file.close();
    error.clear();
    EXPECT_FALSE(EditorFiles::document_kind(path, error));
    EXPECT_FALSE(error.isEmpty());
  }
}

TEST(EditorFiles, MissionLinksUseTheRepositoryThenTheMissionDirectory) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  ASSERT_TRUE(QDir(dir.path()).mkdir(QStringLiteral("custom")));
  const QString mission = dir.filePath(QStringLiteral("custom/mission.json"));
  const QString linked = dir.filePath(QStringLiteral("custom/map.json"));
  const QString shared = dir.filePath(QStringLiteral("map.json"));
  QString error;
  MapData map;
  ASSERT_TRUE(map.save_to_json(linked, &error)) << error.toStdString();
  EXPECT_EQ(EditorFiles::document_kind(linked, error),
            EditorFiles::DocumentKind::Battlefield);
  MissionData data;
  data.set_value("map_path", "map.json");
  ASSERT_TRUE(data.save_to_json(mission, &error)) << error.toStdString();
  EXPECT_EQ(EditorFiles::document_kind(mission, error),
            EditorFiles::DocumentKind::Mission);
  const auto resolve = [&](const QString& name) {
    return EditorFiles::resolve_authored_path(name, dir.path(), mission);
  };
  EXPECT_EQ(resolve(data.map_path()), linked);
  ASSERT_TRUE(map.save_to_json(shared, &error)) << error.toStdString();
  EXPECT_EQ(resolve(data.map_path()), shared);
  EXPECT_EQ(resolve(QStringLiteral(" :/map.json ")), shared);
  EXPECT_EQ(resolve(linked), linked);
  EXPECT_TRUE(resolve(QString()).isEmpty());
}

TEST(EditorWorkspace, MissionPalettePopulatesOnceWithItsInitialQuery) {
  int inserts = 0;
  CommandPalette palette;
  auto* results = palette.findChild<QListWidget*>();
  ASSERT_NE(results, nullptr);
  QObject::connect(results->model(),
                   &QAbstractItemModel::rowsInserted,
                   results,
                   [&inserts]() { ++inserts; });
  palette.set_entries({{QStringLiteral("Mission A"), {}, {}, {}},
                       {QStringLiteral("Battlefield"), {}, {}, {}}});
  palette.open_with(QStringLiteral("mission "));
  EXPECT_EQ(inserts, 1);
  ASSERT_EQ(results->count(), 1);
  EXPECT_TRUE(results->item(0)->text().contains(QStringLiteral("Mission A")));
}

TEST(EditorWorkspace, DismissingTheMissionPickerKeepsTheActiveWorkspaceChecked) {
  EditorWindow window;
  QToolButton* mission = nullptr;
  QToolButton* battlefield = nullptr;
  for (auto* tab : window.findChildren<QToolButton*>()) {
    if (tab->property("workspace").toBool()) {
      if (tab->text().startsWith(QStringLiteral("Mission"))) {
        mission = tab;
      } else if (tab->text() == QStringLiteral("Battlefield")) {
        battlefield = tab;
      }
    }
  }
  ASSERT_NE(mission, nullptr);
  ASSERT_NE(battlefield, nullptr);
  mission->click();
  auto* palette = window.findChild<CommandPalette*>();
  ASSERT_NE(palette, nullptr);
  palette->reject();
  EXPECT_EQ(window.workspace(), EditorWindow::Workspace::Battlefield);
  EXPECT_TRUE(battlefield->isChecked());
  EXPECT_FALSE(mission->isChecked());
}

TEST(EditorWorkspace, SavePromptFromCampaignWritesTheDirtyBattlefieldOnly) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString map_path = directory.filePath(QStringLiteral("map.json"));
  const QString world_path = directory.filePath(QStringLiteral("world.json"));
  MapData fixture;
  ASSERT_TRUE(fixture.save_to_json(map_path));
  EditorWindow window;
  ASSERT_TRUE(window.load_file(map_path));
  auto* map = window.findChild<MapData*>();
  auto* world = window.findChild<CampaignWorkspace*>();
  ASSERT_NE(map, nullptr);
  ASSERT_NE(world, nullptr);
  map->execute_command(std::make_unique<AddWorldPropCmd>(map, WorldPropElement{}));
  ASSERT_TRUE(map->is_modified());
  world->document()->adopt(StrategicTest::micro_world(), nullptr, {}, world_path);
  window.set_workspace(EditorWindow::Workspace::Campaign);

  QTimer::singleShot(0, &window, [&window]() {
    auto* prompt = window.findChild<QMessageBox*>();
    ASSERT_NE(prompt, nullptr);
    if (auto* save = prompt->button(QMessageBox::Save)) {
      save->click();
    } else {
      prompt->reject();
      FAIL() << "Expected a save prompt";
    }
  });
  EXPECT_TRUE(window.close());
  EXPECT_FALSE(QFileInfo::exists(world_path));
  ASSERT_TRUE(fixture.load_from_json(map_path));
  EXPECT_EQ(fixture.world_props().size(), 1);
}

TEST(EditorWorkspace, TimeEditsWriteOnceAndExternalChangesDoNotEcho) {
  MapData map;
  int changes = 0;
  QWidget parent;
  auto* panel = create_environment_panel(&map, &parent);
  QDoubleSpinBox* time = nullptr;
  for (auto* spin : panel->findChildren<QDoubleSpinBox*>()) {
    if (spin->suffix() == QStringLiteral(" h")) {
      time = spin;
    }
  }
  ASSERT_NE(time, nullptr);
  QObject::connect(&map, &MapData::data_changed, panel, [&changes]() { ++changes; });
  time->setValue(8.25);
  EXPECT_EQ(changes, 1);
  EXPECT_DOUBLE_EQ(map.environment().value(MapJsonKeys::start_time).toDouble(), 8.25);
  map.set_environment({{MapJsonKeys::start_time, 16.5}});
  EXPECT_EQ(changes, 2);
  EXPECT_DOUBLE_EQ(time->value(), 16.5);
}

TEST(EditorWorkspace, ShortcutsAndUndoFollowTheActiveDocument) {
  using Workspace = EditorWindow::Workspace;
  int rewrites = 0;
  EditorWindow window;
  EXPECT_EQ(window.workspace(), Workspace::Battlefield);
  auto* map = window.findChild<MapData*>();
  auto* canvas = window.findChild<MapCanvas*>();
  ASSERT_NE(map, nullptr);
  ASSERT_NE(canvas, nullptr);
  EXPECT_FALSE(canvas->world_view());
  EXPECT_FALSE(canvas->edits_paused());
  auto* toolbar = window.findChild<QToolBar*>(QStringLiteral("battlefieldDocument"));
  ASSERT_NE(toolbar, nullptr);
  for (const auto& name :
       {QStringLiteral("inspectPath"), QStringLiteral("exportPlayerMap")}) {
    auto* action = window.findChild<QAction*>(name);
    ASSERT_NE(action, nullptr);
    EXPECT_TRUE(toolbar->actions().contains(action));
  }
  auto* undo = action_for(window, QKeySequence::Undo);
  auto* redo = action_for(window, QKeySequence::Redo);
  auto* campaign = action_for(window, QKeySequence(Qt::CTRL | Qt::Key_1));
  auto* battlefield = action_for(window, QKeySequence(Qt::CTRL | Qt::Key_2));
  ASSERT_NE(undo, nullptr);
  ASSERT_NE(redo, nullptr);
  ASSERT_NE(campaign, nullptr);
  ASSERT_NE(battlefield, nullptr);

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  MapData fixture;
  const QString path = dir.filePath(QStringLiteral("workspace-map.json"));
  QString error;
  ASSERT_TRUE(fixture.save_to_json(path, &error)) << error.toStdString();
  ASSERT_TRUE(window.load_file(path));
  EXPECT_FALSE(canvas->preview_pending());
  auto* preview = action_for(window, QKeySequence(Qt::Key_F6));
  auto* select_all = action_for(window, QKeySequence::SelectAll);
  ASSERT_NE(preview, nullptr);
  ASSERT_NE(select_all, nullptr);
  preview->trigger();
  EXPECT_TRUE(canvas->world_view());
  preview->trigger();
  EXPECT_FALSE(canvas->edits_paused());
  auto* context = window.findChild<QTextBrowser*>(QStringLiteral("campaignContext"));
  ASSERT_NE(context, nullptr);
  EXPECT_TRUE(context->document()->isEmpty());
  window.select_sidebar_tab(QStringLiteral("Campaign context"));
  EXPECT_FALSE(context->document()->isEmpty());
  QObject::connect(
      context, &QTextBrowser::textChanged, context, [&rewrites]() { ++rewrites; });
  map->execute_command(std::make_unique<AddWorldPropCmd>(map, WorldPropElement{}));
  ASSERT_TRUE(undo->isEnabled());
  EXPECT_EQ(rewrites, 0);
  campaign->trigger();
  ASSERT_EQ(window.workspace(), Workspace::Campaign);
  EXPECT_FALSE(preview->isEnabled());
  EXPECT_FALSE(select_all->isEnabled());
  auto* world = window.findChild<CampaignWorkspace*>();
  ASSERT_NE(world, nullptr);
  auto* document = world->document();
  document->adopt(StrategicTest::micro_world(), nullptr, {});
  ASSERT_FALSE(undo->isEnabled());
  ASSERT_TRUE(document->remove(QStringLiteral("saddle")));
  ASSERT_TRUE(undo->isEnabled());
  window.open_command_palette();
  auto* palette = window.findChild<CommandPalette*>();
  ASSERT_NE(palette, nullptr);
  auto* query = palette->findChild<QLineEdit*>();
  ASSERT_NE(query, nullptr);
  query->setText(QStringLiteral("Validate Campaign"));
  QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
  QApplication::sendEvent(query, &enter);
  EXPECT_TRUE(document->is_modified());
  EXPECT_TRUE(document->can_undo());
  undo->trigger();
  EXPECT_NE(document->definition().site(QStringLiteral("saddle")), nullptr);
  EXPECT_EQ(map->world_props().size(), 1);
  EXPECT_TRUE(redo->isEnabled());

  battlefield->trigger();
  EXPECT_EQ(window.workspace(), Workspace::Battlefield);
  EXPECT_TRUE(preview->isEnabled());
  EXPECT_TRUE(select_all->isEnabled());
  ASSERT_TRUE(undo->isEnabled());
  undo->trigger();
  EXPECT_TRUE(map->world_props().isEmpty());
  redo->trigger();
  EXPECT_EQ(map->world_props().size(), 1);
  EXPECT_TRUE(document->can_redo());
}

TEST(EditorWorkspace, CampaignDocksTrackSelectionAndTimelineWithoutEditing) {
  int changes = 0;
  CampaignWorkspace workspace;
  auto* document = workspace.document();
  document->adopt(StrategicTest::micro_world(), nullptr, {});
  auto* dock = workspace.findChild<QDockWidget*>(QStringLiteral("campaign_inspector"));
  ASSERT_NE(dock, nullptr);
  auto* browser = dock->findChild<QTextBrowser*>();
  ASSERT_NE(browser, nullptr);
  workspace.select_entity(QStringLiteral("saddle"));
  EXPECT_EQ(document->selection(), QStringLiteral("saddle"));
  EXPECT_TRUE(browser->toPlainText().contains(QStringLiteral("Saddle")));
  EXPECT_TRUE(CampaignUi::inspector_html(*document, document->selection())
                  .contains(QStringLiteral("href='open:saddle'")));
  auto* timeline =
      workspace.findChild<QDockWidget*>(QStringLiteral("campaign_timeline"));
  ASSERT_NE(timeline, nullptr);
  auto* detail = timeline->findChild<QTextBrowser*>();
  ASSERT_NE(detail, nullptr);
  QObject::connect(
      detail, &QTextBrowser::textChanged, detail, [&changes]() { ++changes; });
  workspace.set_timeline(QStringLiteral("battle"));
  EXPECT_EQ(document->timeline_index(), 2);
  EXPECT_EQ(changes, 1);
  auto* explorer =
      workspace.findChild<QDockWidget*>(QStringLiteral("campaign_explorer"));
  ASSERT_NE(explorer, nullptr);
  auto* outline = explorer->findChild<QTreeWidget*>();
  ASSERT_NE(outline, nullptr);
  ASSERT_EQ(outline->selectedItems().size(), 1);
  EXPECT_EQ(outline->selectedItems().front()->data(0, CampaignUi::k_id_role).toString(),
            document->selection());
  EXPECT_EQ(workspace.site_for_battlefield({}, QStringLiteral("siege_of_citadel")),
            QStringLiteral("citadel"));
  EXPECT_FALSE(document->can_undo());
  EXPECT_FALSE(document->is_modified());
}

TEST(EditorWorkspace, ObjectFilteringReusesRowsAndAuditsUntilTheMapChanges) {
  MapData map;
  map.add_world_prop(WorldPropElement{});
  auto rock = WorldPropElement{};
  rock.type = QStringLiteral("rock");
  map.add_world_prop(rock);
  int resets = 0;
  int audits = 0;
  bool visible = true;
  ObjectsPanel panel(&map);
  panel.set_problem_source([&audits]() {
    ++audits;
    return QSet<ElementRef>{{static_cast<int>(ElementKind::WorldProp), 0}};
  });
  panel.set_layer_visibility([&visible](int) { return visible; });
  panel.show();
  auto* search = panel.findChild<QLineEdit*>(QStringLiteral("objectsSearch"));
  auto* source = panel.findChild<QComboBox*>(QStringLiteral("objectsProvenance"));
  auto* tree = panel.findChild<QTreeWidget*>(QStringLiteral("objectsTree"));
  ASSERT_NE(search, nullptr);
  ASSERT_NE(source, nullptr);
  ASSERT_NE(tree, nullptr);
  ASSERT_EQ(tree->topLevelItemCount(), 1);
  auto* group = tree->topLevelItem(0);
  ASSERT_EQ(group->childCount(), 2);
  auto* first = group->child(0);
  first->setSelected(true);
  QObject::connect(
      tree->model(), &QAbstractItemModel::modelReset, tree, [&resets]() { ++resets; });
  EXPECT_EQ(audits, 0);
  source->setCurrentText(QStringLiteral("With problems"));
  EXPECT_EQ(panel.shown_count(), 1);
  search->setText(QStringLiteral("fire"));
  search->setText(QStringLiteral("firecamp authored"));
  EXPECT_EQ(panel.shown_count(), 1);
  ASSERT_EQ(resets, 0);
  EXPECT_TRUE(first->isSelected());
  EXPECT_TRUE(group->child(1)->isHidden());
  visible = false;
  panel.refresh_layers();
  EXPECT_TRUE(first->isDisabled());
  visible = true;
  panel.refresh_layers();
  EXPECT_FALSE(first->isDisabled());
  EXPECT_EQ(audits, 1);

  map.remove_world_prop(0);
  search->setText(QStringLiteral("rock"));
  EXPECT_EQ(panel.shown_count(), 1);
  EXPECT_EQ(audits, 2);
  EXPECT_EQ(tree->topLevelItem(0)->childCount(), 1);
}

} // namespace
