#pragma once

#include <QVector3D>

#include <array>
#include <vector>

#include "render/geom/sculpt/field.h"

// Hair and beards of carved heads, made of separate locks as a mason cuts them. They
// share the frame of face() in anatomy.h and lie on the head that function makes.
namespace Render::GL::Sculpt {

class Hair {
public:
  // A lock leaves the head at `root`, passes `middle` and ends in a point at `tip`.
  void lock(const QVector3D& root,
            const QVector3D& middle,
            const QVector3D& tip,
            float thick);

  // A curl wound up like a snail shell, seen from `outward`.
  void curl(const QVector3D& at, const QVector3D& outward, float radius);

  // All of them, run together just enough to be one piece of stone.
  [[nodiscard]] auto distance(const QVector3D& q) const -> float;

private:
  static constexpr std::size_t k_points = 6;
  struct Strand {
    Path<k_points> path;
    std::array<float, k_points> radius;
    QVector3D middle;
    float reach;
  };
  struct Whorl {
    QVector3D at;
    QVector3D axis;
    float radius;
  };
  // Spots further out than the head's own size only need to know roughly.
  static constexpr float k_head_reach = 0.260F;

  std::vector<Strand> m_strands;
  std::vector<Whorl> m_whorls;
};

// Short hair combed forward from the crown, and the close beard that went with it:
// how a Roman wore both until the barbers won, two generations after Hannibal.
[[nodiscard]] auto cropped_hair() -> Field;
[[nodiscard]] auto cropped_beard() -> Field;

// The curls of a god or a hero, and a beard to match.
[[nodiscard]] auto curled_hair() -> Field;
[[nodiscard]] auto curled_beard() -> Field;
[[nodiscard]] auto long_beard() -> Field;

// Hair that stands off the head like flames, and a beard in two points.
[[nodiscard]] auto wild_hair() -> Field;
[[nodiscard]] auto wild_beard() -> Field;

// Parted over the brow and drawn back in waves to a knot.
[[nodiscard]] auto parted_hair() -> Field;

} // namespace Render::GL::Sculpt
