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

// Minerva in arms: spear upright, one hand resting on the shield that stands at her
// side, and pushed back on her head the crested Corinthian helmet that she wears on the
// bronze thirds of an as which Rome struck from 211 BC.
namespace Render::GL::Sculpt {

namespace {

constexpr std::array<Girth, 11> k_gown{{{0.010F, 0.222F, 0.250F, 0.000F, 0.010F},
                                        {0.110F, 0.196F, 0.226F, 0.000F, 0.010F},
                                        {0.450F, 0.166F, 0.202F, 0.000F, 0.010F},
                                        {0.800F, 0.162F, 0.204F, 0.004F, 0.012F},
                                        {0.950F, 0.158F, 0.204F, 0.002F, 0.010F},
                                        {1.095F, 0.124F, 0.158F, 0.000F, 0.000F},
                                        {1.200F, 0.134F, 0.172F, 0.006F, 0.000F},
                                        {1.330F, 0.158F, 0.200F, 0.012F, 0.000F},
                                        {1.430F, 0.124F, 0.206F, -0.004F, 0.000F},
                                        {1.500F, 0.086F, 0.142F, -0.014F, 0.000F},
                                        {1.560F, 0.062F, 0.074F, -0.016F, 0.000F}}};

// The upper cloth doubled over the belt and falling to the hips.
constexpr std::array<Girth, 5> k_overfold{{{0.730F, 0.226F, 0.262F, 0.004F, 0.010F},
                                           {0.860F, 0.204F, 0.246F, 0.004F, 0.010F},
                                           {1.000F, 0.176F, 0.216F, 0.002F, 0.006F},
                                           {1.090F, 0.136F, 0.170F, 0.000F, 0.000F},
                                           {1.130F, 0.126F, 0.160F, 0.000F, 0.000F}}};

struct Minerva {
  static constexpr float k_head = 1.08F;
  static constexpr float k_hand = 1.16F;
  Pose head =
      facing({0.034F, 1.695F, 0.004F}, {1.0F, -0.04F, -0.16F}, {0.0F, 1.0F, 0.0F});
  QVector3D right_elbow{0.095F, 1.250F, 0.318F};
  QVector3D right_wrist{0.175F, 1.500F, 0.262F};
  Pose fist = facing(right_wrist, {0.80F, 0.10F, 0.60F}, {-0.60F, 0.0F, 0.80F});
  static constexpr float k_shield = 0.385F;
  // The shield stands before her left hip and turns its face to the visitor.
  Pose shield =
      facing({0.168F, 0.478F, -0.272F}, {0.0F, 1.0F, 0.0F}, {0.56F, 0.10F, -0.82F});
  QVector3D rim = shield.world({k_shield, 0.006F, 0.0F});
  Pose palm = facing(rim + QVector3D(-0.052F, 0.030F, -0.030F),
                     {0.83F, -0.14F, 0.50F},
                     {0.16F, 0.98F, 0.0F});
  QVector3D left_wrist = palm.origin;
  QVector3D left_elbow{-0.020F, 1.168F, -0.296F};

  // Where the spear crosses the closed hand.
  [[nodiscard]] auto spear_foot() const -> QVector3D {
    QVector3D const at = fist.world({0.062F * k_hand, -0.030F * k_hand, 0.0F});
    return {at.x(), 0.0F, at.z()};
  }

  [[nodiscard]] static auto gown(const QVector3D& p) -> float {
    Drape const skirt = drape(p, k_gown);
    // Straight flutes hide the leg that bears her weight; the other knee shows.
    float const leg = std::min(
        limb(p, {0.030F, 0.900F, -0.090F}, {0.142F, 0.500F, -0.112F}, 0.098F, 0.078F),
        limb(p, {0.142F, 0.500F, -0.112F}, {0.070F, 0.070F, -0.140F}, 0.078F, 0.058F));
    float const turn =
        skirt.bearing + (0.12F * std::sin((3.0F * skirt.bearing) + 0.4F));
    float const depth = mix(0.036F, 0.010F, ramp(0.20F, 1.05F, p.y())) *
                        ramp(1.12F, 1.02F, p.y()) * ramp(-0.020F, 0.055F, leg + 0.030F);
    float body = skirt.distance + (depth * (1.0F - pleat((turn * 14.0F) + 0.7F)));
    body = fuse(body, leg, 0.045F);
    // Cloth pulled towards the shoulder pins.
    float const gather = 0.010F * (1.0F - pleat((skirt.bearing * 11.0F) + 1.1F)) *
                         ramp(1.12F, 1.22F, p.y()) * ramp(1.50F, 1.38F, p.y());
    body += gather;

    Drape const upper = drape(p, k_overfold);
    float const sway = upper.bearing + (0.10F * std::sin(2.0F * upper.bearing));
    float const crease = pleat((sway * 9.0F) + 2.0F);
    float const hem =
        0.795F + (0.040F * crease) + (0.030F * std::sin(upper.bearing + 0.7F));
    float overfold = upper.distance +
                     (mix(0.026F, 0.008F, ramp(0.80F, 1.08F, p.y())) * (1.0F - crease));
    overfold = overlap(overfold, hem - p.y(), 0.010F);
    body = fuse(body, overfold, 0.008F);

    float const belt = std::sqrt((skirt.distance * skirt.distance) +
                                 ((p.y() - 1.108F) * (p.y() - 1.108F)));
    body = fuse(body, belt - 0.017F, 0.006F);
    return fuse(body, aegis(p, skirt), 0.006F);
  }

