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
  mark_selection(m_selected);
}

void Registry::mark_selection(const QStringList& ids) {
  m_selected = ids;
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
  m_selected.clear();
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
    std::atomic_store(&m_dictionary,
                      std::make_shared<const Translations>(m_active.translations));
  }
  mark_selection(ids);
  return valid;
}

void Registry::refresh() {
  scan();
  const auto ids = read_selection();
  Content scratch;
  if (m_error.isEmpty()) {
    build(ids, scratch);
  }
  mark_selection(ids);
}

auto Registry::persist(const QStringList& ids) -> bool {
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
  mark_selection(ids);
  return true;
}

auto Registry::set_enabled(const QString& id, bool enabled) -> bool {
  scan();
  auto ids = read_selection();
  if (!m_error.isEmpty()) {
    return false;
  }
  mark_selection(ids);
  ids.removeAll(id);
  if (enabled) {
    ids.append(id);
  }
  ids.sort();
  Content scratch;
  return build(ids, scratch) && persist(ids);
}

auto Registry::reset() -> bool {
  return persist({});
}

auto Registry::reload_translations() -> bool {
  if (!m_error.isEmpty()) {
    return false;
  }
  if (m_active.order.isEmpty()) {
    return true;
  }
  scan();
  Content scratch;
  if (!build(m_active.order, scratch)) {
    return false;
  }
  if (scratch.profile != m_active.profile) {
    m_error = QStringLiteral("Gameplay data changed. Restart to apply your mods.");
    return false;
  }
  std::atomic_store(
      &m_dictionary,
      std::make_shared<const Translations>(std::move(scratch.translations)));
  return true;
}

} // namespace Game::Mods
