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

// Hercules to the Romans and Melqart to Carthage, bearded and wreathed as Hannibal's
// family put him on their coins. The body went into the lime kiln long ago; the head
// was too heavy to move, so it leans back in the rubble and looks at the sky, and one
// finger is still making its point.
namespace Render::GL::Sculpt {

namespace {

struct Colossus {
  static constexpr float k_size = 3.06F;
  Pose head = facing(
      {-0.060F, 0.452F, -0.030F}, {0.835F, 0.545F, 0.080F}, {-0.540F, 0.835F, -0.110F});
  Field hair = curled_hair();
  Field beard = curled_beard();

  // A crack from the crown through one eye, and a flake gone from the jaw.
  [[nodiscard]] static auto damaged(const QVector3D& q, float solid) -> float {
    float const crack = std::abs(q.z() + 0.058F - (0.24F * (q.y() - 0.05F)) -
                                 (0.006F * std::sin(q.y() * 85.0F)));
    solid = cut_away(solid, std::max(crack - 0.0018F, -0.030F - q.y()), 0.003F);
    float const flake =
        ball(q, {0.030F, -0.100F, 0.078F}, 0.026F) + (0.008F * rubble(q * 5.0F));
    return cut_away(solid, flake, 0.003F);
  }

  [[nodiscard]] auto on_head(const Field& part, const QVector3D& p) const -> float {
    QVector3D const q = head.local(p) / k_size;
    return damaged(q, part(q)) * k_size;
  }

  [[nodiscard]] static auto finger(const QVector3D& p) -> float {
    Pose const pose =
        facing({0.335F, -0.120F, 0.425F}, {-0.04F, 1.0F, -0.13F}, {1.0F, 0.0F, 0.25F});
    QVector3D const q = pose.local(p);
    float solid = limb(q, {0.0F, 0.0F, 0.0F}, {0.190F, 0.004F, 0.0F}, 0.066F, 0.058F);
    solid =
        fuse(solid,
             limb(q, {0.190F, 0.004F, 0.0F}, {0.330F, 0.000F, 0.0F}, 0.057F, 0.053F),
             0.012F);
    solid =
        fuse(solid,
             limb(q, {0.330F, 0.000F, 0.0F}, {0.440F, -0.004F, 0.0F}, 0.053F, 0.044F),
             0.012F);
    float const nail =
        block(q, {0.440F, 0.052F, 0.0F}, {0.040F, 0.016F, 0.031F}, 0.012F);
    return cut_away(solid, nail, 0.006F);
  }

  // What broke off lies where it fell.
  [[nodiscard]] static auto pieces(const QVector3D& p) -> float {
    struct Piece {
      QVector3D at;
      QVector3D half;
      float turn;
    };
    std::array<Piece, 4> const k_pieces{
        {{{-0.270F, -0.060F, 0.420F}, {0.130F, 0.090F, 0.085F}, 0.35F},
         {{0.110F, -0.070F, 0.420F}, {0.080F, 0.062F, 0.070F}, -0.60F},
         {{0.420F, -0.090F, -0.330F}, {0.080F, 0.070F, 0.115F}, 0.50F},
         {{-0.430F, -0.080F, -0.350F}, {0.070F, 0.080F, 0.100F}, -0.30F}}};
    float solid = k_far;
    for (auto const& piece : k_pieces) {
      Pose const pose = facing(piece.at,
                               {std::cos(piece.turn), 0.10F, std::sin(piece.turn)},
                               {-0.10F, 1.0F, 0.08F});
      solid = std::min(solid,
                       block(pose.local(p), {}, piece.half, 0.016F) +
                           (0.012F * rubble(p * 1.3F)));
    }
    return solid;
  }

  // The triumph is still on his brow, open at the nape where it was tied.
  void lay_wreath(Mesh& mesh) const {
    constexpr int k_leaves = 7;
    for (float const side : {-1.0F, 1.0F}) {
      for (int leaf = 0; leaf < k_leaves; ++leaf) {
        float const turn = mix(
            2.05F, 0.20F, static_cast<float>(leaf) / static_cast<float>(k_leaves - 1));
        for (float const row : {-1.0F, 1.0F}) {
          auto const on_brow = [&](float bearing, float out, float up) {
            float const radius = 0.120F + out;
            return head.world(QVector3D(-0.018F + (radius * 1.05F * std::cos(bearing)),
                                        0.074F + (0.018F * std::cos(bearing)) + up,
                                        side * radius * 0.93F * std::sin(bearing)) *
                              k_size);
          };
          QVector3D const root = on_brow(turn + 0.14F, 0.000F, row * 0.002F);
          QVector3D const tip = on_brow(turn - 0.34F, 0.008F, row * 0.027F);
          append_blade(mesh,
                       {.root = root,
                        .tip = tip,
                        .face = unit(root - head.origin),
                        .width = 0.100F,
                        .thickness = 0.028F,
                        .belly = 0.5F,
                        .root_width = 0.30F,
                        .bow = 0.026F,
                        .pieces = 3});
        }
      }
    }
  }
};

} // namespace

auto colossus_figure() -> Figure {
  auto const him = std::make_shared<const Colossus>();
  Figure figure;
  figure.plinth = {.half_x = 0.360F, .half_z = 0.360F, .ruined = true};
  figure.add(
      [him](const QVector3D& p) {
        return him->on_head([](const QVector3D& q) { return face(q, {.years = 0.7F}); },
                            p);
      },
      {-0.56F, -0.05F, -0.46F},
      {0.56F, 1.00F, 0.42F},
      0.0095F,
      1900,
      Material::Stone,
      0.30F);
  figure.add([him](const QVector3D& p) { return him->on_head(him->hair, p); },
             {-0.58F, -0.05F, -0.48F},
             {0.50F, 1.06F, 0.44F},
             0.0115F,
             2000);
  figure.add([him](const QVector3D& p) { return him->on_head(him->beard, p); },
             {-0.05F, -0.05F, -0.42F},
             {0.58F, 0.60F, 0.40F},
             0.0115F,
             1300);
  figure.add([](const QVector3D& p) { return Colossus::finger(p); },
             {0.24F, -0.17F, 0.30F},
             {0.48F, 0.42F, 0.54F},
             0.0095F,
             300);
  figure.add([](const QVector3D& p) { return Colossus::pieces(p); },
             {-0.58F, -0.17F, -0.55F},
             {0.56F, 0.10F, 0.56F},
             0.0140F,
             420);
  figure.fittings = [him](Mesh& mesh, const Field& everything) {
    std::size_t const first = mesh.vertices.size();
    him->lay_wreath(mesh);
    weather(mesh, first, Material::Bronze, everything, 0.50F);
  };
  return figure;
}

} // namespace Render::GL::Sculpt
