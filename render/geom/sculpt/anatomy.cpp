#include "render/geom/sculpt/anatomy.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Render::GL::Sculpt {

namespace {

// Both halves of a face are the same, so only the right one is described.
auto mirrored(const QVector3D& p) -> QVector3D {
  return {p.x(), p.y(), std::abs(p.z())};
}

// Eyeball and lids: a ball that swells wherever the almond between the lids does
// not leave it bare.
auto eye(const QVector3D& q, float soft) -> float {
  constexpr QVector3D k_centre(0.0690F, 0.0005F, 0.0350F);
  float const across = (q.z() - k_centre.z() + 0.0005F) / mix(0.0190F, 0.0200F, soft);
  float const open = std::max(1.0F - (across * across), -1.5F);
  // The outer corner sits a little higher than the inner one.
  float const y = q.y() - (0.06F * (q.z() - k_centre.z()));
  float const above = y - (0.0014F + (mix(0.0064F, 0.0074F, soft) * open));
  float const below = -y - (0.0022F + (mix(0.0050F, 0.0056F, soft) * open));
  float const lids = std::max(0.0052F * ramp(-0.0016F, 0.0030F, above),
                              0.0036F * ramp(-0.0016F, 0.0030F, below));
  return length_of(q - k_centre) - 0.0178F - lids;
}

auto lips(const QVector3D& at, float head, float soft) -> float {
  // A softer mouth is fuller, and not as wide.
  QVector3D const q(at.x(), at.y(), at.z() * mix(1.0F, 1.16F, soft));
  static Path<7> const bow = bend<7>({0.1005F, -0.0604F, 0.0F},
                                     {0.1010F, -0.0572F, 0.0125F},
                                     {0.0845F, -0.0660F, 0.0255F});
  static Path<7> const pout = bend<7>({0.0980F, -0.0740F, 0.0F},
                                      {0.0985F, -0.0766F, 0.0125F},
                                      {0.0845F, -0.0686F, 0.0230F});
  static Path<9> const parting = bend<9>({0.1040F, -0.0668F, 0.0F},
                                         {0.1070F, -0.0656F, 0.0150F},
                                         {0.0850F, -0.0672F, 0.0295F});
  float const full = mix(1.0F, 1.24F, soft);
  head = fuse(head, cord(q, bow, 0.0050F * full, 0.0028F), 0.011F);
  head = fuse(head, cord(q, pout, 0.0070F * full, 0.0030F), 0.011F);
  // Pressed in rather than cut out, so that the corners close without a tear.
  return head + (0.0062F * ramp(0.0062F, 0.0F, cord(q, parting, 0.0F, 0.0F)));
}

} // namespace

auto face(const QVector3D& p, const Countenance& who) -> float {
  QVector3D const q = mirrored(p);
  float const soft = who.soft;

  // Cranium, jaw, cheekbones, muzzle and chin, run together into one oval.
  float head = egg(q, {-0.0100F, 0.0360F, 0.0F}, {0.1060F, 0.1050F, 0.0850F});
  head = fuse(head,
              egg(q,
                  {0.0200F, mix(-0.0480F, -0.0440F, soft), 0.0F},
                  {0.0720F, 0.0780F, mix(0.0700F, 0.0630F, soft)}),
              0.050F);
  head =
      fuse(head,
           ball(q,
                {0.0140F, mix(-0.0620F, -0.0560F, soft), mix(0.0420F, 0.0370F, soft)},
                mix(0.0290F, 0.0240F, soft)),
           0.036F);
  head = fuse(head, ball(q, {0.0480F, -0.0200F, 0.0440F}, 0.0310F), 0.040F);
  head = fuse(
      head, egg(q, {0.0620F, -0.0620F, 0.0F}, {0.0360F, 0.0330F, 0.0400F}), 0.030F);
  if (soft > 0.0F) {
    // Full cheeks, without a hollow under the bone.
    head = fuse(head, ball(q, {0.0500F, -0.0440F, 0.0380F}, 0.0280F * soft), 0.034F);
  }
  head = fuse(head,
              egg(q,
                  {mix(0.0720F, 0.0690F, soft), mix(-0.0990F, -0.0965F, soft), 0.0F},
                  {0.0250F, 0.0210F, mix(0.0310F, 0.0235F, soft)}),
              0.034F);
  if (who.years > 0.0F) {
    float const hollow =
        egg(q, {0.0800F, -0.0500F, 0.0620F}, {0.0180F, 0.0280F, 0.0100F});
    head = cut_away(head, hollow + (0.0040F * (1.0F - who.years)), 0.022F);
    float const fold =
        limb(q, {0.0980F, -0.0390F, 0.0200F}, {0.0850F, -0.0660F, 0.0350F}, 0.0F, 0.0F);
    head += 0.0042F * who.years * ramp(0.0075F, 0.0F, fold);
  }

  // Forehead and nose are one line. The brow throws the shadow that makes a face
  // at a distance.
  head = cut_away(
      head, egg(q, {0.0985F, 0.0000F, 0.0370F}, {0.0265F, 0.0165F, 0.0245F}), 0.015F);
  Path<7> const brow = bend<7>({0.0915F, 0.0215F, 0.0050F},
                               {0.0975F, mix(0.0335F, 0.0375F, soft), 0.0370F},
                               {0.0590F, 0.0170F, 0.0650F});
  head = fuse(head,
              cord(q, brow, mix(0.0066F, 0.0042F, soft), mix(0.0060F, 0.0038F, soft)),
              0.018F);
  head = fuse(head,
              limb(q,
                   {0.0890F, 0.0240F, 0.0F},
                   {mix(0.1065F, 0.1050F, soft), -0.0290F, 0.0F},
                   mix(0.0085F, 0.0074F, soft),
                   mix(0.0112F, 0.0098F, soft)),
              0.017F);
  head = fuse(head,
              egg(q,
                  {0.0960F, -0.0330F, 0.0110F},
                  {0.0110F, 0.0092F, mix(0.0092F, 0.0078F, soft)}),
              0.007F);
  head = cut_away(
      head, egg(q, {0.1010F, -0.0435F, 0.0074F}, {0.0066F, 0.0044F, 0.0036F}), 0.004F);

  head = fuse(head, eye(q, soft), 0.0050F);
  head = lips(q, head, soft);

  float ear = egg(q, {-0.0060F, -0.0060F, 0.0880F}, {0.0190F, 0.0300F, 0.0105F});
  ear = cut_away(
      ear, egg(q, {-0.0020F, -0.0020F, 0.0995F}, {0.0105F, 0.0185F, 0.0075F}), 0.0040F);
  head = fuse(head, ear, 0.007F);
  return fuse(head,
              limb(q,
                   {-0.020F, -0.070F, 0.0F},
                   {-0.036F, -0.215F, 0.0F},
                   mix(0.056F, 0.049F, soft),
                   mix(0.066F, 0.057F, soft)),
              0.030F);
}

