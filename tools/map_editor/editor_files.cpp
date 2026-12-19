#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QTabWidget>

#include "campaign_workspace.h"
#include "document_files.h"
#include "editor_window.h"
#include "generator_client.h"

namespace MapEditor {

namespace {

constexpr auto k_last_dialog_directory_key = "map_editor/last_dialog_directory";

auto editor_settings() -> QSettings {
  return QSettings(QSettings::IniFormat,
                   QSettings::UserScope,
                   QCoreApplication::organizationName(),
                   QCoreApplication::applicationName());
}

auto normalizedDisplayPath(const QString& file_path) -> QString {
  return QDir::toNativeSeparators(QFileInfo(file_path).absoluteFilePath());
}

} // namespace

void EditorWindow::reset_to_new_map() {
  m_canvas->clear_tool();
  m_canvas->clear_selection();
  m_map_data->clear();
  m_canvas->zoom_to_fit();
  set_mission_mode(false);
  m_current_file_path.clear();
  m_linked_map_file_path.clear();
  update_window_title();
}

void EditorWindow::new_map() {
  if (!maybe_save()) {
    return;
  }

  reset_to_new_map();
  m_anchor_site.clear();
  set_workspace(Workspace::Battlefield);
  show_action_feedback("Created a new unsaved map.");
}

void EditorWindow::new_mission() {
  if (!maybe_save()) {
    return;
  }

  m_canvas->clear_tool();
  m_canvas->clear_selection();
  m_mission_data->clear();
  m_map_data->clear();
  set_mission_mode(true);
  m_current_file_path.clear();
  m_linked_map_file_path.clear();
  QString map_error;
  load_linked_map(m_mission_data->map_path(), &map_error);
  update_window_title();
  m_sidebar_tabs->setCurrentWidget(m_mission_scroll);
  m_anchor_site.clear();
  set_workspace(Workspace::Mission);
  show_action_feedback(QStringLiteral("Created a new unsaved mission."));
}

void EditorWindow::open_map() {
  if (!maybe_save()) {
    return;
  }

  const QString file_path =
      QFileDialog::getOpenFileName(this,
                                   "Open Map",
                                   default_map_dialog_path(QString()),
                                   "JSON Files (*.json);;All Files (*)");

  if (file_path.isEmpty()) {
    return;
  }

  load_file(file_path);
}

bool EditorWindow::load_file(const QString& file_path) {
  QString error_message;
  const auto kind = EditorFiles::document_kind(file_path, error_message);
  if (!kind) {
    show_load_failure(file_path, error_message);
    return false;
  }
  remember_dialog_directory(file_path);

  if (*kind == EditorFiles::DocumentKind::Mission) {
    if (!m_mission_data->load_from_json(file_path, &error_message)) {
      show_load_failure(file_path, error_message);
      return false;
    }
    set_mission_mode(true);
    m_current_file_path = QFileInfo(file_path).absoluteFilePath();
    QString map_error;
    if (!load_linked_map(m_mission_data->map_path(), &map_error)) {
      // A broken mission link must not retain the previous document's file.
      m_linked_map_file_path.clear();
      m_map_data->clear();
      m_canvas->clear_selection();
      m_canvas->clear_tool();
      show_action_feedback(
          QStringLiteral("Mission loaded; linked map failed: ") + map_error, false);
      QMessageBox::warning(
          this,
          QStringLiteral("Linked Map Missing"),
          QStringLiteral(
              "The mission loaded, but its battlefield could not be opened:\n%1")
              .arg(map_error));
    } else {
      show_action_feedback(
          QStringLiteral("Loaded mission \"%1\" from %2")
              .arg(m_mission_data->title(), normalizedDisplayPath(file_path)));
    }
    update_window_title();
    m_sidebar_tabs->setCurrentWidget(m_mission_scroll);
    m_anchor_site.clear();
    ensure_campaign_context_world();
    set_workspace(Workspace::Mission);
    return true;
  }

  if (m_map_data->load_from_json(file_path, &error_message)) {
    set_mission_mode(false);
    m_current_file_path = QFileInfo(file_path).absoluteFilePath();
    m_linked_map_file_path.clear();
    m_canvas->clear_tool();
    m_canvas->clear_selection();
    m_canvas->zoom_to_fit();
    update_window_title();
    show_action_feedback(QStringLiteral("Opened %1").arg(m_map_data->name()));
    m_anchor_site.clear();
    ensure_campaign_context_world();
    set_workspace(Workspace::Battlefield);
    return true;
  }
  show_load_failure(file_path, error_message);
  return false;
}

void EditorWindow::save_map() {
  if (m_workspace == Workspace::Campaign && m_campaign != nullptr) {
    m_campaign->save();
    return;
  }
  if (m_current_file_path.isEmpty() ||
      EditorFiles::protected_target(m_current_file_path)) {
    save_map_as();
  } else if (m_mission_mode) {
    save_mission_to_path(m_current_file_path, true);
  } else {
    save_map_to_path(m_current_file_path, true);
  }
}

void EditorWindow::save_map_as() {
  if (m_workspace == Workspace::Campaign && m_campaign != nullptr) {
    m_campaign->save_as();
    return;
  }
  QString suggested_name =
      m_mission_mode ? m_mission_data->id().trimmed() : m_map_data->name().trimmed();
  if (suggested_name.isEmpty()) {
    suggested_name = m_mission_mode ? "untitled_mission" : "untitled_map";
  }
  suggested_name.replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9_-]+")),
                         QStringLiteral("_"));
  const QString initial_path =
      default_map_dialog_path(suggested_name.toLower() + QStringLiteral(".json"));
  QString file_path =
      QFileDialog::getSaveFileName(this,
                                   m_mission_mode ? QStringLiteral("Save Mission As")
                                                  : QStringLiteral("Save Map As"),
                                   initial_path,
                                   "JSON Files (*.json);;All Files (*)");

  if (file_path.isEmpty()) {
    show_action_feedback("Save As cancelled.", false);
    return;
  }

  if (!file_path.endsWith(".json", Qt::CaseInsensitive)) {
    file_path += ".json";
    // The native dialog only checked the exact name entered.
    if (QFileInfo::exists(file_path) &&
        QMessageBox::question(this,
                              tr("Replace file?"),
                              tr("Replace %1?").arg(normalizedDisplayPath(file_path)),
                              QMessageBox::Yes | QMessageBox::Cancel,
                              QMessageBox::Cancel) != QMessageBox::Yes) {
      return;
    }
  }

  if (m_mission_mode) {
    save_mission_to_path(file_path, true);
  } else {
    save_map_to_path(file_path, true);
  }
}

