#pragma once

#include <optional>

#include "game/core/entity_id.h"
#include "game/map/map_definition.h"
#include "game/map/visibility_service.h"
#include "scene/environment_lighting.h"

namespace App::Core {

// Falling rain or snow as the simulation wants it shown.
struct WeatherLook {
  bool enabled{false};
  Game::Map::WeatherType type{Game::Map::WeatherType::Rain};
  float intensity{0.0F};
  float wind_strength{0.0F};
  float wind_direction_deg{0.0F};
};

// How the battlefield looks at one moment, decided by the simulation and drawn by the
// render thread. It crosses as part of a PresentationFrame and never in pieces: a
// renderer that is told about the light while it is drawing puts two lights into one
// picture.
struct BattlefieldLook {
  float animation_time{0.0F};
  float presentation_time{0.0F};
  std::optional<Render::EnvironmentLightingState> lighting;
  std::optional<WeatherLook> weather;
  // Null when nothing is hidden from this player.
  Game::Map::VisibilityService::SnapshotPtr fog_of_war;
  // Nobody commands in a film: no rings, flags or zones on the grass.
  bool cinematic{false};
  // The view over a commander's shoulder instead of the strategic one, and whose.
  bool commander_view{false};
  Engine::Core::EntityID followed_commander{0};
};

} // namespace App::Core
