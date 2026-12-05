#pragma once

#include <QString>
#include <QVariantList>

#include "map_transformer.h"

namespace Game::Systems {
class NationRegistry;
class OwnerRegistry;
} // namespace Game::Systems

namespace Game::Map {

// Who sits where in a skirmish. The game and the headless player both build a
// match from this, so that the same lobby gives them the same battlefield.
struct SkirmishRoster {
  MapTransformOptions transform;
  QVariantList configs;
  int local_owner = 0;
  bool spectator = false;
  bool one_team_only = false;
};

// Reads the map's seats, then records the local player and every side's nation.
[[nodiscard]] auto
resolve_skirmish_roster(const QString& map_path,
                        const QVariantList& player_configs,
                        int selected_player_id,
                        Game::Systems::OwnerRegistry& owners,
                        Game::Systems::NationRegistry& nations) -> SkirmishRoster;

} // namespace Game::Map
