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

// The two beasts of the set: a lion sitting guard, and a war elephant as Hannibal's
// family struck it on their Spanish silver, with a cloaked driver and his goad.
// Towers belong to the bigger elephants of Pyrrhus and Antiochus.
namespace Render::GL::Sculpt {

namespace {

struct Lion {
  static constexpr float k_head = 1.16F;
  Pose head =
      facing({0.180F, 0.870F, 0.030F}, {1.0F, -0.04F, 0.34F}, {0.0F, 1.0F, 0.0F});
  Path<9> tail = bend<9>(
      {-0.330F, 0.110F, 0.020F}, {-0.470F, -0.010F, 0.330F}, {0.010F, 0.050F, 0.262F});

  [[nodiscard]] auto body(const QVector3D& p) const -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    float solid = egg(q, {-0.190F, 0.215F, 0.0F}, {0.195F, 0.215F, 0.165F});
    solid =
        fuse(solid,
             limb(q, {-0.160F, 0.270F, 0.0F}, {0.070F, 0.610F, 0.0F}, 0.170F, 0.165F),
             0.080F);
    solid =
        fuse(solid, egg(q, {0.120F, 0.530F, 0.0F}, {0.120F, 0.180F, 0.130F}), 0.060F);
    // Haunches folded tight against the flanks.
    solid = fuse(
        solid, egg(q, {-0.130F, 0.195F, 0.140F}, {0.178F, 0.180F, 0.084F}), 0.026F);
    solid = fuse(
        solid,
        limb(q, {-0.030F, 0.090F, 0.180F}, {-0.190F, 0.050F, 0.180F}, 0.050F, 0.046F),
        0.020F);
    solid = fuse(solid, paw(q - QVector3D(0.045F, 0.0F, 0.182F)), 0.018F);
    float const fore = std::min(
        limb(q, {0.130F, 0.540F, 0.098F}, {0.182F, 0.300F, 0.100F}, 0.078F, 0.058F),
        limb(q, {0.182F, 0.300F, 0.100F}, {0.178F, 0.060F, 0.102F}, 0.056F, 0.050F));
    solid = fuse(solid, fore, 0.034F);
    solid = fuse(solid, paw(q - QVector3D(0.215F, 0.0F, 0.104F)), 0.018F);
    float const brush = egg(p, {0.050F, 0.052F, 0.262F}, {0.085F, 0.044F, 0.042F}) +
                        (0.008F * (1.0F - pleat((p.x() * 60.0F) + (p.y() * 80.0F))));
    solid = fuse(solid, std::min(cord(p, tail, 0.034F, 0.026F), brush), 0.012F);
    return solid;
  }

  [[nodiscard]] static auto paw(const QVector3D& q) -> float {
    float solid = egg(q, {0.0F, 0.036F, 0.0F}, {0.092F, 0.046F, 0.056F});
    float const toes =
        0.012F * (1.0F - pleat((q.z() * 118.0F) + 3.1416F)) * ramp(0.0F, 0.05F, q.x());
    return std::max(solid + toes, -q.y() - 0.004F);
  }

  // Flame-shaped locks in rows that spread from the face over the shoulders.
  [[nodiscard]] auto mane(const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_head;
    float solid = egg(q, {-0.080F, 0.000F, 0.0F}, {0.158F, 0.190F, 0.176F});
    solid =
        fuse(solid, egg(q, {-0.015F, -0.190F, 0.0F}, {0.116F, 0.205F, 0.126F}), 0.070F);
    solid =
        fuse(solid, egg(q, {-0.170F, -0.170F, 0.0F}, {0.130F, 0.190F, 0.140F}), 0.070F);
    // The rows close up on themselves inside the shoulders, out of sight.
    QVector3D const from_face = q - QVector3D(0.120F, 0.010F, 0.0F);
    QVector3D const crownward(-0.785F, 0.62F, 0.0F);
    float const away = length_of(from_face);
    float const around =
        std::atan2(from_face.z(), QVector3D::dotProduct(from_face, crownward));
    float const curl = 0.10F * std::sin((away * 46.0F) + (around * 3.0F));
    float const row = (away - 0.105F) / 0.112F;
    float const level = std::floor(row);
    float const within = row - level;
    float const lock = pleat(((around + curl) * 11.0F) + (level * 3.1416F));
    // Every lock swells from its root and ends in a point over the next row.
    float const swell = std::sqrt(std::clamp(within * 1.6F, 0.0F, 1.0F)) *
                        ramp(1.02F, 0.62F, within - (0.30F * lock) + 0.18F);
    solid -= 0.040F * lock * swell;
    solid += 0.010F;
    float const opening = egg(q, {0.120F, 0.004F, 0.0F}, {0.126F, 0.122F, 0.112F});
    return cut_away(solid, opening, 0.020F) * k_head;
  }

