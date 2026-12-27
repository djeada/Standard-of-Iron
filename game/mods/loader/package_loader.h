#pragma once

#include <QJsonValue>

#include "game/mods/mod_registry.h"

namespace Game::Mods::Detail {

auto discover(const QString& directory) -> QList<Package>;
auto resolve(const QList<Package>& packages,
             const QStringList& selection,
             Content& out,
             QString& error) -> bool;
auto read_ids(const QJsonValue& value, QStringList& ids) -> bool;

} // namespace Game::Mods::Detail