  // The goatskin over her breast, its edge a row of snakes.
  [[nodiscard]] static auto aegis(const QVector3D& p, const Drape& chest) -> float {
    float const coil = 0.016F * std::sin(chest.bearing * 26.0F);
    float const lower =
        1.205F + (0.62F * std::max(std::abs(p.z()) - 0.02F, 0.0F)) + coil;
    float const shell =
        chest.distance - 0.013F - (0.006F * std::cos(chest.bearing * 26.0F));
    return overlap(overlap(shell, lower - p.y(), 0.010F), p.y() - 1.490F, 0.010F);
  }

  [[nodiscard]] auto arms(const QVector3D& p) const -> float {
    return std::min(arm(p, {0.000F, 1.440F, 0.196F}, right_elbow, right_wrist, 0.96F),
                    arm(p, {0.000F, 1.440F, -0.196F}, left_elbow, left_wrist, 0.96F));
  }

  [[nodiscard]] auto spear_hand(const QVector3D& p) const -> float {
    QVector3D const q = fist.local(p) / k_hand;
    return hand({q.x(), q.y(), -q.z()}, k_grip) * k_hand;
  }

  [[nodiscard]] auto shield_hand(const QVector3D& p) const -> float {
    return hand(palm.local(p) / k_hand, k_open) * k_hand;
  }

  [[nodiscard]] auto visage(const QVector3D& p) const -> float {
    return face(head.local(p) / k_head, {.soft = 0.85F}) * k_head;
  }

  [[nodiscard]] auto hair(const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_head;
    // Hair drawn back under the helmet and falling in a rope between the
    // shoulders.
    float const wave = pleat((q.y() * 95.0F) + (std::abs(q.z()) * 40.0F));
    float hair = egg(q, {-0.030F, 0.012F, 0.0F}, {0.112F, 0.098F, 0.104F});
    hair = overlap(hair, q.x() - 0.040F - (0.25F * q.y()), 0.020F) - (0.006F * wave);
    float const rope = cord(q,
                            std::array<QVector3D, 3>{{{-0.080F, -0.040F, 0.0F},
                                                      {-0.118F, -0.170F, 0.0F},
                                                      {-0.150F, -0.330F, 0.0F}}},
                            0.056F,
                            0.036F) -
                       (0.005F * wave);
    // Two waves escape from under the rim and frame her brow.
    QVector3D const m(q.x(), q.y(), std::abs(q.z()));
    static Path<6> const wave_low = bend<6>(
        {0.100F, 0.062F, 0.004F}, {0.076F, 0.052F, 0.086F}, {0.000F, 0.006F, 0.094F});
    static Path<6> const wave_high = bend<6>(
        {0.094F, 0.080F, 0.004F}, {0.070F, 0.074F, 0.090F}, {-0.020F, 0.030F, 0.098F});
    hair = fuse(hair, cord(m, wave_low, 0.0110F, 0.0130F), 0.005F);
    hair = fuse(hair, cord(m, wave_high, 0.0120F, 0.0130F), 0.005F);
    return fuse(hair, rope, 0.030F) * k_head;
  }

