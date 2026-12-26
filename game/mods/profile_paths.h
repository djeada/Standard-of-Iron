#pragma once

#include <QDir>
#include <QStandardPaths>
#include <QString>

#include "game/mods/mod_registry.h"

namespace Game::Mods {

// Use the running profile throughout the process, including background saves.
// Enabling or disabling a pack for next launch must never redirect an open game.
[[nodiscard]] inline auto profile_data_root() -> QString {
  const QString root =
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  const QString profile = registry().profile_id();
  return profile.isEmpty()
             ? root
             : QDir(root).filePath(QStringLiteral("mod-profiles/%1").arg(profile));
}

} // namespace Game::Mods
