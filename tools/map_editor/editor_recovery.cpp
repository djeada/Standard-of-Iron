// EditorWindow's crash recovery (#1649). The store itself, its locking and
// its integrity checks live in recovery_store; this file decides what is
// dirty, when to snapshot it and how a snapshot is put back.

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QUrl>

#include "campaign_workspace.h"
#include "editor_window.h"
#include "map_data.h"
#include "mission_data.h"
#include "mission_panel.h"
#include "world_document.h"

namespace MapEditor {

namespace {

// Edits are gathered for this long before a snapshot is written, so a drag
// that changes the map every frame costs one write, not hundreds.
constexpr int k_snapshot_delay_ms = 4000;

auto describe(const Recovery::Document& document) -> QString {
  const QString kind = Recovery::kind_name(document.kind);
  if (document.original_path.isEmpty()) {
    return QStringLiteral("• A new %1, never saved").arg(kind);
  }
  const QFileInfo original(document.original_path);
  QString state;
  if (!original.exists()) {
    state = QStringLiteral(" — the file is no longer there (renamed or deleted)");
  } else {
    state = QStringLiteral(" — last saved %1")
                .arg(QLocale().toString(original.lastModified(), QLocale::ShortFormat));
  }
  return QStringLiteral("• The %1 %2%3")
      .arg(kind, QDir::toNativeSeparators(document.original_path), state);
}

// Where Save should write a restored document: its own file, unless the
// folder it lived in is gone, in which case Save asks for a place.
auto writable_original(const QString& path) -> QString {
  if (path.isEmpty() || !QFileInfo(path).absoluteDir().exists()) {
    return {};
  }
  return QFileInfo(path).absoluteFilePath();
}

} // namespace

void EditorWindow::enable_recovery() {
  if (m_recovery || Recovery::disabled_by_environment()) {
    return;
  }
  m_recovery = std::make_unique<Recovery::Session>(
      Recovery::recovery_root(), QCoreApplication::applicationVersion());
  if (!m_recovery->locked()) {
    m_recovery.reset();
    return;
  }
  m_recovery_timer = new QTimer(this);
  m_recovery_timer->setSingleShot(true);
  m_recovery_timer->setInterval(k_snapshot_delay_ms);
  connect(
      m_recovery_timer, &QTimer::timeout, this, &EditorWindow::write_recovery_snapshot);

  const auto schedule = [this]() {
    if (m_recovery_timer != nullptr && !m_recovery_timer->isActive()) {
      m_recovery_timer->start();
    }
  };
  // Saving, or replacing the document, makes it clean: the snapshot goes at
  // once rather than after the delay.
  const auto settle = [this](bool modified) {
    if (!modified) {
      write_recovery_snapshot();
    }
  };
  connect(m_map_data, &MapData::data_changed, this, schedule);
  connect(m_mission_data, &MissionData::data_changed, this, schedule);
  connect(m_map_data, &MapData::modified_changed, this, settle);
  connect(m_mission_data, &MissionData::modified_changed, this, settle);
  watch_campaign_for_recovery();
}

void EditorWindow::watch_campaign_for_recovery() {
  if (!m_recovery || m_campaign == nullptr || m_campaign_recovery_watched) {
    return;
  }
  m_campaign_recovery_watched = true;
  auto* document = m_campaign->document();
  connect(document, &WorldDocument::changed, this, [this]() {
    if (m_recovery_timer != nullptr && !m_recovery_timer->isActive()) {
      m_recovery_timer->start();
    }
  });
  connect(document, &WorldDocument::modified_changed, this, [this](bool modified) {
    if (!modified) {
      write_recovery_snapshot();
    }
  });
}

void EditorWindow::write_recovery_snapshot() {
  if (!m_recovery) {
    return;
  }
  if (m_recovery_timer != nullptr) {
    m_recovery_timer->stop();
  }
  QVector<Recovery::Document> dirty;
  const bool mission_dirty = m_mission_mode && m_mission_data->is_modified();
  if (m_map_data->is_modified() || mission_dirty) {
    // A mission and its battlefield come back together, or the restored
    // mission could point at a map without the changes made for it.
    dirty.append({Recovery::Kind::Map,
                  m_mission_mode ? m_linked_map_file_path : m_current_file_path,
                  m_map_data->to_json_bytes(),
                  {}});
    if (m_mission_mode) {
      dirty.append({Recovery::Kind::Mission,
                    m_current_file_path,
                    m_mission_data->to_json_string().toUtf8(),
                    {}});
    }
  }
  if (m_campaign != nullptr && m_campaign->document()->is_modified()) {
    const auto* document = m_campaign->document();
    dirty.append(
        {Recovery::Kind::Campaign, document->path(), document->to_bytes(), {}});
  }
  if (dirty.isEmpty()) {
    m_recovery->clear();
    return;
  }
  QString error;
  if (!m_recovery->save(dirty, &error) && !m_recovery_warned) {
    m_recovery_warned = true;
    show_action_feedback(
        QStringLiteral("Crash recovery could not save a copy of your work: %1")
            .arg(error),
        false);
  }
}

void EditorWindow::retire_recovery_snapshot() {
  if (m_recovery) {
    m_recovery->clear();
  }
}

auto EditorWindow::offer_recovery() -> bool {
  if (!m_recovery) {
    return false;
  }
  bool restored = false;
  for (const Recovery::Snapshot& orphan :
       Recovery::find_orphans(QFileInfo(m_recovery->directory()).absolutePath())) {
    QStringList lines;
    for (const auto& document : orphan.documents) {
      lines.append(describe(document));
    }
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Recover Unsaved Work"));
    box.setIcon(orphan.intact() ? QMessageBox::Question : QMessageBox::Warning);
    const QString when =
        QLocale().toString(orphan.saved_at.toLocalTime(), QLocale::ShortFormat);
    if (orphan.intact()) {
      box.setText(QStringLiteral(
                      "The editor closed unexpectedly. A copy of the unsaved work from "
                      "%1 was kept:")
                      .arg(when));
      box.setInformativeText(
          lines.join(QLatin1Char('\n')) +
          QStringLiteral("\n\nRestore opens it unsaved; your files on disk are not "
                         "changed until you save."));
    } else {
      box.setText(QStringLiteral(
                      "A copy of unsaved work from %1 was kept, but it is damaged (%2) "
                      "and cannot be restored safely.")
                      .arg(when, orphan.damage));
      box.setInformativeText(lines.join(QLatin1Char('\n')));
    }
    QStringList details;
    for (const auto& document : orphan.documents) {
      details.append(QStringLiteral("%1 snapshot: %2\n  original: %3")
                         .arg(Recovery::kind_name(document.kind),
                              QDir::toNativeSeparators(document.snapshot_path),
                              document.original_path.isEmpty()
                                  ? QStringLiteral("(never saved)")
                                  : QDir::toNativeSeparators(document.original_path)));
    }
    box.setDetailedText(details.join(QLatin1Char('\n')));
    QPushButton* restore = nullptr;
    if (orphan.intact()) {
      restore = box.addButton(QStringLiteral("Restore"), QMessageBox::AcceptRole);
    }
    auto* inspect =
        box.addButton(QStringLiteral("Show Files"), QMessageBox::ActionRole);
    auto* discard =
        box.addButton(QStringLiteral("Discard"), QMessageBox::DestructiveRole);
    auto* later =
        box.addButton(QStringLiteral("Keep for Later"), QMessageBox::RejectRole);
    box.setDefaultButton(restore != nullptr ? restore : later);
    // Show Files opens the snapshot folder and asks again.
    while (true) {
      box.exec();
      if (box.clickedButton() != inspect) {
        break;
      }
      QDesktopServices::openUrl(QUrl::fromLocalFile(orphan.directory));
    }
    if (box.clickedButton() == discard) {
      Recovery::discard(orphan.directory);
      show_action_feedback(QStringLiteral("Discarded the recovered work."));
    } else if (restore != nullptr && box.clickedButton() == restore && !restored) {
      QString error;
      if (restore_recovery_snapshot(orphan, &error)) {
        restored = true;
        // Our own session holds the work now; the orphan can go.
        write_recovery_snapshot();
        Recovery::discard(orphan.directory);
      } else {
        QMessageBox::warning(this,
                             QStringLiteral("Recover Unsaved Work"),
                             QStringLiteral("The work could not be restored: %1\nThe "
                                            "copy is kept; choose Keep for Later or "
                                            "Discard next time.")
                                 .arg(error));
      }
    }
  }
  return restored;
}

auto EditorWindow::restore_recovery_snapshot(const Recovery::Snapshot& snapshot,
                                             QString* out_error) -> bool {
  const auto* map = snapshot.document(Recovery::Kind::Map);
  const auto* mission = snapshot.document(Recovery::Kind::Mission);
  const auto* campaign = snapshot.document(Recovery::Kind::Campaign);

  if (map != nullptr) {
    if (!maybe_save()) {
      if (out_error != nullptr) {
        *out_error = QStringLiteral("the open document was not put away");
      }
      return false;
    }
    QJsonObject mission_root;
    if (mission != nullptr) {
      QJsonParseError parse_error{};
      const QJsonDocument parsed =
          QJsonDocument::fromJson(mission->bytes, &parse_error);
      if (parse_error.error != QJsonParseError::NoError || !parsed.isObject()) {
        if (out_error != nullptr) {
          *out_error = QStringLiteral("the mission copy is unreadable: %1")
                           .arg(parse_error.errorString());
        }
        return false;
      }
      mission_root = parsed.object();
    }
    if (!m_map_data->load_from_bytes(map->bytes, out_error)) {
      return false;
    }
    m_canvas->clear_tool();
    m_canvas->clear_selection();
    m_canvas->zoom_to_fit();
    if (mission != nullptr) {
      m_mission_data->clear();
      m_mission_data->set_root(mission_root);
      m_mission_data->set_modified(true);
      set_mission_mode(true);
      m_current_file_path = writable_original(mission->original_path);
      m_linked_map_file_path = writable_original(map->original_path);
      m_mission_panel->refresh();
      set_workspace(Workspace::Mission);
    } else {
      set_mission_mode(false);
      m_current_file_path = writable_original(map->original_path);
      m_linked_map_file_path.clear();
      set_workspace(Workspace::Battlefield);
    }
    m_map_data->set_modified(true);
    update_window_title();
  }

  if (campaign != nullptr) {
    ensure_campaign();
    if (!m_campaign->maybe_save()) {
      if (out_error != nullptr) {
        *out_error = QStringLiteral("the open campaign was not put away");
      }
      return false;
    }
    if (!m_campaign->document()->recover(campaign->snapshot_path,
                                         writable_original(campaign->original_path),
                                         out_error)) {
      return false;
    }
    if (map == nullptr) {
      set_workspace(Workspace::Campaign);
    }
  }
  show_action_feedback(
      QStringLiteral(
          "Restored unsaved work from %1. It stays unsaved until you save it.")
          .arg(QLocale().toString(snapshot.saved_at.toLocalTime(),
                                  QLocale::ShortFormat)));
  return true;
}

} // namespace MapEditor