  // A Corinthian helmet worn on the back of the head, so that its empty mask
  // stares at the sky above her own face.
  [[nodiscard]] auto helmet(const QVector3D& p) const -> float {
    QVector3D const raw = head.local(p) / k_head;
    QVector3D const q(raw.x(), raw.y(), std::abs(raw.z()));
    float shell = egg(q, {-0.030F, 0.076F, 0.0F}, {0.128F, 0.104F, 0.112F});
    shell = overlap(shell, 0.052F + (0.22F * q.x()) - q.y(), 0.012F);
    float mask = egg(q, {0.070F, 0.092F, 0.0F}, {0.104F, 0.044F, 0.092F});
    mask = overlap(mask, 0.066F + (0.05F * q.x()) - q.y(), 0.010F);
    mask = cut_away(
        mask, egg(q, {0.112F, 0.130F, 0.036F}, {0.026F, 0.022F, 0.018F}), 0.006F);
    shell = fuse(shell, mask, 0.024F);
    float const flare = egg(q, {-0.092F, 0.030F, 0.0F}, {0.066F, 0.074F, 0.098F});
    shell = fuse(shell, flare, 0.030F);

    // The crest: a stiff brush over the crown that sweeps down behind.
    float const x = q.x() + 0.030F;
    float const y = q.y() - 0.070F;
    float const around = std::atan2(y, x);
    float const turn = around < -1.7F ? around + 6.2831853F : around;
    float const height = mix(0.182F, 0.232F, ramp(0.55F, 1.75F, turn)) -
                         (0.040F * ramp(2.5F, 3.9F, turn));
    float const bristles = 0.0045F * pleat(turn * 26.0F);
    float const brush = std::max({std::sqrt((x * x) + (y * y)) - height,
                                  0.080F - std::sqrt((x * x) + (y * y)),
                                  q.z() - 0.018F - bristles,
                                  (0.62F - turn) * 0.16F,
                                  (turn - 4.05F) * 0.16F});
    return fuse(shell, brush, 0.010F) * k_head;
  }

  [[nodiscard]] auto shield_solid(const QVector3D& p) const -> float {
    QVector3D const q = shield.local(p);
    float const reach = std::sqrt((q.x() * q.x()) + (q.z() * q.z()));
    return std::max(reach - k_shield, std::abs(q.y() - 0.010F) - 0.012F);
  }

  [[nodiscard]] static auto base(const QVector3D& p) -> float {
    float const foot = egg(p, {0.205F, 0.026F, -0.112F}, {0.098F, 0.038F, 0.044F});
    float const other = egg(p, {0.175F, 0.026F, 0.110F}, {0.095F, 0.038F, 0.044F});
    return std::min(foot, other);
  }

  // The Gorgon's head, tongue out, with a ruff of snakes.
  Pose gorgon = facing({0.176F, 1.330F, 0.0F}, {1.0F, 0.12F, 0.0F}, {0.0F, 1.0F, 0.0F});

