#pragma once

#include <QJsonObject>
#include <QString>

#include "game/mods/mod_registry.h"
#include "game/systems/nation_id.h"
#include "game/units/spawn_type.h"

namespace Game::Map::ModForce {

// Keep the engine's fixed type vocabulary. Only dotted IDs belong to packages,
// so ordinary content does not need a registry lookup or an enabled mod.
[[nodiscard]] inline auto
resolve_nation(QString& nation, QJsonObject& preset, QString* error) -> bool {
  if (!nation.contains(QLatin1Char('.'))) {
    return true;
  }
  preset = Game::Mods::registry().nation(nation);
  Game::Systems::NationID parsed{};
  if (!Game::Systems::try_parse_nation_id(preset.value("base").toString(), parsed)) {
    if (error != nullptr) {
      *error = QStringLiteral("Unknown or disabled mod nation '%1'").arg(nation);
    }
    return false;
  }
  nation = Game::Systems::nation_id_to_qstring(parsed);
  return true;
}

// An explicit variant wins. An explicit nation on a squad replaces its
// owner's preset, allowing mixed armies without changing either base roster.
[[nodiscard]] inline auto resolve_troop(QString& type,
                                        QString& nation,
                                        const QJsonObject& owner_preset,
                                        QString& variant_id,
                                        QString* error) -> bool {
  QJsonObject preset;
  if (nation.isEmpty()) {
    preset = owner_preset;
  } else if (!resolve_nation(nation, preset, error)) {
    return false;
  }

  if (type.contains(QLatin1Char('.'))) {
    variant_id = type;
  } else if (!preset.isEmpty()) {
    variant_id = preset.value("troops").toObject().value(type).toString();
  }
  if (variant_id.isEmpty()) {
    return true;
  }

  const auto variant = Game::Mods::registry().troop(variant_id);
  Game::Units::SpawnType base{};
  if (!Game::Units::try_parse_spawn_type(variant.value("base").toString(), base) ||
      !Game::Units::is_troop_spawn(base)) {
    if (error != nullptr) {
      *error = QStringLiteral("Unknown or disabled mod troop '%1'").arg(variant_id);
    }
    return false;
  }
  type = Game::Units::spawn_typeToQString(base);
  return true;
}

} // namespace Game::Map::ModForce
