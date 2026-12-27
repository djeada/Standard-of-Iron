#pragma once

#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/species/animation_state_components.h"
#include "render/entity/wildlife/wildlife_draw_state.h"

namespace Render::Wildlife {
struct Clip;
}

namespace Render::GL {
class EntityRendererRegistry;
}

namespace Render::GL::Wildlife {

// Which clip an animal should be playing right now.
[[nodiscard]] auto
resolve_wildlife_clip(Render::Creature::Pipeline::CreatureKind kind,
                      const DrawState& state,
                      GaitTier tier) -> Render::Creature::AnimationStateId;

[[nodiscard]] auto resolve_wildlife_phase(Render::Creature::Pipeline::CreatureKind kind,
                                          const DrawState& state,
                                          const Render::Wildlife::Clip& clip) -> float;

void register_wildlife_renderers(EntityRendererRegistry& registry);

} // namespace Render::GL::Wildlife
