#pragma once

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QStringList>

#include <atomic>
#include <memory>

namespace Game::Mods {

struct Package {
  QString id;
  QString name;
  QString version;
  QString description;
  QString error;
  QStringList dependencies;
  bool active = false;
  bool enabled = false;
  QString root;
  QJsonObject manifest;
  QStringList load_after;
};

using Translations = QMap<QString, QJsonObject>;

struct Content {
  QStringList order;
  QString profile;
  QStringList maps;
  QStringList missions;
  QMap<QString, QString> mission_files;
  QMap<QString, QString> mission_maps;
  QMap<QString, QJsonObject> troops;
  QMap<QString, QJsonObject> nations;
  QMap<QString, QString> audio;
  QMap<QString, QString> animations;
  Translations translations;
};

// Queries are available to the simulation without linking the client or any
// loader. Only startup installs gameplay data. UI edits affect the next launch.
class Registry {
public:
  static auto default_directory() -> QString;
  auto initialize(const QString& directory, bool validate_all = false) -> bool;
  void refresh();
  auto set_enabled(const QString& id, bool enabled) -> bool;
  auto reset() -> bool;
  auto reload_translations() -> bool;

  [[nodiscard]] auto directory() const -> QString { return m_directory; }
  [[nodiscard]] auto error() const -> QString { return m_error; }
  [[nodiscard]] auto packages() const -> QList<Package> { return m_packages; }
  [[nodiscard]] auto has_active_mods() const -> bool {
    return !m_active.order.isEmpty();
  }
  [[nodiscard]] auto profile_id() const -> QString { return m_active.profile; }
  [[nodiscard]] auto active_ids() const -> QStringList { return m_active.order; }
  // The next launch can differ from both the running game and the last
  // attempted edit. Rejected changes must not hide a valid saved order.
  [[nodiscard]] auto selection_valid() const -> bool { return m_selection_valid; }
  [[nodiscard]] auto needs_restart() const -> bool { return m_needs_restart; }
  [[nodiscard]] auto selected_ids() const -> QStringList { return m_selected; }
  [[nodiscard]] auto planned_order() const -> QStringList { return m_planned_order; }
  [[nodiscard]] auto mission_paths() const -> QStringList { return m_active.missions; }
  [[nodiscard]] auto map_paths() const -> QStringList { return m_active.maps; }
  [[nodiscard]] auto mission_path(const QString& id) const -> QString {
    return m_active.mission_files.value(id);
  }
  [[nodiscard]] auto mission_map(const QString& path) const -> QString {
    return content().mission_maps.value(path);
  }
  [[nodiscard]] auto troop(const QString& id) const -> QJsonObject {
    return content().troops.value(id);
  }
  [[nodiscard]] auto nation(const QString& id) const -> QJsonObject {
    return content().nations.value(id);
  }
  [[nodiscard]] auto audio_path(const QString& id) const -> QString {
    return m_active.audio.value(id);
  }
  [[nodiscard]] auto animations() const -> QMap<QString, QString> {
    return m_active.animations;
  }
  [[nodiscard]] auto translate(const QString& language,
                               const QString& text) const -> QString {
    const auto snapshot = std::atomic_load(&m_dictionary);
    if (!snapshot) {
      return {};
    }
    const auto it = snapshot->constFind(language);
    return it == snapshot->cend() ? QString{} : it.value().value(text).toString();
  }

private:
  // Existing content readers can resolve staged variants during validation.
  // Never publish the candidate to a running simulation or renderer thread.
  inline static thread_local const Content* s_candidate = nullptr;
  [[nodiscard]] auto content() const -> const Content& {
    return s_candidate != nullptr ? *s_candidate : m_active;
  }
  void scan();
  auto build(const QStringList& ids, Content& out) -> bool;
  auto persist(const QStringList& ids, const Content& selection) -> bool;
  auto refresh_selection(bool reload) -> bool;
  auto read_selection() -> QStringList;
  void mark_selection(const QStringList& ids, const Content* validated);
  QString m_directory;
  QString m_error;
  QStringList m_selected;
  QStringList m_planned_order;
  bool m_selection_valid = true;
  bool m_needs_restart = false;
  QList<Package> m_packages;
  Content m_active;
  std::shared_ptr<const Translations> m_dictionary;
};

inline auto registry() -> Registry& {
  static Registry instance;
  return instance;
}

} // namespace Game::Mods
