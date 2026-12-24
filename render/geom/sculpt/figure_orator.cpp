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

// A magistrate who has the crowd's ear, or thinks he has. He is cast in bronze, as
// nearly every public statue in Rome was before the loot of Greece arrived, and he
// wears what men wore there during the war with Hannibal: a toga cut short and drawn
// tight, laced boots, a close beard and no wreath. The model is the "Arringatore" in
// Florence, with a head like the "Capitoline Brutus".
namespace Render::GL::Sculpt {

namespace {

constexpr std::array<Girth, 9> k_toga{{{0.330F, 0.182F, 0.226F, 0.000F, 0.000F},
                                       {0.480F, 0.172F, 0.216F, 0.004F, 0.000F},
                                       {0.740F, 0.164F, 0.210F, 0.006F, 0.000F},
                                       {0.950F, 0.162F, 0.212F, 0.004F, -0.004F},
                                       {1.110F, 0.150F, 0.202F, 0.000F, 0.000F},
                                       {1.300F, 0.158F, 0.226F, 0.000F, 0.000F},
                                       {1.420F, 0.136F, 0.228F, -0.008F, 0.000F},
                                       {1.500F, 0.096F, 0.156F, -0.014F, 0.000F},
                                       {1.560F, 0.066F, 0.080F, -0.016F, 0.000F}}};

struct Orator {
  static constexpr std::size_t k_folds = 8;
  static constexpr float k_head = 1.12F;
  std::array<Path<19>, k_folds> folds;
  Pose head =
      facing({0.034F, 1.702F, 0.006F}, {1.0F, 0.03F, 0.26F}, {0.0F, 1.0F, 0.0F});
  QVector3D elbow{0.170F, 1.470F, 0.375F};
  QVector3D wrist{0.318F, 1.690F, 0.372F};
  Pose raised = facing(wrist, {0.60F, 0.80F, -0.02F}, {-0.80F, 0.60F, 0.0F});
  Field hair = cropped_hair();
  Field beard = cropped_beard();

  Orator() {
    // The cloth is flung over the left shoulder and pulled round under the right arm.
    // There is too little of it to hang in rolls: its folds stay narrow and taut.
    for (std::size_t i = 0; i < k_folds; ++i) {
      float const s = static_cast<float>(i) / static_cast<float>(k_folds - 1);
      float const low = mix(1.200F, 0.560F, s);
      for (std::size_t k = 0; k < folds[i].size(); ++k) {
        // From the left shoulder across the chest, lowest at the right hip, and up
        // again over the back.
        float const u = static_cast<float>(k) / static_cast<float>(folds[i].size() - 1);
        float const bearing = mix(-0.62F - (0.42F * s), 4.05F + (0.30F * s), u);
        float const sag =
            1.0F - std::pow(std::abs((u - 0.46F) / (u < 0.46F ? 0.46F : 0.54F)), 1.9F);
        float const y = mix(1.466F - (0.016F * s), low, sag);
        GirthAt const g = girth_at(k_toga, y);
        folds[i][k] = {g.centre_x + (g.half_x * std::cos(bearing)),
                       y,
                       g.centre_z + (g.half_z * std::sin(bearing))};
      }
    }
  }

  [[nodiscard]] auto robe(const QVector3D& p) const -> float {
    Drape const gown = drape(p, k_toga);
    // The free leg pushes the cloth smooth; everywhere else it falls in flutes.
    float const leg = std::min(
        limb(p, {0.030F, 0.920F, 0.092F}, {0.138F, 0.500F, 0.104F}, 0.096F, 0.076F),
        limb(p, {0.138F, 0.500F, 0.104F}, {0.100F, 0.200F, 0.128F}, 0.076F, 0.062F));
    float const depth = mix(0.024F, 0.005F, ramp(0.30F, 1.10F, p.y())) *
                        ramp(-0.020F, 0.060F, leg + 0.030F);
    float const turn = gown.bearing + (0.20F * std::sin((2.0F * gown.bearing) + 0.8F)) +
                       (0.22F * (p.y() - 0.4F));
    float body = gown.distance + (depth * (1.0F - pleat(turn * 14.0F)));
    body = fuse(body, leg, 0.050F);
    body = fuse(body, sleeve_and_curtain(p), 0.040F);

    float cloth = k_far;
    for (std::size_t i = 0; i < k_folds; ++i) {
      // The first is the upper edge, rolled over once on itself.
      float const thick =
          i == 0 ? 0.0290F : 0.0165F + (0.0045F * static_cast<float>(i % 2));
      cloth = fuse(cloth, cord(p, folds[i], thick, thick), 0.010F);
    }
    body = fuse(body, cloth, 0.016F);

    // The hem is one long curve that climbs from his left shin to his right knee.
    float const hem = 0.352F + (0.055F * std::sin(gown.bearing + 0.35F)) -
                      (0.030F * std::cos(gown.bearing));
    body = overlap(body, hem - p.y(), 0.012F);
    // Hollow below, so that his legs stand in the shadow of the cloth.
    body = cut_away(
        body, egg(p, {0.030F, 0.300F, 0.0F}, {0.150F, 0.110F, 0.185F}), 0.010F);

    // The tunic's short sleeve on the raised arm, open at the end.
    float sleeve =
        limb(p, {0.000F, 1.446F, 0.180F}, {0.098F, 1.462F, 0.300F}, 0.084F, 0.100F);
    sleeve = cut_away(
        sleeve,
        limb(p, {0.122F, 1.466F, 0.330F}, {0.180F, 1.472F, 0.404F}, 0.068F, 0.080F),
        0.012F);
    return fuse(body, sleeve, 0.044F);
  }

