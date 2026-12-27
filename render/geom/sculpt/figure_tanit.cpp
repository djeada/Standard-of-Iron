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

// Tanit, the lady of Carthage. She has folded two wings round her hips like the winged
// woman on the coffin lid from the cemetery of the rabs, holds a dove and a box of
// incense, and wears the disc and the crescent that the city cut on its stelae.
namespace Render::GL::Sculpt {

namespace {

constexpr std::array<Girth, 9> k_dress{{{0.030F, 0.156F, 0.186F, 0.000F, 0.000F},
                                        {0.260F, 0.138F, 0.168F, 0.000F, 0.000F},
                                        {0.600F, 0.146F, 0.182F, 0.002F, 0.000F},
                                        {0.880F, 0.156F, 0.198F, 0.000F, 0.000F},
                                        {1.070F, 0.118F, 0.150F, 0.000F, 0.000F},
                                        {1.290F, 0.138F, 0.180F, 0.010F, 0.000F},
                                        {1.410F, 0.112F, 0.186F, -0.002F, 0.000F},
                                        {1.490F, 0.078F, 0.124F, -0.010F, 0.000F},
                                        {1.550F, 0.056F, 0.064F, -0.010F, 0.000F}}};

struct Tanit {
  static constexpr float k_head = 1.08F;
  static constexpr float k_hand = 1.08F;
  Pose head = facing({0.034F, 1.690F, 0.0F}, {1.0F, -0.04F, 0.0F}, {0.0F, 1.0F, 0.0F});
  QVector3D right_elbow{0.000F, 1.110F, 0.256F};
  QVector3D right_wrist{0.150F, 0.960F, 0.236F};
  Pose holding = facing(right_wrist, {0.88F, -0.46F, -0.06F}, {0.46F, 0.88F, 0.0F});
  QVector3D left_elbow{0.004F, 1.120F, -0.252F};
  QVector3D left_wrist{0.190F, 1.136F, -0.158F};
  Pose carrying = facing(left_wrist, {0.90F, 0.02F, 0.43F}, {0.0F, -1.0F, 0.0F});

  [[nodiscard]] auto dress(const QVector3D& p) const -> float {
    Drape const cloth = drape(p, k_dress);
    float const skirt = ramp(0.40F, 0.10F, p.y());
    float body = cloth.distance + ((0.004F + (0.018F * skirt)) *
                                   (1.0F - pleat((cloth.bearing * 17.0F) + 3.1416F)));
    float const at_sash = p.y() - 1.024F;
    body = fuse(
        body,
        std::sqrt((cloth.distance * cloth.distance) + (at_sash * at_sash * 0.60F)) -
            0.034F,
        0.005F);
    float const sleeves =
        std::min(limb(p, {0.0F, 1.402F, 0.166F}, right_elbow, 0.066F, 0.062F),
                 limb(p, {0.0F, 1.402F, -0.166F}, left_elbow, 0.066F, 0.062F)) +
        (0.005F * (1.0F - pleat((p.y() * 80.0F) + (p.x() * 40.0F))));
    body = fuse(body, sleeves, 0.030F);
    return std::max(body, 0.012F - p.y());
  }

  // One wing: it leaves the hip, covers the leg and lies across to the other side.
  // `side` is the hip it grows from, `lift` how far it stands off the dress.
  [[nodiscard]] static auto
  wing(const QVector3D& p, const Drape& cloth, float side, float lift) -> float {
    float const down = 1.010F - p.y();
    float const across = (side * p.z()) + 0.150F - (0.300F * down);
    // Three rows of short feathers, and long ones below them that end apart.
    float const run = cloth.bearing * side;
    float const row = down / 0.105F;
    float const level = std::floor(row);
    float const within = row - level;
    float quill;
    float edge = 0.0F;
    if (row < 4.0F) {
      float const scale = pleat((run * 13.0F) + (level * 3.1416F));
      quill = 0.018F *
              (1.0F - (scale * ramp(1.10F, 0.55F, within - (0.30F * scale) + 0.10F)));
    } else {
      float const vane = pleat(run * 13.0F);
      quill = 0.017F * (1.0F - vane);
      edge = 0.070F * vane;
    }
    float solid = cloth.distance - lift + quill;
    solid = overlap(solid, -across, 0.010F);
    solid = overlap(solid, 0.230F - edge + (0.10F * std::abs(p.z())) - p.y(), 0.008F);
    return overlap(solid, p.y() - 1.000F, 0.014F);
  }

  [[nodiscard]] static auto wings(const QVector3D& p) -> float {
    Drape const cloth = drape(p, k_dress);
    return std::min(wing(p, cloth, 1.0F, 0.030F), wing(p, cloth, -1.0F, 0.048F));
  }