auto arm(const QVector3D& p,
         const QVector3D& shoulder,
         const QVector3D& elbow,
         const QVector3D& wrist,
         float build) -> float {
  QVector3D const swell = elbow + ((wrist - elbow) * 0.30F);
  QVector3D const biceps = shoulder + ((elbow - shoulder) * 0.45F);
  float solid = limb(p, shoulder, biceps, 0.064F * build, 0.060F * build);
  solid = fuse(solid, limb(p, biceps, elbow, 0.058F * build, 0.048F * build), 0.026F);
  solid = fuse(solid, limb(p, elbow, swell, 0.048F * build, 0.053F * build), 0.024F);
  return fuse(solid, limb(p, swell, wrist, 0.053F * build, 0.033F * build), 0.030F);
}

auto hand(const QVector3D& p, const Fingers& fingers) -> float {
  float solid = block(p, {0.048F, 0.000F, 0.000F}, {0.046F, 0.0165F, 0.040F}, 0.015F);
  struct Digit {
    float bend;
    float across;
    float reach;
  };
  std::array<Digit, 4> const digits{{{fingers.little, -1.5F, 0.80F},
                                     {fingers.ring, -0.5F, 0.96F},
                                     {fingers.middle, 0.5F, 1.03F},
                                     {fingers.index, 1.5F, 0.95F}}};
  for (Digit const& digit : digits) {
    // Straight fingers fan out a little; closed ones pack together.
    float const fan = mix(0.0045F, 0.0F, digit.bend) * digit.across;
    float const first = digit.bend * 1.25F;
    float const second = first + (digit.bend * 1.75F);
    QVector3D const knuckle(0.088F, 0.000F, 0.0210F * digit.across);
    QVector3D const joint = knuckle + QVector3D(0.046F * digit.reach * std::cos(first),
                                                -0.046F * digit.reach * std::sin(first),
                                                fan);
    QVector3D const tip = joint + QVector3D(0.043F * digit.reach * std::cos(second),
                                            -0.043F * digit.reach * std::sin(second),
                                            fan);
    solid = fuse(solid,
                 std::min(limb(p, knuckle, joint, 0.0138F, 0.0122F),
                          limb(p, joint, tip, 0.0122F, 0.0098F)),
                 0.005F);
  }
  QVector3D const root(0.022F, -0.004F, 0.030F);
  QVector3D const joint(mix(0.066F, 0.048F, fingers.thumb),
                        mix(-0.012F, -0.040F, fingers.thumb),
                        mix(0.062F, 0.038F, fingers.thumb));
  QVector3D const tip(mix(0.104F, 0.078F, fingers.thumb),
                      mix(-0.014F, -0.062F, fingers.thumb),
                      mix(0.068F, 0.026F, fingers.thumb));
  return fuse(solid,
              std::min(limb(p, root, joint, 0.0168F, 0.0138F),
                       limb(p, joint, tip, 0.0138F, 0.0108F)),
              0.013F);
}

} // namespace Render::GL::Sculpt
