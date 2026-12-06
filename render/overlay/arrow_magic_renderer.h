#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

namespace Render::GL {
class FrameSubmitter;

// The colour of a bow's magic on its arrows, the one the equipment panel
// gives it: fire orange, frost pale blue, venom green. None for a plain bow.
[[nodiscard]] auto arrow_magic_color(std::uint8_t magic) -> std::optional<QVector3D>;

// One arrow in flight, as much of it as its magic needs.
struct ArrowFlight {
  QVector3D start;
  QVector3D end;
  QVector3D head;
  float progress{0.0F};
  float arc_height{0.0F};
  float scale{1.0F};
  std::uint8_t magic{0};
};

// An arrow from an enchanted bow carries its magic in flight: motes of that
// colour stream behind the head, a small light goes with it, and a fire
// arrow burns at the point.
void draw_arrow_magic(FrameSubmitter* renderer,
                      const ArrowFlight& flight,
                      const QVector3D& color);

} // namespace Render::GL
