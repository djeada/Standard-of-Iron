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

// A priest of Carthage after the marble coffin lid from the cemetery of the rabs: long
// robe and beard, the right hand raised in blessing, a box of incense in the left.
namespace Render::GL::Sculpt {

namespace {

constexpr std::array<Girth, 8> k_tunic{{{0.040F, 0.186F, 0.226F, 0.000F, 0.000F},
                                        {0.300F, 0.172F, 0.210F, 0.002F, 0.000F},
                                        {0.700F, 0.158F, 0.200F, 0.004F, 0.000F},
                                        {1.020F, 0.148F, 0.196F, 0.002F, 0.000F},
                                        {1.260F, 0.156F, 0.222F, 0.002F, 0.000F},
                                        {1.400F, 0.136F, 0.226F, -0.006F, 0.000F},
                                        {1.490F, 0.096F, 0.150F, -0.014F, 0.000F},
                                        {1.560F, 0.068F, 0.082F, -0.014F, 0.000F}}};

struct Priest {
  static constexpr float k_head = 1.12F;
  static constexpr float k_hand = 1.20F;
  Pose head = facing({0.034F, 1.700F, 0.0F}, {1.0F, -0.02F, 0.06F}, {0.0F, 1.0F, 0.0F});
  QVector3D right_elbow{0.072F, 1.170F, 0.300F};
  QVector3D right_wrist{0.214F, 1.396F, 0.318F};
  Pose blessing = facing(right_wrist, {0.18F, 0.98F, 0.02F}, {-0.98F, 0.18F, 0.0F});
  QVector3D left_elbow{0.000F, 1.140F, -0.286F};
  QVector3D left_wrist{0.206F, 1.106F, -0.210F};
  Pose carrying = facing(left_wrist, {0.96F, 0.02F, 0.28F}, {0.0F, -1.0F, 0.0F});
  Field hair = curled_hair();
  Field beard = curled_beard();

  [[nodiscard]] auto robe(const QVector3D& p) const -> float {
    Drape const cloth = drape(p, k_tunic);
    float const turn =
        cloth.bearing + (0.10F * std::sin((2.0F * cloth.bearing) + 1.2F));
    float const deep = mix(0.030F, 0.006F, ramp(0.10F, 1.20F, p.y()));
    float body = cloth.distance + (deep * (1.0F - pleat((turn * 13.0F) + 0.4F)));
    body = overlap(body, 0.058F - p.y(), 0.012F);

    // The badge of his office: a long fringed stole over the left shoulder.
    float const across = p.z() + 0.126F - (0.05F * (p.y() - 1.0F));
    float const lower = p.x() > 0.0F ? 0.560F : 0.760F;
    float stole = std::max(cloth.distance - 0.034F, std::abs(across) - 0.078F);
    stole = overlap(stole, lower - p.y(), 0.008F);
    float const fringe = 0.010F * (1.0F - pleat(across * 190.0F)) *
                         ramp(lower + 0.085F, lower + 0.070F, p.y());
    stole += fringe;
    body = fuse(body, stole, 0.004F);

    // Wide sleeves, open at the elbow.
    float right = limb(p, {-0.004F, 1.396F, 0.196F}, right_elbow, 0.090F, 0.098F);
    right = fuse(right,
                 limb(p,
                      right_elbow,
                      right_elbow + ((right_wrist - right_elbow) * 0.24F),
                      0.096F,
                      0.090F),
                 0.014F);
    right += 0.007F * (1.0F - pleat((p.y() * 70.0F) - (p.z() * 40.0F)));
    right = cut_away(right,
                     limb(p,
                          right_elbow + ((right_wrist - right_elbow) * 0.20F),
                          right_wrist,
                          0.066F,
                          0.090F),
                     0.010F);
    float left = limb(p, {-0.004F, 1.396F, -0.196F}, left_elbow, 0.090F, 0.094F);
    left = fuse(left,
                limb(p,
                     left_elbow,
                     left_elbow + ((left_wrist - left_elbow) * 0.42F),
                     0.092F,
                     0.080F),
                0.014F);
    left = fuse(
        left,
        limb(p, {0.020F, 1.060F, -0.292F}, {0.070F, 1.010F, -0.262F}, 0.066F, 0.042F),
        0.040F);
    left += 0.007F * (1.0F - pleat((p.y() * 70.0F) + (p.z() * 40.0F)));
    return fuse(body, std::min(right, left), 0.034F);
  }