void EditorWindow::show_load_failure(const QString& file_path,
                                     const QString& error_message) {
  const QString display_path = normalizedDisplayPath(file_path);
  const QString detail = error_message.trimmed().isEmpty()
                             ? QString("Unable to load the JSON file.")
                             : error_message;
  show_action_feedback("Load failed: " + display_path, false);
  QMessageBox::critical(
      this,
      "Load Failed",
      QString("Could not load file:\n%1\n\nReason: %2").arg(display_path, detail));
}

void EditorWindow::show_save_failure(const QString& file_path,
                                     const QString& error_message) {
  const QString display_path = normalizedDisplayPath(file_path);
  const QString detail = error_message.trimmed().isEmpty()
                             ? QString("Unable to write the map file.")
                             : error_message;
  show_action_feedback("Save failed: " + display_path, false);
  QMessageBox::critical(
      this,
      "Save Failed",
      QString("Could not save \"%1\" to:\n%2\n\nReason: %3")
          .arg(m_mission_mode ? m_mission_data->title() : m_map_data->name(),
               display_path,
               detail));
}

QString EditorWindow::default_map_dialog_path(const QString& fallback_name) const {
  if (!m_current_file_path.isEmpty() &&
      (fallback_name.isEmpty() ||
       !EditorFiles::protected_target(m_current_file_path))) {
    return m_current_file_path;
  }
  QString directory = load_last_dialog_directory();
  if (directory.isEmpty() || !QDir(directory).exists() ||
      (!fallback_name.isEmpty() &&
       EditorFiles::protected_target(QDir(directory).filePath(fallback_name)))) {
    directory = EditorFiles::draft_directory();
  }
  return fallback_name.isEmpty() ? directory : QDir(directory).filePath(fallback_name);
}

QString EditorWindow::load_last_dialog_directory() {
  return editor_settings().value(k_last_dialog_directory_key).toString();
}

