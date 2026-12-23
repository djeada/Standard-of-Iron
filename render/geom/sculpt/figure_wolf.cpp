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

// The she-wolf with the twins, which the aediles Ogulnius set up by the fig tree in
// 296 BC out of the fines of moneylenders. She is brown bronze; the boys are bright,
// because nobody has ever walked past without touching them for luck.
namespace Render::GL::Sculpt {

namespace {

struct Wolf {
  static constexpr float k_head = 1.12F;
  // She turns her head to whoever comes too close.
  Pose head =
      facing({0.312F, 0.752F, 0.052F}, {0.60F, -0.14F, 0.79F}, {0.0F, 1.0F, 0.0F});
  QVector3D withers{0.150F, 0.590F, 0.004F};
  QVector3D nape{0.290F, 0.735F, 0.036F};
  std::array<Pose, 2> twins{
      facing({0.036F, 0.0F, 0.052F}, {0.30F, 0.0F, 0.95F}, {0.0F, 1.0F, 0.0F}),
      facing({-0.112F, 0.0F, -0.046F}, {-0.35F, 0.0F, -0.94F}, {0.0F, 1.0F, 0.0F})};

  [[nodiscard]] auto body(const QVector3D& p) const -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    // A deep chest, a tucked-up belly and every rib to be counted.
    float solid = egg(q, {0.120F, 0.522F, 0.0F}, {0.152F, 0.150F, 0.104F});
    solid =
        fuse(solid,
             limb(q, {0.080F, 0.540F, 0.0F}, {-0.230F, 0.552F, 0.0F}, 0.110F, 0.084F),
             0.060F);
    solid = fuse(
        solid, egg(q, {-0.240F, 0.522F, 0.030F}, {0.104F, 0.112F, 0.074F}), 0.050F);
    float const flank = ramp(-0.170F, -0.110F, p.x()) * ramp(0.130F, 0.060F, p.x()) *
                        ramp(0.625F, 0.560F, p.y()) * ramp(0.395F, 0.440F, p.y());
    solid += 0.0100F * flank * (1.0F - pleat((p.x() * 118.0F) + (p.y() * 34.0F)));
    for (int i = 0; i < 4; ++i) {
      float const x = -0.190F + (0.074F * static_cast<float>(i));
      solid = fuse(
          solid,
          limb(q, {x, 0.448F, 0.040F}, {x + 0.004F, 0.398F, 0.050F}, 0.026F, 0.0110F),
          0.014F);
    }

    float fore =
        limb(q, {0.160F, 0.490F, 0.078F}, {0.186F, 0.290F, 0.080F}, 0.066F, 0.041F);
    fore = fuse(
        fore,
        limb(q, {0.186F, 0.290F, 0.080F}, {0.196F, 0.070F, 0.080F}, 0.040F, 0.030F),
        0.016F);
    float hind =
        limb(q, {-0.238F, 0.500F, 0.070F}, {-0.176F, 0.342F, 0.090F}, 0.088F, 0.056F);
    hind = fuse(
        hind,
        limb(q, {-0.176F, 0.342F, 0.090F}, {-0.292F, 0.196F, 0.086F}, 0.054F, 0.032F),
        0.020F);
    hind = fuse(
        hind,
        limb(q, {-0.292F, 0.196F, 0.086F}, {-0.258F, 0.060F, 0.086F}, 0.032F, 0.028F),
        0.014F);
    solid = fuse(solid, std::min(fore, hind), 0.034F);
    solid = fuse(solid,
                 std::min(paw(q - QVector3D(0.216F, 0.0F, 0.080F)),
                          paw(q - QVector3D(-0.236F, 0.0F, 0.086F))),
                 0.012F);

    static Path<8> const tail = bend<8>(
        {-0.318F, 0.566F, 0.0F}, {-0.428F, 0.520F, 0.010F}, {-0.392F, 0.250F, 0.036F});
    float const brush = egg(p, {-0.400F, 0.330F, 0.028F}, {0.036F, 0.110F, 0.036F}) +
                        (0.008F * (1.0F - pleat((p.y() * 70.0F) + (p.z() * 60.0F))));
    solid = fuse(solid, fuse(cord(p, tail, 0.032F, 0.022F), brush, 0.020F), 0.022F);
    return fuse(solid, mane(p), 0.012F);
  }

  [[nodiscard]] static auto paw(const QVector3D& q) -> float {
    float const toes =
        0.008F * (1.0F - pleat((q.z() * 170.0F) + 3.1416F)) * ramp(0.0F, 0.03F, q.x());
    return std::max(egg(q, {0.0F, 0.028F, 0.0F}, {0.056F, 0.034F, 0.038F}) + toes,
                    -q.y() - 0.004F);
  }