  [[nodiscard]] auto mask(const QVector3D& p) const -> float {
    QVector3D const raw = head.local(p) / k_head;
    QVector3D const q(raw.x(), raw.y(), std::abs(raw.z()));
    float solid = egg(q, {0.000F, 0.018F, 0.0F}, {0.118F, 0.104F, 0.106F});
    solid = fuse(solid,
                 block(q, {0.108F, -0.030F, 0.0F}, {0.062F, 0.044F, 0.050F}, 0.034F),
                 0.030F);
    solid =
        fuse(solid,
             limb(q, {0.040F, 0.076F, 0.0F}, {0.158F, 0.008F, 0.0F}, 0.040F, 0.026F),
             0.026F);
    solid = fuse(
        solid,
        limb(q, {0.092F, 0.062F, 0.020F}, {0.052F, 0.054F, 0.078F}, 0.020F, 0.017F),
        0.014F);
    solid = cut_away(
        solid, egg(q, {0.112F, 0.026F, 0.054F}, {0.026F, 0.017F, 0.024F}), 0.010F);
    solid = fuse(solid, ball(q, {0.080F, 0.024F, 0.050F}, 0.0155F), 0.005F);
    solid = fuse(solid, ball(q, {0.136F, -0.036F, 0.030F}, 0.036F), 0.012F);
    solid =
        fuse(solid, egg(q, {0.168F, -0.002F, 0.0F}, {0.018F, 0.016F, 0.030F}), 0.008F);
    solid =
        fuse(solid, egg(q, {0.110F, -0.086F, 0.0F}, {0.046F, 0.026F, 0.036F}), 0.018F);
    solid = cut_away(
        solid,
        std::min(
            limb(q, {0.182F, -0.068F, 0.0F}, {0.140F, -0.066F, 0.040F}, 0.009F, 0.008F),
            limb(q,
                 {0.140F, -0.066F, 0.040F},
                 {0.080F, -0.074F, 0.062F},
                 0.008F,
                 0.006F)),
        0.006F);
    solid = cut_away(
        solid,
        limb(q, {0.196F, -0.012F, 0.0F}, {0.182F, -0.058F, 0.0F}, 0.005F, 0.005F),
        0.006F);
    solid = fuse(
        solid, egg(q, {-0.020F, 0.120F, 0.094F}, {0.024F, 0.036F, 0.034F}), 0.012F);
    return cut_away(solid,
                    egg(q, {0.004F, 0.124F, 0.098F}, {0.016F, 0.022F, 0.020F}),
                    0.008F) *
           k_head;
  }
};

struct Elephant {
  static constexpr float k_cloth_x = -0.105F;
  static constexpr float k_man = 0.42F;
  Path<13> trunk = curl();
  Pose driver =
      facing({0.086F, 1.088F, 0.0F}, {1.0F, -0.10F, 0.16F}, {0.0F, 1.0F, 0.0F});
  Field hair = cropped_hair();
  // The goad runs through his right hand.
  QVector3D goad_foot{0.128F, 0.945F, 0.118F};
  QVector3D goad_tip{0.250F, 1.200F, 0.098F};

  // Down from the brow, out, and up over the head in a trumpet.
  [[nodiscard]] static auto curl() -> Path<13> {
    Path<13> path;
    auto const low =
        bend<7>({0.312F, 0.690F, 0.0F}, {0.372F, 0.500F, 0.0F}, {0.412F, 0.660F, 0.0F});
    auto const high =
        bend<7>({0.412F, 0.660F, 0.0F}, {0.446F, 0.810F, 0.0F}, {0.350F, 1.000F, 0.0F});
    std::copy(low.begin(), low.end(), path.begin());
    std::copy(high.begin() + 1, high.end(), path.begin() + 7);
    return path;
  }

