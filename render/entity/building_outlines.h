#pragma once

#include <QVector2D>

#include <limits>
#include <span>

#include "render/entity/building_extrusion.h"

// The sections builders of both nations work from. Every one is in metres, with its
// second coordinate up.
namespace Render::GL::Outline {

// Part of an ellipse round `center`, counted in degrees from its right to the left.
[[nodiscard]] auto arc(const QVector2D& center,
                       const QVector2D& radii,
                       float from_degrees,
                       float to_degrees,
                       int pieces) -> BuildingOutline;

enum class Head {
  // A round arch, as Rome builds them.
  Arch,
  // Leaning jambs under a straight lintel, as Carthage learned it from Egypt.
  Battered
};

// A way through a wall, open down to its foot.
struct Opening {
  float from{0.0F};
  float to{0.0F};
  float top{0.0F};
};

// A wall from one end to the other with openings in it, in order from left to right.
[[nodiscard]] auto wall(float from,
                        float to,
                        float foot,
                        float top,
                        std::span<const Opening> openings,
                        Head head) -> BuildingOutline;

// Where the upper edge of a damaged wall has broken off: from here to its right end it
// stands no lower than `low` and no higher than `high`. `stone` is the length of one.
struct Break {
  float from{std::numeric_limits<float>::max()};
  float low{0.0F};
  float high{0.0F};
  int seed{0};
  float stone{0.17F};
};
[[nodiscard]] auto broken_off(BuildingOutline wall, const Break& at) -> BuildingOutline;

// One opening by itself, to fill it with a door or with the dark behind it.
[[nodiscard]] auto
leaf(const Opening& opening, float foot, Head head) -> BuildingOutline;

// An optional lip covers the cut edge of the opening inside the jamb.
[[nodiscard]] auto surround(const Opening& opening,
                            float foot,
                            float width,
                            Head head,
                            float lip = 0.0F) -> BuildingOutline;

// A moulding on a wall that ends at `face` and looks towards `out` (1 or -1): it stands
// on `foot`, reaches `depth` into the wall and `flare` out of it.
struct Moulding {
  float face{0.0F};
  float out{1.0F};
  float foot{0.0F};
  float height{0.1F};
  float flare{0.05F};
  float depth{0.04F};
};
// A roll, a hollow throat and a flat fillet: the crown of every Punic wall.
[[nodiscard]] auto cavetto(const Moulding& moulding) -> BuildingOutline;
// A fillet, a swelling and a hollow, and the drip over them: the crown of a Roman one.
[[nodiscard]] auto cyma(const Moulding& moulding) -> BuildingOutline;

// A bracket that springs from a wall at `foot` and carries what lies on `top`.
[[nodiscard]] auto
corbel(float wall, float reach, float foot, float top) -> BuildingOutline;

// A shallow dome or a heap: the half of an ellipse over its foot.
[[nodiscard]] auto
heap(const QVector2D& foot, float half, float height) -> BuildingOutline;

} // namespace Render::GL::Outline
