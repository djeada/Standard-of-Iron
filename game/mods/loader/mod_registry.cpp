#include "game/mods/mod_registry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QStandardPaths>

#include <utility>

#include "package_loader.h"

namespace Game::Mods {

auto Registry::default_directory() -> QString {
  const auto base =
      QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  return base.isEmpty() ? QString{}
                        : QDir(base).filePath(QStringLiteral("standard_of_iron/mods"));
}

auto Registry::read_selection() -> QStringList {
  QStringList ids;
  if (m_directory.isEmpty()) {
    return ids;
  }
  QFile file(QDir(m_directory).filePath(QStringLiteral("enabled.json")));
  const QFileInfo info(file);
  if (!info.exists() && !info.isSymLink()) {
    return ids;
  }
  if (info.isSymLink() || !info.isFile() || info.size() > 32768 ||
      !file.open(QIODevice::ReadOnly) ||
      !Detail::read_ids(
          QJsonDocument::fromJson(file.read(32769)).object().value("enabled"), ids)) {
    m_error =
        QStringLiteral("Cannot read enabled.json. Reset the selection to recover.");
    return {};
  }
  return ids;
}

void Registry::scan() {
  m_error.clear();
  m_packages = Detail::discover(m_directory);
}

void Registry::mark_selection(const QStringList& ids, const Content* validated) {
  m_selected = ids;
  m_selection_valid = validated != nullptr;
  m_planned_order = validated ? validated->order : QStringList{};
  m_needs_restart = validated && validated->profile != m_active.profile;
  for (auto& package : m_packages) {
    package.enabled = ids.contains(package.id);
    package.active = m_active.order.contains(package.id);
  }
}

auto Registry::build(const QStringList& ids, Content& out) -> bool {
  QScopedValueRollback<const Content*> const staged(s_candidate, &out);
  m_error.clear();
  return Detail::resolve(m_packages, ids, out, m_error);
}

auto Registry::initialize(const QString& directory, bool validate_all) -> bool {
  m_directory = directory;
  m_active = {};
  mark_selection({}, nullptr);
  std::atomic_store(&m_dictionary, std::shared_ptr<const Translations>{});
  scan();
  QStringList ids;
  if (validate_all) {
    for (const auto& pack : std::as_const(m_packages)) {
      if (!pack.error.isEmpty()) {
        m_error = pack.name + ": " + pack.error;
        return false;
      }
      ids.append(pack.id);
    }
    if (ids.isEmpty()) {
      m_error = QStringLiteral("No mod packages found.");
      return false;
    }
  } else {
    ids = read_selection();
  }
  Content scratch;
  const bool valid = m_error.isEmpty() && build(ids, scratch);
  if (valid) {
    m_active = std::move(scratch);
    std::atomic_store(
        &m_dictionary,
        std::make_shared<const Translations>(std::move(m_active.translations)));
  }
  mark_selection(ids, valid ? &m_active : nullptr);
  return valid;
}

void Registry::refresh() {
  refresh_selection(false);
}

auto Registry::reload_translations() -> bool {
  return refresh_selection(true);
}

auto Registry::refresh_selection(bool reload) -> bool {
  scan();
  const auto ids = read_selection();
  Content scratch;
  const bool valid = m_error.isEmpty() && build(ids, scratch);
  mark_selection(ids, valid ? &scratch : nullptr);

  // Reuse the validated content. Never mix a pending package's dictionary
  // into the running game or rescan an entire collection twice on Refresh.
  if (!reload || !valid || m_active.order.isEmpty() || m_needs_restart) {
    return false;
  }
  std::atomic_store(
      &m_dictionary,
      std::make_shared<const Translations>(std::move(scratch.translations)));
  return true;
}

auto Registry::persist(const QStringList& ids, const Content& selection) -> bool {
  if (m_directory.isEmpty() || QFileInfo(m_directory).isSymLink() ||
      !QDir().mkpath(m_directory)) {
    m_error = QStringLiteral("Cannot create the mods folder.");
    return false;
  }
  const auto path = QDir(m_directory).filePath(QStringLiteral("enabled.json"));
  QSaveFile file(path);
  const auto bytes =
      QJsonDocument(QJsonObject{{"enabled", QJsonArray::fromStringList(ids)}}).toJson();
  if (QFileInfo(path).isSymLink() || !file.open(QIODevice::WriteOnly) ||
      file.write(bytes) != bytes.size() || !file.commit()) {
    m_error = QStringLiteral("Cannot save enabled.json. Check the mods folder.");
    return false;
  }
  m_error.clear();
  mark_selection(ids, &selection);
  return true;
}

auto Registry::set_enabled(const QString& id, bool enabled) -> bool {
  scan();
  auto ids = read_selection();
  if (!m_error.isEmpty()) {
    mark_selection(ids, nullptr);
    return false;
  }
  ids.removeAll(id);
  if (enabled) {
    ids.append(id);
  }
  ids.sort();
  Content scratch;
  if (build(ids, scratch) && persist(ids, scratch)) {
    return true;
  }

  // A refresh also accounts for changes on disk since the last menu visit.
  // Preserve the attempted edit's diagnostic if the saved selection is sound.
  const QString rejected = m_error;
  refresh();
  if (m_selection_valid) {
    m_error = rejected;
  }
  return false;
}

auto Registry::reset() -> bool {
  return persist({}, {});
}

} // namespace Game::Mods
