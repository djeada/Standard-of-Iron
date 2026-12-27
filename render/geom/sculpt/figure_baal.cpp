#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>

#include "render/geom/sculpt/anatomy.h"
#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/figures.h"
#include "render/geom/sculpt/fittings.h"
#include "render/geom/sculpt/hair.h"

// Baal Hammon, lord of Carthage, on a throne that two winged sphinxes carry: long
// beard, tall crown of feathers, one hand raised over the city. He is the god of the
// stela from Hadrumetum and of the terracotta from Thinissut.
namespace Render::GL::Sculpt {

namespace {

constexpr std::array<Girth, 7> k_chest{{{0.560F, 0.176F, 0.224F, -0.080F, 0.000F},
                                        {0.720F, 0.146F, 0.186F, -0.078F, 0.000F},
                                        {0.880F, 0.142F, 0.186F, -0.070F, 0.000F},
                                        {1.060F, 0.158F, 0.226F, -0.066F, 0.000F},
                                        {1.170F, 0.130F, 0.222F, -0.074F, 0.000F},
                                        {1.250F, 0.092F, 0.140F, -0.080F, 0.000F},
                                        {1.310F, 0.068F, 0.080F, -0.080F, 0.000F}}};

struct Baal {
  static constexpr float k_head = 1.08F;
  static constexpr float k_hand = 1.22F;
  static constexpr float k_sphinx_head = 0.60F;
  static constexpr float k_side = 0.286F;
  Pose head = facing({-0.026F, 1.440F, 0.0F}, {1.0F, -0.06F, 0.0F}, {0.0F, 1.0F, 0.0F});
  QVector3D right_elbow{0.030F, 0.960F, 0.300F};
  QVector3D right_wrist{0.176F, 1.130F, 0.286F};
  Pose blessing = facing(right_wrist, {0.16F, 0.98F, 0.0F}, {-0.98F, 0.16F, 0.0F});
  QVector3D left_elbow{0.000F, 0.930F, -0.286F};
  QVector3D left_wrist{0.196F, 0.790F, -0.150F};
  Pose resting = facing(left_wrist, {0.96F, -0.24F, 0.10F}, {0.24F, 0.97F, 0.0F});
  Field beard = long_beard();

  // Everything he wears, down to the footstool.
  [[nodiscard]] auto robe(const QVector3D& p) const -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    float knees =
        limb(q, {-0.100F, 0.640F, 0.090F}, {0.224F, 0.640F, 0.110F}, 0.118F, 0.090F);
    knees = fuse(
        knees,
        limb(q, {0.236F, 0.610F, 0.110F}, {0.262F, 0.140F, 0.108F}, 0.086F, 0.074F),
        0.040F);
    float skirt = block(p, {0.110F, 0.360F, 0.0F}, {0.190F, 0.310F, 0.170F}, 0.080F);
    skirt = fuse(skirt, knees, 0.060F);
    // The cloth hangs from knee to knee in one bow, and in straight folds below it.
    float const front = ramp(0.120F, 0.240F, p.x());
    float const bow = p.y() + (2.4F * p.z() * p.z());
    skirt += 0.013F * front * (1.0F - pleat(bow * 78.0F)) *
             ramp(0.420F, 0.500F, p.y()) * ramp(0.680F, 0.620F, p.y());
    skirt += 0.018F * front * (1.0F - pleat((p.z() * 88.0F) + 3.1416F)) *
             ramp(0.480F, 0.360F, p.y());
    skirt = overlap(skirt, 0.076F - p.y(), 0.012F);

    Drape const cloth = drape(p, k_chest);
    // A mantle drawn from the left shoulder to the right hip over a pleated shirt.
    float const slope = p.y() - (1.050F - (1.15F * p.z()));
    float const under = pleat((cloth.bearing * 13.0F) + 0.8F);
    float const folds = pleat((slope * 62.0F) + (0.8F * std::sin(p.z() * 9.0F)));
    float const over = ramp(0.030F, 0.010F, slope);
    float chest = cloth.distance + (0.007F * (1.0F - under)) - (0.022F * over) +
                  (0.013F * over * (1.0F - folds));
    chest = fuse(chest,
                 std::sqrt((cloth.distance * cloth.distance) + (slope * slope * 0.5F)) -
                     0.024F,
                 0.010F);
    float body = fuse(skirt, chest, 0.060F);

