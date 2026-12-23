#include "render/geom/sculpt/homestead.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

#include "render/geom/sculpt/creepers.h"
#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/fittings.h"
#include "render/geom/sculpt/masonry.h"

namespace Render::GL::Sculpt {

namespace {

constexpr float k_course = 0.092F;
constexpr float k_outer_x = 0.88F;
constexpr float k_outer_z = 0.72F;
constexpr float k_thick = 0.170F;
constexpr float k_ridge = 1.500F;
constexpr float k_fall = 0.560F;

auto roof_plane(float z) -> float {
  return k_ridge - (k_fall * std::abs(z));
}

// How high the masonry still stands. It breaks along its courses.
auto wall_top(const QVector3D& p) -> float {
  float const x = p.x();
  float const z = p.z();
  if (x < -0.66F) {
    return roof_plane(z) - 0.045F;
  }
  float const front = mix(1.10F, 0.42F, ramp(-0.05F, 0.74F, x));
  float const back = mix(1.10F, 0.80F, ramp(0.42F, 0.84F, x));
  float const side = mix(0.42F, 0.80F, ramp(-0.60F, 0.62F, z)) +
                     (0.34F * ramp(0.34F, 0.10F, std::abs(z - 0.06F)));
  float const standing = x > 0.66F ? side : (z < 0.0F ? front : back);
  return k_course *
         std::floor((standing + (0.050F * rubble({x * 0.8F, 0.0F, z * 0.8F}))) /
                    k_course);
}

auto openings(const QVector3D& p) -> float {
  float const door =
      block(p, {-0.120F, 0.500F, -0.640F}, {0.180F, 0.430F, 0.160F}, 0.004F);
  float const window =
      block(p, {0.250F, 0.700F, 0.640F}, {0.150F, 0.170F, 0.160F}, 0.004F);
  return std::min(door, window);
}

auto shell(const QVector3D& p) -> float {
  float const x = std::abs(p.x());
  float const z = std::abs(p.z());
  float const outside = std::max(x - k_outer_x, z - k_outer_z);
  float const inside = std::max(x - k_outer_x + k_thick, z - k_outer_z + k_thick);
  return std::max(outside, -inside);
}

auto walls(const QVector3D& p) -> float {
  // Long and short dressed stones hold the corners together.
  float const along_x = k_outer_x - std::abs(p.x());
  float const along_z = k_outer_z - std::abs(p.z());
  bool const even = std::fmod(std::floor(p.y() / (k_course * 2.0F)), 2.0F) == 0.0F;
  bool const quoin =
      along_x < (even ? 0.240F : 0.150F) && along_z < (even ? 0.150F : 0.240F);
  float solid = shell(p) + (quoin ? -0.014F : 0.008F * rubble(p * 1.1F));
  solid = std::max({solid, p.y() - wall_top(p) - (0.010F * rubble(p * 1.6F)), -p.y()});
  return std::max(solid, -openings(p));
}

auto base(const QVector3D& p) -> float {
  float const rough = 0.012F * rubble(p * 1.1F);
  float solid =
      block(p, {0.0F, 0.020F, 0.0F}, {0.960F, 0.050F, 0.790F}, 0.012F) + rough;
  solid = std::min(
      solid, block(p, {-0.120F, 0.060F, -0.660F}, {0.215F, 0.045F, 0.125F}, 0.014F));
  // Stones that rolled away from the fallen corner.
  struct Lump {
    QVector3D at;
    float size;
  };
  for (Lump const& lump : {Lump{{1.035F, 0.060F, -0.590F}, 0.088F},
                           Lump{{1.030F, 0.050F, 0.470F}, 0.075F},
                           Lump{{0.990F, 0.045F, -0.330F}, 0.058F},
                           Lump{{-1.035F, 0.050F, 0.500F}, 0.075F}}) {
    float const facet =
        block(p, lump.at, QVector3D(1.20F, 0.80F, 1.0F) * lump.size, lump.size * 0.28F);
    solid = std::min(solid, facet + (0.018F * rubble(p * 1.5F)));
  }
  return solid;
}

// The roof came down into the room and has been growing over since.
auto heap(const QVector3D& p) -> float {
  float const rough = 0.030F * rubble(p * 0.8F);
  float solid = egg(p, {0.420F, 0.060F, 0.120F}, {0.440F, 0.290F, 0.470F});
  solid =
      fuse(solid, egg(p, {-0.250F, 0.050F, 0.330F}, {0.400F, 0.140F, 0.250F}), 0.10F);
  solid = fuse(
      solid, block(p, {0.0F, 0.050F, 0.0F}, {0.730F, 0.052F, 0.570F}, 0.01F), 0.08F);
  return std::max(solid + rough,
                  std::max(std::abs(p.x()) - 0.80F, std::abs(p.z()) - 0.64F));
}

constexpr float k_tile = 0.132F;
constexpr float k_row = 0.232F;
constexpr float k_verge = -0.950F;

// Tiles went one by one, so the edge of what is left follows their grid.
constexpr std::array<int, 4> k_front_tiles{7, 7, 5, 4};
constexpr std::array<int, 4> k_back_tiles{5, 4, 4, 3};

// The roof as one plain slab: what the rest of the house is shaded by.
auto roof(const QVector3D& p) -> float {
  float const above = (p.y() - roof_plane(p.z())) * 0.872F;
  auto const row = static_cast<std::size_t>(
      std::clamp(std::abs(p.z()) / (k_row * 0.872F), 0.0F, 3.0F));
  int const kept = p.z() < 0.0F ? k_front_tiles[row] : k_back_tiles[row];
  return std::max({std::abs(above - 0.010F) - 0.028F,
                   k_verge - p.x(),
                   p.x() - k_verge - (static_cast<float>(kept) * k_tile),
                   std::abs(p.z()) - 0.790F});
}

void append_roof(Mesh& mesh) {
  for (float const side : {-1.0F, 1.0F}) {
    auto const& kept = side < 0.0F ? k_front_tiles : k_back_tiles;
    append_tiles(mesh,
                 {.origin = {k_verge, k_ridge + 0.004F, side * 0.012F},
                  .across = {1.0F, 0.0F, 0.0F},
                  .down = unit({0.0F, -k_fall, side}),
                  .columns = 7,
                  .rows = 4,
                  .width = k_tile,
                  .course = k_row * 0.940F,
                  .laid = [&kept](int column, int row) {
                    return column < kept[static_cast<std::size_t>(row)];
                  }});
  }
  append_ridge_tiles(mesh,
                     {k_verge - 0.010F, k_ridge + 0.012F, 0.0F},
                     {-0.085F, k_ridge + 0.012F, 0.0F},
                     0.062F,
                     4,
                     Material::Clay);
}

void append_timbers(Mesh& mesh, const Field& everything) {
  std::size_t const first = mesh.vertices.size();
  auto const rafter = [&](float x, float side, float reach, bool snapped) {
    QVector3D const top(x, k_ridge - 0.045F, side * 0.015F);
    float const z = side * reach;
    append_pole(mesh,
                {.a = top,
                 .b = {x + (0.012F * std::sin(x * 31.0F)), roof_plane(z) - 0.045F, z},
                 .radius_a = 0.036F,
                 .radius_b = 0.034F,
                 .snapped = snapped});
  };
  append_pole(mesh,
              {.a = {-0.930F, k_ridge - 0.055F, 0.0F},
               .b = {0.330F, k_ridge - 0.085F, 0.010F},
               .radius_a = 0.052F,
               .radius_b = 0.046F,
               .snapped = true,
               .sides = 7});
  rafter(-0.060F, -1.0F, 0.770F, false);
  rafter(0.140F, -1.0F, 0.420F, true);
  rafter(-0.300F, 1.0F, 0.770F, false);
  rafter(-0.090F, 1.0F, 0.770F, false);
  rafter(0.130F, 1.0F, 0.560F, true);
  rafter(0.290F, 1.0F, 0.200F, true);
  // The other half of the ridge beam, one end on the wall and one on the floor.
  append_pole(mesh,
              {.a = {0.800F, 1.120F, 0.060F},
               .b = {0.060F, 0.300F, -0.130F},
               .radius_a = 0.046F,
               .radius_b = 0.050F,
               .snapped = true,
               .sides = 7});
  append_pole(mesh,
              {.a = {0.640F, 0.180F, -0.300F},
               .b = {0.300F, 0.480F, 0.520F},
               .radius_a = 0.030F,
               .radius_b = 0.028F});
  append_pole(mesh,
              {.a = {0.180F, 0.190F, 0.400F},
               .b = {0.560F, 0.400F, -0.180F},
               .radius_a = 0.029F,
               .radius_b = 0.026F,
               .snapped = true});

  append_plank(mesh, {.origin = {-0.120F, 0.968F, -0.640F}}, {0.265F, 0.040F, 0.104F});
  append_plank(mesh, {.origin = {0.250F, 0.892F, 0.640F}}, {0.215F, 0.026F, 0.096F});

  // The door hangs from its upper hinge.
  Pose const door =
      facing({-0.225F, 0.500F, -0.430F}, {0.42F, 0.05F, 0.90F}, {-0.07F, 1.0F, 0.04F});
  for (int board = 0; board < 4; ++board) {
    float const at = (static_cast<float>(board) - 1.5F) * 0.078F;
    Pose plank = door;
    plank.origin = door.world({at, board == 3 ? -0.05F : 0.0F, 0.0F});
    append_plank(mesh, plank, {0.036F, board == 3 ? 0.320F : 0.385F, 0.014F});
  }
  for (float const y : {-0.240F, 0.230F}) {
    Pose batten = door;
    batten.origin = door.world({0.0F, y, 0.022F});
    append_plank(mesh, batten, {0.150F, 0.028F, 0.012F});
  }
  weather(mesh, first, Material::Timber, everything);
}

void append_pots(Mesh& mesh, const Field& everything) {
  std::size_t const first = mesh.vertices.size();
  constexpr std::array<Turn, 9> k_jar{{{0.000F, 0.000F, true},
                                       {0.000F, 0.050F, false},
                                       {0.110F, 0.112F, false},
                                       {0.220F, 0.128F, false},
                                       {0.320F, 0.096F, false},
                                       {0.352F, 0.070F, true},
                                       {0.382F, 0.088F, true},
                                       {0.382F, 0.064F, true},
                                       {0.250F, 0.000F, true}}};
  append_turned(mesh, {.origin = {1.020F, 0.0F, -0.060F}}, k_jar, 10);
  // Tiles where they landed.
  struct Shard {
    QVector3D at;
    float turn;
    float tilt;
  };
  for (Shard const& shard : {Shard{{0.180F, 0.300F, -0.120F}, 0.4F, 0.30F},
                             Shard{{0.420F, 0.375F, 0.230F}, 1.9F, 0.42F},
                             Shard{{0.560F, 0.330F, -0.060F}, 2.7F, -0.35F},
                             Shard{{0.260F, 0.300F, 0.330F}, 5.1F, 0.25F},
                             Shard{{-0.280F, 0.195F, 0.250F}, 3.6F, 0.20F},
                             Shard{{-0.020F, 0.170F, 0.060F}, 1.1F, 0.15F},
                             Shard{{0.480F, 0.250F, -0.330F}, 4.2F, 0.30F},
                             Shard{{-0.560F, 0.090F, -0.725F}, 0.3F, 0.10F},
                             Shard{{1.050F, 0.030F, 0.200F}, 2.2F, 0.10F}}) {
    QVector3D const way(std::cos(shard.turn), shard.tilt, std::sin(shard.turn));
    append_blade(mesh,
                 {.root = shard.at - (way * 0.080F),
                  .tip = shard.at + (way * 0.080F),
                  .face = {-shard.tilt * way.x(), 1.0F, -shard.tilt * way.z()},
                  .width = 0.110F,
                  .thickness = 0.050F,
                  .belly = 0.5F,
                  .root_width = 0.95F,
                  .tip_width = 0.90F,
                  .pieces = 1});
  }
  weather(mesh, first, Material::Clay, everything);
}

} // namespace

auto build_abandoned_home() -> Mesh {
  std::array<Carving, 4> const parts{{
      {walls,
       {-0.92F, 0.04F, -0.76F},
       {0.92F, 1.50F, 0.76F},
       0.0165F,
       1700,
       Material::Plaster},
      {base, {-1.16F, -0.05F, -0.82F}, {1.16F, 0.17F, 0.82F}, 0.0170F, 420},
      {heap,
       {-0.82F, 0.02F, -0.66F},
       {0.88F, 0.42F, 0.66F},
       0.0190F,
       380,
       Material::Earth},
      {roof, {-0.98F, 1.02F, -0.80F}, {-0.02F, 1.56F, 0.80F}, 0.0100F, 0},
  }};
  Field const everything = on_ground(all_of(parts));
  Mesh mesh;
  carve_all(mesh, parts, everything);
  append_roof(mesh);
  append_timbers(mesh, everything);
  append_pots(mesh, everything);
  Field const stone = all_of(std::span(parts).first<2>());
  append_ivy(mesh,
             stone,
             {.centre = {0.780F, 0.420F, 0.660F},
              .reach = 0.430F,
              .leaves = 210,
              .leaf = 0.084F,
              .seed = 5U,
              .limit_x = 1.150F,
              .limit_z = 0.815F});
  append_ivy(mesh,
             stone,
             {.centre = {-0.860F, 0.260F, -0.560F},
              .reach = 0.300F,
              .leaves = 90,
              .leaf = 0.084F,
              .seed = 11U,
              .limit_x = 1.150F,
              .limit_z = 0.815F});
  return mesh;
}

} // namespace Render::GL::Sculpt