  [[nodiscard]] auto arms(const QVector3D& p) const -> float {
    return std::min(arm(p, {0.0F, 1.390F, 0.200F}, right_elbow, right_wrist, 1.02F),
                    arm(p, {0.0F, 1.390F, -0.200F}, left_elbow, left_wrist, 1.02F));
  }

  [[nodiscard]] auto hands(const QVector3D& p) const -> float {
    QVector3D const up = blessing.local(p) / k_hand;
    return std::min(hand({up.x(), up.y(), -up.z()}, k_open) * k_hand,
                    hand(carrying.local(p) / k_hand, k_resting) * k_hand);
  }

  [[nodiscard]] static auto feet(const QVector3D& p) -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    return std::max(egg(q, {0.176F, 0.026F, 0.094F}, {0.098F, 0.042F, 0.046F}),
                    -0.004F - p.y());
  }

  [[nodiscard]] auto on_head(const Field& part, const QVector3D& p) const -> float {
    return part(head.local(p) / k_head) * k_head;
  }
};

} // namespace

auto priest_figure() -> Figure {
  auto const him = std::make_shared<const Priest>();
  Figure figure;
  figure.size = 1.10F;
  figure.plinth = {.half_x = 0.315F,
                   .half_z = 0.315F,
                   .shaft = 0.300F,
                   .lamps = Material::SoulFlame};
  figure.add([him](const QVector3D& p) { return him->robe(p); },
             {-0.24F, 0.03F, -0.40F},
             {0.32F, 1.62F, 0.42F},
             0.0125F,
             2500);
  figure.add(
      [him](const QVector3D& p) {
        return him->on_head([](const QVector3D& q) { return face(q, {.years = 0.5F}); },
                            p);
      },
      {-0.13F, 1.46F, -0.14F},
      {0.20F, 1.88F, 0.14F},
      0.0040F,
      950,
      Material::Stone,
      0.44F);
  figure.add([him](const QVector3D& p) { return him->on_head(him->hair, p); },
             {-0.16F, 1.56F, -0.16F},
             {0.20F, 1.94F, 0.16F},
             0.0060F,
             900,
             Material::Stone,
             0.10F);
  figure.add([him](const QVector3D& p) { return him->on_head(him->beard, p); },
             {-0.03F, 1.46F, -0.15F},
             {0.21F, 1.70F, 0.15F},
             0.0052F,
             700,
             Material::Stone,
             0.10F);
  figure.add([him](const QVector3D& p) { return him->arms(p); },
             {-0.08F, 1.04F, -0.38F},
             {0.28F, 1.48F, 0.40F},
             0.0110F,
             220);
  figure.add([him](const QVector3D& p) { return him->hands(p); },
             {0.10F, 1.02F, -0.32F},
             {0.44F, 1.72F, 0.42F},
             0.0066F,
             520);
  figure.add([](const QVector3D& p) { return Priest::feet(p); },
             {0.05F, -0.02F, -0.16F},
             {0.30F, 0.09F, 0.16F},
             0.0100F,
             90);
  figure.fittings = [him](Mesh& mesh, const Field& everything) {
    std::size_t const first = mesh.vertices.size();
    append_incense_box(mesh, him->carrying.world({0.082F, -0.030F, 0.0F}));
    weather(mesh, first, Material::Bronze, everything, 0.30F);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
