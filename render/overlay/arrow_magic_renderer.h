#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

namespace Game::Systems {
struct ProjectileView;
}

namespace Render::GL {
class FrameSubmitter;

// The colour of a bow's magic on its arrows, the one the equipment panel
// gives it: fire orange, frost pale blue, venom green. None for a plain bow.
[[nodiscard]] auto arrow_magic_color(std::uint8_t magic) -> std::optional<QVector3D>;

// An arrow from an enchanted bow carries its magic in flight: motes of that
// colour stream behind the head, a small light goes with it, and a fire
// arrow burns at the point.
void draw_arrow_magic(FrameSubmitter* renderer,
                      const Game::Systems::ProjectileView& projectile,
                      const QVector3D& head,
                      const QVector3D& color);

} // namespace Render::GL
