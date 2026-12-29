#pragma once

#include <QVariantList>
#include <QVariantMap>

#include <algorithm>

#include "game/systems/resource_types.h"

namespace Game::Map {

struct CampStart {
  int homes = 2;
  int farms = 1;
  int builder_crews = 3;
  int barracks_reserve = 200;
  int squads = 2;
};

// The local launch, replay header and saved restart all carry the seat list.
// The human seat owns the optional local match settings. Old launches, observers
// and network seats have none, so they keep the map's original rules.
struct SkirmishOptions {
  QString mode = QStringLiteral("elimination");
  bool checkpoint_income = false;
  CampStart camp;
  Game::Systems::ResourceOverlay supplies;

  [[nodiscard]] static auto read(const QVariantList& seats) -> SkirmishOptions {
    SkirmishOptions options;
    for (const auto& entry : seats) {
      const auto seat = entry.toMap();
      if (!seat.value("isHuman").toBool() || !seat.contains("skirmishRules")) {
        continue;
      }
      const auto values = seat.value("skirmishRules").toMap();
      const auto mode = values.value("mode").toString();
      if (mode == "domination" || mode == "assassination") {
        options.mode = mode;
      }
      options.checkpoint_income = values.value("checkpointIncome").toBool();
      const int squads = values.value("squads", 2).toInt();
      if (squads == 1 || squads == 4 || squads == 6) {
        options.camp.squads = squads;
      }
      for (const auto resource : Game::Systems::k_all_resource_types) {
        if (resource == Game::Systems::ResourceType::Gold) {
          continue; // Gold has its own existing treasury control.
        }
        bool ok = false;
        const int amount =
            values.value(QLatin1String(Game::Systems::resource_type_key(resource)))
                .toInt(&ok);
        if (ok && amount >= 0) {
          options.supplies.set(resource, std::min(amount, 9999));
        }
      }
      break;
    }
    return options;
  }
};

} // namespace Game::Map
