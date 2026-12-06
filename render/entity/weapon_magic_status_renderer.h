#pragma once

namespace Engine::Core {
class World;
}

namespace Render::GL {
class FrameSubmitter;

// What an enchanted weapon leaves on those it strikes, other than fire (which
// burns like any other fire): green motes and a sickly light on the poisoned,
// rime and pale glints on the chilled.
void render_weapon_magic_statuses(FrameSubmitter* renderer, Engine::Core::World* world);

} // namespace Render::GL
