#include <algorithm>
#include <cmath>

#include "sculpt.h"

namespace Render::GL::IronDragon {
namespace {
using Creature::Flesh;

constexpr float k_bone = .98F;
// Everything below is given for a skull of size one.
constexpr float k_size = 1.36F;

// Pieces of the skull, measured from where it sits on the neck.
class Head {
public:
  auto piece(Bone bone, V a, V b, float from, float to, float tone = k_bone) -> Flesh& {
    Flesh flesh;
    flesh.a = k_nape + k_size * a;
    flesh.b = k_nape + k_size * b;
    flesh.radius_a = k_size * from;
    flesh.radius_b = k_size * to;
    flesh.bone = bone;
    flesh.blend = .022F;
    flesh.tone = tone;
    m_flesh.push_back(flesh);
    return m_flesh.back();
  }
  void both(Bone bone, V a, V b, float from, float to, float tone = k_bone) {
    for (float const s : k_sides) {
      piece(bone, {s * a.x(), a.y(), a.z()}, {s * b.x(), b.y(), b.z()}, from, to, tone);
    }
  }
  void hollow(V a, V b, float from, float to) {
    for (float const s : k_sides) {
      auto& hole = piece(
          Bone::Skull, {s * a.x(), a.y(), a.z()}, {s * b.x(), b.y(), b.z()}, from, to);
      hole.carve = true;
      hole.blend = .010F;
    }
  }
  void grow(Sculpt& out) {
    out.grow({.name = "iron_dragon_skull",
              .flesh = m_flesh,
              .cell = .0145F,
              .weight_softness = .004F});
    m_flesh.clear();
  }

private:
  std::vector<Flesh> m_flesh;
};

// The line the upper teeth stand on, from the corner of the mouth to the nose.
auto gum(float t) -> V {
  return {.098F - .052F * std::pow(t, 1.6F),
          -.048F - .012F * std::sin(t * 3.1F),
          .24F + .47F * t};
}
// And the lower ones, on the jaw.
auto lower_gum(float t) -> V {
  return {.088F - .050F * std::pow(t, 1.5F), -.128F + .008F * t, .24F + .45F * t};
}

void add_bone(Head& head) {
  constexpr Bone skull = Bone::Skull;
  constexpr Bone jaw = Bone::Jaw;
  // Brain case, and a long snout that drops towards the nose.
  head.piece(skull, {0, .045F, .02F}, {0, .060F, .20F}, .092F, .098F).squash = {
      1.12F, .86F, 1};
  head.piece(skull, {0, .036F, .24F}, {0, -.006F, .60F}, .086F, .054F).squash = {
      1.F, .80F, 1};
  head.piece(skull, {0, -.004F, .60F}, {0, -.014F, .70F}, .056F, .047F);
  head.piece(skull, {0, .110F, .20F}, {0, .048F, .60F}, .022F, .017F);
  // Brows that overhang the eyes, cheekbones that flare behind them.
  head.both(skull, {.050F, .078F, .42F}, {.108F, .118F, .20F}, .017F, .030F);
  head.both(skull, {.108F, .118F, .20F}, {.128F, .104F, .06F}, .030F, .024F);
  head.both(skull, {.080F, -.030F, .40F}, {.128F, -.032F, .20F}, .022F, .026F);
  head.both(skull, {.128F, -.032F, .20F}, {.128F, .010F, .02F}, .026F, .033F);
  head.both(skull, {.128F, .010F, .02F}, {.112F, .090F, .02F}, .030F, .028F);
  // The rim the teeth stand in.
  for (int i = 0; i < 6; ++i) {
    V const a = gum(static_cast<float>(i) / 6.F);
    V const b = gum(static_cast<float>(i + 1) / 6.F);
    head.both(skull, a, b, .020F, .020F);
  }
  // A frill of bone at the back.
  head.both(skull, {.09F, .07F, .02F}, {.150F, .110F, -.12F}, .032F, .010F);
  head.both(skull, {.10F, .00F, .02F}, {.155F, .000F, -.10F}, .026F, .008F);
  head.piece(skull, {0, .10F, .04F}, {0, .135F, -.10F}, .032F, .010F);

  head.hollow({.108F, .052F, .245F}, {.150F, .060F, .255F}, .044F, .058F);
  head.hollow({.118F, .046F, .115F}, {.160F, .046F, .115F}, .030F, .042F);
  head.hollow({.072F, .010F, .400F}, {.115F, .014F, .450F}, .020F, .032F);
  head.hollow({.030F, .028F, .665F}, {.062F, .046F, .700F}, .012F, .021F);
  // The roof of the mouth.
  head.piece(skull, {0, -.105F, .20F}, {0, -.085F, .62F}, .066F, .030F, 0.F).carve =
      true;

  // Two branches that meet in the chin, with dried skin between them.
  constexpr V k_hinge{.112F, -.085F, .045F};
  head.both(jaw, k_hinge, {.106F, -.135F, .20F}, .034F, .032F);
  head.both(jaw, {.116F, -.045F, .10F}, {.110F, -.115F, .16F}, .018F, .026F);
  for (int i = 0; i < 5; ++i) {
    V const a = lower_gum(static_cast<float>(i) / 5.F);
    V const b = lower_gum(static_cast<float>(i + 1) / 5.F);
    head.both(jaw, a - V{0, .014F, 0}, b - V{0, .014F, 0}, .026F, .023F);
  }
  head.piece(jaw, {0, -.142F, .685F}, {0, -.172F, .64F}, .034F, .024F);
  head.piece(jaw, {0, -.150F, .16F}, {0, -.146F, .62F}, .034F, .020F, 0.F).squash = {
      1.6F, .5F, 1};
}

void add_teeth(Sculpt& out) {
  // Uneven, with fangs near the nose and in the middle of the row.
  constexpr int k_upper = 10;
  constexpr int k_lower = 9;
  auto const length = [](int i, float t) {
    float const fang = std::max(std::exp(-90.F * (t - .90F) * (t - .90F)),
                                .72F * std::exp(-60.F * (t - .45F) * (t - .45F)));
    return .034F + .062F * fang + .010F * static_cast<float>((i * 7) % 3);
  };
  for (float const s : k_sides) {
    for (int i = 0; i < k_upper; ++i) {
      float const t = .03F + .95F * static_cast<float>(i) / (k_upper - 1);
      V const g = gum(t);
      V const root = k_nape + k_size * V{s * g.x(), g.y(), g.z()};
      float const tall = length(i, t);
      out.spike(Bone::Skull,
                Role::Tooth,
                root,
                root + k_size * V{s * .010F, -tall * .75F, .010F},
                root + k_size * V{s * .001F, -tall - .016F, -.012F},
                k_size * (.010F + tall * .10F),
                6);
    }
    for (int i = 0; i < k_lower; ++i) {
      float const t = .07F + .93F * static_cast<float>(i) / (k_lower - 1);
      V const g = lower_gum(t);
      V const root = k_nape + k_size * V{s * g.x(), g.y(), g.z()};
      float const tall = length(i + 1, t * .96F) * .86F;
      out.spike(Bone::Jaw,
                Role::Tooth,
                root,
                root + k_size * V{s * .010F, tall * .75F, .008F},
                root + k_size * V{s * .002F, tall + .016F, -.010F},
                k_size * (.009F + tall * .10F),
                6);
    }
  }
}

// Swept back and up, ringed like those of a goat.
void add_horn(Sculpt& out, V root, V bow, V tip, float radius, int rings) {
  Pull pull;
  pull.add(Bone::Skull, 1.F);
  out.stem({.path =
                [=](float t) {
                  return k_nape + k_size * (root * ((1 - t) * (1 - t)) +
                                            bow * (2 * t * (1 - t)) + tip * (t * t));
                },
            .radius =
                [=](float t) {
                  float const ring =
                      1.F + .09F * (1.F - t) *
                                std::sin(t * static_cast<float>(rings) * 6.2832F);
                  return k_size * radius * ring * (1.F - std::pow(t, 1.5F)) + .002F;
                },
            .pull = [=](float) { return pull; },
            .role = Role::Horn,
            .steps = rings * 4,
            .sides = 10});
}
} // namespace

void add_skull(Sculpt& out) {
  Head head;
  add_bone(head);
  head.grow(out);
  add_teeth(out);
  for (float const s : k_sides) {
    add_horn(out,
             {s * .072F, .105F, .06F},
             {s * .20F, .235F, -.16F},
             {s * .175F, .40F, -.50F},
             .043F,
             8);
    add_horn(out,
             {s * .118F, .055F, .00F},
             {s * .235F, .035F, -.10F},
             {s * .250F, .105F, -.31F},
             .029F,
             5);
    auto const thorn = [&](Bone bone, V root, V bow, V tip, float radius) {
      auto const at = [s](V v) {
        return k_nape + k_size * V{s * v.x(), v.y(), v.z()};
      };
      out.spike(bone, Role::Horn, at(root), at(bow), at(tip), k_size * radius);
    };
    thorn(Bone::Skull,
          {.105F, .125F, .17F},
          {.135F, .165F, .12F},
          {.140F, .185F, .03F},
          .018F);
    thorn(Bone::Skull,
          {.070F, .100F, .33F},
          {.082F, .130F, .30F},
          {.082F, .142F, .24F},
          .012F);
    thorn(Bone::Jaw,
          {.108F, -.125F, .10F},
          {.150F, -.150F, .03F},
          {.150F, -.145F, -.06F},
          .018F);
    thorn(Bone::Jaw,
          {.085F, -.150F, .30F},
          {.105F, -.185F, .25F},
          {.102F, -.195F, .18F},
          .013F);
    out.bead(Bone::Skull,
             Role::Eye,
             k_nape + k_size * V{s * .092F, .054F, .252F},
             k_size * .027F);
  }
  for (int i = 0; i < 4; ++i) {
    float const z = .56F - .10F * static_cast<float>(i);
    float const y = .058F + .017F * static_cast<float>(i);
    out.spike(Bone::Skull,
              Role::Horn,
              k_nape + k_size * V{0, y, z},
              k_nape + k_size * V{0, y + .040F + .008F * i, z - .010F},
              k_nape + k_size * V{0, y + .052F + .012F * i, z - .055F},
              k_size * .012F);
  }
  // A beard of thorns below the chin.
  out.spike(Bone::Jaw,
            Role::Horn,
            k_nape + k_size * V{0, -.165F, .65F},
            k_nape + k_size * V{0, -.225F, .63F},
            k_nape + k_size * V{0, -.255F, .54F},
            k_size * .017F);
}

} // namespace Render::GL::IronDragon
