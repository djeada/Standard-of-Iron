#pragma once

#include "game/core/entity.h"

namespace Engine::Core {
class World;
}

namespace Render::GL {

class FrameSubmitter;

// The light catching a weapon that is about to come down on the led commander.
// It is the only warning drawn in the world: who he has locked and what he is
// aiming at are the HUD's to show, and the ground stays ground.
void render_rpg_telegraphs(FrameSubmitter* renderer,
                           Engine::Core::World* snapshot,
                           Engine::Core::EntityID commander_id);

} // namespace Render::GL
