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

// Charun, who waits at the doors of Etruscan tombs with a mallet: hook-nosed,
// tusked and with the ears of a goat. He is not there to hurt anybody. He only makes
// sure that the dead stay in and that everyone else thinks twice. At night his eyes are
// open.
namespace Render::GL::Sculpt {

namespace {

constexpr std::array<Girth, 9> k_tunic{{{0.590F, 0.196F, 0.242F, 0.000F, 0.000F},
                                        {0.780F, 0.172F, 0.214F, 0.000F, 0.000F},
                                        {0.950F, 0.150F, 0.192F, 0.000F, 0.000F},
                                        {1.060F, 0.138F, 0.176F, 0.002F, 0.000F},
                                        {1.220F, 0.158F, 0.216F, 0.006F, 0.000F},
                                        {1.360F, 0.166F, 0.244F, 0.004F, 0.000F},
                                        {1.450F, 0.128F, 0.214F, -0.006F, 0.000F},
                                        {1.520F, 0.090F, 0.134F, -0.010F, 0.000F},
                                        {1.580F, 0.072F, 0.084F, -0.010F, 0.000F}}};

constexpr std::array<Girth, 6> k_cloak{{{0.010F, 0.246F, 0.336F, -0.052F, 0.000F},
                                        {0.400F, 0.220F, 0.306F, -0.050F, 0.000F},
                                        {0.900F, 0.196F, 0.284F, -0.044F, 0.000F},
                                        {1.300F, 0.172F, 0.272F, -0.034F, 0.000F},
                                        {1.440F, 0.138F, 0.226F, -0.026F, 0.000F},
                                        {1.520F, 0.090F, 0.140F, -0.020F, 0.000F}}};

struct Charun {
  static constexpr float k_head = 1.26F;
  static constexpr float k_hand = 1.26F;
  Pose head = facing({0.056F, 1.688F, 0.0F}, {1.0F, -0.20F, 0.12F}, {0.0F, 1.0F, 0.0F});
  QVector3D butt{0.306F, 1.150F, 0.0F};
  Pose upper_hand =
      facing({0.240F, 1.212F, 0.084F}, {0.62F, -0.06F, -0.80F}, {0.10F, 1.0F, 0.0F});
  Pose lower_hand =
      facing({0.234F, 1.176F, -0.090F}, {0.58F, -0.02F, 0.84F}, {0.10F, 1.0F, 0.0F});
  Field hair = wild_hair();
  Field beard = wild_beard();

  // A short belted tunic with crossed straps, as he wears it on every tomb wall.
  [[nodiscard]] static auto tunic(const QVector3D& p) -> float {
    Drape const cloth = drape(p, k_tunic);
    float const turn =
        cloth.bearing + (0.10F * std::sin((3.0F * cloth.bearing) + 0.6F));
    float const flute = pleat(turn * 15.0F);
    float const skirt = ramp(1.06F, 0.90F, p.y());
    float body =
        cloth.distance +
        ((1.0F - flute) * ((0.030F * skirt * ramp(1.05F, 0.65F, p.y())) + 0.004F));
    float const hem =
        0.625F + (0.016F * flute) + (0.024F * std::sin((cloth.bearing * 2.0F) + 0.5F));
    body = overlap(body, hem - p.y(), 0.010F);
    body =
        cut_away(body, egg(p, {0.0F, 0.590F, 0.0F}, {0.150F, 0.100F, 0.196F}), 0.010F);
    float const at_belt = p.y() - 1.052F;
    float const belt =
        std::sqrt((cloth.distance * cloth.distance) + (at_belt * at_belt * 0.45F));
    body = fuse(body, belt - 0.021F, 0.006F);
    float const strap = std::abs(std::abs(p.z()) - (0.60F * (p.y() - 1.080F))) * 0.86F;
    float const band = std::max(
        {std::sqrt((strap * strap * 0.6F) + (cloth.distance * cloth.distance)) - 0.017F,
         1.080F - p.y(),
         -p.x()});
    return fuse(body, band, 0.005F);
  }

  // Behind him the stone is left standing as a heavy cloak.
  [[nodiscard]] static auto cloak(const QVector3D& p) -> float {
    Drape const cloth = drape(p, k_cloak);
    float const turn =
        cloth.bearing + (0.14F * std::sin((3.0F * cloth.bearing) + 0.5F));
    float const deep = mix(0.052F, 0.010F, ramp(0.10F, 1.35F, p.y()));
    float body = cloth.distance + (deep * (1.0F - pleat(turn * 12.0F)));
    body =
        overlap(body, p.x() + mix(0.105F, 0.040F, ramp(0.30F, 1.35F, p.y())), 0.020F);
    // Two rolls run over the shoulders to a pair of brooches.
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    static Path<7> const roll = bend<7>(
        {-0.110F, 1.440F, 0.190F}, {-0.010F, 1.560F, 0.206F}, {0.104F, 1.400F, 0.150F});
    return fuse(body, cord(q, roll, 0.046F, 0.034F), 0.026F);
  }

