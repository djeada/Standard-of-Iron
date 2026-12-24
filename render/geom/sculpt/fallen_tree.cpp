#include "render/geom/sculpt/fallen_tree.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

#include "render/geom/sculpt/creepers.h"
#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/fittings.h"

namespace Render::GL::Sculpt {

namespace {

struct Bole {
  float x;
  float y;
  float z;
  float radius;
};

constexpr std::array<Bole, 6> k_bole{{{-1.080F, 0.268F, -0.010F, 0.262F},
                                      {-0.760F, 0.246F, 0.012F, 0.236F},
                                      {-0.300F, 0.226F, 0.030F, 0.216F},
                                      {0.200F, 0.206F, 0.024F, 0.196F},
                                      {0.640F, 0.190F, 0.000F, 0.174F},
                                      {1.000F, 0.186F, -0.012F, 0.150F}}};

// A spot seen from the heart of the trunk.
struct Around {
  float across;
  float bearing;
  float radius;
};

auto around(const QVector3D& p) -> Around {
  std::size_t next = 1;
  while (next + 1 < k_bole.size() && k_bole[next].x < p.x()) {
    ++next;
  }
  Bole const& a = k_bole[next - 1];
  Bole const& b = k_bole[next];
  float const t = ramp(a.x, b.x, p.x());
  float const y = p.y() - mix(a.y, b.y, t);
  float const z = p.z() - mix(a.z, b.z, t);
  return {std::sqrt((y * y) + (z * z)), std::atan2(z, y), mix(a.radius, b.radius, t)};
}

// An old trunk is a bundle of cords that wind round each other.
auto swell(const Around& at, float x) -> float {
  float const flare = ramp(-0.72F, -1.06F, x);
  return (0.024F * std::sin((at.bearing * 3.0F) + (x * 3.6F) + 1.1F)) +
         (0.012F * std::sin((at.bearing * 5.0F) + (x * 4.6F) + 0.2F)) +
         (flare * 0.036F * std::sin((at.bearing * 6.0F) + 0.6F));
}

auto limbs(const QVector3D& p, float skin) -> float {
  auto const branch = [&](const QVector3D& root,
                          const QVector3D& elbow,
                          const QVector3D& tip,
                          float r0,
                          float r1) {
    return cord(p, bend<5>(root, elbow, tip), r0 + skin, r1 + skin);
  };
  return std::min({branch({0.900F, 0.190F, -0.030F},
                          {1.050F, 0.200F, -0.100F},
                          {1.165F, 0.320F, -0.190F},
                          0.112F,
                          0.070F),
                   branch({0.900F, 0.180F, 0.000F},
                          {1.070F, 0.150F, 0.090F},
                          {1.200F, 0.135F, 0.190F},
                          0.115F,
                          0.076F),
                   branch({-0.430F, 0.330F, 0.010F},
                          {-0.350F, 0.500F, -0.020F},
                          {-0.200F, 0.590F, -0.080F},
                          0.098F,
                          0.056F),
                   branch({0.330F, 0.250F, 0.090F},
                          {0.440F, 0.340F, 0.190F},
                          {0.555F, 0.450F, 0.255F},
                          0.072F,
                          0.042F)});
}

// Where the bark has come away: positive inside the bare patches.
auto peeled(const QVector3D& p) -> float {
  float const rough = 0.035F * rubble(p * 0.85F);
  float const flank =
      0.270F - length_of(QVector3D(
                   (p.x() - 0.080F) * 0.50F, (p.y() - 0.360F) * 0.85F, p.z() - 0.190F));
  float const back =
      0.185F -
      length_of(QVector3D((p.x() - 0.600F) * 0.50F, p.y() - 0.330F, p.z() + 0.110F));
  float const top = p.x() - 1.010F;
  return std::max({flank, back, top}) + rough;
}

auto hollow(const QVector3D& p) -> float {
  return egg(p, {0.090F, 0.300F, 0.200F}, {0.160F, 0.092F, 0.175F}) +
         (0.012F * rubble(p * 0.9F));
}

auto wood(const QVector3D& p) -> float {
  Around const at = around(p);
  float const grain = 0.007F * pleat((at.bearing * 13.0F) + (p.x() * 7.0F) +
                                     (1.5F * std::sin(p.x() * 6.0F)));
  float solid = at.across - at.radius - swell(at, p.x()) + 0.030F - grain;
  solid = std::max({solid, p.x() - 0.985F, -1.000F - p.x()});
  solid = fuse(solid, limbs(p, -0.014F), 0.040F);
  return cut_away(solid, hollow(p), 0.018F);
}

auto bark(const QVector3D& p) -> float {
  Around const at = around(p);
  float const furrow = pleat((at.bearing * 9.0F) + (p.x() * 4.0F) +
                             (2.2F * std::sin(p.x() * 4.0F + at.bearing)));
  float solid = at.across - at.radius - swell(at, p.x()) - (0.018F * furrow) +
                (0.007F * rubble(p * 1.3F));
  solid = std::max({solid, p.x() - 1.000F, -1.010F - p.x()});
  // Knots.
  solid =
      fuse(solid, egg(p, {-0.060F, 0.330F, -0.150F}, {0.105F, 0.075F, 0.065F}), 0.050F);
  solid =
      fuse(solid, egg(p, {-0.420F, 0.150F, 0.215F}, {0.090F, 0.080F, 0.055F}), 0.050F);
  solid = fuse(solid, limbs(p, 0.0F), 0.050F);
  return overlap(solid, peeled(p) * 0.8F, 0.010F);
}

// Torn out of the ground as one plate, broad at the bole and frayed at the rim.
auto roots(const QVector3D& p) -> float {
  struct Root {
    float bearing;
    float reach;
    float curl;
    float thick;
  };
  QVector3D const heart(-0.975F, 0.262F, -0.005F);
  float solid = k_far;
  for (Root const& root : {Root{0.10F, 0.360F, -0.075F, 0.092F},
                           Root{1.10F, 0.322F, 0.060F, 0.084F},
                           Root{2.05F, 0.316F, -0.050F, 0.088F},
                           Root{4.10F, 0.312F, 0.050F, 0.084F},
                           Root{5.15F, 0.322F, -0.060F, 0.090F}}) {
    QVector3D const out(0.0F, std::cos(root.bearing), std::sin(root.bearing));
    QVector3D const side(0.0F, -out.z(), out.y());
    auto const main =
        bend<6>(heart + (out * 0.040F) + QVector3D(0.080F, 0.0F, 0.0F),
                heart + (out * (root.reach * 0.78F)) + QVector3D(-0.010F, 0.0F, 0.0F),
                heart + (out * root.reach) + (side * root.curl) +
                    QVector3D(-0.165F, 0.0F, 0.0F));
    auto const fork = bend<4>(main[3],
                              main[3] + (out * 0.060F) - (side * root.curl * 0.7F),
                              main[3] + (out * 0.072F) - (side * root.curl * 1.9F) +
                                  QVector3D(-0.060F, 0.0F, 0.0F));
    solid =
        fuse(solid,
             std::min(cord(p, main, root.thick, 0.024F), cord(p, fork, 0.046F, 0.019F)),
             0.034F);
  }
  return std::max(solid + (0.006F * rubble(p * 1.5F)), -0.040F - p.y());
}

// The soil that came up with them.
auto clod(const QVector3D& p) -> float {
  return egg(p, {-1.015F, 0.262F, -0.005F}, {0.100F, 0.255F, 0.250F}) +
         (0.028F * rubble(p * 1.1F));
}

// Three shelves of bracket fungus, one above the other.
auto brackets(const QVector3D& p) -> float {
  float solid = k_far;
  for (QVector3D const& at : {QVector3D(-0.670F, 0.385F, 0.170F),
                              QVector3D(-0.560F, 0.300F, 0.218F),
                              QVector3D(-0.700F, 0.215F, 0.232F)}) {
    float const shelf = egg(p, at, {0.116F, 0.044F, 0.100F});
    solid = std::min(solid, overlap(shelf, at.y() - 0.004F - p.y(), 0.010F));
  }
  return solid;
}

void append_breaks(Mesh& mesh, const Field& everything) {
  std::size_t const first = mesh.vertices.size();
  struct Break {
    QVector3D at;
    QVector3D way;
    float size;
  };
  int turn = 0;
  for (Break const& broken :
       {Break{{1.150F, 0.315F, -0.184F}, {0.52F, 0.70F, -0.44F}, 0.066F},
        Break{{1.170F, 0.137F, 0.180F}, {0.72F, 0.10F, 0.50F}, 0.070F},
        Break{{-0.205F, 0.588F, -0.078F}, {0.78F, 0.48F, -0.30F}, 0.056F},
        Break{{0.552F, 0.447F, 0.253F}, {0.64F, 0.62F, 0.36F}, 0.042F}}) {
    Pose const end = along_axis(broken.at, broken.way, {0.0F, 0.0F, 1.0F});
    for (int splinter = 0; splinter < 4; ++splinter) {
      float const spin =
          (1.5708F * static_cast<float>(splinter)) + (0.7F * static_cast<float>(turn));
      QVector3D const out = (end.x * std::cos(spin)) + (end.z * std::sin(spin));
      float const length =
          broken.size *
          (1.1F +
           (0.6F * std::abs(std::sin(static_cast<float>(turn + (splinter * 3))))));
      append_blade(mesh,
                   {.root = broken.at + (out * broken.size * 0.42F) -
                            (end.y * broken.size * 0.5F),
                    .tip = broken.at + (out * broken.size * 0.55F) + (end.y * length),
                    .face = out,
                    .width = broken.size * 1.25F,
                    .thickness = broken.size * 0.60F,
                    .belly = 0.20F,
                    .root_width = 0.90F,
                    .pieces = 1});
    }
    ++turn;
  }
  weather(mesh, first, Material::Heartwood, everything);
}

// Somebody lives in there, and wakes at dusk.
void append_lodger(Mesh& mesh, const Field& everything) {
  std::size_t const first = mesh.vertices.size();
  constexpr std::array<Turn, 4> k_eye{{{-0.008F, 0.000F, false},
                                       {-0.004F, 0.011F, false},
                                       {0.004F, 0.011F, false},
                                       {0.008F, 0.000F, false}}};
  for (float const x : {0.068F, 0.108F}) {
    append_turned(
        mesh,
        along_axis({x, 0.302F, 0.105F}, {0.10F, 0.35F, 1.0F}, {1.0F, 0.0F, 0.0F}),
        k_eye,
        8);
  }
  weather(mesh, first, Material::Flame, everything);
}

} // namespace

auto build_fallen_tree() -> Mesh {
  std::array<Carving, 5> const parts{{
      {bark,
       {-1.12F, -0.02F, -0.35F},
       {1.29F, 0.68F, 0.35F},
       0.0140F,
       1750,
       Material::Bark},
      {wood,
       {-1.10F, -0.02F, -0.34F},
       {1.28F, 0.66F, 0.34F},
       0.0140F,
       760,
       Material::Heartwood},
      {roots,
       {-1.24F, -0.05F, -0.36F},
       {-0.80F, 0.68F, 0.36F},
       0.0130F,
       860,
       Material::Bark},
      {clod,
       {-1.15F, -0.02F, -0.30F},
       {-0.86F, 0.56F, 0.29F},
       0.0180F,
       170,
       Material::Earth},
      {brackets,
       {-0.84F, 0.18F, 0.05F},
       {-0.42F, 0.45F, 0.35F},
       0.0105F,
       130,
       Material::Heartwood},
  }};
  Field const everything = on_ground(all_of(parts));
  Mesh mesh;
  carve_all(mesh, parts, everything);
  append_breaks(mesh, everything);
  append_lodger(mesh, everything);
  append_ivy(mesh,
             all_of(std::span(parts).first<2>()),
             {.centre = {-0.150F, 0.300F, -0.130F},
              .reach = 0.330F,
              .leaves = 66,
              .leaf = 0.082F,
              .seed = 13U,
              .limit_x = 1.300F,
              .limit_z = 0.345F});
  return mesh;
}

} // namespace Render::GL::Sculpt
