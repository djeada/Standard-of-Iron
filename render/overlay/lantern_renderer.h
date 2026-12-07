#pragma once

namespace Engine::Core {
class World;
}

namespace Render::GL {
class FrameSubmitter;

// On a map whose night has gloom, the local player's people carry their own
// light: a wide warm lantern on the commander, smaller torches on each squad.
void render_lanterns(FrameSubmitter* renderer,
                     Engine::Core::World& world,
                     int local_owner_id);

} // namespace Render::GL