  [[nodiscard]] auto gorgoneion(const QVector3D& p) const -> float {
    QVector3D const raw = gorgon.local(p);
    QVector3D const q(raw.x(), raw.y(), std::abs(raw.z()));
    float const out = std::sqrt((q.y() * q.y()) + (q.z() * q.z()));
    float const around = std::atan2(q.z(), q.y());
    float solid = egg(q, {0.0F, 0.0F, 0.0F}, {0.030F, 0.050F, 0.048F});
    float const snakes =
        std::sqrt(((out - 0.056F) * (out - 0.056F)) + (q.x() * q.x())) -
        (0.009F + (0.008F * pleat(around * 9.0F)));
    solid = fuse(solid, snakes, 0.004F);
    solid = cut_away(solid, ball(q, {0.030F, 0.010F, 0.019F}, 0.0085F), 0.004F);
    solid = cut_away(
        solid,
        limb(q, {0.030F, -0.020F, 0.0F}, {0.024F, -0.016F, 0.020F}, 0.006F, 0.004F),
        0.003F);
    return fuse(
        solid,
        limb(q, {0.024F, -0.022F, 0.0F}, {0.022F, -0.040F, 0.0F}, 0.008F, 0.005F),
        0.003F);
  }
};

} // namespace

auto minerva_figure() -> Figure {
  auto const her = std::make_shared<const Minerva>();
  Figure figure;
  figure.size = 1.09F;
  figure.plinth = {.half_x = 0.345F, .half_z = 0.345F, .shaft = 0.300F};
  figure.add([](const QVector3D& p) { return Minerva::gown(p); },
             {-0.29F, -0.01F, -0.31F},
             {0.31F, 1.62F, 0.33F},
             0.0135F,
             2150);
  figure.add([her](const QVector3D& p) { return her->visage(p); },
             {-0.14F, 1.44F, -0.15F},
             {0.22F, 1.86F, 0.15F},
             0.0038F,
             1050,
             Material::Stone,
             0.46F);
  figure.add([her](const QVector3D& p) { return her->hair(p); },
             {-0.24F, 1.30F, -0.18F},
             {0.22F, 1.86F, 0.18F},
             0.0066F,
             420);
  figure.add([her](const QVector3D& p) { return her->helmet(p); },
             {-0.32F, 1.52F, -0.18F},
             {0.26F, 2.04F, 0.18F},
             0.0080F,
             520,
             Material::Bronze);
  figure.add([her](const QVector3D& p) { return her->arms(p); },
             {-0.12F, 0.82F, -0.38F},
             {0.28F, 1.54F, 0.44F},
             0.0110F,
             300);
  figure.add([her](const QVector3D& p) { return her->spear_hand(p); },
             {0.10F, 1.41F, 0.18F},
             {0.36F, 1.60F, 0.42F},
             0.0070F,
             170);
  figure.add([her](const QVector3D& p) { return her->shield_hand(p); },
             {0.02F, 0.76F, -0.36F},
             {0.32F, 0.98F, -0.08F},
             0.0070F,
             170);
  figure.add([](const QVector3D& p) { return Minerva::base(p); },
             {0.06F, -0.02F, -0.18F},
             {0.32F, 0.08F, 0.18F},
             0.0110F,
             90);
  figure.add([her](const QVector3D& p) { return her->gorgoneion(p); },
             {0.12F, 1.24F, -0.08F},
             {0.23F, 1.42F, 0.08F},
             0.0060F,
             260,
             Material::Bronze);
  QVector3D const spear = her->spear_foot();
  QVector3D const rim(0.42F, 0.42F, 0.42F);
  figure.stand_in([her](const QVector3D& p) { return her->shield_solid(p); },
                  her->shield.origin - rim,
                  her->shield.origin + rim);
  figure.stand_in(
      [spear](const QVector3D& p) {
        return limb(p, spear, spear + QVector3D(0.0F, 1.9F, 0.0F), 0.010F, 0.010F);
      },
      spear - QVector3D(0.01F, 0.0F, 0.01F),
      spear + QVector3D(0.01F, 1.91F, 0.01F));
  figure.fittings = [her, spear](Mesh& mesh, const Field& everything) {
    std::size_t const first = mesh.vertices.size();
    constexpr std::array<Turn, 9> k_bowl{{{-0.004F, 0.000F, true},
                                          {-0.004F, 0.384F, true},
                                          {0.014F, 0.387F, true},
                                          {0.030F, 0.366F, false},
                                          {0.026F, 0.326F, true},
                                          {0.042F, 0.316F, false},
                                          {0.082F, 0.200F, false},
                                          {0.100F, 0.100F, false},
                                          {0.106F, 0.000F, false}}};
    append_turned(mesh, her->shield, k_bowl, 28);
    // A blazing sun in relief round the boss.
    constexpr std::array<Turn, 5> k_boss{{{0.090F, 0.098F, true},
                                          {0.118F, 0.092F, true},
                                          {0.118F, 0.070F, true},
                                          {0.146F, 0.048F, false},
                                          {0.156F, 0.000F, false}}};
    append_turned(mesh, her->shield, k_boss, 16);
    for (int ray = 0; ray < 12; ++ray) {
      float const turn = 6.2831853F * static_cast<float>(ray) / 12.0F;
      QVector3D const out(std::cos(turn), 0.0F, std::sin(turn));
      append_blade(
          mesh,
          {.root = her->shield.world((out * 0.084F) + QVector3D(0.0F, 0.104F, 0.0F)),
           .tip =
               her->shield.world((out * (ray % 2 == 0 ? 0.300F : 0.235F)) +
                                 QVector3D(0.0F, ray % 2 == 0 ? 0.050F : 0.074F, 0.0F)),
           .face = her->shield.y,
           .width = 0.050F,
           .thickness = 0.026F,
           .belly = 0.08F,
           .root_width = 0.9F,
           .pieces = 1});
    }
    constexpr std::array<Turn, 7> k_spear{{{0.000F, 0.000F, true},
                                           {0.000F, 0.016F, true},
                                           {1.770F, 0.013F, true},
                                           {1.775F, 0.024F, true},
                                           {1.800F, 0.026F, true},
                                           {1.860F, 0.014F, true},
                                           {1.865F, 0.000F, true}}};
    append_turned(mesh, {.origin = spear}, k_spear, 8);
    append_blade(mesh,
                 {.root = spear + QVector3D(0.0F, 1.835F, 0.0F),
                  .tip = spear + QVector3D(0.0F, 2.080F, 0.0F),
                  .face = {0.8F, 0.0F, 0.6F},
                  .width = 0.066F,
                  .thickness = 0.026F,
                  .belly = 0.30F,
                  .root_width = 0.35F,
                  .pieces = 3});
    weather(mesh, first, Material::Bronze, everything);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