  [[nodiscard]] auto beast(const QVector3D& p) const -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    float solid = egg(q, {-0.090F, 0.565F, 0.0F}, {0.285F, 0.215F, 0.195F});
    solid =
        fuse(solid, egg(q, {0.050F, 0.590F, 0.0F}, {0.170F, 0.205F, 0.175F}), 0.060F);
    // Three pillars and one foot lifted in mid-stride.
    auto const pillar = [](const QVector3D& at, float x, float z) {
      float const leg =
          limb(at, {x, 0.480F, z}, {x + 0.008F, 0.050F, z + 0.004F}, 0.088F, 0.066F);
      float const foot = limb(at,
                              {x + 0.012F, 0.020F, z + 0.004F},
                              {x + 0.010F, 0.060F, z + 0.004F},
                              0.078F,
                              0.066F);
      return std::max(fuse(leg, foot, 0.020F), -0.004F - at.y());
    };
    float legs = std::min(pillar(q, -0.265F, 0.106F), k_far);
    if (p.z() < 0.0F) {
      legs = std::min(legs, pillar(q, 0.090F, 0.112F));
    } else {
      float lifted =
          limb(q, {0.080F, 0.500F, 0.112F}, {0.190F, 0.345F, 0.116F}, 0.088F, 0.070F);
      lifted = fuse(
          lifted,
          limb(q, {0.190F, 0.345F, 0.116F}, {0.158F, 0.180F, 0.116F}, 0.068F, 0.064F),
          0.024F);
      lifted = fuse(
          lifted,
          limb(q, {0.156F, 0.190F, 0.116F}, {0.166F, 0.140F, 0.116F}, 0.066F, 0.078F),
          0.014F);
      lifted = overlap(lifted, 0.150F - q.y() - (0.35F * (q.x() - 0.16F)), 0.014F);
      legs = std::min(legs, lifted);
    }
    solid = fuse(solid, legs, 0.050F);

    float head = egg(q, {0.235F, 0.710F, 0.0F}, {0.128F, 0.150F, 0.118F});
    head = fuse(head, ball(q, {0.215F, 0.815F, 0.042F}, 0.072F), 0.040F);
    head = fuse(head,
                limb(q, {0.285F, 0.600F, 0.0F}, {0.350F, 0.540F, 0.0F}, 0.052F, 0.026F),
                0.030F);
    head = fuse(head, ball(q, {0.330F, 0.625F, 0.050F}, 0.034F), 0.020F);
    head = cut_away(head, ball(q, {0.328F, 0.738F, 0.098F}, 0.016F), 0.012F);
    solid = fuse(solid, head, 0.050F);

    float around = 0.0F;
    float nearest = k_far;
    for (std::size_t i = 0; i + 1 < trunk.size(); ++i) {
      float const reach = length_of(p - trunk[i]);
      if (reach < nearest) {
        nearest = reach;
        around = static_cast<float>(i) + along(p, trunk[i], trunk[i + 1]);
      }
    }
    float const rings = 0.0035F * (1.0F - pleat(around * 6.2831853F * 1.5F));
    solid = fuse(solid, cord(p, trunk, 0.072F, 0.032F) + rings, 0.030F);
    auto const tail = bend<5>(
        {-0.360F, 0.620F, 0.0F}, {-0.440F, 0.520F, 0.030F}, {-0.405F, 0.300F, 0.050F});
    return fuse(solid, cord(p, tail, 0.024F, 0.016F), 0.018F);
  }

  // Gilded tusks, broad at the root and swept up at the tip.
  [[nodiscard]] static auto tusks(const QVector3D& p) -> float {
    static Path<7> const curve = bend<7>(
        {0.300F, 0.628F, 0.062F}, {0.405F, 0.480F, 0.128F}, {0.432F, 0.600F, 0.118F});
    return cord({p.x(), p.y(), std::abs(p.z())}, curve, 0.030F, 0.008F);
  }