  [[nodiscard]] auto arms(const QVector3D& p) const -> float {
    return std::min(arm(p, {0.0F, 1.400F, 0.168F}, right_elbow, right_wrist, 0.86F),
                    arm(p, {0.0F, 1.400F, -0.168F}, left_elbow, left_wrist, 0.86F));
  }

  [[nodiscard]] auto hands(const QVector3D& p) const -> float {
    QVector3D const low = holding.local(p) / k_hand;
    return std::min(hand({low.x(), low.y(), -low.z()}, k_resting) * k_hand,
                    hand(carrying.local(p) / k_hand, k_resting) * k_hand);
  }

  [[nodiscard]] static auto feet(const QVector3D& p) -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    return std::max(egg(q, {0.146F, 0.022F, 0.062F}, {0.084F, 0.034F, 0.038F}),
                    -0.004F - p.y());
  }

  [[nodiscard]] auto visage(const QVector3D& p) const -> float {
    return face(head.local(p) / k_head, {.soft = 1.0F}) * k_head;
  }

  // Two plaits fall over either shoulder.
  [[nodiscard]] auto hair(const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_head;
    QVector3D const m(q.x(), q.y(), std::abs(q.z()));
    float solid = egg(q, {-0.020F, 0.030F, 0.0F}, {0.116F, 0.108F, 0.102F});
    solid =
        overlap(solid, 0.062F - (0.30F * ramp(0.050F, -0.050F, q.x())) - q.y(), 0.014F);
    for (int i = 0; i < 2; ++i) {
      auto const n = static_cast<float>(i);
      Path<6> const plait =
          bend<6>({0.002F - (0.040F * n), 0.030F, 0.084F + (0.006F * n)},
                  {-0.004F - (0.030F * n), -0.120F, 0.108F + (0.008F * n)},
                  {0.066F - (0.036F * n), -0.232F, 0.074F + (0.034F * n)});
      solid = fuse(solid, cord(m, plait, 0.0270F, 0.0225F), 0.006F);
    }
    solid += 0.006F * (1.0F - pleat((q.y() * 150.0F) + (m.z() * 60.0F))) *
             ramp(0.020F, -0.020F, q.y());
    return solid * k_head;
  }

  // A cap of feathers with wings down to her cheeks.
  [[nodiscard]] auto headdress(const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_head;
    QVector3D const m(q.x(), q.y(), std::abs(q.z()));
    float shell = egg(q, {-0.014F, 0.042F, 0.0F}, {0.122F, 0.120F, 0.108F});
    float const rim = 0.084F - (0.150F * ramp(0.030F, 0.100F, m.z())) -
                      (0.060F * ramp(0.04F, -0.10F, q.x()));
    shell = overlap(shell, rim - q.y(), 0.008F);
    shell +=
        0.008F *
        (1.0F - pleat((std::atan2(q.y() - 0.03F, m.z()) * 13.0F) + (q.x() * 26.0F)));
    return shell * k_head;
  }

  // The disc in the crescent, on a low round base.
  [[nodiscard]] auto disc(const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_head;
    QVector3D const m(q.x(), q.y(), std::abs(q.z()));
    float const out = length_of({q.x() - 0.004F, 0.0F, q.z()});
    float solid = overlap(out - 0.058F - (0.10F * (q.y() - 0.150F)),
                          std::abs(q.y() - 0.158F) - 0.024F,
                          0.006F);
    static Path<9> const horn = bend<9>(
        {0.004F, 0.186F, 0.020F}, {0.004F, 0.224F, 0.158F}, {0.004F, 0.384F, 0.092F});
    solid = fuse(solid, cord(m, horn, 0.0190F, 0.0075F), 0.008F);
    float const round = length_of({0.0F, q.y() - 0.268F, q.z()}) - 0.064F;
    solid = std::min(solid,
                     overlap(round,
                             std::abs(q.x() - 0.004F) - 0.0135F +
                                 (0.08F * std::max(round + 0.064F, 0.0F)),
                             0.006F));
    return solid * k_head;
  }

  [[nodiscard]] static auto collar(const QVector3D& p) -> float {
    Drape const cloth = drape(p, k_dress);
    float solid = k_far;
    for (int strand = 0; strand < 3; ++strand) {
      float const at = 1.440F - (0.042F * static_cast<float>(strand)) -
                       (0.045F * std::cos(cloth.bearing));
      float const lift = p.y() - at;
      solid = std::min(solid,
                       std::sqrt((lift * lift) + (cloth.distance * cloth.distance)) -
                           0.0145F);
    }
    return std::max(solid + (0.005F * (1.0F - pleat(cloth.bearing * 40.0F))),
                    -0.020F - p.x());
  }

