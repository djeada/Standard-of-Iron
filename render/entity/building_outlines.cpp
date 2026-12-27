#include "render/entity/building_outlines.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "render/entity/building_decay.h"

namespace Render::GL::Outline {
namespace {

constexpr int k_arch_pieces = 14;
constexpr int k_throat_pieces = 7;
constexpr float k_batter = 0.045F;

void append(BuildingOutline& outline, const BuildingOutline& more) {
  outline.insert(outline.end(), more.begin(), more.end());
}

// The way over an opening from the foot of its left jamb to the foot of its right one,
// grown by `by` all round.
auto over(const Opening& opening, float foot, float by, Head head) -> BuildingOutline {
  const float from = opening.from - by;
  const float to = opening.to + by;
  const float top = opening.top + by;
  if (head == Head::Battered) {
    const float lean =
        std::min(k_batter * (opening.top - foot), 0.18F * (opening.to - opening.from));
    return {{from, foot}, {from + lean, top}, {to - lean, top}, {to, foot}};
  }
  const float radius = (to - from) * 0.5F;
  const float rise = std::min(radius, (top - foot) * 0.75F);
  BuildingOutline way{{from, foot}};
  append(way,
         arc({from + radius, top - rise}, {radius, rise}, 180.0F, 0.0F, k_arch_pieces));
  way.push_back({to, foot});
  return way;
}

} // namespace

auto arc(const QVector2D& center,
         const QVector2D& radii,
         float from_degrees,
         float to_degrees,
         int pieces) -> BuildingOutline {
  BuildingOutline points;
  points.reserve(static_cast<std::size_t>(pieces) + 1U);
  for (int i = 0; i <= pieces; ++i) {
    const float share = static_cast<float>(i) / static_cast<float>(pieces);
    const float angle = (from_degrees + ((to_degrees - from_degrees) * share)) *
                        std::numbers::pi_v<float> / 180.0F;
    points.push_back(
        center + QVector2D(radii.x() * std::cos(angle), radii.y() * std::sin(angle)));
  }
  return points;
}

auto wall(float from,
          float to,
          float foot,
          float top,
          std::span<const Opening> openings,
          Head head) -> BuildingOutline {
  BuildingOutline outline{{from, top}, {from, foot}};
  for (const Opening& opening : openings) {
    append(outline, over(opening, foot, 0.0F, head));
  }
  outline.push_back({to, foot});
  outline.push_back({to, top});
  return outline;
}

auto broken_off(BuildingOutline wall, const Break& at) -> BuildingOutline {
  const QVector2D corner = wall.back();
  wall.pop_back();
  const float length = corner.x() - at.from;
  const int pieces = std::max(2, static_cast<int>(std::lround(length / at.stone)));
  const float width = length / static_cast<float>(pieces);
  for (int i = 0; i < pieces; ++i) {
    // Whole stones are left standing, with a sloping break from one to the next.
    const float height = at.low + ((at.high - at.low) * decay_hash(at.seed + i));
    const float right = corner.x() - (width * static_cast<float>(i));
    wall.push_back({right - (i == 0 ? 0.0F : width * 0.18F), height});
    wall.push_back({right - (width * 0.86F), height});
  }
  wall.push_back({at.from, corner.y()});
  return wall;
}

auto leaf(const Opening& opening, float foot, Head head) -> BuildingOutline {
  return over(opening, foot, 0.0F, head);
}

auto surround(const Opening& opening,
              float foot,
              float width,
              Head head) -> BuildingOutline {
  BuildingOutline outline = over(opening, foot, width, head);
  BuildingOutline inner = over(opening, foot, 0.0F, head);
  outline.insert(outline.end(), inner.rbegin(), inner.rend());
  return outline;
}

auto cavetto(const Moulding& m) -> BuildingOutline {
  const float roll = m.height * 0.11F;
  const float fillet = m.height * 0.22F;
  const float top = m.foot + m.height;
  const float throat_foot = m.foot + (roll * 2.0F);
  const float throat_top = top - fillet;
  const float lip = m.face + (m.out * m.flare);
  BuildingOutline outline{{m.face - (m.out * m.depth), top},
                          {m.face - (m.out * m.depth), m.foot},
                          {m.face, m.foot}};
  append(outline, arc({m.face, m.foot + roll}, {m.out * roll, roll}, -60.0F, 60.0F, 5));
  // The hollow bends away from the wall like a quarter of a hoop.
  append(outline,
         arc({lip, throat_foot},
             {-m.out * m.flare * 0.96F, throat_top - throat_foot},
             8.0F,
             90.0F,
             k_throat_pieces));
  outline.push_back({lip + (m.out * m.flare * 0.10F), throat_top});
  outline.push_back({lip + (m.out * m.flare * 0.10F), top});
  return outline;
}

auto cyma(const Moulding& m) -> BuildingOutline {
  const auto at = [&](float out, float up) {
    return QVector2D(m.face + (m.out * m.flare * out), m.foot + (m.height * up));
  };
  BuildingOutline outline{{m.face - (m.out * m.depth), m.foot + m.height},
                          {m.face - (m.out * m.depth), m.foot},
                          at(0.0F, 0.0F),
                          at(0.18F, 0.0F),
                          at(0.18F, 0.12F)};
  // An egg-shaped swelling carries the drip, and a hollow goes on over it.
  append(outline,
         arc(at(0.18F, 0.40F),
             {m.out * m.flare * 0.34F, m.height * 0.26F},
             -80.0F,
             10.0F,
             5));
  outline.push_back(at(0.76F, 0.46F));
  outline.push_back(at(0.76F, 0.62F));
  append(outline,
         arc(at(1.0F, 0.62F),
             {-m.out * m.flare * 0.22F, m.height * 0.24F},
             10.0F,
             90.0F,
             5));
  outline.push_back(at(1.06F, 0.88F));
  outline.push_back(at(1.06F, 1.0F));
  return outline;
}

auto corbel(float wall, float reach, float foot, float top) -> BuildingOutline {
  const float nose = (top - foot) * 0.24F;
  BuildingOutline outline{{wall, top}, {wall, foot}};
  append(
      outline,
      arc({wall + reach, foot}, {-reach * 0.94F, top - nose - foot}, 0.0F, 90.0F, 9));
  outline.push_back({wall + reach, top});
  return outline;
}

auto heap(const QVector2D& foot, float half, float height) -> BuildingOutline {
  return arc(foot, {half, height}, 0.0F, 180.0F, 14);
}

} // namespace Render::GL::Outline
