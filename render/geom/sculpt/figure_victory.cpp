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

// Victory as the third century knew her: she has just landed on the bow of a warship,
// her dress still full of wind, with a palm on her arm and a wreath for whoever has
// earned it. The ram is of the pattern that was lost by the dozen off the Aegates in
// 241 BC. She got her globe only from Octavian, two centuries later.
namespace Render::GL::Sculpt {

namespace {

constexpr std::array<Girth, 10> k_gown{{{0.270F, 0.262F, 0.246F, -0.215F, 0.000F},
                                        {0.420F, 0.222F, 0.216F, -0.152F, 0.000F},
                                        {0.700F, 0.164F, 0.184F, -0.060F, 0.000F},
                                        {1.000F, 0.140F, 0.180F, 0.002F, 0.000F},
                                        {1.160F, 0.140F, 0.182F, 0.018F, 0.000F},
                                        {1.310F, 0.110F, 0.140F, 0.030F, 0.000F},
                                        {1.475F, 0.138F, 0.172F, 0.050F, 0.000F},
                                        {1.580F, 0.108F, 0.178F, 0.044F, 0.000F},
                                        {1.645F, 0.074F, 0.120F, 0.040F, 0.000F},
                                        {1.700F, 0.054F, 0.064F, 0.044F, 0.000F}}};

constexpr std::array<Girth, 4> k_overfold{{{1.010F, 0.196F, 0.232F, -0.018F, 0.000F},
                                           {1.140F, 0.168F, 0.208F, 0.008F, 0.000F},
                                           {1.290F, 0.120F, 0.150F, 0.028F, 0.000F},
                                           {1.340F, 0.112F, 0.142F, 0.032F, 0.000F}}};

struct Victory {
  static constexpr float k_head = 0.98F;
  static constexpr float k_hand = 1.10F;
  Field hair = parted_hair();
  Pose head =
      facing({0.090F, 1.812F, 0.0F}, {1.0F, -0.16F, 0.10F}, {0.10F, 1.0F, 0.0F});
  QVector3D right_elbow{0.168F, 1.462F, 0.268F};
  QVector3D right_wrist{0.330F, 1.560F, 0.236F};
  Pose lifting = facing(right_wrist, {0.95F, 0.30F, 0.02F}, {-0.28F, 0.95F, 0.0F});
  QVector3D left_elbow{0.004F, 1.350F, -0.262F};
  QVector3D left_wrist{0.180F, 1.290F, -0.262F};
  Pose holding = facing(left_wrist, {0.96F, -0.10F, 0.24F}, {0.24F, 0.0F, -0.97F});

  // The front of both wings, as (back, up) from the shoulder blade.
  static constexpr std::array<std::array<float, 2>, 4> k_wing_edge{
      {{0.000F, 0.000F}, {0.030F, 0.180F}, {0.100F, 0.340F}, {0.190F, 0.450F}}};

  [[nodiscard]] static auto
  wing_point(float side, float back, float up, float out) -> QVector3D {
    // Wings sweep back and apart; `out` lifts a feather off the one beneath.
    return {-0.070F - (0.780F * back) + (0.600F * out),
            1.500F + up,
            side * (0.060F + (0.600F * back) + (0.780F * out))};
  }

  [[nodiscard]] static auto wing_edge(float t) -> std::array<float, 2> {
    float const at = t * 3.0F;
    auto const i = std::min(static_cast<std::size_t>(at), std::size_t{2});
    float const f = at - static_cast<float>(i);
    return {mix(k_wing_edge[i][0], k_wing_edge[i + 1][0], f),
            mix(k_wing_edge[i][1], k_wing_edge[i + 1][1], f)};
  }

