#include "app/core/mod_manager.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QUrl>
#include <QVariantMap>

#include <utility>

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

auto ModManager::selection_valid() const -> bool {
  return Game::Mods::registry().selection_valid();
}

auto ModManager::active_count() const -> int {
  return static_cast<int>(Game::Mods::registry().active_ids().size());
}

auto ModManager::selected_count() const -> int {
  return static_cast<int>(Game::Mods::registry().selected_ids().size());
}

auto ModManager::needs_restart() const -> bool {
  return Game::Mods::registry().needs_restart();
}

void ModManager::update_entries() {
  m_entries.clear();
  const auto& mods = Game::Mods::registry();
  const auto order = mods.planned_order();
  auto missing = mods.active_ids();
  missing.append(mods.selected_ids());
  missing.removeDuplicates();
  auto packages = mods.packages();
  for (const auto& package : std::as_const(packages)) {
    missing.removeAll(package.id);
  }

  // Keep missing IDs actionable so a player can disable a removed package
  // without resetting all the other selections.
  for (const auto& id : std::as_const(missing)) {
    Game::Mods::Package absent;
    absent.id = id;
    absent.name = id;
    absent.error =
        mods.selected_ids().contains(id)
            ? QStringLiteral("Folder missing. Restore the package or disable it.")
            : QStringLiteral("Folder missing. Restart to finish disabling this mod.");
    absent.active = mods.active_ids().contains(id);
    absent.enabled = mods.selected_ids().contains(id);
    packages.append(absent);
  }
  for (const auto& package : std::as_const(packages)) {
    m_entries.append(QVariantMap{
        {QStringLiteral("id"), package.id},
        {QStringLiteral("name"), package.name},
        {QStringLiteral("version"), package.version},
        {QStringLiteral("description"), package.description},
        {QStringLiteral("author"),
         package.manifest.value("author").toString().trimmed().left(100)},
        {QStringLiteral("folder"), QFileInfo(package.root).fileName()},
        {QStringLiteral("load_position"),
         static_cast<int>(order.indexOf(package.id)) + 1},
        {QStringLiteral("dependencies"),
         package.dependencies.join(QStringLiteral(", "))},
        {QStringLiteral("error"), package.error},
        {QStringLiteral("active"), package.active},
        {QStringLiteral("enabled"), package.enabled},
    });
  }
  emit changed();
}

void ModManager::refresh(bool reload_translations) {
  auto& mods = Game::Mods::registry();
  if (!reload_translations) {
    mods.refresh();
  } else if (mods.reload_translations()) {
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
