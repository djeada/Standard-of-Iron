#include <array>
#include <cmath>
#include <numbers>

#include "anatomy.h"

namespace Render::GL::IronDragon {
namespace {

// One panel between two fingers. The fold axes run along the two straight
// edges. Keep these exactly on the bones at both resolutions, even at full
// camber. The long free edge is scalloped and split by old tears.
struct Sail {
  V wrist;
  V a;
  V b;
  int index;

  // Length of the surviving hide along each ray. Keep the same outline at
  // both distances, including the long rents and the bare ends of the fingers.
  static constexpr std::array<std::array<float, 13>, 4> hem{{
      {1, .84F, .78F, .83F, .66F, .73F, .72F, .49F, .76F, .79F, .74F, .88F, 1},
      {1, .87F, .81F, .55F, .73F, .68F, .77F, .72F, .65F, .81F, .88F, .86F, 1},
      {1, .91F, .77F, .84F, .78F, .65F, .46F, .70F, .80F, .76F, .89F, .85F, 1},
      {1, .89F, .85F, .79F, .83F, .73F, .78F, .80F, .59F, .83F, .85F, .92F, 1},
  }};

  auto point(int column, float v) const -> V {
    float const u = float(column) / (hem.front().size() - 1);
    float const arc = 4.F * u * (1.F - u);
    // Concentrate the damage at the free edge so that the wrist stays taut.
    float const reach = hem[index][column];
    float const depth = v * (reach + .5F * (1.F - reach) * (1.F - v));
    float const camber =
        (.182F + .021F * index) * arc * std::sin(depth * std::numbers::pi_v<float>);
    return wrist + ((a - wrist) * (1.F - u) + (b - wrist) * u) * depth +
           V{0, camber, 0};
  }