  // The hair of her neck lies in rows of curls, one like the other.
  [[nodiscard]] auto mane(const QVector3D& p) const -> float {
    float const t = along(p, withers, nape);
    QVector3D const from = p - (withers + ((nape - withers) * t));
    float const around = std::atan2(
        from.z(), QVector3D::dotProduct(from, QVector3D(-0.72F, 0.69F, 0.0F)));
    float const row = (length_of(p - nape) - 0.020F) / 0.050F;
    float const level = std::floor(row);
    float const within = row - level;
    float const lock = pleat((around * 12.0F) + (level * 3.1416F));
    float const swell = std::sqrt(std::clamp(within * 1.8F, 0.0F, 1.0F)) *
                        ramp(1.02F, 0.66F, within - (0.24F * lock) + 0.14F);
    return length_of(from) - mix(0.100F, 0.079F, t) - (0.019F * lock * swell) + 0.004F;
  }

  [[nodiscard]] auto mask(const QVector3D& p) const -> float {
    QVector3D const at = head.local(p) / k_head;
    QVector3D const q(at.x(), at.y(), std::abs(at.z()));
    float solid = egg(q, {0.000F, 0.010F, 0.0F}, {0.088F, 0.070F, 0.074F});
    solid =
        fuse(solid, egg(q, {-0.040F, -0.030F, 0.0F}, {0.070F, 0.080F, 0.082F}), 0.040F);
    solid =
        fuse(solid,
             limb(q, {0.050F, 0.002F, 0.0F}, {0.168F, -0.020F, 0.0F}, 0.047F, 0.027F),
             0.030F);
    solid = fuse(
        solid, egg(q, {0.150F, -0.034F, 0.016F}, {0.032F, 0.020F, 0.018F}), 0.012F);
    solid =
        fuse(solid, egg(q, {0.190F, -0.008F, 0.0F}, {0.014F, 0.013F, 0.018F}), 0.006F);
    // She shows her teeth.
    float const jaw =
        limb(q, {0.030F, -0.060F, 0.0F}, {0.136F, -0.092F, 0.0F}, 0.032F, 0.018F);
    solid = fuse(solid, jaw, 0.012F);
    solid = cut_away(
        solid,
        limb(q, {0.200F, -0.064F, 0.0F}, {0.064F, -0.050F, 0.040F}, 0.0125F, 0.0060F),
        0.006F);
    solid = cut_away(
        solid,
        limb(q, {0.180F, -0.066F, 0.0F}, {0.070F, -0.048F, 0.0F}, 0.0145F, 0.0100F),
        0.006F);
    // A knitted brow over deep eyes, wrinkles on the bridge of the nose.
    solid = cut_away(
        solid, egg(q, {0.082F, 0.030F, 0.043F}, {0.022F, 0.014F, 0.018F}), 0.008F);
    solid = fuse(
        solid,
        limb(q, {0.094F, 0.031F, 0.012F}, {0.056F, 0.050F, 0.044F}, 0.0115F, 0.0085F),
        0.012F);
    solid = fuse(solid, ball(q, {0.066F, 0.028F, 0.041F}, 0.0135F), 0.003F);
    solid += 0.003F * (1.0F - pleat(q.x() * 260.0F)) * ramp(0.095F, 0.110F, q.x()) *
             ramp(0.160F, 0.145F, q.x()) * ramp(-0.010F, 0.004F, q.y());
    float ear =
        limb(q, {-0.030F, 0.046F, 0.050F}, {-0.022F, 0.116F, 0.074F}, 0.0320F, 0.0060F);
    ear = cut_away(
        ear,
        limb(q, {0.006F, 0.060F, 0.060F}, {-0.002F, 0.106F, 0.079F}, 0.0180F, 0.0030F),
        0.005F);
    return fuse(solid, ear, 0.010F) * k_head;
  }

  // One of the boys: he kneels in a long shirt and reaches up for his breakfast.
  [[nodiscard]] static auto boy(const QVector3D& at) -> float {
    constexpr std::array<Girth, 6> k_shirt{{{0.000F, 0.090F, 0.092F, -0.012F, 0.000F},
                                            {0.040F, 0.084F, 0.086F, -0.010F, 0.000F},
                                            {0.110F, 0.062F, 0.066F, -0.002F, 0.000F},
                                            {0.170F, 0.058F, 0.064F, 0.000F, 0.000F},
                                            {0.200F, 0.044F, 0.054F, 0.000F, 0.000F},
                                            {0.222F, 0.026F, 0.030F, 0.000F, 0.000F}}};
    QVector3D const q(at.x(), at.y(), std::abs(at.z()));
    Drape const cloth = drape(at, k_shirt);
    float solid = cloth.distance + (0.0110F * ramp(0.130F, 0.030F, at.y()) *
                                    (1.0F - pleat(cloth.bearing * 9.0F)));
    float const sash = at.y() - 0.120F;
    solid = fuse(solid,
                 std::sqrt((cloth.distance * cloth.distance) + (sash * sash)) - 0.0095F,
                 0.004F);
    float reach =
        limb(q, {0.000F, 0.186F, 0.044F}, {0.034F, 0.244F, 0.080F}, 0.030F, 0.024F);
    reach = fuse(
        reach,
        limb(q, {0.034F, 0.244F, 0.080F}, {0.028F, 0.328F, 0.060F}, 0.0180F, 0.0145F),
        0.008F);
    reach = fuse(reach, ball(q, {0.028F, 0.341F, 0.057F}, 0.0190F), 0.006F);
    solid = fuse(solid,
                 limb(at, {0.0F, 0.200F, 0.0F}, {0.002F, 0.262F, 0.0F}, 0.030F, 0.027F),
                 0.010F);
    return fuse(solid, reach, 0.014F);
  }