void EditorWindow::remember_dialog_directory(const QString& file_path) {
  const QString directory = QFileInfo(file_path).absolutePath();
  if (directory.isEmpty()) {
    return;
  }
  editor_settings().setValue(k_last_dialog_directory_key, directory);
}

bool EditorWindow::save_map_to_path(const QString& file_path,
                                    bool update_current_path) {
  const QString absolute_path = QFileInfo(file_path).absoluteFilePath();
  if (EditorFiles::protected_target(absolute_path)) {
    show_save_failure(absolute_path,
                      tr("Choose a draft outside game assets and My Maps."));
    return false;
  }
  QString error_message;
  if (!m_map_data->save_to_json(absolute_path, &error_message)) {
    show_save_failure(absolute_path, error_message);
    return false;
  }

  if (update_current_path) {
    m_current_file_path = absolute_path;
  }

  remember_dialog_directory(absolute_path);
  m_map_data->set_modified(false);
  update_window_title();
  show_action_feedback(
      QString("Saved \"%1\" to %2")
          .arg(m_map_data->name(), normalizedDisplayPath(absolute_path)));
  return true;
}

bool EditorWindow::save_mission_to_path(const QString& file_path,
                                        bool update_current_path) {
  const QString absolute_path = QFileInfo(file_path).absoluteFilePath();
  if (EditorFiles::protected_target(absolute_path)) {
    show_save_failure(absolute_path,
                      tr("Choose a draft outside game assets and My Maps."));
    return false;
  }
  if (!m_linked_map_file_path.isEmpty() &&
      QFileInfo(absolute_path) == QFileInfo(m_linked_map_file_path)) {
    show_save_failure(absolute_path, tr("Choose a separate file for the mission."));
    return false;
  }
  QString error_message;
  if (m_map_data->is_modified()) {
    if (m_linked_map_file_path.isEmpty() ||
        EditorFiles::protected_target(m_linked_map_file_path)) {
      const auto suggested = m_linked_map_file_path.isEmpty()
                                 ? QStringLiteral("battlefield.json")
                                 : QFileInfo(m_linked_map_file_path).fileName();
      const auto copy = QFileDialog::getSaveFileName(
          this,
          tr("Save Linked Battlefield Copy"),
          QDir(EditorFiles::draft_directory()).filePath(suggested),
          tr("Battlefield (*.json)"));
      if (copy.isEmpty()) {
        return false;
      }
      if (EditorFiles::protected_target(copy) ||
          QFileInfo(copy) == QFileInfo(absolute_path) ||
          (!m_current_file_path.isEmpty() &&
           QFileInfo(copy) == QFileInfo(m_current_file_path))) {
        show_save_failure(copy,
                          tr("Choose a separate draft file for this battlefield."));
        return false;
      }
      if (!m_map_data->save_to_json(copy, &error_message)) {
        show_save_failure(copy, error_message);
        return false;
      }
      m_linked_map_file_path = QFileInfo(copy).absoluteFilePath();
      m_mission_data->set_value(QStringLiteral("map_path"), m_linked_map_file_path);
    } else if (!m_map_data->save_to_json(m_linked_map_file_path, &error_message)) {
      show_save_failure(m_linked_map_file_path, error_message);
      return false;
    }
    m_map_data->set_modified(false);
  }

  if (!m_mission_data->save_to_json(absolute_path, &error_message)) {
    show_save_failure(absolute_path, error_message);
    return false;
  }
  if (update_current_path) {
    m_current_file_path = absolute_path;
  }
  remember_dialog_directory(absolute_path);
  m_mission_data->set_modified(false);
  update_window_title();
  show_action_feedback(
      QStringLiteral("Saved mission \"%1\" to %2")
          .arg(m_mission_data->title(), normalizedDisplayPath(absolute_path)));
  return true;
}

bool EditorWindow::save_current_document() {
  save_map();
  return m_mission_mode
             ? !m_mission_data->is_modified() && !m_map_data->is_modified() &&
                   !m_current_file_path.isEmpty()
             : !m_map_data->is_modified() && !m_current_file_path.isEmpty();
}