    float sleeves = limb(p, {-0.066F, 1.150F, 0.200F}, right_elbow, 0.086F, 0.078F);
    sleeves = fuse(sleeves,
                   limb(p,
                        right_elbow,
                        right_elbow + ((right_wrist - right_elbow) * 0.55F),
                        0.078F,
                        0.074F),
                   0.016F);
    sleeves = cut_away(sleeves,
                       limb(p,
                            right_elbow + ((right_wrist - right_elbow) * 0.45F),
                            right_wrist,
                            0.050F,
                            0.062F),
                       0.008F);
    float const left =
        std::min(limb(p, {-0.066F, 1.150F, -0.200F}, left_elbow, 0.086F, 0.078F),
                 limb(p, left_elbow, left_wrist, 0.076F, 0.056F));
    return fuse(body, fuse(sleeves, left, 0.010F), 0.034F);
  }

  [[nodiscard]] auto hands(const QVector3D& p) const -> float {
    QVector3D const up = blessing.local(p) / k_hand;
    float const right = std::min(hand({up.x(), up.y(), -up.z()}, k_open) * k_hand,
                                 limb(p, right_elbow, right_wrist, 0.050F, 0.036F));
    return std::min(right, hand(resting.local(p) / k_hand, k_resting) * k_hand);
  }

  [[nodiscard]] static auto throne(const QVector3D& p) -> float {
    float solid = block(p, {-0.090F, 0.300F, 0.0F}, {0.250F, 0.300F, 0.236F}, 0.012F);
    float back = block(p, {-0.306F, 0.640F, 0.0F}, {0.044F, 0.660F, 0.250F}, 0.014F);
    // The back rises to a round top.
    back = overlap(back,
                   length_of({0.0F, std::max(p.y() - 1.060F, 0.0F), p.z()}) - 0.252F,
                   0.014F);
    solid = std::min(solid, back);
    solid = std::min(
        solid, block(p, {0.300F, 0.034F, 0.0F}, {0.120F, 0.034F, 0.180F}, 0.010F));
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    return std::min(solid, egg(q, {0.336F, 0.096F, 0.096F}, {0.076F, 0.032F, 0.040F}));
  }

