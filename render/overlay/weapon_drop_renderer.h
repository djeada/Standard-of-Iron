#pragma once

namespace Game::Systems {
struct RenderEffectsFrame;
}

namespace Render::GL {
class FrameSubmitter;

// Commanders' weapons waiting on the field: each one upright above the ground,
// turning about its own length, inside a ring in the colour of its tier and
// under a steady light in the colour of its magic, with a column of light
// rising over it. One just taken flies up into the commander's hand, and a
// burst of light runs out over the ground.
void render_weapon_drops(FrameSubmitter* renderer,
                         const Game::Systems::RenderEffectsFrame& effects);

} // namespace Render::GL