  // The dove of the goddess, asleep in her hand.
  [[nodiscard]] auto dove(const QVector3D& p) const -> float {
    Pose const at = facing(holding.world({0.070F, 0.062F, 0.0F}),
                           {0.96F, 0.10F, -0.20F},
                           {0.0F, 1.0F, 0.0F});
    constexpr float k_plump = 1.30F;
    QVector3D const q = at.local(p) / k_plump;
    QVector3D const m(q.x(), q.y(), std::abs(q.z()));
    float solid = egg(q, {0.0F, 0.0F, 0.0F}, {0.072F, 0.040F, 0.038F});
    solid =
        fuse(solid,
             limb(q, {-0.050F, 0.004F, 0.0F}, {-0.122F, 0.014F, 0.0F}, 0.022F, 0.014F),
             0.020F);
    solid = fuse(
        solid, egg(m, {-0.020F, 0.012F, 0.028F}, {0.066F, 0.026F, 0.018F}), 0.006F);
    solid =
        fuse(solid,
             limb(q, {0.044F, 0.014F, 0.0F}, {0.064F, 0.052F, 0.0F}, 0.024F, 0.021F),
             0.016F);
    return fuse(solid,
                limb(q, {0.076F, 0.054F, 0.0F}, {0.096F, 0.048F, 0.0F}, 0.009F, 0.004F),
                0.006F) *
           k_plump;
  }
};

} // namespace

auto tanit_figure() -> Figure {
  auto const her = std::make_shared<const Tanit>();
  Figure figure;
  figure.size = 1.12F;
  figure.plinth = {.half_x = 0.300F,
                   .half_z = 0.300F,
                   .shaft = 0.180F,
                   .lamps = Material::SoulFlame};
  figure.add([her](const QVector3D& p) { return her->dress(p); },
             {-0.20F, -0.01F, -0.34F},
             {0.22F, 1.62F, 0.34F},
             0.0115F,
             1500);
  figure.add([](const QVector3D& p) { return Tanit::wings(p); },
             {-0.24F, 0.14F, -0.28F},
             {0.24F, 1.03F, 0.28F},
             0.0085F,
             1900);
  figure.add([her](const QVector3D& p) { return her->visage(p); },
             {-0.13F, 1.44F, -0.13F},
             {0.19F, 1.87F, 0.13F},
             0.0037F,
             950,
             Material::Stone,
             0.46F);
  figure.add([her](const QVector3D& p) { return her->hair(p); },
             {-0.16F, 1.28F, -0.20F},
             {0.18F, 1.85F, 0.20F},
             0.0070F,
             700);
  figure.add([her](const QVector3D& p) { return her->headdress(p); },
             {-0.18F, 1.60F, -0.15F},
             {0.20F, 1.90F, 0.15F},
             0.0055F,
             560,
             Material::Bronze,
             0.24F);
  figure.add([her](const QVector3D& p) { return her->disc(p); },
             {-0.07F, 1.80F, -0.18F},
             {0.12F, 2.14F, 0.18F},
             0.0060F,
             560,
             Material::Bronze,
             0.40F);
  figure.add([](const QVector3D& p) { return Tanit::collar(p); },
             {-0.04F, 1.28F, -0.22F},
             {0.18F, 1.52F, 0.22F},
             0.0065F,
             380,
             Material::Bronze,
             0.30F);
  figure.add([her](const QVector3D& p) { return her->arms(p); },
             {-0.08F, 0.88F, -0.34F},
             {0.26F, 1.48F, 0.34F},
             0.0100F,
             240);
  figure.add([her](const QVector3D& p) { return her->hands(p); },
             {0.10F, 0.80F, -0.26F},
             {0.40F, 1.24F, 0.32F},
             0.0066F,
             420);
  figure.add([her](const QVector3D& p) { return her->dove(p); },
             {0.06F, 0.82F, 0.12F},
             {0.44F, 1.14F, 0.36F},
             0.0060F,
             340);
  figure.add([](const QVector3D& p) { return Tanit::feet(p); },
             {0.04F, -0.02F, -0.12F},
             {0.25F, 0.08F, 0.12F},
             0.0090F,
             80);
  figure.fittings = [her](Mesh& mesh, const Field& everything) {
    std::size_t const first = mesh.vertices.size();
    append_incense_box(mesh, her->carrying.world({0.076F, -0.028F, 0.0F}));
    weather(mesh, first, Material::Bronze, everything, 0.30F);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
