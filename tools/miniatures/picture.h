#pragma once

#include <QImage>
#include <QPoint>

namespace Miniatures {

// Everything below the feet that a picture keeps: the front of the shadow, and boots
// that stand out over the edge of the wall.
inline constexpr int k_below_feet = 24;

// The same instant drawn twice, larger than it will be shown: before a dark board and
// before a light one. What looks the same in both is the figure.
struct Shot {
  QImage on_dark;
  QImage on_light;
  // How many drawn pixels make one pixel of the picture.
  int samples{1};
  // Where the feet stand, in pixels of the picture.
  QPoint feet;
};

// Two pictures with the same outline: the painted miniature, and the bare plaster it
// was before the painter came. The feet stand in the middle, k_below_feet over the
// lower edge.
struct Pair {
  QImage painted;
  QImage bare;
};

[[nodiscard]] auto is_figure(QRgb on_dark, QRgb on_light) -> bool;

// How many pieces can be struck off a thing before next to nothing is left of it.
inline constexpr int k_most_broken = 4;

// With `broken`, that many pieces have been struck off and lie beside it.
[[nodiscard]] auto finish_pair(const Shot& shot, int broken = 0) -> Pair;

// The thing alone, without a shadow and without room around it: a sign beside a price.
[[nodiscard]] auto finish_sign(const Shot& shot) -> QImage;

} // namespace Miniatures