  [[nodiscard]] static auto gown(const QVector3D& p) -> float {
    Drape const skirt = drape(p, k_gown);
    float const left = std::min(
        limb(p, {0.040F, 1.100F, -0.075F}, {0.146F, 0.760F, -0.078F}, 0.090F, 0.070F),
        limb(p, {0.146F, 0.760F, -0.078F}, {0.060F, 0.420F, -0.055F}, 0.070F, 0.046F));
    float const right = std::min(
        limb(p, {0.020F, 1.100F, 0.080F}, {0.062F, 0.740F, 0.088F}, 0.090F, 0.070F),
        limb(p, {0.062F, 0.740F, 0.088F}, {-0.050F, 0.430F, 0.062F}, 0.070F, 0.046F));
    float const legs = std::min(left, right);
    float const turn =
        skirt.bearing + (0.18F * std::sin((2.0F * skirt.bearing) + 0.3F));
    float const behind = ramp(1.2F, 2.6F, std::abs(skirt.bearing));
    float const depth =
        mix(0.036F + (0.020F * behind), 0.007F, ramp(0.35F, 1.15F, p.y())) *
        ramp(1.60F, 1.40F, p.y()) * ramp(-0.020F, 0.050F, legs + 0.026F);
    float const flute = pleat(turn * 13.0F);
    float body = skirt.distance + (depth * (1.0F - flute));
    // The wind lifts the hem behind her into a train of points.
    float const hem = 0.340F + (0.130F * ramp(-0.06F, -0.44F, p.x())) -
                      (0.050F * flute * behind) +
                      (0.018F * std::sin(skirt.bearing * 9.0F));
    body = overlap(body, hem - p.y(), 0.012F);
    body = fuse(body, legs, 0.034F);

    Drape const upper = drape(p, k_overfold);
    float const crease = pleat((upper.bearing * 10.0F) + 1.6F);
    float const edge =
        1.060F + (0.034F * crease) + (0.050F * ramp(0.05F, -0.20F, p.x()));
    float overfold =
        upper.distance + (0.018F * (1.0F - crease) * ramp(1.32F, 1.12F, p.y()));
    overfold = overlap(overfold, edge - p.y(), 0.010F);
    body = fuse(body, overfold, 0.008F);
    float const belt = std::sqrt((skirt.distance * skirt.distance) +
                                 ((p.y() - 1.318F) * (p.y() - 1.318F)));
    body = fuse(body, belt - 0.015F, 0.006F);
    // Cross-bands over the breast.
    float const strap = std::abs(std::abs(p.z()) - (0.62F * (p.y() - 1.330F))) * 0.85F;
    float const band = std::max(
        std::sqrt((strap * strap) + (skirt.distance * skirt.distance)) - 0.012F,
        1.330F - p.y());
    return fuse(body, band, 0.005F);
  }

  [[nodiscard]] static auto shoulders_of_wings(const QVector3D& p) -> float {
    float solid = k_far;
    float const side = p.z() < 0.0F ? -1.0F : 1.0F;
    for (int i = 0; i < 6; ++i) {
      auto const a = wing_edge(static_cast<float>(i) / 6.0F);
      auto const b = wing_edge(static_cast<float>(i + 1) / 6.0F);
      float const thick = mix(0.042F, 0.029F, static_cast<float>(i) / 6.0F);
      solid = fuse(solid,
                   limb(p,
                        wing_point(side, a[0], a[1], 0.0F),
                        wing_point(side, b[0], b[1], 0.0F),
                        thick,
                        thick - 0.003F),
                   0.012F);
    }
    return solid;
  }

  [[nodiscard]] auto arms(const QVector3D& p) const -> float {
    float const right =
        arm(p, {0.045F, 1.578F, 0.168F}, right_elbow, right_wrist, 0.92F);
    float const left = arm(p, {0.045F, 1.578F, -0.168F}, left_elbow, left_wrist, 0.92F);
    return std::min(right, left);
  }

  [[nodiscard]] auto hands(const QVector3D& p) const -> float {
    QVector3D const up = lifting.local(p) / k_hand;
    float const right = hand({up.x(), up.y(), -up.z()}, k_grip) * k_hand;
    return std::min(right, hand(holding.local(p) / k_hand, k_grip) * k_hand);
  }