  // Left arm, crooked under the cloth that falls from it in a curtain.
  [[nodiscard]] static auto sleeve_and_curtain(const QVector3D& p) -> float {
    float const arm = std::min(
        limb(p, {-0.004F, 1.430F, -0.190F}, {-0.046F, 1.150F, -0.272F}, 0.084F, 0.080F),
        limb(p, {-0.046F, 1.150F, -0.272F}, {0.150F, 1.115F, -0.268F}, 0.078F, 0.056F));
    float const drop = std::clamp((1.12F - p.y()) / 0.70F, 0.0F, 1.0F);
    // Three folds that swing outwards and end in a stepped hem.
    float const run = p.x() - 0.045F - (0.024F * drop);
    float const wave = std::sin((run * 46.0F) + 0.6F);
    float const hem = 0.470F + (0.050F * wave) + (0.55F * std::abs(run) * drop);
    float const spread = mix(0.100F, 0.134F, drop);
    float const swing = p.z() + 0.264F + (0.014F * drop) + (0.028F * wave * drop);
    QVector3D const at(run * (0.150F / spread), p.y(), swing);
    float curtain = block(at, {0.0F, 0.780F, 0.0F}, {0.150F, 0.390F, 0.034F}, 0.032F);
    curtain = overlap(curtain, hem - p.y(), 0.014F);
    return fuse(arm, curtain, 0.036F);
  }

  // Shins and the laced boots of a senator, tied off below the calf.
  [[nodiscard]] static auto boots(const QVector3D& p) -> float {
    struct Leg {
      QVector3D knee;
      QVector3D ankle;
      QVector3D toes;
    };
    constexpr std::array<Leg, 2> k_legs{{{{0.040F, 0.480F, -0.092F},
                                          {0.062F, 0.080F, -0.094F},
                                          {0.232F, 0.026F, -0.106F}},
                                         {{0.132F, 0.480F, 0.106F},
                                          {0.086F, 0.080F, 0.146F},
                                          {0.244F, 0.026F, 0.182F}}}};
    float solid = k_far;
    for (Leg const& leg : k_legs) {
      QVector3D const calf =
          leg.knee + ((leg.ankle - leg.knee) * 0.34F) + QVector3D(-0.012F, 0.0F, 0.0F);
      float shin = limb(p, leg.knee, calf, 0.058F, 0.064F);
      shin = fuse(shin, limb(p, calf, leg.ankle, 0.064F, 0.042F), 0.030F);
      QVector3D const heel = leg.ankle + QVector3D(-0.014F, -0.046F, 0.0F);
      float foot = limb(p, leg.ankle, heel, 0.047F, 0.040F);
      foot = fuse(
          foot,
          limb(p, heel + QVector3D(0.040F, 0.014F, 0.0F), leg.toes, 0.044F, 0.031F),
          0.030F);
      shin = fuse(shin, foot, 0.026F);
      // Four straps wound round the leg, and the knot they end in.
      QVector3D const down = unit(leg.ankle - calf);
      for (int strap = 0; strap < 4; ++strap) {
        QVector3D const at =
            leg.ankle - (down * (0.018F + (0.040F * static_cast<float>(strap))));
        float const wide = 0.041F + (0.0058F * static_cast<float>(strap));
        shin = fuse(
            shin,
            ring(p,
                 at,
                 unit(down + QVector3D(0.0F, 0.0F, strap % 2 == 0 ? 0.22F : -0.22F)),
                 wide,
                 0.0080F),
            0.004F);
      }
      solid = std::min(solid, std::max(shin, -0.004F - p.y()));
    }
    return solid;
  }

