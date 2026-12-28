#include <algorithm>
#include <cmath>
#include <numbers>

#include "sculpt.h"

namespace Render::GL::IronDragon {
namespace {
using Creature::Flesh;

// Dried flesh is 0 and bare bone is 1. Everything between is skin drawn tight over it.
constexpr float k_sinew = 0.F;
constexpr float k_taut = .35F;
constexpr float k_bone = .98F;

class Carcass {
public:
  auto piece(Bone bone, V a, V b, float from, float to, float tone, float blend = .022F)
      -> Flesh& {
    Flesh flesh;
    flesh.a = a;
    flesh.b = b;
    flesh.radius_a = from;
    flesh.radius_b = to;
    flesh.bone = bone;
    flesh.blend = blend;
    flesh.tone = tone;
    m_flesh.push_back(flesh);
    return m_flesh.back();
  }
  void
  both(Bone bone, V a, V b, float from, float to, float tone, float blend = .022F) {
    for (float const s : k_sides) {
      piece(bone,
            {s * a.x(), a.y(), a.z()},
            {s * b.x(), b.y(), b.z()},
            from,
            to,
            tone,
            blend);
    }
  }
  void grow(Sculpt& out, float cell) {
    out.grow({.name = "iron_dragon",
              .flesh = std::move(m_flesh),
              .cell = cell,
              .weight_softness = .030F});
    m_flesh.clear();
  }

private:
  std::vector<Flesh> m_flesh;
};

auto mix(V a, V b, float t) -> V {
  return a + (b - a) * t;
}

auto trunk(float z) -> Bone {
  return z > k_loin.z() ? Bone::Chest : Bone::Hips;
}

// Where the ribs run: how wide the cage is at some place, and how deep.
struct Cage {
  float width;
  float depth;
  float middle;
};
auto cage(float z) -> Cage {
  float const front = std::clamp((z + .42F) / .86F, 0.F, 1.F);
  float const swell = std::sin(std::pow(front, 1.25F) * 2.30F);
  float const depth = .150F + .215F * swell;
  return {.130F + .165F * swell, depth, .205F - depth};
}

void add_ribs(Carcass& on) {
  constexpr int k_ribs = 9;
  constexpr int k_steps = 7;
  for (int i = 0; i < k_ribs; ++i) {
    float const root = .45F - .094F * static_cast<float>(i);
    bool const floating = i >= k_ribs - 2;
    for (float const s : k_sides) {
      V previous;
      for (int step = 0; step <= k_steps; ++step) {
        float const t = static_cast<float>(step) / k_steps * (floating ? .62F : .94F);
        float const angle = t * std::numbers::pi_v<float>;
        // They lean back on their way down, and the gristle brings them forward again.
        float const z = root - .15F * std::sin(std::min(angle, 2.1F) * .75F) +
                        .10F * std::max(t - .7F, 0.F);
        Cage const c = cage(z);
        V const at{s * c.width * std::pow(std::sin(angle), .82F),
                   c.middle + c.depth * std::cos(angle),
                   z};
        if (step > 0) {
          float const thick = .025F - .007F * std::abs(t - .35F);
          on.piece(trunk(root), previous, at, thick, thick, k_bone, .012F);
        }
        previous = at;
      }
    }
  }
}

void add_trunk(Carcass& on) {
  // What is left inside the cage. The gaps between the ribs open on it.
  for (float z = .28F; z > -.40F; z -= .12F) {
    Cage const a = cage(z);
    Cage const b = cage(z - .12F);
    float const narrow = .80F;
    auto& lining = on.piece(trunk(z),
                            {0, a.middle + .015F, z},
                            {0, b.middle + .015F, z - .12F},
                            a.depth * .84F,
                            b.depth * .84F,
                            k_sinew,
                            .04F);
    lining.squash = {a.width / a.depth * narrow, 1, 1};
  }
  // Skin over the back and the muscles that swing the wings.
  auto& back = on.piece(
      Bone::Chest, {0, .165F, .30F}, {0, .165F, -.16F}, .105F, .08F, k_taut, .05F);
  back.squash = {1.35F, .62F, 1};
  auto& loin = on.piece(
      Bone::Hips, {0, .05F, -.22F}, {0, .05F, -.62F}, .135F, .140F, k_taut, .06F);
  loin.squash = {.95F, 1, 1};
  on.both(Bone::Chest, {.12F, .15F, .20F}, {.25F, .20F, .20F}, .115F, .095F, .2F, .05F);
  on.both(
      Bone::Chest, {.15F, -.12F, .32F}, {.24F, .12F, .22F}, .065F, .080F, .2F, .04F);
  on.both(
      Bone::Chest, {.10F, -.38F, .28F}, {.18F, -.17F, .34F}, .060F, .080F, .2F, .04F);
  // Shoulder blade, breastbone, hips.
  on.both(
      Bone::Chest, {.12F, .245F, .02F}, {.25F, .17F, .25F}, .024F, .038F, k_bone, .02F);
  on.both(Bone::Hips,
          {.05F, .19F, -.42F},
          {.145F, .15F, -.60F},
          .028F,
          .046F,
          k_bone,
          .025F);
  on.both(Bone::Hips,
          {.145F, .15F, -.60F},
          {.075F, .02F, -.86F},
          .046F,
          .024F,
          k_bone,
          .025F);
  on.both(
      Bone::Hips, {.13F, .02F, -.58F}, {.03F, -.12F, -.50F}, .044F, .032F, .85F, .025F);

  // Plates up the breast to the root of the neck, and back along the belly, one laid
  // over the next.
  constexpr float k_front = .28F;
  Cage const breast = cage(k_front);
  for (int i = 0; i < 8; ++i) {
    float const angle = -1.35F + .27F * static_cast<float>(i);
    float const reach = breast.depth * .93F;
    float const y = breast.middle + reach * std::sin(angle);
    float const z = k_front + reach * std::cos(angle);
    float const wide = breast.width * (.80F - .06F * static_cast<float>(i));
    on.both(Bone::Chest,
            {0, y - .035F, z},
            {wide, y + .055F, z - wide * .55F},
            .030F,
            .017F,
            k_bone,
            .010F);
  }
  for (int i = 0; i < 9; ++i) {
    float const z = .26F - .088F * static_cast<float>(i);
    Cage const c = cage(z);
    float const low = c.middle - c.depth - .012F;
    float const wide = .34F * c.width + .040F;
    on.both(trunk(z),
            {0, low, z + .030F},
            {wide, low + .055F, z - .050F},
            .030F,
            .016F,
            k_bone,
            .010F);
  }

  // The spine, from the neck to the tail.
  for (int i = 0; i < 13; ++i) {
    float const z = .43F - .095F * static_cast<float>(i);
    float const y = z > k_loin.z() ? .21F : .21F + (z - k_loin.z()) * .16F;
    float const tall = .115F - .045F * std::abs(z - .12F);
    on.piece(
        trunk(z), {0, y, z + .018F}, {0, y, z - .018F}, .045F, .045F, k_bone, .018F);
    on.piece(trunk(z),
             {0, y + .03F, z},
             {0, y + .03F + tall, z - .065F},
             .021F,
             .007F,
             k_bone,
             .014F);
    on.both(trunk(z),
            {.02F, y, z},
            {.075F, y + .015F, z - .02F},
            .017F,
            .010F,
            k_bone,
            .012F);
  }
}

void add_neck(Carcass& on) {
  for (std::size_t i = 0; i < k_neck_count; ++i) {
    V const from = k_neck[i];
    V const to = i + 1 < k_neck_count ? k_neck[i + 1] : k_nape;
    Bone const bone = Bone::Neck + i;
    V const along = (to - from).normalized();
    V const back = V::crossProduct(along, {1, 0, 0}).normalized(); // the nape side
    float const at = static_cast<float>(i);
    float const thick = .094F - .006F * at;
    on.piece(bone, from, to, thick, thick - .007F, .12F, .03F);
    // The gullet runs free below the bones.
    on.piece(bone,
             from - back * (thick * .95F),
             to - back * (thick * .85F),
             .046F,
             .043F,
             k_sinew,
             .022F);
    for (int band = 0; band < 3; ++band) {
      V const mid = mix(from, to, (static_cast<float>(band) + .5F) / 3.F) -
                    back * (thick * .95F + .024F);
      on.both(bone,
              mid - along * .016F,
              mid + V{.058F, 0, 0} + back * .042F + along * .022F,
              .024F,
              .013F,
              .9F,
              .009F);
    }
    for (int half = 0; half < 2; ++half) {
      V const mid = mix(from, to, .25F + .5F * static_cast<float>(half)) + back * .022F;
      float const big = thick * .86F;
      on.piece(bone,
               mid - along * .030F,
               mid + along * .030F,
               big,
               big * .92F,
               k_bone,
               .014F);
      on.piece(bone,
               mid + back * .045F,
               mid + back * (.185F - .017F * at) - along * .085F,
               .026F,
               .007F,
               k_bone,
               .014F);
      on.both(bone,
              mid - back * .010F + V{big * .7F, 0, 0},
              mid - back * .030F - along * .060F + V{big + .035F, 0, 0},
              .019F,
              .009F,
              k_bone,
              .012F);
    }
  }
}

void add_leg(Carcass& on, std::size_t index) {
  auto const& leg = k_legs[index];
  bool const hind = index >= 2;
  float const size = hind ? 1.F : .74F;
  auto const bone = [index](LegBone part) {
    return leg_bone(index, part);
  };
  Bone const thigh = bone(LegBone::Thigh);
  Bone const shank = bone(LegBone::Shank);
  Bone const foot = bone(LegBone::Foot);
  // Thigh: a bone with withered muscle behind it.
  V const behind{0, 0, -.045F * size};
  auto& haunch = on.piece(thigh,
                          mix(leg.socket, leg.knee, .06F),
                          mix(leg.socket, leg.knee, .62F),
                          .112F * size,
                          .058F * size,
                          .22F,
                          .045F);
  haunch.squash = {.72F, 1, 1.05F};
  on.piece(thigh, leg.socket, leg.knee, .040F * size, .036F * size, k_bone, .02F);
  on.piece(thigh,
           mix(leg.socket, leg.knee, .45F) + behind,
           leg.knee + behind * .5F,
           .046F * size,
           .026F * size,
           k_sinew,
           .02F);
  // Knee cap, shin, and the cord down to the heel.
  on.piece(shank,
           leg.knee + V{0, .012F, .022F} * size,
           leg.knee - V{0, .018F, -.012F} * size,
           .049F * size,
           .042F * size,
           k_bone,
           .016F);
  on.piece(shank, leg.knee, leg.ankle, .035F * size, .029F * size, k_bone, .016F);
  V const calf = mix(leg.knee, leg.ankle, .30F) + V{0, -.030F, 0} * size;
  on.piece(shank, leg.knee, calf, .036F * size, .046F * size, .1F, .026F);
  on.piece(shank, calf, leg.ankle, .046F * size, .017F * size, k_sinew, .016F);
  on.piece(foot,
           leg.ankle + V{0, .010F, -.030F} * size,
           leg.ankle,
           .022F * size,
           .040F * size,
           k_bone,
           .016F);
  on.piece(foot, leg.ankle, leg.toes, .034F * size, .038F * size, .8F, .018F);
}

// Three toes in front and one behind, each with a joint in it and a claw on the end.
void add_toes(Sculpt& out, Carcass& on, std::size_t index) {
  auto const& leg = k_legs[index];
  float const size = index >= 2 ? 1.F : .74F;
  Bone const bone = leg_bone(index, LegBone::Toes);
  for (int i = 0; i < 4; ++i) {
    float const angle =
        i == 3 ? std::numbers::pi_v<float> : .48F * static_cast<float>(i - 1);
    V const way{std::sin(angle), 0, std::cos(angle)};
    float const length = (i == 3 ? .11F : i == 1 ? .19F : .165F) * size;
    V const knuckle = leg.toes + way * (length * .52F) + V{0, .030F, 0} * size;
    V const end = leg.toes + way * length - V{0, .022F, 0} * size;
    on.piece(bone, leg.toes, knuckle, .031F * size, .026F * size, .75F, .014F);
    on.piece(bone, knuckle, end, .026F * size, .019F * size, .85F, .010F);
    out.spike(bone,
              Role::Horn,
              end - way * (.012F * size),
              end + way * (.075F * size) + V{0, .018F * size, 0},
              end + way * (.115F * size) - V{0, .085F * size, 0},
              .021F * size);
  }
}

void add_tail(Sculpt& out, Carcass& on) {
  on.piece(Bone::Hips, {0, .07F, -.50F}, tail_joint(0), .115F, .078F, .2F, .04F);
  for (std::size_t i = 0; i < k_tail_count; ++i) {
    V const from = tail_joint(i);
    V const to = tail_joint(i + 1);
    Bone const bone = Bone::Tail + i;
    float const at = static_cast<float>(i) / static_cast<float>(k_tail_count);
    float const next = static_cast<float>(i + 1) / static_cast<float>(k_tail_count);
    auto const girth = [](float t) {
      return .074F * std::pow(1.F - t, .85F) + .010F;
    };
    on.piece(bone, from, to, girth(at), girth(next), .12F, .025F);
    int const links = i < 6 ? 3 : 2;
    for (int link = 0; link < links; ++link) {
      float const t = (static_cast<float>(link) + .5F) / static_cast<float>(links);
      float const big = girth(at + (next - at) * t);
      V const mid = mix(from, to, t) + V{0, big * .30F, 0};
      on.piece(bone,
               mid + V{0, 0, .032F},
               mid - V{0, 0, .032F},
               big * .86F,
               big * .80F,
               k_bone,
               .012F);
      float const tall = .030F + big * 1.45F;
      on.piece(bone,
               mid + V{0, big * .5F, 0},
               mid + V{0, big * .5F + tall, -tall * .85F},
               .012F + big * .14F,
               .006F,
               k_bone,
               .012F);
      on.both(bone,
              mid + V{big * .5F, -big * .1F, 0},
              mid + V{big * 1.15F + .012F, -big * .1F, -tall * .5F},
              .009F + big * .12F,
              .006F,
              k_bone,
              .010F);
    }
  }
  // A barbed blade at the end.
  Bone const last = Bone::Tail + (k_tail_count - 1);
  V const end = tail_joint(k_tail_count);
  out.spike(last,
            Role::Horn,
            end + V{0, 0, .06F},
            end - V{0, -.02F, .12F},
            end - V{0, .03F, .34F},
            .024F);
  for (float const s : k_sides) {
    for (int i = 0; i < 3; ++i) {
      V const root = end + V{0, 0, .10F - .085F * static_cast<float>(i)};
      float const long_ = .20F - .045F * static_cast<float>(i);
      out.spike(last,
                Role::Horn,
                root,
                root + V{s * long_ * .8F, .01F, -.01F},
                root + V{s * long_, 0, -long_ * .95F},
                .017F);
    }
  }
}

// The arm of a wing as far as the wrist, where the fingers begin.
void add_arm(Sculpt& out, Carcass& on, std::size_t index) {
  auto const& w = k_wings[index];
  float const s = k_sides[index];
  Bone const arm = wing_bone(index, WingBone::Arm);
  Bone const forearm = wing_bone(index, WingBone::Forearm);
  Bone const hand = wing_bone(index, WingBone::Hand);
  V const below{0, -.045F, 0};
  V const behind = V::crossProduct({0, s, 0}, w.wrist - w.elbow).normalized() * .055F;

  on.piece(Bone::Chest, {s * .14F, .18F, .20F}, w.shoulder, .085F, .080F, .15F, .04F);
  on.piece(arm, w.shoulder, mix(w.shoulder, w.elbow, .42F), .078F, .070F, .15F, .04F);
  on.piece(arm, mix(w.shoulder, w.elbow, .42F), w.elbow, .070F, .038F, .15F, .04F);
  on.piece(arm, w.shoulder + V{0, .03F, 0}, w.elbow, .036F, .034F, k_bone, .022F);
  on.piece(arm,
           mix(w.shoulder, w.elbow, .2F) + below,
           w.elbow + below * .4F,
           .040F,
           .020F,
           k_sinew,
           .02F);
  // Two bones with a gap between them, and a cord along the front.
  on.piece(forearm, w.elbow, w.elbow, .056F, .056F, k_bone, .02F);
  on.piece(forearm, w.elbow, w.wrist, .034F, .030F, k_bone, .014F);
  on.piece(
      forearm, w.elbow - behind, w.wrist - behind * .45F, .024F, .019F, k_bone, .012F);
  on.piece(forearm,
           w.elbow + below,
           mix(w.elbow, w.wrist, .5F) + below * .5F,
           .046F,
           .026F,
           .05F,
           .03F);
  on.piece(hand, w.wrist, w.wrist, .058F, .058F, k_bone, .02F);
  // Spur at the elbow, hooks at the wrist.
  out.spike(arm,
            Role::Horn,
            w.elbow,
            w.elbow + V{s * .02F, .05F, -.12F},
            w.elbow + V{s * .07F, .06F, -.25F},
            .028F);
  out.spike(hand,
            Role::Horn,
            w.wrist,
            w.wrist + V{s * .02F, .12F, .17F},
            w.wrist + V{s * .13F, .07F, .33F},
            .036F,
            9);
  out.spike(hand,
            Role::Horn,
            w.wrist + V{s * -.03F, 0, .01F},
            w.wrist + V{s * -.09F, .06F, .11F},
            w.wrist + V{s * -.06F, .01F, .21F},
            .024F);
}
} // namespace

void add_body(Sculpt& out) {
  Carcass on;
  add_trunk(on);
  add_ribs(on);
  add_neck(on);
  for (std::size_t i = 0; i < k_legs.size(); ++i) {
    add_leg(on, i);
    add_toes(out, on, i);
  }
  on.grow(out, .0195F);
  add_tail(out, on);
  on.grow(out, .0175F);
  for (std::size_t i = 0; i < k_wings.size(); ++i) {
    add_arm(out, on, i);
    on.grow(out, .0205F);
  }
}

} // namespace Render::GL::IronDragon
