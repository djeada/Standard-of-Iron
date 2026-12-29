#pragma once

#include <QString>
#include <QVariantList>

#include <cstdint>
#include <optional>

#include "game/mission/difficulty_profile.h"

namespace Engine::Core {
class World;
}

namespace Game::Map {
struct SkirmishOptions;
}

namespace Game::Session {
class SessionContext;
}

namespace Game::Systems {
class VictoryService;
}

namespace Game::Mission {

void activate_skirmish_rules(Engine::Core::World& world,
                             const Game::Map::SkirmishOptions& options,
                             Game::Systems::VictoryService* victory);

struct SkirmishSetupRequest {
  QString map_path;
  QVariantList player_configs;
  // The seat this peer plays.
  int local_owner = 1;
  // The seat whose difficulty scaling and starting stock the match follows.
  // Every peer of a networked match must name the same one.
  int anchor_owner = 1;
  std::optional<int> starting_gold;
  std::uint64_t seed = 1;
  bool economy_only = false;
};

struct SkirmishSetupResult {
  bool ok = false;
  QString error;
  QString map_name;
  int local_owner = 1;
  int grid_width = 0;
  int grid_height = 0;
  float tile_size = 1.0F;
};

[[nodiscard]] auto
skirmish_difficulty(const QVariantList& player_configs) -> MatchDifficulty;

// Builds a skirmish battlefield in a fresh session, in the order the graphical
// game builds it and without a renderer. The caller registers the runtime
// systems first.
[[nodiscard]] auto
set_up_skirmish(Game::Session::SessionContext& session,
                const SkirmishSetupRequest& request,
                Game::Systems::VictoryService* victory) -> SkirmishSetupResult;

} // namespace Game::Mission
