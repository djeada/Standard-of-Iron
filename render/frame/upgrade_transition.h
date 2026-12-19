#pragma once

#include <algorithm>

#include "game/accessibility/motion_settings.h"
#include "game/core/component_presentation.h"
#include "game/core/entity.h"

namespace Render {

// All upgrade visuals share the simulation's transient clock. A restored save
// or a spectator joining an ongoing match sees the finished architecture.
[[nodiscard]] inline auto
upgrade_progress(const Engine::Core::Entity* entity) -> float {
  using namespace Engine::Core;
  const auto* registry = entity ? entity->registry() : nullptr;
  const auto* effect =
      registry ? registry->try_get<ProductionCompletionComponent>(entity->get_id())
               : nullptr;
  if (!effect || effect->style != SpawnFlareStyle::Upgrade ||
      effect->duration <= 0.0F ||
      Game::Accessibility::MotionSettings::reduced_motion()) {
    return 1.0F;
  }
  return std::clamp(1.0F - effect->remaining / effect->duration, 0.0F, 1.0F);
}

} // namespace Render
