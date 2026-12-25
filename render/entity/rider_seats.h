#pragma once

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Render {
class WorldView;
} // namespace Render

namespace Render::GL {

// Puts every animal a commander rides under him where he is drawn at this moment, and
// tells him where it has him: in the saddle, or on the floor of a howdah. Once a frame,
// before anybody is drawn.
void seat_riders(Engine::Core::World& world,
                 const Render::WorldView& view,
                 float animation_time);

} // namespace Render::GL