  [[nodiscard]] static auto feet(const QVector3D& p) -> float {
    float const left =
        limb(p, {0.070F, 0.405F, -0.055F}, {0.135F, 0.352F, -0.058F}, 0.040F, 0.026F);
    float const right =
        limb(p, {-0.058F, 0.420F, 0.062F}, {-0.010F, 0.372F, 0.062F}, 0.038F, 0.026F);
    return std::min(left, right);
  }

  // Half the width of the hull at deck height, and the height of the deck.
  [[nodiscard]] static auto beam(float x) -> float {
    float const t = std::clamp((x + 0.100F) / 0.470F, 0.0F, 1.0F);
    return 0.028F + (0.204F * std::sqrt(1.0F - (t * t)));
  }
  [[nodiscard]] static auto sheer(float x) -> float {
    return 0.335F + (0.105F * ramp(0.130F, 0.380F, x));
  }

  // The bow of a warship: planks, oar box, a painted eye and a curled stem.
  [[nodiscard]] static auto prow(const QVector3D& p) -> float {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    float const deck = sheer(q.x());
    float const flare = mix(0.52F, 1.0F, ramp(-0.020F, 0.290F, q.y()));
    float side = (q.z() - (beam(q.x()) * flare)) * 0.88F;
    // Two wales run round the hull and follow the deck up to the stem.
    for (float const below : {0.030F, 0.125F}) {
      side -= 0.013F * ramp(0.020F, 0.009F, std::abs(q.y() - (deck - below)));
    }
    // The sea still breaks round her foot.
    side -= 0.030F * ramp(0.075F, 0.0F, q.y()) *
            (0.45F + (0.55F * pleat((q.x() * 44.0F) + (q.y() * 30.0F))));
    float const stem = 0.330F + (0.050F * ramp(0.080F, 0.440F, q.y()));
    float hull = overlap(side, q.y() - deck, 0.010F);
    hull = overlap(hull, q.x() - stem, 0.024F);
    hull = std::max({hull, -0.400F - q.x(), -0.004F - q.y()});
    // The deck lies a hand below the rail.
    float const well = std::max({(q.z() - (beam(q.x()) * flare) + 0.024F) * 0.88F,
                                 deck - 0.016F - q.y(),
                                 q.x() - 0.300F});
    hull = cut_away(hull, well, 0.006F);

    float box = block(q, {-0.210F, 0.262F, 0.220F}, {0.190F, 0.038F, 0.062F}, 0.010F);
    box = overlap(box, (0.55F * q.x()) + q.z() - 0.232F, 0.010F);
    for (float const port : {-0.340F, -0.254F, -0.168F, -0.082F}) {
      box = cut_away(
          box, egg(q, {port, 0.262F, 0.286F}, {0.023F, 0.019F, 0.036F}), 0.004F);
    }
    hull = fuse(hull, box, 0.010F);

    float const u = (q.x() - 0.236F) / 1.65F;
    float const v = q.y() - 0.262F;
    float const out = std::sqrt((u * u) + (v * v));
    float const on_side = std::abs(side) - 0.006F;
    float const lid = std::max(std::abs(out - 0.031F) - 0.0065F, on_side);
    hull = fuse(hull, lid - 0.003F, 0.004F);

    static Path<9> const curl =
        bend<9>({0.356F, 0.380F, 0.0F}, {0.462F, 0.520F, 0.0F}, {0.352F, 0.612F, 0.0F});
    float const post = cord(q, curl, 0.034F, 0.020F);
    return fuse(
        hull, fuse(post, ball(q, {0.338F, 0.606F, 0.0F}, 0.034F), 0.012F), 0.022F);
  }

  [[nodiscard]] auto on_head(const Field& part, const QVector3D& p) const -> float {
    return part(head.local(p) / k_head) * k_head;
  }

  // Two branches of laurel tied into a ring, thick with leaves.
  Pose wreath = along_axis(lifting.world({0.060F, -0.104F, 0.0F}),
                           {0.42F, 0.05F, 0.90F},
                           {1.0F, 0.0F, 0.0F});

