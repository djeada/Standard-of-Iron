#pragma once

namespace Engine::Core {
class World;
}

namespace Render::GL {

class FrameSubmitter;

void render_dark_portals(FrameSubmitter& renderer, Engine::Core::World& world);

} // namespace Render::GL
