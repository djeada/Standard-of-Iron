#include <algorithm>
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

  auto point(float u, float v) const -> V {
    float const arc = 4.F * u * (1.F - u);
    float const split =
        std::max(0.F, 1.F - std::abs(u - (index % 2 ? .25F : .75F)) * 9.F);
    float const depth =
        v * (1.F - arc * (.105F + .018F * index) - split * .105F * v * v * v);
    float const camber =
        (.182F + .021F * index) * arc * std::sin(depth * std::numbers::pi_v<float>);
    return wrist + ((a - wrist) * (1.F - u) + (b - wrist) * u) * depth +
           V{0, camber, 0};
  }

  void stretch(Sculpt& hide, Sculpt& red, Sculpt& edge, bool full) const {
    int const cols = full ? 12 : 4;
    int const rows = full ? 9 : 3;
    for (int col = 0; col < cols; ++col) {
      for (int row = 0; row < rows; ++row) {
        // Narrow holes between the stitching and the trailing hem.
        if (full && index < 3 &&
            ((row == 6 && col == 3 + index) || (row == 7 && col == 4 + index))) {
          continue;
        }
        float const lo = float(col) / cols, hi = float(col + 1) / cols;
        float const near_v = float(row) / rows, far_v = float(row + 1) / rows;
        V const p = point(lo, near_v), q = point(hi, near_v);
        V const r = point(hi, far_v), t = point(lo, far_v);
        auto& surface =
            row == rows - 1 || col == 0 ? edge : (row < rows / 2 ? red : hide);
        if (row > 0) {
          surface.sheet(p, q, r);
        }
        surface.sheet(p, r, t);
      }
    }
    if (!full) {
      return;
    }
    // A tendon branches along the underside of each vane.
    for (float side : {.25F, .75F}) {
      V prev = point(side, .13F);
      for (int j = 1; j <= 6; ++j) {
        V const next = point(side, .13F + .084F * j);
        edge.taper(prev, next, .014F - .0015F * j, .0125F - .0015F * j, 5);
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
  silk.sheet(tendon, scallop, spur);
  iron.taper(w.shoulder, w.elbow, .17F, .101F, full ? 10 : 6);
  iron.bead(w.elbow, {.113F, .12F, .123F}, full ? 10 : 6, full ? 6 : 3);
  bone.taper(w.elbow, w.wrist, .095F, .065F);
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
  iron.attach(result, k_grave_iron);
  bone.attach(result, k_bone);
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
    if (full) {
      sail.stretch(silk, red, seam, true);
    }
    V const ray = sail.b - sail.wrist;
    float const radius = i == 3 ? .084F : .048F;
    bone.taper(w.wrist, sail.b, radius, .012F, full ? 8 : 5);
    bone.taper(sail.b - ray * .06F, sail.b + ray * .057F, .033F, .003F, 6);
    if (i == 0) {
      bone.taper(w.wrist, sail.a, .062F, .008F, 6);
    }
    if (full) {
      for (float f : {.33F, .67F}) {
        float const r = radius * (1.F - f) + .027F;
        bone.taper(
            w.wrist + ray * (f - .02F), w.wrist + ray * (f + .035F), r, r * .71F);
      }
      seam.attach(result.sails[i], {.133F, .025F, .056F}, k_material_leather);
      red.attach(result.sails[i], k_marrow, k_material_leather);
    } else {
      // Reuse a single material batch for the distant hide.

      sail.stretch(silk, silk, silk, false);
    }
    silk.attach(result.sails[i], k_membrane, k_material_leather);
    bone.attach(result.sails[i], k_bone);
  }
  return result;
}
} // namespace Render::GL::IronDragon
