#include "campaign_workspace.h"

#include <QAction>
#include <QActionGroup>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QListWidget>
#include <QMessageBox>
#include <QSignalBlocker>

#include <tuple>

#include "campaign_ui.h"
#include "document_files.h"
#include "world_canvas.h"
#include "world_document.h"

namespace MapEditor {

using CampaignUi::k_id_role;
using CampaignUi::plural;

CampaignWorkspace::CampaignWorkspace(QWidget* parent)
    : QMainWindow(parent) {
  setWindowFlags(Qt::Widget);
  setDockNestingEnabled(true);
  setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks);
  m_document = new WorldDocument(this);
  m_canvas = new WorldCanvas(m_document, this);
  setCentralWidget(m_canvas);
  build_toolbar();
  build_explorer();
  build_inspector();
  build_timeline();
  build_problems();

  connect(m_canvas, &WorldCanvas::status_message, this, [this](const QString& message) {
    emit feedback(message, true);
  });
  connect(m_canvas, &WorldCanvas::cursor_moved, this, &CampaignWorkspace::cursor_text);
  connect(m_canvas, &WorldCanvas::path_requested, this, &CampaignWorkspace::show_path);
  connect(m_canvas,
          &WorldCanvas::context_requested,
          this,
          &CampaignWorkspace::show_context_menu);
  connect(m_canvas,
          &WorldCanvas::delete_requested,
          this,
          &CampaignWorkspace::delete_entity);
  connect(m_canvas, &WorldCanvas::tool_changed, this, [this](WorldCanvas::Tool tool) {
    if (tool == WorldCanvas::Tool::Select) {
      m_tools->actions().first()->setChecked(true);
    }
  });
  connect(m_canvas, &WorldCanvas::activated, this, [this](const QString& id) {
    const auto* site = m_document->definition().site(id);
    if (site != nullptr && !site->battlefield.empty()) {
      open_battlefield_for(id);
    } else {
      m_canvas->focus_on(id);
    }
  });
  connect(m_canvas, &WorldCanvas::layers_changed, this, [this](unsigned layers) {
    m_rebuilding = true;
    for (int i = 0; i < m_layers->count(); ++i) {
      auto* item = m_layers->item(i);
      item->setCheckState((layers & item->data(k_id_role).toUInt()) != 0U
                              ? Qt::Checked
                              : Qt::Unchecked);
    }
    m_rebuilding = false;
  });
  // An edit can originate in the form itself. Rebuild once after the
  // signal handlers finish, without destroying the active control mid-edit.
  m_properties_refresh.setSingleShot(true);
  connect(&m_properties_refresh,
          &QTimer::timeout,
          this,
          &CampaignWorkspace::refresh_properties);
  connect(m_document, &WorldDocument::loaded, this, [this]() {
    // The following changed signal populates all docks, including when
    // switching between two worlds with the same counts.
    m_outline_counts = {-1, -1, -1};
    m_outline_timeline = -1;
    const QSignalBlocker blocker(m_event_list);
    m_event_list->clear();
  });
  connect(m_document, &WorldDocument::changed, this, [this]() {
    // WorldDocument also emits changed on every timeline step.
    refresh_inspector();
    refresh_problems();
    refresh_timeline();
    const auto counts = std::make_tuple(m_document->definition().sites.size(),
                                        m_document->definition().routes.size(),
                                        m_document->definition().regions.size());
    const bool structure_changed = counts != m_outline_counts;
    const bool timeline_changed = m_document->timeline_index() != m_outline_timeline;
    if (structure_changed) {
      m_outline_counts = counts;
      refresh_query_sites();
    }
    if (structure_changed || timeline_changed) {
      m_outline_timeline = m_document->timeline_index();
      refresh_outline();
    }
    if (timeline_changed) {
      refresh_properties();
    } else {
      m_properties_refresh.start(0);
    }
    emit summary_changed();
  });
  connect(m_document, &WorldDocument::selection_changed, this, [this]() {
    refresh_inspector();
    refresh_properties();
    refresh_outline_selection();
    emit summary_changed();
  });
  connect(m_document, &WorldDocument::modified_changed, this, [this]() {
    emit summary_changed();
  });
}

auto CampaignWorkspace::has_world() const -> bool {
  return !m_document->definition().id.isEmpty();
}

auto CampaignWorkspace::open_world(const QString& path) -> bool {
  QString error;
  if (!m_document->load(path, &error)) {
    QMessageBox::warning(this,
                         QStringLiteral("Campaign"),
                         QStringLiteral("Could not open %1:\n%2").arg(path, error));
    return false;
  }
  emit feedback(
      QStringLiteral("Opened %1 — %2, %3, %4.")
          .arg(m_document->definition().name,
               plural(static_cast<int>(m_document->definition().sites.size()),
                      QStringLiteral("site"),
                      QStringLiteral("sites")),
               plural(static_cast<int>(m_document->definition().routes.size()),
                      QStringLiteral("route"),
                      QStringLiteral("routes")),
               plural(static_cast<int>(m_document->definition().events.size()),
                      QStringLiteral("event"),
                      QStringLiteral("events"))),
      true);
  return true;
}

void CampaignWorkspace::select_entity(const QString& id) {
  m_document->select(id);
  m_canvas->focus_on(id);
}