  // One sphinx, on either side: a lioness with the head of a woman.
  [[nodiscard]] static auto sphinx(const QVector3D& p) -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()) - k_side);
    float solid =
        limb(q, {0.200F, 0.440F, 0.0F}, {-0.250F, 0.400F, 0.0F}, 0.086F, 0.088F);
    solid =
        fuse(solid, egg(q, {0.252F, 0.440F, 0.0F}, {0.084F, 0.128F, 0.076F}), 0.050F);
    solid =
        fuse(solid,
             limb(q, {0.262F, 0.500F, 0.0F}, {0.286F, 0.610F, 0.0F}, 0.052F, 0.040F),
             0.036F);
    QVector3D const leg(q.x(), q.y(), std::abs(q.z()));
    float fore =
        limb(leg, {0.266F, 0.400F, 0.038F}, {0.282F, 0.060F, 0.040F}, 0.042F, 0.031F);
    float hind =
        limb(leg, {-0.230F, 0.400F, 0.034F}, {-0.180F, 0.240F, 0.050F}, 0.076F, 0.044F);
    hind = fuse(
        hind,
        limb(leg, {-0.180F, 0.240F, 0.050F}, {-0.264F, 0.130F, 0.046F}, 0.042F, 0.030F),
        0.014F);
    hind = fuse(
        hind,
        limb(leg, {-0.264F, 0.130F, 0.046F}, {-0.248F, 0.050F, 0.046F}, 0.030F, 0.029F),
        0.010F);
    float legs = std::min(fore, hind);
    legs = fuse(legs,
                std::min(egg(leg, {0.306F, 0.032F, 0.040F}, {0.056F, 0.036F, 0.034F}),
                         egg(leg, {-0.224F, 0.032F, 0.046F}, {0.056F, 0.036F, 0.034F})),
                0.010F);
    solid = fuse(solid, legs, 0.030F);
    return std::max(solid, -0.004F - p.y());
  }

  [[nodiscard]] static auto sphinx_pose(float side) -> Pose {
    return facing({0.292F, 0.700F, side * k_side},
                  {1.0F, 0.0F, side * 0.10F},
                  {0.0F, 1.0F, 0.0F});
  }

  [[nodiscard]] static auto sphinx_faces(const QVector3D& p) -> float {
    float const side = p.z() < 0.0F ? -1.0F : 1.0F;
    QVector3D const q = sphinx_pose(side).local(p) / k_sphinx_head;
    // Heavy hair behind the ears that ends in a roll on either breast.
    QVector3D const m(q.x(), q.y(), std::abs(q.z()));
    float hair = egg(q, {-0.026F, 0.034F, 0.0F}, {0.122F, 0.114F, 0.112F});
    hair = overlap(hair, 0.070F - (0.30F * ramp(0.06F, -0.02F, q.x())) - q.y(), 0.014F);
    float const fall =
        limb(m, {-0.030F, 0.000F, 0.088F}, {0.036F, -0.230F, 0.082F}, 0.046F, 0.034F) +
        (0.007F * (1.0F - pleat(q.y() * 130.0F)));
    hair = fuse(hair, fall, 0.020F);
    hair += 0.005F * (1.0F - pleat((m.z() * 100.0F) + (q.y() * 20.0F))) *
            ramp(0.02F, 0.06F, q.y());
    return fuse(face(q, {.soft = 1.0F}), hair, 0.006F) * k_sphinx_head;
  }

  [[nodiscard]] auto visage(const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_head;
    return face(q, {.years = 0.5F}) * k_head;
  }

  // Long hair, brushed back and cut square on the shoulders.
  [[nodiscard]] auto hair(const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_head;
    QVector3D const m(q.x(), q.y(), std::abs(q.z()));
    float cap = egg(q, {-0.018F, 0.038F, 0.0F}, {0.118F, 0.110F, 0.100F});
    cap = overlap(cap, 0.066F - (0.40F * ramp(0.050F, -0.060F, q.x())) - q.y(), 0.012F);
    float fall = egg(m, {-0.070F, -0.080F, 0.056F}, {0.060F, 0.130F, 0.062F});
    fall = overlap(fall, -0.176F - q.y(), 0.012F);
    cap = fuse(cap, fall, 0.030F);
    return (cap +
            (0.008F * (1.0F - pleat((std::atan2(q.z(), q.x() + 0.02F) * 17.0F))))) *
           k_head;
  }

  // The crown: a band, and feathers standing upright all round it.
  [[nodiscard]] auto crown(const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_head;
    float const x = q.x() + 0.012F;
    float const around = std::atan2(q.z() * 1.10F, x);
    float const out = std::sqrt((x * x) + (q.z() * q.z() * 1.21F));
    float const up = q.y() - 0.082F;
    float const feather = pleat((around * 14.0F) + 3.1416F);
    float const wide =
        0.112F + (0.13F * up) + (0.012F * feather * ramp(0.040F, 0.060F, up));
    float const top = 0.250F + (0.022F * feather);
    float solid = std::max({(out - wide) * 0.94F, -up, up - top});
    solid = fuse(solid, std::max(out - 0.126F, std::abs(up - 0.024F) - 0.020F), 0.004F);
    return solid * k_head;
  }

  // A collar of three strands.
  [[nodiscard]] static auto collar(const QVector3D& p) -> float {
    Drape const cloth = drape(p, k_chest);
    float solid = k_far;
    for (int strand = 0; strand < 2; ++strand) {
      float const at = 1.205F - (0.046F * static_cast<float>(strand)) -
                       (0.050F * std::cos(cloth.bearing));
      float const lift = p.y() - at;
      solid = std::min(solid,
                       std::sqrt((lift * lift) + (cloth.distance * cloth.distance)) -
                           0.0165F);
    }
    return std::max(solid + (0.005F * (1.0F - pleat(cloth.bearing * 46.0F))),
                    0.005F - p.x());
  }

  static void lay_wings(Mesh& mesh) {
    constexpr int k_feathers = 8;
    for (float const side : {-1.0F, 1.0F}) {
      float const plane = side * (k_side + 0.066F);
      for (int i = 0; i < k_feathers; ++i) {
        float const t = static_cast<float>(i) / static_cast<float>(k_feathers - 1);
        // Straight back over the flank at first, then steeper and steeper.
        QVector3D const root(mix(0.236F, 0.128F, t), mix(0.420F, 0.640F, t), plane);
        float const angle = mix(0.02F, 1.22F, std::pow(t, 1.15F));
        float const length = mix(0.500F, 0.400F, t);
        append_blade(mesh,
                     {.root = root,
                      .tip = root + QVector3D(-length * std::cos(angle),
                                              length * std::sin(angle),
                                              side * 0.020F),
                      .face = {0.0F, 0.0F, side},
                      .width = mix(0.120F, 0.104F, t),
                      .thickness = 0.034F,
                      .belly = 0.72F,
                      .root_width = 0.55F,
                      .bow = 0.012F,
                      .tip_width = 0.36F,
                      .pieces = 3});
      }
      for (int i = 0; i < 6; ++i) {
        float const t = static_cast<float>(i) / 5.0F;
        QVector3D const root(
            mix(0.262F, 0.150F, t), mix(0.420F, 0.640F, t), plane + (side * 0.020F));
        float const angle = mix(0.02F, 1.15F, t);
        append_blade(mesh,
                     {.root = root,
                      .tip = root + QVector3D(-0.210F * std::cos(angle),
                                              0.210F * std::sin(angle),
                                              0.0F),
                      .face = {0.0F, 0.0F, side},
                      .width = 0.106F,
                      .thickness = 0.030F,
                      .belly = 0.66F,
                      .root_width = 0.60F,
                      .tip_width = 0.40F,
                      .pieces = 2});
      }
    }
  }

  // Low round caps on the sphinxes.
  static void lay_caps(Mesh& mesh) {
    constexpr std::array<Turn, 6> k_cap{{{0.046F, 0.052F, true},
                                         {0.046F, 0.066F, true},
                                         {0.064F, 0.066F, true},
                                         {0.066F, 0.058F, true},
                                         {0.124F, 0.070F, true},
                                         {0.124F, 0.000F, true}}};
    for (float const side : {-1.0F, 1.0F}) {
      append_turned(
          mesh,
          {.origin = sphinx_pose(side).origin + QVector3D(-0.010F, 0.0F, 0.0F)},
          k_cap,
          14);
    }
  }
};

} // namespace

