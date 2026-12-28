#include <algorithm>
#include <cmath>
#include <numbers>

#include "sculpt.h"

namespace Render::GL::IronDragon {
namespace {
constexpr float k_pi = std::numbers::pi_v<float>;

auto smooth(float t) -> float {
  float const x = std::clamp(t, 0.F, 1.F);
  return x * x * (3.F - 2.F * x);
}

// A finger is one bend through its middle joint.
struct Strut {
  std::size_t wing;
  std::size_t finger;

  [[nodiscard]] auto at(float t) const -> V {
    auto const& w = k_wings[wing];
    auto const& f = w.fingers[finger];
    return w.wrist * (2 * (t - .5F) * (t - 1)) + f.middle * (4 * t * (1 - t)) +
           f.tip * (2 * t * (t - .5F));
  }
  [[nodiscard]] auto pull(float t) const -> Pull {
    Pull pull;
    float const outer = smooth((t - .38F) / .24F);
    pull.add(finger_bone(wing, finger, false), 1.F - outer);
    pull.add(finger_bone(wing, finger, true), outer);
    return pull;
  }
};

// The rags of the trailing edge: how much of the way out the skin still reaches.
auto tatter(float v, unsigned panel) -> float {
  float const arch = .20F * std::pow(std::max(std::sin(v * k_pi), 0.F), .75F);
  float const seed = static_cast<float>(panel) * 3.7F;
  auto const saw = [&](float count, float phase) {
    float const at = v * count + phase + seed;
    float const f = at - std::floor(at);
    return f < .72F ? f / .72F : (1.F - f) / .28F;
  };
  float const inside = std::min({1.F, v * 9.F, (1.F - v) * 9.F});
  return 1.F - arch -
         inside * (.085F * saw(3.F, .2F) + .045F * saw(7.F, .55F) +
                   .10F * std::pow(saw(2.F, .8F), 6.F));
}

constexpr int k_rows = 14;
constexpr int k_columns = 28;

struct Cloth {
  V at;
  Pull pull;
};

void add_membrane(Sculpt& out,
                  unsigned panel,
                  const std::function<Cloth(float, float)>& cloth) {
  int const rows = out.fewer(k_rows, 4);
  int const columns = out.fewer(k_columns, 8);
  out.sheet(rows, columns, [&](int row, int column) {
    float const v = static_cast<float>(column) / static_cast<float>(columns);
    float const u =
        static_cast<float>(row) / static_cast<float>(rows) * tatter(v, panel);
    Cloth const c = cloth(u, v);
    auto vertex = corner(c.at, {}, v, u, Role::Membrane);
    c.pull.apply(vertex);
    return vertex;
  });
}

// Between two fingers.
void add_fan(Sculpt& out, std::size_t wing, std::size_t finger) {
  Strut const front{wing, finger};
  Strut const back{wing, finger + 1};
  add_membrane(out, static_cast<unsigned>(finger), [=](float u, float v) {
    Cloth c;
    c.at = front.at(u) * (1 - v) + back.at(u) * v;
    c.at += V{0, .11F * std::sin(v * k_pi) * std::sin(u * k_pi * .8F), 0};
    c.pull.add(front.pull(u), 1 - v);
    c.pull.add(back.pull(u), v);
    return c;
  });
}

// Between the arm, the last finger and the flank. Its upper edge runs from the wrist by
// way of the elbow to the shoulder.
void add_apron(Sculpt& out, std::size_t wing) {
  auto const& w = k_wings[wing];
  float const s = k_sides[wing];
  Strut const last{wing, k_finger_count - 1};
  V const armpit{s * .16F, .15F, .06F};
  V const rump{s * .085F, .07F, -.98F};
  add_membrane(out, k_finger_count, [=](float u, float v) {
    // The strut runs on past the wrist, the flank straight back.
    V const outer = last.at(u);
    V const inner = armpit + (rump - armpit) * u;
    V const upper = v < .5F ? w.wrist + (w.elbow - w.wrist) * (v * 2)
                            : w.elbow + (armpit - w.elbow) * (v * 2 - 1);
    V const straight = w.wrist * (1 - v) + armpit * v;
    float const hold = std::pow(1 - u, 1.7F);
    Cloth c;
    c.at = outer * (1 - v) + inner * v + (upper - straight) * (1 - u);
    c.at += V{0, .09F * std::sin(v * k_pi) * std::sin(u * k_pi * .85F), 0};
    float const elbow = smooth((v - .38F) / .24F);
    float const root = smooth((v - .80F) / .20F);
    c.pull.add(wing_bone(wing, WingBone::Forearm), hold * (1 - elbow));
    c.pull.add(wing_bone(wing, WingBone::Arm), hold * elbow * (1 - root));
    c.pull.add(Bone::Chest, hold * root);
    c.pull.add(last.pull(u), (1 - hold) * (1 - v));
    float const hips = smooth((k_loin.z() + .12F - inner.z()) / .24F);
    c.pull.add(Bone::Chest, (1 - hold) * v * (1 - hips));
    c.pull.add(Bone::Hips, (1 - hold) * v * hips);
    return c;
  });
}

// The narrow fold in front of the arm, from the shoulder to the wrist.
void add_apron_front(Sculpt& out, std::size_t wing) {
  auto const& w = k_wings[wing];
  float const s = k_sides[wing];
  V const root{s * .17F, .20F, .33F};
  int const across = out.fewer(5, 2);
  int const along = out.fewer(18, 6);
  out.sheet(across, along, [&](int row, int column) {
    float const v = static_cast<float>(column) / static_cast<float>(along);
    float const u = static_cast<float>(row) / static_cast<float>(across);
    V const arm = v < .5F ? w.shoulder + (w.elbow - w.shoulder) * (v * 2)
                          : w.elbow + (w.wrist - w.elbow) * (v * 2 - 1);
    V const edge = root + (w.wrist - root) * v - V{0, 0, .13F * std::sin(v * k_pi)};
    float const forearm = smooth((v - .38F) / .24F);
    auto vertex = corner(arm + (edge - arm) * u, {}, v, .30F * u, Role::Membrane);
    Pull pull;
    pull.add(wing_bone(wing, WingBone::Forearm), forearm * (1 - u) + v * u);
    pull.add(wing_bone(wing, WingBone::Arm),
             (1 - forearm) * (1 - u) + (1 - v) * u * .6F);
    pull.add(Bone::Chest, (1 - v) * u * .4F);
    pull.apply(vertex);
    return vertex;
  });
}

void add_finger(Sculpt& out, std::size_t wing, std::size_t finger) {
  Strut const strut{wing, finger};
  float const s = k_sides[wing];
  float const stout = finger == 0 ? 1.25F : 1.F;
  out.stem({.path = [=](float t) { return strut.at(t); },
            .radius =
                [=](float t) {
                  float const knuckle =
                      .013F * std::exp(-500.F * (t - .5F) * (t - .5F));
                  return stout * (.034F - .024F * t + knuckle);
                },
            .pull = [=](float t) { return strut.pull(t); },
            .role = Role::Body,
            .steps = 26,
            .sides = 9,
            .tone = .9F});
  // It ends in a hook.
  V const tip = strut.at(1.F);
  V const along = (tip - strut.at(.93F)).normalized();
  out.spike(finger_bone(wing, finger, true),
            Role::Horn,
            tip - along * .03F,
            tip + along * .13F,
            tip + along * .17F + V{s * .01F, -.12F, -.05F},
            .016F * stout);
}
} // namespace

void add_wings(Sculpt& out) {
  for (std::size_t wing = 0; wing < k_wings.size(); ++wing) {
    for (std::size_t finger = 0; finger < k_finger_count; ++finger) {
      add_finger(out, wing, finger);
      if (finger + 1 < k_finger_count) {
        add_fan(out, wing, finger);
      }
    }
    add_apron(out, wing);
    add_apron_front(out, wing);
  }
}

} // namespace Render::GL::IronDragon
