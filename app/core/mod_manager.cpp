#include "app/core/mod_manager.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QUrl>
#include <QVariantMap>

#include "game/mods/mod_registry.h"

ModManager::ModManager(QObject* parent)
    : QObject(parent) {
  update_entries();
}

auto ModManager::directory() const -> QString {
  return QDir::toNativeSeparators(Game::Mods::registry().directory());
}

auto ModManager::has_active_mods() const -> bool {
  return Game::Mods::registry().has_active_mods();
}

auto ModManager::entries() const -> QVariantList {
  return m_entries;
}

auto ModManager::error() const -> QString {
  return Game::Mods::registry().error();
}

auto ModManager::needs_restart() const -> bool {
  return m_needs_restart;
}

void ModManager::update_entries() {
  m_entries.clear();
  m_needs_restart = false;
  auto missing = Game::Mods::registry().active_ids();
  for (const auto& package : Game::Mods::registry().packages()) {
    missing.removeAll(package.id);
    m_needs_restart = m_needs_restart || package.active != package.enabled;
    m_entries.append(QVariantMap{
        {QStringLiteral("id"), package.id},
        {QStringLiteral("name"), package.name},
        {QStringLiteral("version"), package.version},
        {QStringLiteral("description"), package.description},
        {QStringLiteral("dependencies"),
         package.dependencies.join(QStringLiteral(", "))},
        {QStringLiteral("error"), package.error},
        {QStringLiteral("active"), package.active},
        {QStringLiteral("enabled"), package.enabled},
    });
  }
  // An active package can have been removed from disk since startup.
  m_needs_restart = m_needs_restart || !missing.isEmpty();
  emit changed();
}

void ModManager::refresh(bool reload_translations) {
  auto& mods = Game::Mods::registry();
  mods.refresh();
  if (reload_translations && mods.error().isEmpty() && mods.reload_translations()) {
    emit translations_reloaded();
  }
  update_entries();
}

void ModManager::set_enabled(const QString& id, bool enabled) {
  // Always republish the registry's view, including after a rejected change.
  static_cast<void>(Game::Mods::registry().set_enabled(id, enabled));
  update_entries();
}

void ModManager::disable_all() {
  static_cast<void>(Game::Mods::registry().reset());
  update_entries();
}

auto ModManager::open_folder() const -> bool {
  const auto path = Game::Mods::registry().directory();
  return QDir::isAbsolutePath(path) && !QFileInfo(path).isSymLink() &&
         QDir().mkpath(path) && QFileInfo(path).isDir() &&
         QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