  [[nodiscard]] auto laurel(const QVector3D& p) const -> float {
    QVector3D const q = wreath.local(p);
    float const around = std::abs(std::atan2(q.x(), q.z()));
    float const reach = std::sqrt((q.x() * q.x()) + (q.z() * q.z())) - 0.078F;
    // Leaves overlap like scales, pointing up from the knot at the bottom.
    float const row = around * 6.0F;
    float const leaf = 1.0F - (row - std::floor(row));
    float const spread =
        0.62F + (0.38F * std::sin(3.1415927F * std::clamp(leaf, 0.0F, 1.0F)));
    float const u = reach / (1.55F * spread);
    float const v = q.y() / (0.95F * spread);
    return (std::sqrt((u * u) + (v * v)) - 0.0205F) * 0.62F;
  }

  static void lay_feathers(Mesh& mesh) {
    constexpr int k_flight = 10;
    constexpr int k_coverts = 8;
    for (float const side : {-1.0F, 1.0F}) {
      QVector3D const outward =
          unit(wing_point(side, 0.0F, 0.0F, 1.0F) - wing_point(side, 0.0F, 0.0F, 0.0F));
      auto const feather =
          [&](float t, float angle, float length, float width, float lift, int pieces) {
            auto const at = wing_edge(t);
            QVector3D const root = wing_point(side, at[0], at[1], lift);
            QVector3D const tip = wing_point(side,
                                             at[0] + (length * std::cos(angle)),
                                             at[1] + (length * std::sin(angle)),
                                             lift * 0.4F);
            append_blade(mesh,
                         {.root = root,
                          .tip = tip,
                          .face = outward,
                          .width = width,
                          .thickness = 0.026F,
                          .belly = 0.70F,
                          .root_width = 0.60F,
                          .bow = 0.022F,
                          .tip_width = 0.34F,
                          .pieces = pieces});
          };
      for (int i = 0; i < k_flight; ++i) {
        float const t = static_cast<float>(i) / static_cast<float>(k_flight - 1);
        // From the ones that hang beside her hip to the ones that point up.
        feather(mix(0.06F, 1.0F, t),
                mix(-1.32F, 0.98F, std::pow(t, 1.25F)),
                mix(0.46F, 0.31F, t) + (0.09F * std::sin(t * 3.14159F)),
                mix(0.142F, 0.112F, t),
                (i % 2 == 0) ? 0.000F : 0.013F,
                3);
      }
      for (int i = 0; i < k_coverts; ++i) {
        float const t = static_cast<float>(i) / static_cast<float>(k_coverts - 1);
        feather(mix(0.02F, 0.96F, t),
                mix(-1.20F, 0.72F, std::pow(t, 1.2F)),
                mix(0.250F, 0.165F, t),
                mix(0.124F, 0.090F, t),
                (i % 2 == 0) ? 0.030F : 0.040F,
                2);
      }
    }
  }