  [[nodiscard]] auto limbs(const QVector3D& p) const -> float {
    float const right = arm(p,
                            {0.000F, 1.424F, 0.226F},
                            {0.082F, 1.190F, 0.330F},
                            upper_hand.origin,
                            1.26F);
    float const left = arm(p,
                           {0.000F, 1.424F, -0.226F},
                           {0.078F, 1.176F, -0.330F},
                           lower_hand.origin,
                           1.26F);
    float solid = std::min(right, left);
    for (float const side : {-1.0F, 1.0F}) {
      // He leans a little; the weight is on his left leg.
      QVector3D const hip(0.004F, 0.800F, side * 0.104F);
      QVector3D const knee(side > 0.0F ? 0.082F : 0.030F, 0.480F, side * 0.140F);
      QVector3D const ankle(side > 0.0F ? 0.030F : 0.000F,
                            0.090F,
                            side * (side > 0.0F ? 0.176F : 0.150F));
      QVector3D const calf =
          knee + ((ankle - knee) * 0.32F) - QVector3D(0.018F, 0.0F, 0.0F);
      float leg = limb(p, hip, knee, 0.104F, 0.072F);
      leg = fuse(leg, limb(p, knee, calf, 0.070F, 0.079F), 0.026F);
      leg = fuse(leg, limb(p, calf, ankle, 0.079F, 0.052F), 0.030F);
      QVector3D const toes = ankle + QVector3D(0.166F, -0.056F, side * 0.036F);
      leg = fuse(leg,
                 limb(p, ankle - QVector3D(0.016F, 0.044F, 0.0F), toes, 0.052F, 0.036F),
                 0.030F);
      // Boots with a turned-down top.
      QVector3D const down = unit(ankle - calf);
      leg = fuse(leg, ring(p, calf + (down * 0.030F), down, 0.074F, 0.0175F), 0.008F);
      leg = fuse(leg, ring(p, ankle - (down * 0.030F), down, 0.054F, 0.0100F), 0.006F);
      solid = std::min(solid, std::max(leg, -0.004F - p.y()));
    }
    return solid;
  }

  [[nodiscard]] auto mask(const QVector3D& p) const -> float {
    QVector3D const at = head.local(p) / k_head;
    QVector3D const q(at.x(), at.y(), std::abs(at.z()));
    float solid = face(at, {.years = 1.0F});
    // The beak, and brows knitted over it.
    static Path<8> const beak = bend<8>(
        {0.090F, 0.026F, 0.0F}, {0.164F, 0.016F, 0.0F}, {0.134F, -0.052F, 0.0F});
    solid = fuse(solid, cord(q, beak, 0.0165F, 0.0110F), 0.015F);
    solid = fuse(
        solid, egg(q, {0.1160F, -0.0110F, 0.0F}, {0.0320F, 0.0370F, 0.0165F}), 0.014F);
    static Path<6> const brow = bend<6>({0.104F, 0.0140F, 0.0080F},
                                        {0.112F, 0.0300F, 0.0360F},
                                        {0.066F, 0.0440F, 0.0760F});
    solid = fuse(solid, cord(q, brow, 0.0105F, 0.0080F), 0.010F);
    // Ears like a goat's.
    float ear = limb(
        q, {-0.004F, -0.004F, 0.084F}, {-0.040F, 0.070F, 0.138F}, 0.0230F, 0.0045F);
    ear = cut_away(
        ear,
        limb(q, {0.014F, 0.004F, 0.102F}, {-0.020F, 0.058F, 0.138F}, 0.0130F, 0.0020F),
        0.004F);
    return fuse(solid, ear, 0.008F) * k_head;
  }

  [[nodiscard]] auto on_head(const Field& part, const QVector3D& p) const -> float {
    return part(head.local(p) / k_head) * k_head;
  }

  // Both hands folded over the butt of the mallet, the right one uppermost.
  [[nodiscard]] auto hands(const QVector3D& p) const -> float {
    QVector3D const right = upper_hand.local(p) / k_hand;
    float const over = hand({right.x(), right.y(), -right.z()}, k_resting) * k_hand;
    return std::min(over, hand(lower_hand.local(p) / k_hand, k_resting) * k_hand);
  }