  [[nodiscard]] static auto ears(const QVector3D& p) -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    Pose const ear =
        facing({0.150F, 0.690F, 0.178F}, {-0.52F, 0.0F, 0.85F}, {0.0F, 1.0F, 0.0F});
    QVector3D const e = ear.local(q);
    // A broad fan, ragged at the hem and dished towards the front.
    float solid = egg(e, {0.030F, -0.010F, 0.0F}, {0.122F, 0.172F, 0.024F});
    solid =
        fuse(solid, egg(e, {-0.020F, 0.075F, 0.0F}, {0.100F, 0.090F, 0.028F}), 0.030F);
    solid = cut_away(
        solid, egg(e, {0.030F, 0.000F, -0.036F}, {0.098F, 0.140F, 0.032F}), 0.010F);
    return solid + (0.006F * std::sin(e.y() * 60.0F) * ramp(0.05F, 0.13F, e.x()));
  }

  // Saddle cloth: how far off the animal's back a spot is, and how far inside the
  // edge of the cloth.
  struct OnCloth {
    float lift;
    float inside;
  };
  [[nodiscard]] static auto on_cloth(const QVector3D& p) -> OnCloth {
    float const x = std::abs(p.x() - k_cloth_x);
    float const back = egg({p.x(), p.y(), std::abs(p.z())},
                           {-0.090F, 0.565F, 0.0F},
                           {0.297F, 0.232F, 0.211F});
    float const hem = 0.500F + (0.55F * std::max(x - 0.115F, 0.0F));
    return {back, std::min(0.176F - x, p.y() - hem)};
  }

  [[nodiscard]] static auto saddle(const QVector3D& p) -> float {
    OnCloth const at = on_cloth(p);
    return overlap(at.lift, -at.inside, 0.008F);
  }

  [[nodiscard]] static auto border(const QVector3D& p) -> float {
    OnCloth const at = on_cloth(p);
    float const across = std::abs(at.inside - 0.022F) - 0.017F;
    return overlap(at.lift - 0.010F, across, 0.006F);
  }

  // He sits on the neck with his feet behind the ears.
  [[nodiscard]] auto man(const QVector3D& p) const -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    float solid =
        limb(p, {0.046F, 0.845F, 0.0F}, {0.060F, 0.985F, 0.0F}, 0.062F, 0.064F);
    solid =
        fuse(solid,
             limb(q, {0.060F, 1.000F, 0.0F}, {0.060F, 0.998F, 0.064F}, 0.036F, 0.034F),
             0.024F);
    solid =
        fuse(solid,
             limb(p, {0.064F, 1.000F, 0.0F}, {0.080F, 1.060F, 0.0F}, 0.026F, 0.024F),
             0.014F);
    float leg =
        limb(q, {0.050F, 0.845F, 0.040F}, {0.150F, 0.800F, 0.128F}, 0.046F, 0.034F);
    leg = fuse(
        leg,
        limb(q, {0.150F, 0.800F, 0.128F}, {0.116F, 0.670F, 0.158F}, 0.032F, 0.021F),
        0.012F);
    leg = fuse(
        leg,
        limb(q, {0.112F, 0.655F, 0.160F}, {0.156F, 0.640F, 0.160F}, 0.021F, 0.014F),
        0.010F);
    solid = fuse(solid, leg, 0.020F);
    solid += 0.004F * (1.0F - pleat((p.z() * 150.0F) + (p.x() * 60.0F))) *
             ramp(0.990F, 0.930F, p.y()) * ramp(0.780F, 0.830F, p.y());

    float right =
        limb(p, {0.060F, 1.000F, 0.072F}, {0.104F, 0.936F, 0.138F}, 0.030F, 0.025F);
    right = fuse(right,
                 limb(p,
                      {0.104F, 0.936F, 0.138F},
                      goad_foot + ((goad_tip - goad_foot) * 0.30F),
                      0.025F,
                      0.019F),
                 0.010F);
    right = fuse(
        right, ball(p, goad_foot + ((goad_tip - goad_foot) * 0.32F), 0.025F), 0.008F);
    float left =
        limb(p, {0.060F, 1.000F, -0.072F}, {0.112F, 0.930F, -0.112F}, 0.030F, 0.025F);
    left = fuse(
        left,
        limb(p, {0.112F, 0.930F, -0.112F}, {0.186F, 0.898F, -0.062F}, 0.024F, 0.018F),
        0.010F);
    left =
        fuse(left, egg(p, {0.200F, 0.894F, -0.052F}, {0.028F, 0.014F, 0.020F}), 0.008F);
    solid = fuse(solid, std::min(right, left), 0.014F);

    // His cloak falls from the shoulders and spreads over the back of the beast.
    float cloak =
        limb(q, {0.040F, 0.990F, 0.020F}, {-0.075F, 0.800F, 0.040F}, 0.066F, 0.094F);
    cloak += 0.012F * (1.0F - pleat((p.z() * 88.0F) + 3.1416F)) *
             ramp(1.010F, 0.900F, p.y());
    cloak = std::max(cloak, p.x() - 0.046F);
    cloak =
        fuse(cloak,
             ring(p, {0.062F, 1.018F, 0.0F}, unit({0.25F, 1.0F, 0.0F}), 0.050F, 0.019F),
             0.020F);
    return fuse(solid, cloak, 0.012F);
  }

  [[nodiscard]] auto head_of_man(const QVector3D& p) const -> float {
    QVector3D const q = driver.local(p) / k_man;
    return fuse(face(q, {.years = 0.5F}), hair(q), 0.005F) * k_man;
  }
};

} // namespace