QString EditorWindow::repository_root() const {
  // Opening a document must never redirect executable or script discovery.
  const QDir bin(QCoreApplication::applicationDirPath());
  const QString root =
      Generator::find_repository_root({bin.absolutePath(), QDir::currentPath()});
  if (!root.isEmpty()) {
    return root;
  }
#ifdef Q_OS_MACOS
  if (bin.exists(QStringLiteral("../Resources/assets"))) {
    return QDir::cleanPath(bin.filePath(QStringLiteral("../Resources")));
  }
#endif
  return bin.absolutePath();
}

QString EditorWindow::resolve_authored_path(const QString& authored_path) const {
  return EditorFiles::resolve_authored_path(
      authored_path, repository_root(), m_current_file_path);
}

bool EditorWindow::load_linked_map(const QString& authored_path, QString* out_error) {
  const QString resolved = resolve_authored_path(authored_path);
  if (resolved.isEmpty() || !QFileInfo::exists(resolved)) {
    if (out_error != nullptr) {
      *out_error = QStringLiteral("Map '%1' does not exist.").arg(authored_path);
    }
    return false;
  }
  QString error;
  const auto kind = EditorFiles::document_kind(resolved, error);
  if (kind != EditorFiles::DocumentKind::Battlefield ||
      !m_map_data->load_from_json(resolved, &error)) {
    if (error.isEmpty()) {
      error = tr("Choose a battlefield file for the mission.");
    }
    if (out_error != nullptr) {
      *out_error = error;
    }
    return false;
  }
  m_linked_map_file_path = resolved;
  m_canvas->clear_tool();
  m_canvas->clear_selection();
  m_canvas->zoom_to_fit();
  m_mission_panel->refresh();
  return true;
}

void EditorWindow::on_mission_map_path_changed(const QString& map_path) {
  if (!m_mission_mode) {
    return;
  }
  const QString resolved = resolve_authored_path(map_path);
  if (resolved == m_linked_map_file_path) {
    m_mission_data->set_value(QStringLiteral("map_path"), map_path);
    return;
  }
  if (m_map_data->is_modified()) {
    const auto choice = QMessageBox::question(
        this,
        QStringLiteral("Save Battlefield Changes"),
        QStringLiteral(
            "Save changes to the current linked battlefield before switching?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (choice == QMessageBox::Cancel) {
      m_mission_panel->refresh();
      return;
    }
    if (choice == QMessageBox::Save) {
      QString error;
      if (m_linked_map_file_path.isEmpty() ||
          EditorFiles::protected_target(m_linked_map_file_path)) {
        m_mission_panel->refresh();
        QMessageBox::information(
            this,
            tr("Save Battlefield Changes"),
            tr("Save your mission with a battlefield copy first."));
        return;
      }
      if (!m_map_data->save_to_json(m_linked_map_file_path, &error)) {
        m_mission_panel->refresh();
        show_save_failure(m_linked_map_file_path, error);
        return;
      }
    }
  }
  QString error;
  if (!load_linked_map(map_path, &error)) {
    m_mission_panel->refresh();
    show_action_feedback(QStringLiteral("Could not load linked map: ") + error, false);
  } else {
    m_mission_data->set_value(QStringLiteral("map_path"), map_path);
    show_action_feedback(QStringLiteral("Loaded linked battlefield %1")
                             .arg(normalizedDisplayPath(m_linked_map_file_path)));
  }
}

bool EditorWindow::maybe_save() {
  if (!m_map_data->is_modified() &&
      (!m_mission_mode || !m_mission_data->is_modified())) {
    return true;
  }

  QMessageBox::StandardButton const ret = QMessageBox::warning(
      this,
      "Unsaved Changes",
      m_mission_mode ? "The mission or linked battlefield has been modified.\n"
                       "Do you want to save your changes?"
                     : "The map has been modified.\nDo you want to save your changes?",
      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

  if (ret == QMessageBox::Save) {
    return save_current_document();
  }
  if (ret == QMessageBox::Cancel) {
    return false;
  }
  return true;
}

void EditorWindow::closeEvent(QCloseEvent* event) {
  if (m_campaign != nullptr && !m_campaign->maybe_save()) {
    event->ignore();
    return;
  }
  if (maybe_save()) {
    // Everything was saved or deliberately thrown away.
    retire_recovery_snapshot();
    event->accept();
  } else {
    event->ignore();
  }
}

} // namespace MapEditor
