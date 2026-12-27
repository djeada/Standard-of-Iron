#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

#include "render/geom/props/sculpted_props.h"
#include "render/geom/sculpt/creepers.h"
#include "render/geom/sculpt/field.h"
#include "render/geom/sculpt/fittings.h"
#include "render/geom/sculpt/graveyard.h"
#include "render/geom/sculpt/masonry.h"

namespace Render::GL::Sculpt {

namespace {

constexpr float k_floor = 0.240F;
constexpr float k_beam = 1.130F;
constexpr float k_eave = 1.350F;
constexpr float k_ridge = 1.800F;
constexpr float k_roof_x = 0.950F;
constexpr float k_fall = (k_ridge - k_eave) / k_roof_x;

auto box(const QVector3D& p,
         const QVector3D& low,
         const QVector3D& high,
         float round) -> float {
  return block(p, (low + high) * 0.5F, (high - low) * 0.5F, round);
}

auto steps(const QVector3D& p) -> float {
  float const worn = 0.006F * rubble(p * 0.9F);
  // Three centuries of mourners have hollowed the middle.
  float const tread =
      0.012F * std::exp(-9.0F * p.x() * p.x()) * ramp(0.60F, 0.75F, p.z());
  QVector3D const q = p + QVector3D(0.0F, tread, 0.0F);
  return std::min(
             {box(q, {-0.990F, -0.06F, -1.050F}, {0.990F, 0.080F, 1.000F}, 0.014F),
              box(q, {-0.920F, 0.00F, -0.980F}, {0.920F, 0.160F, 0.920F}, 0.012F),
              box(q, {-0.850F, 0.05F, -0.920F}, {0.850F, k_floor, 0.835F}, 0.012F)}) +
         worn;
}

auto cella(const QVector3D& p) -> float {
  float solid =
      box(p, {-0.730F, 0.15F, -0.850F}, {0.730F, k_beam + 0.04F, 0.550F}, 0.006F);
  solid = std::min(
      solid,
      box(p, {-0.765F, 0.15F, -0.885F}, {0.765F, k_floor + 0.085F, 0.585F}, 0.010F));
  for (float const x : {-0.700F, 0.700F}) {
    for (float const z : {-0.820F, 0.520F}) {
      solid = std::min(solid,
                       box(p,
                           {x - 0.085F, 0.15F, z - 0.085F},
                           {x + 0.085F, k_beam + 0.04F, z + 0.085F},
                           0.008F));
      solid = std::min(solid,
                       box(p,
                           {x - 0.105F, k_beam - 0.090F, z - 0.105F},
                           {x + 0.105F, k_beam + 0.02F, z + 0.105F},
                           0.010F));
    }
  }
  // The doorway and its frame.
  solid = std::min(solid,
                   box(p, {-0.345F, 0.20F, 0.480F}, {0.345F, 1.005F, 0.592F}, 0.008F));
  solid = std::min(solid,
                   box(p, {-0.400F, 0.985F, 0.480F}, {0.400F, 1.045F, 0.640F}, 0.008F));
  return std::max(
      solid, -box(p, {-0.262F, k_floor, 0.120F}, {0.262F, 0.930F, 0.800F}, 0.006F));
}

auto porch(const QVector3D& p) -> float {
  float solid = k_far;
  for (float const x : {-0.500F, 0.500F}) {
    solid = std::min(solid,
                     column(p,
                            {.foot = {x, k_floor - 0.006F, 0.715F},
                             .height = k_beam - k_floor + 0.012F,
                             .radius = 0.078F}));
  }
  return solid;
}

auto roof_line(float x) -> float {
  return k_ridge - (k_fall * std::abs(x));
}

auto gable(const QVector3D& p) -> float {
  float solid =
      box(p, {-0.810F, k_beam, -0.920F}, {0.810F, k_beam + 0.075F, 0.815F}, 0.006F);
  solid = std::min(solid,
                   box(p,
                       {-0.822F, k_beam + 0.070F, -0.932F},
                       {0.822F, k_beam + 0.165F, 0.827F},
                       0.006F));
  solid = std::min(solid,
                   box(p,
                       {-0.905F, k_beam + 0.165F, -0.990F},
                       {0.905F, k_eave - 0.008F, 0.880F},
                       0.012F));
  // The gable ends, set back behind their raking cornice.
  float const under = (p.y() - roof_line(p.x()) + 0.030F) * 0.90F;
  float const field =
      std::max({under, k_eave - 0.03F - p.y(), std::abs(p.z() + 0.055F) - 0.860F});
  float const rake = std::max({std::abs(under + 0.020F) - 0.032F,
                               k_eave - 0.045F - p.y(),
                               std::abs(p.z() + 0.055F) - 0.935F,
                               0.840F - std::abs(p.z() + 0.055F)});
  solid = std::min({solid, field, rake});
  return solid;
}

const QVector3D k_medal(0.0F, k_eave + 0.165F, 0.805F);

// A face nobody remembers looks out of the gable.
auto mask(const QVector3D& p) -> float {
  QVector3D const f = p - k_medal;
  QVector3D const g(std::abs(f.x()), f.y(), f.z());
  float solid = egg(f, {0.0F, 0.0F, 0.0F}, {0.058F, 0.074F, 0.044F});
  solid = fuse(solid,
               limb(g, {0.0F, 0.022F, 0.040F}, {0.0F, -0.008F, 0.050F}, 0.008F, 0.012F),
               0.012F);
  solid = cut_away(
      solid, egg(g, {0.024F, 0.014F, 0.042F}, {0.015F, 0.012F, 0.018F}), 0.004F);
  return cut_away(
      solid, egg(g, {0.0F, -0.038F, 0.044F}, {0.023F, 0.010F, 0.018F}), 0.004F);
}

auto roof(const QVector3D& p) -> float {
  float const above = (p.y() - roof_line(p.x())) * 0.904F;
  float const slab = std::max({std::abs(above) - 0.028F,
                               std::abs(p.x()) - k_roof_x,
                               std::abs(p.z() + 0.055F) - 0.900F});
  float const ridge =
      std::sqrt((p.x() * p.x()) + ((p.y() - k_ridge) * (p.y() - k_ridge))) - 0.050F;
  return std::min(slab, std::max(ridge, std::abs(p.z() + 0.055F) - 0.900F));
}

void append_roof(Mesh& mesh) {
  constexpr float k_columns = 9.0F;
  float const length = std::sqrt(1.0F + (k_fall * k_fall)) * k_roof_x;
  for (float const side : {-1.0F, 1.0F}) {
    append_tiles(mesh,
                 {.origin = {side * 0.010F, k_ridge, -0.955F},
                  .across = {0.0F, 0.0F, 1.0F},
                  .down = unit({side, -k_fall, 0.0F}),
                  .columns = static_cast<int>(k_columns),
                  .rows = 4,
                  .width = 1.800F / k_columns,
                  .course = length / 4.12F,
                  .material = Material::Stone,
                  // Two have slipped off at the back.
                  .laid = [side](int column, int row) {
                    return side > 0.0F || column != 2 || row < 2;
                  }});
  }
  append_ridge_tiles(mesh,
                     {0.0F, k_ridge + 0.008F, -0.970F},
                     {0.0F, k_ridge + 0.008F, 0.860F},
                     0.072F,
                     6,
                     Material::Stone);
}

void append_frieze(Mesh& mesh, const Field& everything) {
  std::size_t const first = mesh.vertices.size();
  for (int i = 0; i < 7; ++i) {
    float const x = (static_cast<float>(i) - 3.0F) * 0.255F;
    append_plank(
        mesh, {.origin = {x, k_beam + 0.121F, 0.832F}}, {0.056F, 0.043F, 0.016F});
  }
  append_hoop(mesh, k_medal, {0.0F, 0.0F, 1.0F}, 0.112F, 0.021F, 16, 5);
  weather(mesh, first, Material::Stone, everything);
}

// Palmettes at the peak and the four corners of the roof.
void append_palmettes(Mesh& mesh, const Field& everything) {
  std::size_t const first = mesh.vertices.size();
  auto const palmette = [&](const QVector3D& foot, float facing_z, float size) {
    constexpr int k_leaves = 5;
    for (int leaf = 0; leaf < k_leaves; ++leaf) {
      float const turn = (static_cast<float>(leaf) - 2.0F) * 0.46F;
      QVector3D const way(std::sin(turn), std::cos(turn), 0.0F);
      float const reach = size * (1.0F - (0.12F * std::abs(turn)));
      append_blade(mesh,
                   {.root = foot - QVector3D(0.0F, 0.02F, 0.0F),
                    .tip = foot + (way * reach),
                    .face = {0.0F, 0.0F, facing_z},
                    .width = size * 0.50F,
                    .thickness = size * 0.34F,
                    .belly = 0.70F,
                    .root_width = 0.42F,
                    .tip_width = 0.50F,
                    .pieces = 2});
    }
  };
  palmette({0.0F, k_ridge + 0.040F, 0.862F}, 1.0F, 0.135F);
  palmette({0.0F, k_ridge + 0.040F, -0.972F}, -1.0F, 0.130F);
  for (float const x : {-0.905F, 0.905F}) {
    palmette({x * 0.985F, k_eave + 0.022F, 0.862F}, 1.0F, 0.120F);
  }
  weather(mesh, first, Material::Stone, everything);
}

void append_doors(Mesh& mesh, const Field& everything) {
  std::size_t first = mesh.vertices.size();
  // One leaf is shut. The other has been opened, from which side is anyone's guess.
  struct Leaf {
    Pose pose;
    float side;
  };
  float const top = 0.930F - k_floor;
  Leaf const shut{
      facing({-0.262F, k_floor, 0.470F}, {1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}), 1.0F};
  Leaf const ajar{
      facing({0.262F, k_floor, 0.470F}, {-0.62F, 0.0F, -0.78F}, {0.0F, 1.0F, 0.0F}),
      -1.0F};
  for (Leaf const& leaf : {shut, ajar}) {
    Pose at = leaf.pose;
    at.origin = leaf.pose.world({0.130F, top * 0.5F, 0.0F});
    append_plank(mesh, at, {0.129F, top * 0.5F, 0.016F});
    for (float const y : {0.27F, 0.73F}) {
      for (float const face : {-1.0F, 1.0F}) {
        at.origin = leaf.pose.world({0.130F, top * y, face * 0.018F});
        append_plank(mesh, at, {0.092F, top * 0.185F, 0.008F});
      }
    }
  }
  Pose const knob = facing(shut.pose.world({0.222F, top * 0.50F, 0.0F}),
                           {0.0F, 1.0F, 0.0F},
                           {0.0F, 0.0F, 1.0F});
  append_hoop(mesh,
              knob.origin + QVector3D(0.0F, -0.034F, 0.030F),
              {0.0F, 0.0F, 1.0F},
              0.034F,
              0.007F,
              10,
              5);
  weather(mesh, first, Material::Bronze, everything);

  // It is dark in there, and after sunset something looks back.
  first = mesh.vertices.size();
  constexpr std::array<Turn, 5> k_eye{{{-0.014F, 0.000F, false},
                                       {-0.009F, 0.013F, false},
                                       {0.000F, 0.018F, false},
                                       {0.009F, 0.013F, false},
                                       {0.014F, 0.000F, false}}};
  for (float const x : {0.030F, 0.108F}) {
    append_turned(mesh,
                  facing({x, 0.655F, 0.190F},
                         {1.0F, x > 0.06F ? 0.35F : -0.35F, 0.0F},
                         {0.0F, 0.0F, 1.0F}),
                  k_eye,
                  9);
  }
  weather(mesh, first, Material::SoulFlame, everything);
}

void append_bowls(Mesh& mesh, const Field& everything) {
  for (float const x : {-k_mausoleum_bowl_x, k_mausoleum_bowl_x}) {
    std::size_t first = mesh.vertices.size();
    Pose const stand{.origin = {x, 0.0F, k_mausoleum_bowl_z}};
    constexpr std::array<Turn, 9> k_stand{{{-0.020F, 0.125F, true},
                                           {0.060F, 0.125F, true},
                                           {0.085F, 0.092F, false},
                                           {0.110F, 0.060F, false},
                                           {0.200F, 0.050F, false},
                                           {0.380F, 0.044F, false},
                                           {0.440F, 0.062F, false},
                                           {0.470F, 0.082F, true},
                                           {0.490F, 0.000F, true}}};
    append_turned(mesh, stand, k_stand, 10);
    weather(mesh, first, Material::Stone, everything);
    first = mesh.vertices.size();
    std::array<Turn, 8> const bowl{{{0.462F, 0.000F, true},
                                    {0.470F, 0.050F, false},
                                    {0.505F, 0.105F, false},
                                    {0.560F, 0.145F, false},
                                    {k_mausoleum_bowl_height - 0.012F, 0.158F, true},
                                    {k_mausoleum_bowl_height, 0.176F, true},
                                    {k_mausoleum_bowl_height, 0.140F, true},
                                    {k_mausoleum_bowl_height - 0.050F, 0.000F, true}}};
    append_turned(mesh, stand, bowl, 12);
    weather(mesh, first, Material::Bronze, everything);
    // Cold coals.
    first = mesh.vertices.size();
    std::array<Turn, 3> const coals{
        {{k_mausoleum_bowl_height - 0.034F, 0.140F, false},
         {k_mausoleum_bowl_height - 0.008F, 0.085F, false},
         {k_mausoleum_bowl_height + 0.004F, 0.000F, false}}};
    append_turned(mesh, stand, coals, 9);
    weather(mesh, first, Material::Iron, everything);
  }
}

} // namespace

auto build_mausoleum() -> Mesh {
  std::array<Carving, 6> const parts{{
      {cella,
       {-0.82F, 0.20F, -0.94F},
       {0.82F, 1.16F, 0.66F},
       0.0170F,
       900,
       Material::Ashlar},
      {steps, {-1.00F, -0.03F, -1.06F}, {1.00F, 0.26F, 1.01F}, 0.0190F, 460},
      {gable, {-0.94F, 1.11F, -1.01F}, {0.94F, 1.86F, 0.90F}, 0.0150F, 620},
      {roof, {-0.95F, 1.30F, -0.96F}, {0.95F, 1.86F, 0.86F}, 0.0100F, 0},
      {porch, {-0.62F, 0.20F, 0.59F}, {0.62F, 1.14F, 0.84F}, 0.0110F, 700},
      {mask,
       k_medal - QVector3D(0.08F, 0.10F, 0.02F),
       k_medal + QVector3D(0.08F, 0.10F, 0.08F),
       0.0065F,
       180},
  }};
  Field const everything = on_ground(all_of(parts));
  Mesh mesh;
  carve_all(mesh, parts, everything);
  append_roof(mesh);
  append_frieze(mesh, everything);
  append_palmettes(mesh, everything);
  append_doors(mesh, everything);
  append_bowls(mesh, everything);
  Field const stone = all_of(std::span(parts).first<4>());
  append_ivy(mesh,
             stone,
             {.centre = {-0.780F, 0.560F, -0.500F},
              .reach = 0.460F,
              .leaves = 170,
              .leaf = 0.082F,
              .seed = 9U,
              .limit_x = 0.990F,
              .limit_z = 1.150F});
  append_ivy(mesh,
             stone,
             {.centre = {-0.880F, 1.330F, -0.620F},
              .reach = 0.330F,
              .leaves = 110,
              .leaf = 0.082F,
              .seed = 31U,
              .limit_x = 0.990F,
              .limit_z = 1.150F});
  return mesh;
}

} // namespace Render::GL::Sculpt