  [[nodiscard]] auto raised_arm(const QVector3D& p) const -> float {
    return arm(p, {0.020F, 1.452F, 0.225F}, elbow, wrist, 1.06F);
  }

  [[nodiscard]] auto palm(const QVector3D& p) const -> float {
    // The hand is carved a little large, as hands seen from below are.
    QVector3D const q = raised.local(p) / 1.18F;
    return std::min(hand({q.x(), q.y(), -q.z()}, k_open) * 1.18F,
                    limb(p, wrist, raised.world({0.030F, 0.0F, 0.0F}), 0.034F, 0.032F));
  }

  [[nodiscard]] static auto left_hand(const QVector3D& p) -> float {
    float const wrist =
        limb(p, {0.140F, 1.112F, -0.268F}, {0.215F, 1.118F, -0.268F}, 0.038F, 0.032F);
    return fuse(
        wrist, egg(p, {0.246F, 1.122F, -0.268F}, {0.046F, 0.042F, 0.036F}), 0.020F);
  }

  // A head of its own size and turn, asked for by one of its parts.
  [[nodiscard]] auto on_head(const Field& part, const QVector3D& p) const -> float {
    return part(head.local(p) / k_head) * k_head;
  }
};

} // namespace

auto orator_figure() -> Figure {
  auto const him = std::make_shared<const Orator>();
  constexpr Material k_cast = Material::Cast;
  Figure figure;
  figure.size = 1.10F;
  figure.plinth = {.half_x = 0.315F, .half_z = 0.315F, .shaft = 0.300F};
  figure.add([him](const QVector3D& p) { return him->robe(p); },
             {-0.34F, 0.26F, -0.36F},
             {0.36F, 1.64F, 0.44F},
             0.0115F,
             2500,
             k_cast);
  figure.add([](const QVector3D& p) { return Orator::boots(p); },
             {-0.05F, -0.02F, -0.18F},
             {0.30F, 0.46F, 0.24F},
             0.0080F,
             560,
             k_cast);
  figure.add(
      [him](const QVector3D& p) {
        return him->on_head([](const QVector3D& q) { return face(q, {.years = 0.8F}); },
                            p);
      },
      {-0.13F, 1.46F, -0.14F},
      {0.21F, 1.88F, 0.18F},
      0.0040F,
      1150,
      k_cast,
      0.44F);
  figure.add([him](const QVector3D& p) { return him->on_head(him->hair, p); },
             {-0.17F, 1.54F, -0.16F},
             {0.20F, 1.92F, 0.18F},
             0.0056F,
             850,
             k_cast,
             0.10F);
  figure.add([him](const QVector3D& p) { return him->on_head(him->beard, p); },
             {-0.02F, 1.54F, -0.14F},
             {0.20F, 1.72F, 0.16F},
             0.0038F,
             640,
             k_cast,
             0.30F);
  figure.add([him](const QVector3D& p) { return him->raised_arm(p); },
             {-0.06F, 1.36F, 0.14F},
             {0.40F, 1.74F, 0.46F},
             0.0100F,
             150,
             k_cast);
  figure.add([him](const QVector3D& p) { return him->palm(p); },
             {0.24F, 1.62F, 0.26F},
             {0.50F, 1.94F, 0.48F},
             0.0060F,
             330,
             k_cast);
  figure.add([](const QVector3D& p) { return Orator::left_hand(p); },
             {0.08F, 1.04F, -0.33F},
             {0.32F, 1.19F, -0.21F},
             0.0080F,
             60,
             k_cast);
  figure.fittings = [him](Mesh& mesh, const Field& everything) {
    std::size_t const first = mesh.vertices.size();
    constexpr std::array<Turn, 6> k_scroll{{{0.000F, 0.000F, true},
                                            {0.000F, 0.026F, true},
                                            {0.016F, 0.026F, true},
                                            {0.016F, 0.021F, true},
                                            {0.250F, 0.021F, true},
                                            {0.250F, 0.000F, true}}};
    append_turned(
        mesh,
        facing({0.232F, 1.005F, -0.274F}, {1.0F, -0.15F, 0.0F}, {0.15F, 1.0F, 0.05F}),
        k_scroll,
        8);
    weather(mesh, first, k_cast, everything);
    append_inlaid_eyes(mesh, him->head, Orator::k_head);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