  // His head is tipped back, and big for the rest of him as children's heads are.
  [[nodiscard]] static auto face_of_boy(const QVector3D& at) -> float {
    constexpr float k_size = 0.52F;
    Pose const face_up =
        facing({0.004F, 0.274F, 0.0F}, {0.90F, 0.43F, 0.0F}, {-0.43F, 0.90F, 0.0F});
    QVector3D const h = face_up.local(at) / k_size;
    float const curls =
        0.010F *
        pleat((std::atan2(h.y() - 0.02F, h.x() + 0.02F) * 9.0F) + (h.z() * 70.0F)) *
        pleat((h.z() * 60.0F) - (h.x() * 40.0F) + 1.2F);
    float cap = egg(h, {-0.014F, 0.042F, 0.0F}, {0.108F, 0.106F, 0.090F}) - curls;
    cap = overlap(cap, h.x() - 0.050F - (0.55F * (h.y() - 0.05F)), 0.012F);
    // The neck belongs to the body: a head thrown back leaves it behind.
    float const head_only =
        overlap(face(h, {.soft = 1.0F}), -0.118F - h.y() + (0.35F * h.x()), 0.010F);
    return fuse(head_only, cap, 0.006F) * k_size;
  }

  [[nodiscard]] auto brothers(const QVector3D& p) const -> float {
    return std::min(boy(twins[0].local(p)), boy(twins[1].local(p)));
  }

  [[nodiscard]] auto faces(const QVector3D& p) const -> float {
    return std::min(face_of_boy(twins[0].local(p)), face_of_boy(twins[1].local(p)));
  }

  void lay_teeth(Mesh& mesh) const {
    struct Fang {
      QVector3D root;
      QVector3D tip;
    };
    constexpr std::array<Fang, 4> k_fangs{
        {{{0.166F, -0.044F, 0.017F}, {0.162F, -0.074F, 0.017F}},
         {{0.132F, -0.042F, 0.026F}, {0.130F, -0.060F, 0.026F}},
         {{0.140F, -0.082F, 0.013F}, {0.142F, -0.056F, 0.015F}},
         {{0.106F, -0.076F, 0.022F}, {0.106F, -0.058F, 0.024F}}}};
    for (Fang const& fang : k_fangs) {
      for (float const side : {-1.0F, 1.0F}) {
        auto const at = [&](const QVector3D& spot) {
          return head.world(QVector3D(spot.x(), spot.y(), side * spot.z()) * k_head);
        };
        append_blade(mesh,
                     {.root = at(fang.root),
                      .tip = at(fang.tip),
                      .face = head.z * side,
                      .width = 0.0135F,
                      .thickness = 0.0110F,
                      .belly = 0.10F,
                      .root_width = 0.9F,
                      .pieces = 1});
      }
    }
  }
};

} // namespace

auto wolf_figure() -> Figure {
  auto const her = std::make_shared<const Wolf>();
  Figure figure;
  figure.size = 1.17F;
  figure.plinth = {.half_x = 0.355F, .half_z = 0.300F, .shaft = 0.300F};
  figure.add([her](const QVector3D& p) { return her->body(p); },
             {-0.47F, -0.02F, -0.17F},
             {0.42F, 0.88F, 0.18F},
             0.0095F,
             2700,
             Material::Cast);
  figure.add([her](const QVector3D& p) { return her->mask(p); },
             {0.19F, 0.62F, -0.08F},
             {0.47F, 0.93F, 0.26F},
             0.0056F,
             1000,
             Material::Cast);
  figure.add([her](const QVector3D& p) { return her->brothers(p); },
             {-0.21F, -0.02F, -0.23F},
             {0.16F, 0.38F, 0.24F},
             0.0072F,
             900,
             Material::Bronze);
  figure.add([her](const QVector3D& p) { return her->faces(p); },
             {-0.21F, 0.17F, -0.15F},
             {0.13F, 0.37F, 0.16F},
             0.0032F,
             1000,
             Material::Bronze,
             0.40F);
  figure.fittings = [her](Mesh& mesh, const Field& everything) {
    std::size_t const first = mesh.vertices.size();
    her->lay_teeth(mesh);
    weather(mesh, first, Material::Bone, everything, 0.55F);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