  void stretch(Sculpt& hide, Sculpt& red, Sculpt& edge, bool full) const {
    constexpr int cols = int(hem.front().size()) - 1;
    int const rows = full ? 8 : 2;
    int const rent = index % 2 == 0 ? 3 : 8;
    for (int col = 0; col < cols; ++col) {
      for (int row = 0; row < rows; ++row) {
        float const near_v = float(row) / rows, far_v = float(row + 1) / rows;
        V const p = point(col, near_v), q = point(col + 1, near_v);
        V const r = point(col + 1, far_v), t = point(col, far_v);
        bool const charred = row == rows - 1 || col == 0 || col == cols - 1;
        auto& surface = charred ? edge : (row < 2 + std::abs(col - 6) ? red : hide);
        // Two missing triangles either side of a common edge make a narrow
        // split in the hide. Stagger the splits between panels.
        if (row > 0 && !(row == 5 && col == rent - 1)) {
          surface.sheet(p, q, r);
        }
        if (!(row == 5 && col == rent)) {
          surface.sheet(p, r, t);
        }
      }
    }
    if (!full) {
      return;
    }
    // Tendons follow the same samples as the hide, right up to each tear.
    for (int col : {3, 8}) {
      V prev = wrist;
      for (int j = 1; j <= 5; ++j) {
        V const next = point(col, float(j) / rows);
        edge.taper(prev, next, .017F - .002F * j, .015F - .002F * j, 5);
        prev = next;
      }
    }
  }
};

auto inner_wing(const Wing& w, bool full) -> Joint {
  Joint result;
  Sculpt iron, bone, silk, inlay;
  float const s = w.wrist.x() < 0 ? -1.F : 1.F;
  V const hip{w.shoulder.x(), w.shoulder.y(), -.63F};
  V const scallop{.95F * s, .14F, -.84F};
  V const spur = w.tips[0];
  V const tendon{1.15F * s, .51F, -.23F};
  silk.sheet(w.shoulder, w.elbow, hip);
  silk.sheet(w.elbow, hip, scallop);
  silk.sheet(w.elbow, scallop, tendon);
  silk.sheet(w.elbow, tendon, w.wrist);
  silk.sheet(w.wrist, tendon, spur);
  V const notch{1.20F * s, .30F, -.70F};
  V const shred{1.31F * s, .31F, -1.14F};
  silk.sheet(tendon, scallop, notch);
  silk.sheet(tendon, notch, shred);
  silk.sheet(tendon, shred, spur);
  iron.taper(w.shoulder, w.elbow, .17F, .101F, full ? 10 : 6);
  iron.bead(w.elbow, {.113F, .12F, .123F}, full ? 10 : 6, full ? 6 : 3);
  bone.taper(w.elbow, w.wrist, .095F, .065F, full ? 8 : 5);
  bone.curve(w.elbow,
             w.elbow + V{.17F * s, .06F, -.25F},
             w.elbow + V{.30F * s, .20F, -.51F},
             .085F,
             .004F,
             full ? 4 : 2);
  iron.bead(w.wrist, {.154F, .125F, .151F}, full ? 10 : 6, full ? 6 : 3);
  bone.curve(w.wrist,
             w.wrist + V{-.17F * s, .31F, .16F},
             w.wrist + V{-.244F * s, .119F, .443F},
             .099F,
             .003F,
             full ? 7 : 3);
  if (full) {
    bone.curve(w.elbow, w.elbow + V{.16F * s, .12F, .60F}, w.wrist, .058F, .028F);
    for (int i = 1; i <= 3; ++i) {
      auto const at = [&](float t) {
        return w.elbow + (w.wrist - w.elbow) * t;
      };
      float const u = .22F * i;
      inlay.taper(at(u), at(u + .035F), .107F - .026F * u, .106F - .026F * u);
      V const anchor = at(u + .032F);
      iron.taper(anchor, anchor + V{-.125F * s, .197F, .048F}, .065F);
    }
    for (float t : {.33F, .67F}) {
      V const p = w.shoulder + (w.elbow - w.shoulder) * t;
      bone.curve(p, p + V{.052F * s, .18F, -.12F}, p + V{.08F * s, .20F, -.32F}, .076F);
    }
    inlay.bead(w.wrist + V{0, .10F, .012F}, {.102F, .059F, .105F});
    silk.taper(w.elbow, scallop, .063F, .012F);
  }
  silk.attach(result, k_membrane, k_material_leather);
  iron.attach(result, k_patina);
  bone.attach(result, k_ivory);
  inlay.attach(result, k_bronze);
  return result;
}
} // namespace

auto wing_skin(const Wing& w, bool full) -> WingSkin {
  WingSkin result;
  result.arm = inner_wing(w, full);
  for (unsigned i = 0; i < result.sails.size(); ++i) {
    Sculpt silk, red, seam, bone;
    Sail const sail{w.wrist, w.tips[i], w.tips[i + 1], int(i)};
    V const ray = sail.b - sail.wrist;
    float const radius = i == 3 ? .094F : .060F;
    bone.taper(w.wrist, sail.b, radius, .012F, full ? 8 : 5);
    V const knuckle = sail.b - ray * .046F;
    bone.curve(knuckle,
               sail.b + ray * .067F + V{0, .077F, 0},
               sail.b + ray * .085F - V{0, .14F, 0},
               .045F,
               .003F,
               full ? 4 : 2,
               5);
    if (i == 0) {
      bone.taper(w.wrist, sail.a, .062F, .008F, 6);
    }
    if (full) {
      for (float f : {.33F, .67F}) {
        float const r = radius * (1.F - f) + .027F;
        bone.taper(
            w.wrist + ray * (f - .02F), w.wrist + ray * (f + .035F), r, r * .71F);
      }
      sail.stretch(silk, red, seam, true);
      seam.attach(result.sails[i], {.116F, .066F, .071F}, k_material_leather);
      red.attach(result.sails[i], k_marrow, k_material_leather);
    } else {
      sail.stretch(silk, silk, silk, false);
    }
    silk.attach(result.sails[i], k_membrane, k_material_leather);
    bone.attach(result.sails[i], k_ivory);
  }
  return result;
}
} // namespace Render::GL::IronDragon
