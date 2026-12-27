#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

#include "render/geom/sculpt/creepers.h"
#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/fittings.h"
#include "render/geom/sculpt/graveyard.h"
#include "render/geom/sculpt/masonry.h"

namespace Render::GL::Sculpt {

namespace {

enum class Cut {
  Gabled,
  Round,
  Pillar,
  Broken
};

struct Headstone {
  float x;
  float z;
  float height;
  float half_width;
  Cut cut;
  // How far the top has sunk sideways and forwards.
  float lean_x;
  float lean_z;
};

constexpr std::array<Headstone, 7> k_headstones{{
    {-0.700F, -0.640F, 0.800F, 0.170F, Cut::Gabled, -0.050F, -0.060F},
    {-0.030F, -0.700F, 0.600F, 0.155F, Cut::Round, -0.150F, 0.050F},
    {0.660F, -0.620F, 0.860F, 0.150F, Cut::Pillar, 0.090F, 0.040F},
    {-0.620F, 0.340F, 0.520F, 0.145F, Cut::Round, 0.060F, -0.170F},
    {0.080F, 0.280F, 0.700F, 0.165F, Cut::Gabled, 0.130F, 0.030F},
    {0.740F, 0.420F, 0.420F, 0.150F, Cut::Broken, -0.060F, 0.080F},
    {-0.200F, 0.800F, 0.460F, 0.130F, Cut::Broken, 0.110F, -0.050F},
}};

auto headstone(const QVector3D& p, const Headstone& stone) -> float {
  Pose const set = facing({stone.x, -0.03F, stone.z},
                          {1.0F, -stone.lean_x, 0.0F},
                          {stone.lean_x, 1.0F, stone.lean_z});
  // x across the face, y up, z towards the reader.
  QVector3D const q = set.local(p);
  float const w = stone.half_width;
  float const h = stone.height;
  float const foot =
      block(q, {0.0F, 0.045F, 0.0F}, {w + 0.045F, 0.060F, 0.100F}, 0.012F);
  if (stone.cut == Cut::Pillar) {
    // A square altar with a rolled top and a dish for the dead man's wine.
    float solid =
        block(q, {0.0F, h * 0.46F, 0.0F}, {w * 0.72F, h * 0.40F, w * 0.62F}, 0.010F);
    float const wreath =
        ring(q, {0.0F, h * 0.50F, w * 0.62F}, {0.0F, 0.0F, 1.0F}, 0.062F, 0.016F);
    solid = std::min(
        {solid,
         wreath,
         block(q, {0.0F, 0.075F, 0.0F}, {w * 0.98F, 0.075F, w * 0.88F}, 0.014F)});
    solid = std::min(
        solid,
        block(q, {0.0F, h * 0.885F, 0.0F}, {w * 0.95F, 0.034F, w * 0.84F}, 0.012F));
    for (float const side : {-1.0F, 1.0F}) {
      solid = std::min(solid,
                       limb(q,
                            {side * w * 0.80F, h * 0.955F, -w * 0.76F},
                            {side * w * 0.80F, h * 0.955F, w * 0.76F},
                            0.036F,
                            0.036F));
    }
    return std::min(solid, egg(q, {0.0F, h * 0.94F, 0.0F}, {0.070F, 0.050F, 0.070F}));
  }
  float const half_thick = 0.052F;
  float slab = std::max(std::abs(q.x()) - w, std::abs(q.z()) - half_thick);
  float top = q.y() - h;
  if (stone.cut == Cut::Gabled) {
    float const eave = h - (w * 0.62F);
    top = (q.y() - h + (0.62F * std::abs(q.x()))) * 0.85F;
    slab = overlap(slab, top, 0.008F);
    // A cornice under the gable and one along its two slopes.
    float const line = block(q,
                             {0.0F, eave - 0.022F, 0.0F},
                             {w + 0.022F, 0.020F, half_thick + 0.018F},
                             0.006F);
    float const rake = std::max({std::abs(top + 0.008F) - 0.022F,
                                 std::abs(q.x()) - w - 0.022F,
                                 std::abs(q.z()) - half_thick - 0.018F});
    slab = std::min({slab, line, rake});
    // The dead man stands in the panel with his spear.
    float panel = block(q,
                        {0.0F, (eave + 0.10F) * 0.5F, half_thick + 0.004F},
                        {w * 0.74F, (eave - 0.16F) * 0.5F, 0.020F},
                        0.004F);
    slab = std::max(slab, -panel);
    float const tall = eave - 0.20F;
    QVector3D const f = q - QVector3D(-0.012F, 0.110F, half_thick - 0.012F);
    float figure = egg(f, {0.0F, tall * 0.88F, 0.0F}, {0.030F, 0.036F, 0.022F});
    figure = fuse(figure,
                  egg(f, {0.0F, tall * 0.60F, 0.0F}, {0.054F, tall * 0.21F, 0.024F}),
                  0.014F);
    figure =
        fuse(figure,
             limb(f, {0.0F, tall * 0.50F, 0.0F}, {0.0F, 0.0F, 0.0F}, 0.050F, 0.060F),
             0.014F);
    figure = std::min(
        figure,
        limb(f, {0.078F, 0.0F, 0.0F}, {0.078F, tall * 0.98F, 0.0F}, 0.010F, 0.010F));
    figure = std::min(figure,
                      limb(f,
                           {0.030F, tall * 0.72F, 0.004F},
                           {0.078F, tall * 0.60F, 0.004F},
                           0.018F,
                           0.015F));
    slab = std::min(slab, std::max(figure, -f.z() - 0.02F));
  } else if (stone.cut == Cut::Round) {
    float const crown =
        std::sqrt((q.x() * q.x()) + ((q.y() - h + w) * (q.y() - h + w))) - w;
    top = q.y() > h - w ? crown : q.y() - h;
    slab = overlap(slab, top, 0.010F);
    float const wreath =
        ring(q, {0.0F, h - w, half_thick}, {0.0F, 0.0F, 1.0F}, w * 0.56F, 0.018F);
    float const line = block(
        q, {0.0F, h - (w * 2.15F), half_thick}, {w * 0.70F, 0.012F, 0.010F}, 0.004F);
    slab = std::min({slab, wreath, line});
  } else {
    top = (q.y() - h + 0.10F - (0.85F * q.x())) * 0.76F + (0.030F * rubble(p * 1.2F));
    slab = overlap(slab, top, 0.008F);
    float const panel = block(q,
                              {0.0F, h * 0.40F, half_thick + 0.004F},
                              {w * 0.72F, h * 0.24F, 0.016F},
                              0.004F);
    slab = std::max(slab, -panel);
  }
  return std::min(slab, foot);
}

// The kerb round the plot, with a post at each corner. Whole lengths are gone.
auto kerb(const QVector3D& p) -> float {
  float const rough = 0.010F * rubble(p * 1.2F);
  auto const length_x = [&](float x0, float x1, float z) {
    return block(
        p, {(x0 + x1) * 0.5F, 0.035F, z}, {(x1 - x0) * 0.5F, 0.075F, 0.055F}, 0.014F);
  };
  auto const length_z = [&](float z0, float z1, float x) {
    return block(
        p, {x, 0.035F, (z0 + z1) * 0.5F}, {0.055F, 0.075F, (z1 - z0) * 0.5F}, 0.014F);
  };
  float solid = std::min({length_x(-0.90F, -0.16F, -0.980F),
                          length_x(-0.13F, 0.42F, -0.985F),
                          length_x(0.46F, 0.92F, -0.975F),
                          length_z(-0.90F, -0.22F, -0.965F),
                          length_z(-0.18F, 0.40F, -0.970F),
                          length_z(-0.88F, -0.36F, 0.965F),
                          length_z(0.10F, 0.52F, 0.970F),
                          length_x(-0.88F, -0.44F, 1.000F),
                          length_x(0.30F, 0.74F, 0.995F)});
  auto const post = [&](float x, float z, float height) {
    float const shaft =
        block(p, {x, height * 0.5F, z}, {0.066F, height * 0.5F, 0.066F}, 0.010F);
    return std::min(shaft, ball(p, {x, height + 0.030F, z}, 0.060F));
  };
  solid = std::min({solid,
                    post(-0.965F, -0.980F, 0.250F),
                    post(0.965F, -0.975F, 0.250F),
                    post(-0.965F, 0.995F, 0.250F)});
  // The fourth post lies where it fell.
  solid = std::min(
      solid,
      limb(p, {0.780F, 0.050F, 0.870F}, {0.930F, 0.055F, 0.700F}, 0.060F, 0.056F));
  // Two slabs that dropped flat off their feet.
  Pose const fallen =
      facing({0.470F, 0.050F, 0.760F}, {0.88F, 0.06F, 0.34F}, {-0.05F, 1.0F, 0.05F});
  QVector3D const f = fallen.local(p);
  float slab = block(f, {}, {0.215F, 0.036F, 0.125F}, 0.012F);
  slab =
      std::max(slab, -block(f, {0.0F, 0.040F, 0.0F}, {0.160F, 0.016F, 0.080F}, 0.004F));
  slab = std::max(slab,
                  0.010F - std::abs(f.x() - 0.060F - (0.25F * f.z()) -
                                    (0.010F * std::sin(f.z() * 60.0F))));
  return std::min(solid, slab) + rough;
}

auto mounds(const QVector3D& p) -> float {
  float const rough = 0.018F * rubble(p * 0.9F);
  float solid = egg(p, {-0.700F, -0.010F, -0.230F}, {0.205F, 0.150F, 0.330F});
  solid =
      std::min(solid, egg(p, {-0.030F, -0.010F, -0.300F}, {0.200F, 0.165F, 0.320F}));
  solid = std::min(solid, egg(p, {-0.620F, -0.010F, 0.660F}, {0.170F, 0.100F, 0.250F}));
  // The third one has been pushed open from below.
  float open = egg(p, {0.665F, -0.020F, -0.220F}, {0.260F, 0.150F, 0.350F});
  open = cut_away(
      open, egg(p, {0.665F, 0.090F, -0.210F}, {0.130F, 0.180F, 0.215F}), 0.03F);
  open = std::min(open, egg(p, {0.440F, -0.010F, 0.080F}, {0.130F, 0.085F, 0.110F}));
  return std::max(std::min(solid, open) + rough, -0.06F - p.y());
}

// What came out of it got as far as one arm and half a skull.
auto riser(const QVector3D& p) -> float {
  QVector3D const elbow(0.700F, 0.020F, -0.150F);
  QVector3D const wrist(0.655F, 0.285F, -0.075F);
  auto const bone = [&](const QVector3D& a, const QVector3D& b, float r) {
    return std::min(
        {limb(p, a, b, r, r), ball(p, a, r * 1.45F), ball(p, b, r * 1.45F)});
  };
  QVector3D const apart(0.018F, 0.0F, 0.006F);
  float arm = std::min(bone(elbow - apart, wrist - (apart * 0.7F), 0.0125F),
                       bone(elbow + apart, wrist + (apart * 0.7F), 0.0115F));
  QVector3D const palm = wrist + QVector3D(-0.012F, 0.048F, 0.020F);
  arm = std::min(arm, egg(p, palm, {0.034F, 0.030F, 0.022F}));
  for (int finger = 0; finger < 4; ++finger) {
    float const spread = (static_cast<float>(finger) - 1.5F);
    QVector3D const root = palm + QVector3D(spread * 0.017F, 0.022F, 0.004F);
    QVector3D const knuckle = root + QVector3D(spread * 0.012F, 0.048F, 0.020F);
    QVector3D const tip = knuckle + QVector3D(spread * 0.003F, 0.018F, 0.044F);
    arm = std::min({arm,
                    limb(p, root, knuckle, 0.0095F, 0.0095F),
                    limb(p, knuckle, tip, 0.0092F, 0.0065F)});
  }
  QVector3D const thumb = palm + QVector3D(-0.036F, 0.004F, 0.010F);
  arm = std::min(
      {arm,
       limb(p, palm, thumb, 0.012F, 0.010F),
       limb(p, thumb, thumb + QVector3D(-0.012F, 0.036F, 0.022F), 0.0095F, 0.007F)});

  // Turned up to see who is there.
  Pose const head =
      facing({0.640F, 0.095F, -0.330F}, {-0.10F, 0.42F, 1.0F}, {0.0F, 1.0F, -0.42F});
  QVector3D q = head.local(p);
  float skull = egg(q, {-0.020F, 0.020F, 0.0F}, {0.098F, 0.085F, 0.078F});
  skull = fuse(skull,
               block(q, {0.045F, -0.050F, 0.0F}, {0.034F, 0.036F, 0.038F}, 0.020F),
               0.030F);
  q.setZ(std::abs(q.z()));
  skull = cut_away(
      skull, egg(q, {0.080F, 0.004F, 0.034F}, {0.030F, 0.024F, 0.021F}), 0.008F);
  skull = cut_away(
      skull, egg(q, {0.092F, -0.034F, 0.0F}, {0.018F, 0.016F, 0.010F}), 0.005F);
  return std::min(arm, skull);
}

// The soldier's own sword stands over him and wears his helmet.
auto helmet(const QVector3D& p) -> float {
  Pose const worn =
      facing({-0.012F, 0.560F, -0.262F}, {0.18F, -0.10F, 1.0F}, {0.10F, 1.0F, 0.06F});
  QVector3D const q = worn.local(p);
  float bowl = egg(q, {0.0F, 0.0F, 0.0F}, {0.108F, 0.118F, 0.094F});
  bowl = std::max(bowl, -0.030F - q.y());
  float const brow = ring(q, {0.0F, -0.022F, 0.0F}, {0.0F, 1.0F, 0.0F}, 0.098F, 0.014F);
  float const nape =
      std::max({egg(q, {-0.055F, -0.055F, 0.0F}, {0.085F, 0.060F, 0.090F}),
                q.x() + 0.040F,
                -0.095F - q.y()});
  float const guard = block({q.x(), q.y(), std::abs(q.z())},
                            {0.030F, -0.085F, 0.082F},
                            {0.040F, 0.062F, 0.010F},
                            0.008F);
  float const crest =
      std::max({std::abs(q.z()) - 0.013F,
                egg(q, {-0.012F, 0.035F, 0.0F}, {0.128F, 0.138F, 0.10F}),
                -0.010F - q.y()});
  return std::min({fuse(bowl, brow, 0.010F), nape, guard, crest});
}

void append_arms(Mesh& mesh, const Field& everything) {
  std::size_t first = mesh.vertices.size();
  QVector3D const point(0.000F, 0.050F, -0.262F);
  QVector3D const hilt(-0.008F, 0.420F, -0.262F);
  append_blade(mesh,
               {.root = hilt,
                .tip = point,
                .face = {0.12F, 0.0F, 1.0F},
                .width = 0.070F,
                .thickness = 0.020F,
                .belly = 0.4F,
                .root_width = 0.95F,
                .tip_width = 0.55F,
                .pieces = 2});
  weather(mesh, first, Material::Iron, everything);
  first = mesh.vertices.size();
  append_plank(mesh,
               facing(hilt, {1.0F, 0.02F, -0.12F}, {0.0F, 1.0F, 0.0F}),
               {0.066F, 0.016F, 0.020F});
  append_pole(mesh,
              {.a = hilt,
               .b = hilt + QVector3D(-0.002F, 0.115F, 0.0F),
               .radius_a = 0.017F,
               .radius_b = 0.018F});
  weather(mesh, first, Material::Bronze, everything);

  // Somebody still brings a lamp and a jug.
  first = mesh.vertices.size();
  constexpr std::array<Turn, 9> k_jug{{{0.000F, 0.000F, true},
                                       {0.000F, 0.034F, false},
                                       {0.055F, 0.066F, false},
                                       {0.115F, 0.058F, false},
                                       {0.158F, 0.026F, false},
                                       {0.185F, 0.024F, true},
                                       {0.200F, 0.036F, true},
                                       {0.200F, 0.022F, true},
                                       {0.150F, 0.000F, true}}};
  append_turned(mesh, {.origin = {-0.470F, 0.0F, -0.520F}}, k_jug, 9);
  // Another lies on its side by the fallen slab.
  append_turned(
      mesh,
      along_axis({0.200F, 0.062F, 0.660F}, {-0.75F, 0.05F, 0.62F}, {0.0F, 1.0F, 0.0F}),
      k_jug,
      9);
  weather(mesh, first, Material::Clay, everything);

  constexpr std::array<Turn, 7> k_bowl{{{0.000F, 0.000F, true},
                                        {0.000F, 0.030F, true},
                                        {0.016F, 0.020F, false},
                                        {0.034F, 0.034F, false},
                                        {0.060F, 0.052F, true},
                                        {0.060F, 0.042F, true},
                                        {0.046F, 0.000F, true}}};
  constexpr std::array<Turn, 5> k_flame{{{0.040F, 0.000F, false},
                                         {0.060F, 0.020F, false},
                                         {0.090F, 0.024F, false},
                                         {0.130F, 0.013F, false},
                                         {0.176F, 0.000F, false}}};
  for (Pose const& spot : {Pose{.origin = {-0.880F, 0.0F, -0.460F}},
                           Pose{.origin = {0.300F, 0.0F, 0.420F}}}) {
    first = mesh.vertices.size();
    append_turned(mesh, spot, k_bowl, 8);
    weather(mesh, first, Material::Bronze, everything);
    first = mesh.vertices.size();
    append_turned(mesh, spot, k_flame, 7);
    weather(mesh, first, Material::SoulFlame, everything);
  }
}

} // namespace

auto build_graves() -> Mesh {
  std::vector<Carving> parts;
  for (Headstone const& stone : k_headstones) {
    QVector3D const at(stone.x, 0.0F, stone.z);
    parts.push_back({[&stone](const QVector3D& p) { return headstone(p, stone); },
                     at + QVector3D(-0.30F, -0.02F, -0.22F),
                     at + QVector3D(0.30F, stone.height + 0.08F, 0.24F),
                     0.0105F,
                     stone.cut == Cut::Broken ? 210 : 440});
  }
  parts.push_back(
      {kerb, {-1.05F, -0.02F, -1.07F}, {1.05F, 0.36F, 1.07F}, 0.0170F, 620});
  std::size_t const stones = parts.size();
  parts.push_back({mounds,
                   {-0.95F, 0.0F, -0.66F},
                   {0.96F, 0.22F, 0.95F},
                   0.0190F,
                   420,
                   Material::Earth});
  parts.push_back({riser,
                   {0.48F, -0.02F, -0.46F},
                   {0.80F, 0.48F, 0.04F},
                   0.0072F,
                   640,
                   Material::Bone});
  parts.push_back({helmet,
                   {-0.18F, 0.38F, -0.44F},
                   {0.16F, 0.76F, -0.08F},
                   0.0085F,
                   420,
                   Material::Bronze});
  Field const everything = on_ground(all_of(parts));
  Mesh mesh;
  carve_all(mesh, parts, everything);
  append_arms(mesh, everything);
  Field const stone = all_of(std::span(parts).first(stones));
  append_ivy(mesh,
             stone,
             {.centre = {-0.780F, 0.300F, -0.700F},
              .reach = 0.300F,
              .leaves = 80,
              .leaf = 0.066F,
              .seed = 3U,
              .limit_x = 1.040F,
              .limit_z = 1.070F});
  append_ivy(mesh,
             stone,
             {.centre = {0.740F, 0.240F, 0.420F},
              .reach = 0.240F,
              .leaves = 60,
              .leaf = 0.066F,
              .seed = 17U,
              .limit_x = 1.040F,
              .limit_z = 1.070F});
  return mesh;
}

} // namespace Render::GL::Sculpt
