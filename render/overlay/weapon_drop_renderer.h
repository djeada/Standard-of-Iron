#pragma once

namespace Game::Systems {
struct RenderEffectsFrame;
}

namespace Render::GL {
class FrameSubmitter;

// Commanders' weapons waiting on the field: each one upright above the ground,
// turning about its own length, inside a ring in the colour of its tier and
// under a steady light in the colour of its magic. Where one has just been
// taken up, a burst of light runs out over the ground.
void render_weapon_drops(FrameSubmitter* renderer,
                         const Game::Systems::RenderEffectsFrame& effects);

} // namespace Render::GL