auto baal_figure() -> Figure {
  auto const him = std::make_shared<const Baal>();
  Figure figure;
  figure.size = 1.10F;
  figure.plinth = {.half_x = 0.360F,
                   .half_z = 0.345F,
                   .shaft = 0.120F,
                   .lamps = Material::SoulFlame};
  figure.add([him](const QVector3D& p) { return him->robe(p); },
             {-0.28F, 0.04F, -0.40F},
             {0.40F, 1.34F, 0.40F},
             0.0125F,
             1500);
  figure.add([](const QVector3D& p) { return Baal::throne(p); },
             {-0.38F, -0.02F, -0.28F},
             {0.44F, 1.34F, 0.28F},
             0.0140F,
             420);
  figure.add([](const QVector3D& p) { return Baal::sphinx(p); },
             {-0.38F, -0.02F, -0.40F},
             {0.40F, 0.68F, 0.40F},
             0.0110F,
             950);
  figure.add([](const QVector3D& p) { return Baal::sphinx_faces(p); },
             {0.18F, 0.53F, -0.40F},
             {0.40F, 0.82F, 0.40F},
             0.0044F,
             850,
             Material::Stone,
             0.34F);
  figure.add([him](const QVector3D& p) { return him->visage(p); },
             {-0.16F, 1.20F, -0.14F},
             {0.13F, 1.60F, 0.14F},
             0.0040F,
             850,
             Material::Stone,
             0.46F);
  figure.add([him](const QVector3D& p) { return him->hair(p); },
             {-0.20F, 1.22F, -0.16F},
             {0.10F, 1.60F, 0.16F},
             0.0075F,
             320);
  figure.add(
      [him](const QVector3D& p) {
        return him->beard(him->head.local(p) / Baal::k_head) * Baal::k_head;
      },
      {-0.06F, 1.04F, -0.14F},
      {0.16F, 1.46F, 0.14F},
      0.0060F,
      620,
      Material::Stone,
      0.14F);
  figure.add([him](const QVector3D& p) { return him->crown(p); },
             {-0.24F, 1.50F, -0.20F},
             {0.18F, 1.88F, 0.20F},
             0.0072F,
             620,
             Material::Bronze,
             0.30F);
  figure.add([](const QVector3D& p) { return Baal::collar(p); },
             {-0.02F, 1.04F, -0.24F},
             {0.14F, 1.28F, 0.24F},
             0.0070F,
             260,
             Material::Bronze,
             0.30F);
  figure.add([him](const QVector3D& p) { return him->hands(p); },
             {0.02F, 0.68F, -0.24F},
             {0.44F, 1.42F, 0.38F},
             0.0070F,
             420);
  figure.fittings = [](Mesh& mesh, const Field& everything) {
    std::size_t first = mesh.vertices.size();
    Baal::lay_wings(mesh);
    weather(mesh, first, Material::Stone, everything, 0.10F);
    first = mesh.vertices.size();
    Baal::lay_caps(mesh);
    weather(mesh, first, Material::Bronze, everything, 0.30F);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