  void lay_mallet(Mesh& mesh, const Field& everything) const {
    std::size_t first = mesh.vertices.size();
    append_pole(mesh,
                {.a = butt,
                 .b = {butt.x(), 0.20F, 0.0F},
                 .radius_a = 0.0230F,
                 .radius_b = 0.0260F,
                 .sides = 9});
    // A barrel of a thing, lying on its side.
    Pose const lying =
        along_axis({butt.x(), 0.148F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F, 0.0F});
    constexpr std::array<Turn, 8> k_barrel{{{-0.232F, 0.000F, true},
                                            {-0.232F, 0.112F, true},
                                            {-0.222F, 0.121F, true},
                                            {-0.080F, 0.132F, false},
                                            {0.080F, 0.132F, false},
                                            {0.222F, 0.121F, true},
                                            {0.232F, 0.112F, true},
                                            {0.232F, 0.000F, true}}};
    append_turned(mesh, lying, k_barrel, 16);
    weather(mesh, first, Material::Cast, everything, 0.45F);
    first = mesh.vertices.size();
    for (float const at : {-0.176F, 0.176F}) {
      std::array<Turn, 4> const hoop{{{at - 0.022F, 0.120F, true},
                                      {at - 0.022F, 0.141F, true},
                                      {at + 0.022F, 0.141F, true},
                                      {at + 0.022F, 0.120F, true}}};
      append_turned(mesh, lying, hoop, 16);
    }
    weather(mesh, first, Material::Bronze, everything);
  }

  // Two tusks push up past his lip, and a brooch sits on either shoulder.
  void lay_trinkets(Mesh& mesh, const Field& everything) const {
    std::size_t first = mesh.vertices.size();
    for (float const side : {-1.0F, 1.0F}) {
      append_blade(
          mesh,
          {.root = head.world(QVector3D(0.098F, -0.074F, side * 0.021F) * k_head),
           .tip = head.world(QVector3D(0.119F, -0.034F, side * 0.029F) * k_head),
           .face = head.x,
           .width = 0.0155F * k_head,
           .thickness = 0.0150F * k_head,
           .belly = 0.10F,
           .root_width = 0.9F});
    }
    weather(mesh, first, Material::Bone, everything, 0.60F);
    first = mesh.vertices.size();
    for (float const side : {-1.0F, 1.0F}) {
      constexpr std::array<Turn, 5> k_brooch{{{0.000F, 0.040F, true},
                                              {0.010F, 0.036F, true},
                                              {0.010F, 0.022F, true},
                                              {0.020F, 0.014F, false},
                                              {0.022F, 0.000F, false}}};
      append_turned(mesh,
                    along_axis({0.124F, 1.396F, side * 0.150F},
                               {1.0F, 0.35F, side * 0.40F},
                               {0.0F, 1.0F, 0.0F}),
                    k_brooch,
                    12);
    }
    weather(mesh, first, Material::Bronze, everything);
    append_inlaid_eyes(mesh, head, k_head, Material::SoulFlame);
  }
};

} // namespace

auto guardian_figure() -> Figure {
  auto const him = std::make_shared<const Charun>();
  Figure figure;
  figure.size = 1.12F;
  figure.plinth = {.half_x = 0.335F,
                   .half_z = 0.335F,
                   .shaft = 0.170F,
                   .lamps = Material::SoulFlame};
  figure.add([](const QVector3D& p) { return Charun::tunic(p); },
             {-0.22F, 0.56F, -0.27F},
             {0.22F, 1.62F, 0.27F},
             0.0110F,
             1150);
  figure.add([](const QVector3D& p) { return Charun::cloak(p); },
             {-0.33F, -0.01F, -0.36F},
             {0.16F, 1.58F, 0.36F},
             0.0145F,
             950);
  figure.add([him](const QVector3D& p) { return him->limbs(p); },
             {-0.10F, -0.02F, -0.42F},
             {0.34F, 1.52F, 0.42F},
             0.0110F,
             1150);
  figure.add([him](const QVector3D& p) { return him->hands(p); },
             {0.12F, 1.04F, -0.26F},
             {0.44F, 1.30F, 0.26F},
             0.0072F,
             420);
  figure.add([him](const QVector3D& p) { return him->mask(p); },
             {-0.15F, 1.42F, -0.20F},
             {0.27F, 1.90F, 0.20F},
             0.0042F,
             1250,
             Material::Stone,
             0.40F);
  figure.add([him](const QVector3D& p) { return him->on_head(him->hair, p); },
             {-0.27F, 1.52F, -0.24F},
             {0.25F, 1.99F, 0.24F},
             0.0070F,
             800);
  figure.add([him](const QVector3D& p) { return him->on_head(him->beard, p); },
             {-0.02F, 1.40F, -0.17F},
             {0.25F, 1.70F, 0.18F},
             0.0060F,
             420);
  float const x = him->butt.x();
  figure.stand_in(
      [x](const QVector3D& p) {
        return std::min(
            limb(p, {x, 0.148F, -0.12F}, {x, 0.148F, 0.12F}, 0.112F, 0.112F),
            limb(p, {x, 0.148F, 0.0F}, {x, 1.140F, 0.0F}, 0.012F, 0.012F));
      },
      {x - 0.14F, 0.0F, -0.26F},
      {x + 0.14F, 1.17F, 0.26F});
  figure.fittings = [him](Mesh& mesh, const Field& everything) {
    him->lay_mallet(mesh, everything);
    him->lay_trinkets(mesh, everything);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
