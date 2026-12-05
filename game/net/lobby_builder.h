#pragma once

#include <QString>

#include <optional>

#include "lobby.h"

namespace Game::Net {

// A battlefield path as every installation spells it (":/assets/maps/x.json"),
// or empty when the file is not one of the game's maps. Only such paths are
// accepted from another player.
[[nodiscard]] auto portable_map_path(const QString& path) -> QString;

// The opening lobby for a map: its first seat is the host's, the next one waits
// for a player and the rest are closed. Every seat starts on its own team.
[[nodiscard]] auto lobby_for_map(const QString& map_path,
                                 const QString& host_name,
                                 QString* error) -> std::optional<Lobby>;

} // namespace Game::Net