void CampaignWorkspace::set_timeline(const QString& event_id) {
  const auto& events = m_document->definition().events;
  for (int i = 0; i < events.size(); ++i) {
    if (events[i].id == event_id) {
      m_document->set_timeline_index(i + 1);
      return;
    }
  }
}

void CampaignWorkspace::undo() {
  if (m_document->can_undo()) {
    m_document->undo();
    emit feedback(QStringLiteral("Undone."), true);
  }
}

void CampaignWorkspace::redo() {
  if (m_document->can_redo()) {
    m_document->redo();
    emit feedback(QStringLiteral("Redone."), true);
  }
}

auto CampaignWorkspace::save() -> bool {
  if (m_document->path().isEmpty() ||
      EditorFiles::protected_target(m_document->path())) {
    return save_as();
  }
  QString error;
  if (!m_document->save(&error)) {
    QMessageBox::warning(this, QStringLiteral("Save failed"), error);
    return false;
  }
  const auto& report = m_document->report();
  emit feedback(QStringLiteral("Saved %1 — %2, %3.")
                    .arg(QFileInfo(m_document->path()).fileName(),
                         plural(report.errors(),
                                QStringLiteral("error"),
                                QStringLiteral("errors")),
                         plural(report.warnings(),
                                QStringLiteral("warning"),
                                QStringLiteral("warnings"))),
                report.errors() == 0);
  return true;
}

auto CampaignWorkspace::save_as() -> bool {
  const QString initial = EditorFiles::protected_target(m_document->path())
                              ? QDir(EditorFiles::draft_directory())
                                    .filePath(QFileInfo(m_document->path()).fileName())
                              : m_document->path();
  const QString path =
      QFileDialog::getSaveFileName(this,
                                   QStringLiteral("Save Campaign World"),
                                   initial,
                                   QStringLiteral("Campaign world (*.json)"));
  if (path.isEmpty()) {
    return false;
  }
  if (EditorFiles::protected_target(path)) {
    QMessageBox::warning(
        this, tr("Save failed"), tr("Choose a draft outside game assets and My Maps."));
    return false;
  }
  QString error;
  if (!m_document->save_as(path, &error)) {
    QMessageBox::warning(this, QStringLiteral("Save failed"), error);
    return false;
  }
  emit feedback(QStringLiteral("Saved %1.").arg(path), true);
  return true;
}

auto CampaignWorkspace::maybe_save() -> bool {
  if (!m_document->is_modified()) {
    return true;
  }
  const auto answer = QMessageBox::question(
      this,
      QStringLiteral("Unsaved campaign changes"),
      QStringLiteral("The campaign world has unsaved changes. Save them first?"),
      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
      QMessageBox::Save);
  if (answer == QMessageBox::Cancel) {
    return false;
  }
  return answer == QMessageBox::Discard || save();
}

void CampaignWorkspace::show_problems() {
  if (auto* dock = findChild<QDockWidget*>(QStringLiteral("campaign_problems"))) {
    dock->show();
    dock->raise();
  }
}

void CampaignWorkspace::validate_now() {
  refresh_problems();
  show_problems();
  const auto& report = m_document->report();
  emit feedback(report.errors() == 0 && report.warnings() == 0
                    ? QStringLiteral("The campaign world passes every check.")
                    : QStringLiteral("%1 and %2 — see Problems.")
                          .arg(plural(report.errors(),
                                      QStringLiteral("error"),
                                      QStringLiteral("errors")),
                               plural(report.warnings(),
                                      QStringLiteral("warning"),
                                      QStringLiteral("warnings"))),
                report.errors() == 0);
}

void CampaignWorkspace::complete_network() {
  const int added = m_document->complete_network();
  emit feedback(
      added == 0
          ? QStringLiteral("The road network is already complete.")
          : QStringLiteral("Added %1 tagged 'auto' — review them in Problems "
                           "and the map. Ctrl+Z undoes.")
                .arg(plural(added, QStringLiteral("route"), QStringLiteral("routes"))),
      true);
}

auto CampaignWorkspace::site_for_battlefield(
    const QString& map_path, const QString& mission_id) const -> QString {
  const auto& def = m_document->definition();
  if (!mission_id.isEmpty()) {
    if (const auto* site = def.site_for_mission(mission_id)) {
      return site->id;
    }
  }
  const QString file = QFileInfo(map_path).fileName();
  if (file.isEmpty()) {
    return {};
  }
  for (const auto& site : def.sites) {
    if (QFileInfo(site.battlefield.map).fileName() == file) {
      return site.id;
    }
  }
  return {};
}

auto CampaignWorkspace::link(const QString& id) const -> QString {
  return CampaignUi::entity_link(*m_document, id);
}

void CampaignWorkspace::handle_link(const QUrl& url) {
  const QString text = url.toString();
  if (text.startsWith(QStringLiteral("sel:"))) {
    select_entity(text.mid(4));
  } else if (text.startsWith(QStringLiteral("event:"))) {
    set_timeline(text.mid(6));
  } else if (text.startsWith(QStringLiteral("path:"))) {
    const QStringList parts = text.mid(5).split(QLatin1Char('|'));
    if (parts.size() == 2) {
      show_path(parts[0], parts[1]);
    }
  } else if (text.startsWith(QStringLiteral("open:"))) {
    open_battlefield_for(text.mid(5));
  } else if (text.startsWith(QStringLiteral("reach:"))) {
    run_reach_query(text.mid(6), 7.0);
  }
}

} // namespace MapEditor