auto lion_figure() -> Figure {
  auto const lion = std::make_shared<const Lion>();
  Figure figure;
  figure.size = 1.20F;
  figure.plinth = {.half_x = 0.358F, .half_z = 0.310F, .shaft = 0.250F};
  figure.add([lion](const QVector3D& p) { return lion->body(p); },
             {-0.46F, -0.01F, -0.26F},
             {0.34F, 0.80F, 0.32F},
             0.0120F,
             1850);
  figure.add([lion](const QVector3D& p) { return lion->mane(p); },
             {-0.24F, 0.34F, -0.28F},
             {0.42F, 1.20F, 0.34F},
             0.0110F,
             1600);
  figure.add([lion](const QVector3D& p) { return lion->mask(p); },
             {0.00F, 0.68F, -0.15F},
             {0.44F, 1.10F, 0.26F},
             0.0085F,
             850);
  return figure;
}

auto elephant_figure() -> Figure {
  auto const beast = std::make_shared<const Elephant>();
  Figure figure;
  figure.size = 1.17F;
  figure.plinth = {.half_x = 0.358F,
                   .half_z = 0.310F,
                   .shaft = 0.280F,
                   .lamps = Material::SoulFlame};
  figure.add([beast](const QVector3D& p) { return beast->beast(p); },
             {-0.46F, -0.02F, -0.23F},
             {0.50F, 1.04F, 0.23F},
             0.0120F,
             2350);
  figure.add([](const QVector3D& p) { return Elephant::ears(p); },
             {-0.02F, 0.46F, -0.34F},
             {0.26F, 0.92F, 0.34F},
             0.0085F,
             480);
  figure.add([](const QVector3D& p) { return Elephant::saddle(p); },
             {-0.30F, 0.46F, -0.24F},
             {0.09F, 0.84F, 0.24F},
             0.0095F,
             300);
  figure.add([](const QVector3D& p) { return Elephant::border(p); },
             {-0.30F, 0.46F, -0.25F},
             {0.09F, 0.84F, 0.25F},
             0.0080F,
             460,
             Material::Bronze);
  figure.add([beast](const QVector3D& p) { return beast->man(p); },
             {-0.18F, 0.61F, -0.20F},
             {0.25F, 1.10F, 0.20F},
             0.0072F,
             1050);
  figure.add([beast](const QVector3D& p) { return beast->head_of_man(p); },
             {0.02F, 1.00F, -0.06F},
             {0.15F, 1.17F, 0.06F},
             0.0026F,
             900,
             Material::Stone,
             0.36F);
  figure.add([](const QVector3D& p) { return Elephant::tusks(p); },
             {0.25F, 0.48F, -0.18F},
             {0.47F, 0.68F, 0.18F},
             0.0075F,
             260,
             Material::Bronze);
  figure.fittings = [beast](Mesh& mesh, const Field& everything) {
    std::size_t const first = mesh.vertices.size();
    QVector3D const run = beast->goad_tip - beast->goad_foot;
    append_pole(mesh,
                {.a = beast->goad_foot,
                 .b = beast->goad_tip,
                 .radius_a = 0.0095F,
                 .radius_b = 0.0085F});
    append_blade(mesh,
                 {.root = beast->goad_tip,
                  .tip = beast->goad_tip + (run * 0.18F),
                  .face = {0.0F, 0.0F, 1.0F},
                  .width = 0.030F,
                  .thickness = 0.016F,
                  .belly = 0.35F});
    append_blade(mesh,
                 {.root = beast->goad_tip,
                  .tip = beast->goad_tip + QVector3D(0.058F, -0.030F, 0.0F),
                  .face = {0.0F, 0.0F, 1.0F},
                  .width = 0.022F,
                  .thickness = 0.014F,
                  .belly = 0.20F,
                  .root_width = 0.8F});
    weather(mesh, first, Material::Bronze, everything);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