  void lay_gilding(Mesh& mesh) const {
    // The palm of victory lies along her left arm and over the shoulder.
    QVector3D const foot = holding.world({0.070F, -0.030F, -0.110F});
    QVector3D const crown(0.030F, 1.960F, -0.350F);
    append_blade(mesh,
                 {.root = foot,
                  .tip = crown,
                  .face = {0.0F, 0.0F, -1.0F},
                  .width = 0.024F,
                  .thickness = 0.024F,
                  .belly = 0.1F,
                  .root_width = 1.0F,
                  .bow = 0.030F,
                  .pieces = 3});
    QVector3D const spine = crown - foot;
    QVector3D const across = unit(QVector3D::crossProduct(spine, {0.0F, 0.0F, 1.0F}));
    for (int pair = 0; pair < 11; ++pair) {
      float const t = 0.32F + (0.060F * static_cast<float>(pair));
      QVector3D const root =
          foot + (spine * t) +
          (QVector3D(0.0F, 0.0F, -1.0F) * (0.030F * 4.0F * t * (1.0F - t)));
      for (float const side : {-1.0F, 1.0F}) {
        append_blade(mesh,
                     {.root = root,
                      .tip = root + (unit(spine) * 0.105F) + (across * (side * 0.078F)),
                      .face = {0.0F, 0.0F, -1.0F},
                      .width = 0.040F,
                      .thickness = 0.012F,
                      .belly = 0.4F,
                      .root_width = 0.5F,
                      .pieces = 1});
      }
    }
    // The ram: three blades a side round a solid beam, sheathed over the keel.
    append_plank(mesh, {.origin = {0.390F, 0.096F, 0.0F}}, {0.108F, 0.066F, 0.020F});
    append_plank(mesh, {.origin = {0.312F, 0.096F, 0.0F}}, {0.026F, 0.074F, 0.070F});
    for (float const fin : {0.044F, 0.096F, 0.148F}) {
      append_plank(mesh, {.origin = {0.412F, fin, 0.0F}}, {0.092F, 0.011F, 0.062F});
    }
    for (float const side : {-1.0F, 1.0F}) {
      constexpr std::array<Turn, 4> k_pupil{{{-0.010F, 0.020F, true},
                                             {0.006F, 0.018F, true},
                                             {0.012F, 0.010F, false},
                                             {0.013F, 0.000F, false}}};
      append_turned(mesh,
                    along_axis({0.236F, 0.262F, side * (beam(0.236F) * 0.985F)},
                               {0.42F, 0.0F, side},
                               {0.0F, 1.0F, 0.0F}),
                    k_pupil,
                    10);
    }
  }
};

} // namespace

auto victory_figure() -> Figure {
  auto const her = std::make_shared<const Victory>();
  Figure figure;
  figure.size = 1.06F;
  figure.plinth = {.half_x = 0.360F, .half_z = 0.275F, .shaft = 0.050F};
  figure.add([](const QVector3D& p) { return Victory::gown(p); },
             {-0.50F, 0.24F, -0.28F},
             {0.27F, 1.74F, 0.28F},
             0.0130F,
             1850);
  figure.add(
      [her](const QVector3D& p) {
        return her->on_head([](const QVector3D& q) { return face(q, {.soft = 1.0F}); },
                            p);
      },
      {-0.06F, 1.58F, -0.13F},
      {0.24F, 1.99F, 0.13F},
      0.0036F,
      1050,
      Material::Stone,
      0.46F);
  figure.add([her](const QVector3D& p) { return her->on_head(her->hair, p); },
             {-0.10F, 1.66F, -0.13F},
             {0.23F, 2.00F, 0.13F},
             0.0052F,
             700,
             Material::Stone,
             0.10F);
  figure.add([her](const QVector3D& p) { return her->arms(p); },
             {-0.08F, 1.22F, -0.34F},
             {0.40F, 1.66F, 0.36F},
             0.0110F,
             240);
  figure.add([her](const QVector3D& p) { return her->hands(p); },
             {0.14F, 1.18F, -0.36F},
             {0.50F, 1.70F, 0.34F},
             0.0070F,
             380);
  figure.add([](const QVector3D& p) { return Victory::feet(p); },
             {-0.12F, 0.31F, -0.11F},
             {0.19F, 0.48F, 0.12F},
             0.0100F,
             70);
  figure.add([](const QVector3D& p) { return Victory::shoulders_of_wings(p); },
             {-0.29F, 1.44F, -0.24F},
             {0.02F, 2.02F, 0.24F},
             0.0110F,
             200);
  figure.add([](const QVector3D& p) { return Victory::prow(p); },
             {-0.42F, -0.02F, -0.30F},
             {0.45F, 0.67F, 0.30F},
             0.0085F,
             1350);
  figure.add([her](const QVector3D& p) { return her->laurel(p); },
             her->wreath.origin - QVector3D(0.13F, 0.13F, 0.13F),
             her->wreath.origin + QVector3D(0.13F, 0.13F, 0.13F),
             0.0062F,
             420,
             Material::Bronze);
  figure.fittings = [her](Mesh& mesh, const Field& everything) {
    std::size_t first = mesh.vertices.size();
    Victory::lay_feathers(mesh);
    // Their roots are sunk into the wing, where no light would get at all.
    weather(mesh, first, Material::Stone, everything, 0.55F);
    first = mesh.vertices.size();
    her->lay_gilding(mesh);
    weather(mesh, first, Material::Bronze, everything);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
