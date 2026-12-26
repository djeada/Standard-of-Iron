#pragma once

#include <optional>

#include "game/core/entity.h"

namespace Render::GL::template_prewarm_runner_detail {

// Animation frames for one variant share an ID. Keep its sparse storage local
// to the worker, but discard all components (including veterancy) on every frame.
class PrewarmScratch {
public:
  auto prepare(Engine::Core::EntityID id) -> Engine::Core::Entity& {
    if (!m_scratch || m_scratch->entity().get_id() != id) {
      m_scratch.emplace(id);
    } else {
      (void)m_scratch->entity().registry()->create_entity_with_id(id);
    }
    return m_scratch->entity();
  }

private:
  std::optional<Engine::Core::StandaloneEntity> m_scratch;
};

} // namespace Render::GL::template_prewarm_runner_detail
