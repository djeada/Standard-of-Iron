#include "render/entity/field_defence_authoring.h"

#include <array>
#include <cmath>
#include <numbers>

#include "render/entity/basin.h"
#include "render/entity/building_cloth.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/camp_hearth.h"
#include "render/entity/farm_meshes.h"
#include "render/entity/market_goods.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::FieldDefence {

namespace {

constexpr auto k_intact = k_building_state_mask_intact;
constexpr auto k_sound = BuildingStateMask::Normal;
constexpr auto k_battered = BuildingStateMask::Damaged;
constexpr auto k_wrecked = BuildingStateMask::Destroyed;

constexpr QVector3D k_bark{0.36F, 0.24F, 0.13F};
constexpr QVector3D k_cut{0.70F, 0.53F, 0.31F};
constexpr QVector3D k_brush{0.33F, 0.27F, 0.13F};
constexpr QVector3D k_leaves{0.30F, 0.35F, 0.12F};
constexpr QVector3D k_hemp{0.60F, 0.49F, 0.30F};
constexpr QVector3D k_iron{0.27F, 0.26F, 0.26F};
constexpr QVector3D k_whetted{0.36F, 0.37F, 0.38F};
constexpr QVector3D k_pitch{0.075F, 0.060F, 0.050F};
constexpr QVector3D k_soot{0.13F, 0.11F, 0.085F};
constexpr QVector3D k_fieldstone{0.47F, 0.44F, 0.39F};
constexpr QVector3D k_clay{0.66F, 0.36F, 0.20F};
constexpr QVector3D k_clay_band{0.42F, 0.21F, 0.12F};

// Between -1 and 1, the same for the same stake every time.
auto uneven(int seed) -> float {
  return (decay_hash(seed) * 2.0F) - 1.0F;
}

void add_pole(BuildingArchetypeDesc& kit,
              const QVector3D& foot,
              const QVector3D& top,
              float radius,
              const QVector3D& color,
              int seed,
              BuildingStateMask states = k_intact) {
  BuildingPartMaterial const wood(kit, k_building_material_wood);
  kit.add_axial_mesh(
      rough_pole_mesh, foot, top, radius, weathered(color, seed, 0.16F), states);
}

// A stake cut to a point, or shod with an iron one.
void add_stake(BuildingArchetypeDesc& kit,
               const QVector3D& foot,
               const QVector3D& tip,
               float radius,
               bool shod,
               int seed,
               BuildingStateMask states = k_intact) {
  const QVector3D shoulder = tip - ((tip - foot).normalized() * (radius * 4.2F));
  add_pole(kit, foot, shoulder, radius, k_bark, seed, states);
  BuildingPartMaterial const point(
      kit, shod ? k_building_material_metal : k_building_material_wood);
  kit.add_cone(shoulder - ((tip - foot).normalized() * (radius * 0.6F)),
               tip,
               radius * (shod ? 1.05F : 0.86F),
               shod ? k_whetted : weathered(k_cut, seed + 7, 0.10F),
               states);
}

// A cord that hangs through a little between its two ends.
void add_cord(BuildingArchetypeDesc& kit,
              const QVector3D& from,
              const QVector3D& to,
              float sag,
              float radius,
              BuildingStateMask states = k_intact) {
  constexpr int k_pieces = 4;
  const auto at = [&](int piece) {
    const float t = static_cast<float>(piece) / static_cast<float>(k_pieces);
    return from + ((to - from) * t) -
           QVector3D(0.0F, 4.0F * sag * t * (1.0F - t), 0.0F);
  };
  BuildingPartMaterial const rope(kit, k_building_material_plant);
  for (int piece = 0; piece < k_pieces; ++piece) {
    kit.add_axial_mesh(Basin::strand, at(piece), at(piece + 1), radius, k_hemp, states);
  }
}

void add_lashing(BuildingArchetypeDesc& kit,
                 const QVector3D& from,
                 const QVector3D& to,
                 float radius,
                 BuildingStateMask states = k_intact) {
  BuildingPartMaterial const rope(kit, k_building_material_plant);
  kit.add_axial_mesh(lashing_mesh, from, to, radius, k_hemp, states);
}

// A cut branch with the leaves still on it.
void add_branch(BuildingArchetypeDesc& kit,
                const QVector3D& cut,
                const QVector3D& end,
                int seed) {
  constexpr int k_blades = 9;
  add_pole(kit, cut, end, 0.011F, k_bark, seed);
  const QVector3D along = (end - cut).normalized();
  const QVector3D across =
      QVector3D::crossProduct(along, {0.0F, 1.0F, 0.0F}).normalized();
  BuildingPartMaterial const plant(kit, k_building_material_plant);
  for (int blade = 0; blade < k_blades; ++blade) {
    const float share =
        0.22F + (0.78F * static_cast<float>(blade) / static_cast<float>(k_blades - 1));
    const float side = blade % 2 == 0 ? 1.0F : -1.0F;
    const QVector3D stalk = cut + ((end - cut) * share);
    const QVector3D reach = (across * side) + (along * 0.75F) +
                            QVector3D(0.0F, 0.18F + (0.30F * uneven(seed + blade)), 0);
    kit.add_axial_mesh(FarmMesh::leaf,
                       stalk,
                       stalk + (reach.normalized() * (0.17F - (0.06F * share))),
                       0.030F,
                       weathered(k_leaves, seed + blade, 0.24F),
                       k_intact);
  }
}

// What is left when a work has been cut to pieces: its timbers, broken off short and
// thrown about where it stood. Stakes still have their points, the rest is splinters.
struct Wreck {
  float half_width{0.0F};
  float half_depth{0.0F};
  float length{0.0F};
  float radius{0.0F};
  int timbers{0};
  bool stakes{false};
};

void add_splinters(BuildingArchetypeDesc& kit,
                   const QVector3D& broken,
                   const QVector3D& along,
                   float radius,
                   int seed) {
  const QVector3D aside =
      QVector3D::crossProduct(along, {0.0F, 1.0F, 0.0F}).normalized();
  for (int splinter = 0; splinter < 3; ++splinter) {
    const float off = 0.46F * static_cast<float>(splinter - 1);
    const QVector3D root = broken + (aside * (radius * off)) - (along * radius);
    const float reach = radius * (1.7F + (1.5F * decay_hash(seed + splinter)));
    kit.add_cone(root,
                 root + (along * reach) + (aside * (radius * 0.4F * off)),
                 radius * 0.52F,
                 weathered(k_cut * 0.72F, seed + splinter, 0.16F),
                 k_wrecked);
  }
}

void add_wreck(BuildingArchetypeDesc& kit, const Wreck& wreck, int seed) {
  for (int i = 0; i < wreck.timbers; ++i) {
    const int piece = seed + (i * 7);
    const float turn = std::numbers::pi_v<float> * decay_hash(piece);
    const float half = wreck.length * (0.32F + (0.24F * decay_hash(piece + 1)));
    const QVector3D along{std::cos(turn) * half, 0.0F, std::sin(turn) * half};
    const float rests = wreck.radius * (0.7F + (1.1F * decay_hash(piece + 2)));
    const QVector3D middle{wreck.half_width * uneven(piece + 3),
                           rests,
                           wreck.half_depth * uneven(piece + 4)};
    const QVector3D raised{0.0F, wreck.length * 0.16F * decay_hash(piece + 5), 0.0F};
    const QVector3D end = middle + along + raised;
    if (wreck.stakes && i % 3 != 0) {
      add_stake(kit, middle - along, end, wreck.radius, false, piece, k_wrecked);
      continue;
    }
    add_pole(kit, middle - along, end, wreck.radius, k_bark, piece, k_wrecked);
    BuildingPartMaterial const wood(kit, k_building_material_wood);
    add_splinters(kit, end, (end - middle + along).normalized(), wreck.radius, piece);
  }
}

// Staves that swell in the middle, and a head let in below their ends.
auto cask_mesh() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("field/cask"), [] {
        constexpr std::array<ProfileRing, 9> rings{{
            {0.0F, 0.80F},
            {0.16F, 0.90F},
            {0.34F, 0.975F},
            {0.50F, 1.0F},
            {0.66F, 0.975F},
            {0.84F, 0.90F},
            {1.0F, 0.80F},
            {1.0F, 0.73F},
            {0.955F, 0.72F},
        }};
        return turned_profile(rings, 16);
      });
  return mesh;
}

// A hoop that has sprung off it.
auto hoop_mesh() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("field/hoop"), [] {
        constexpr std::array<ProfileRing, 5> rings{{
            {0.0F, 0.94F},
            {0.0F, 1.0F},
            {1.0F, 1.0F},
            {1.0F, 0.94F},
            {0.0F, 0.94F},
        }};
        return turned_profile(rings, 18, false);
      });
  return mesh;
}

// How wide the cask is at a height between 0 and 1.
auto cask_girth(float height) -> float {
  const float from_belly = (height - 0.5F) * 2.0F;
  return 1.0F - (0.20F * from_belly * from_belly);
}

// Charred staves thrown out all round, and the hoops that held them.
void add_burst_cask(BuildingArchetypeDesc& kit, float belly, float height) {
  constexpr int k_staves = 13;
  constexpr float k_degrees = 180.0F / std::numbers::pi_v<float>;
  const QVector3D charred{0.17F, 0.115F, 0.075F};
  {
    BuildingPartMaterial const wood(kit, k_building_material_wood);
    for (int stave = 0; stave < k_staves; ++stave) {
      const int seed = 700 + (stave * 5);
      const float angle = 2.0F * std::numbers::pi_v<float> *
                          (static_cast<float>(stave) + (0.6F * uneven(seed))) /
                          static_cast<float>(k_staves);
      const float out = 0.14F + (0.50F * decay_hash(seed + 1));
      const float turn = angle + (0.8F * uneven(seed + 2));
      const float half = height * (0.20F + (0.26F * decay_hash(seed + 3)));
      kit.add_rotated_box({std::cos(angle) * out,
                           0.035F + (0.05F * decay_hash(seed + 4)),
                           std::sin(angle) * out},
                          {half, 0.010F, 0.045F},
                          {0.0F, -turn * k_degrees, 9.0F * uneven(seed + 6)},
                          weathered(charred, seed, 0.30F),
                          k_wrecked);
    }
  }
  BuildingPartMaterial const metal(kit, k_building_material_metal);
  const std::array<QVector3D, 3> hoops{
      {{0.10F, 0.04F, -0.06F}, {-0.34F, 0.02F, 0.24F}, {0.30F, 0.03F, 0.34F}}};
  for (std::size_t i = 0; i < hoops.size(); ++i) {
    const auto seed = static_cast<int>(i) + 760;
    const QVector3D up =
        QVector3D(0.22F * uneven(seed), 1.0F, 0.22F * uneven(seed + 9)).normalized();
    kit.add_axial_mesh(hoop_mesh,
                       hoops[i],
                       hoops[i] + (up * 0.035F),
                       belly * (0.86F + (0.12F * decay_hash(seed))),
                       k_iron,
                       k_wrecked);
  }
}

} // namespace

// Stakes crossed over a felled trunk, with brushwood thrown in between. Where it has
// been hacked at, some of the stakes are stumps.
auto build_barricade_desc() -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_barricade");
  constexpr float k_trunk = 0.54F;
  add_pole(kit,
           {-1.90F, k_trunk, 0.02F},
           {1.90F, k_trunk + 0.03F, -0.01F},
           0.125F,
           k_bark,
           1);
  int seed = 10;
  for (const float x : {-1.52F, -0.76F, 0.0F, 0.76F, 1.52F}) {
    for (const float side : {-1.0F, 1.0F}) {
      ++seed;
      const float stand = x + (side * 0.10F);
      const QVector3D foot{stand - (0.05F * uneven(seed)), -0.14F, -side * 0.50F};
      const QVector3D tip{stand + (0.07F * uneven(seed + 40)),
                          1.20F + (0.09F * uneven(seed + 80)),
                          side * (0.50F + (0.05F * uneven(seed + 120)))};
      const bool hacked = seed % 3 == 0;
      add_stake(kit, foot, tip, 0.066F, false, seed, hacked ? k_sound : k_intact);
      if (hacked) {
        add_pole(
            kit, foot, foot + ((tip - foot) * 0.62F), 0.066F, k_bark, seed, k_battered);
      }
    }
    add_lashing(kit, {x - 0.17F, k_trunk, 0.0F}, {x + 0.17F, k_trunk, 0.0F}, 0.175F);
  }
  // Rails that keep the feet from spreading.
  add_pole(kit, {-1.78F, 0.17F, 0.37F}, {1.74F, 0.13F, 0.40F}, 0.050F, k_bark, 31);
  add_pole(kit,
           {1.80F, 0.16F, -0.38F},
           {-1.72F, 0.14F, -0.36F},
           0.050F,
           k_bark,
           32,
           k_sound);
  for (int bundle = 0; bundle < 3; ++bundle) {
    const float x = -1.14F + (1.14F * static_cast<float>(bundle));
    const float lean = 0.10F * uneven(bundle + 60);
    for (int stick = 0; stick < 5; ++stick) {
      const float turn = 1.2566F * static_cast<float>(stick);
      const QVector3D off{0.05F * uneven((bundle * 9) + stick),
                          0.13F + (0.075F * std::sin(turn)),
                          0.085F * std::cos(turn)};
      add_pole(kit,
               QVector3D(x - 0.62F, 0.0F, -lean) + off,
               QVector3D(x + 0.62F, 0.03F, lean) + off,
               0.036F,
               k_brush,
               70 + (bundle * 5) + stick);
    }
  }
  add_wreck(kit,
            {.half_width = 1.5F,
             .half_depth = 0.42F,
             .length = 1.0F,
             .radius = 0.066F,
             .timbers = 11,
             .stakes = true},
            300);
  return kit;
}

// Rows of iron-shod stakes let into sleepers. The outer rows lean out to either side,
// so that it does not matter from where somebody runs into them.
auto build_spikes_desc() -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_spikes");
  for (const float z : {-0.40F, 0.0F, 0.40F}) {
    const int row = z < 0.0F ? 0 : z > 0.0F ? 2 : 1;
    const float skew = 0.04F * uneven(row + 5);
    add_pole(kit,
             {-1.18F, 0.035F, z - skew},
             {1.18F, 0.045F, z + skew},
             0.062F,
             k_bark,
             row);
    const int stakes = row == 1 ? 6 : 7;
    for (int i = 0; i < stakes; ++i) {
      const int seed = 100 + (row * 10) + i;
      const float x =
          (static_cast<float>(i) - (static_cast<float>(stakes - 1) * 0.5F)) * 0.345F;
      const float out = row == 1 ? 0.14F * (i % 2 == 0 ? 1.0F : -1.0F)
                                 : 0.34F * static_cast<float>(row - 1);
      const float height = (row == 1 ? 0.66F : 0.52F) + (0.06F * uneven(seed));
      add_stake(kit,
                {x, 0.0F, z},
                {x + (0.10F * uneven(seed + 30)),
                 height,
                 z + out + (0.05F * uneven(seed + 60))},
                0.036F,
                true,
                seed,
                seed % 4 == 1 ? k_sound : k_intact);
    }
  }
  add_wreck(kit,
            {.half_width = 0.95F,
             .half_depth = 0.45F,
             .length = 0.62F,
             .radius = 0.044F,
             .timbers = 11,
             .stakes = true},
            400);
  return kit;
}

// A web of cords pegged out over the ground and a sapling bent down to pull it tight.
auto build_snare_desc() -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_snare_trap");
  constexpr int k_pegs = 8;
  constexpr float k_reach = 0.74F;
  const auto around = [](float share, float reach, float height) {
    const float angle = (2.0F * std::numbers::pi_v<float> * share) + 0.39F;
    return QVector3D(std::cos(angle) * reach, height, std::sin(angle) * reach);
  };
  const QVector3D knot{0.0F, 0.09F, 0.0F};
  for (int i = 0; i < k_pegs; ++i) {
    const float here = static_cast<float>(i) / static_cast<float>(k_pegs);
    const float next = static_cast<float>(i + 1) / static_cast<float>(k_pegs);
    add_pole(kit,
             around(here, k_reach - 0.03F, -0.10F),
             around(here, k_reach + 0.05F, 0.27F + (0.03F * uneven(i))),
             0.036F,
             k_cut * 0.8F,
             i);
    const QVector3D tied = around(here, k_reach + 0.01F, 0.19F);
    add_cord(kit, tied, around(next, k_reach + 0.01F, 0.19F), 0.05F, 0.016F);
    add_cord(kit, tied, knot, 0.035F, 0.016F);
    add_cord(
        kit, around(here, 0.40F, 0.115F), around(next, 0.40F, 0.115F), 0.015F, 0.014F);
  }
  const std::array<QVector3D, 5> sapling{{{-0.98F, -0.12F, 0.10F},
                                          {-0.95F, 0.38F, 0.09F},
                                          {-0.80F, 0.72F, 0.07F},
                                          {-0.52F, 0.92F, 0.04F},
                                          {-0.20F, 0.93F, 0.0F}}};
  for (std::size_t i = 0; i + 1 < sapling.size(); ++i) {
    add_pole(kit,
             sapling[i],
             sapling[i + 1] + ((sapling[i + 1] - sapling[i]) * 0.04F),
             0.046F - (0.008F * static_cast<float>(i)),
             k_bark,
             20);
  }
  add_cord(kit, sapling.back(), knot, 0.0F, 0.018F);
  add_lashing(kit,
              knot - QVector3D(0.0F, 0.03F, 0.0F),
              knot + QVector3D(0.0F, 0.05F, 0.0F),
              0.045F);
  // Leafy branches thrown over it. They do not hide everything.
  constexpr int k_branches = 7;
  for (int i = 0; i < k_branches; ++i) {
    const float share = (static_cast<float>(i) + (0.3F * uneven(i + 40))) /
                        static_cast<float>(k_branches);
    const float turned = share + 0.13F + (0.05F * uneven(i + 50));
    add_branch(
        kit, around(share, 0.66F, 0.15F), around(turned, 0.20F, 0.13F), 200 + (i * 20));
  }
  add_wreck(kit,
            {.half_width = 0.55F,
             .half_depth = 0.55F,
             .length = 0.42F,
             .radius = 0.034F,
             .timbers = 7},
            500);
  // Cut cords, each in a loose curl on the ground.
  for (int cord = 0; cord < 4; ++cord) {
    const QVector3D tied = around(0.25F * static_cast<float>(cord), 0.52F, 0.02F);
    QVector3D at = tied;
    float heading = 1.5708F * static_cast<float>(cord) + 2.2F;
    BuildingPartMaterial const rope(kit, k_building_material_plant);
    for (int piece = 0; piece < 7; ++piece) {
      heading += 0.42F + (0.55F * uneven(530 + (cord * 7) + piece));
      const QVector3D next =
          at + (QVector3D(std::cos(heading), 0.0F, std::sin(heading)) * 0.085F);
      kit.add_axial_mesh(Basin::strand, at, next, 0.016F, k_hemp, k_wrecked);
      at = next;
    }
  }
  return kit;
}

// A cauldron that swings between two trestles over its fire, and the jars it is filled
// from.
auto build_oil_desc() -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_burning_oil");
  constexpr float k_beam = 1.10F;
  Camp::add_fire_ring(kit, {0.0F, 0.0F, 0.0F}, 0.46F, k_fieldstone, k_bark);
  for (const float side : {-1.0F, 1.0F}) {
    for (const float leg : {-1.0F, 1.0F}) {
      add_pole(kit,
               {side * 0.70F, -0.10F, leg * 0.46F},
               {side * 0.66F, k_beam + 0.12F, -leg * 0.07F},
               0.052F,
               k_bark,
               static_cast<int>((side * 3.0F) + leg) + 10);
    }
    add_pole(kit,
             {side * 0.69F, 0.36F, -0.31F},
             {side * 0.69F, 0.38F, 0.31F},
             0.032F,
             k_bark,
             static_cast<int>(side) + 20);
    add_lashing(kit,
                {side * 0.66F - 0.05F, k_beam, 0.0F},
                {side * 0.66F + 0.05F, k_beam, 0.0F},
                0.105F);
  }
  add_pole(kit,
           {-0.84F, k_beam, 0.0F},
           {0.84F, k_beam + 0.01F, 0.0F},
           0.056F,
           k_cut * 0.62F,
           5);
  {
    BuildingPartMaterial const metal(kit, k_building_material_metal);
    kit.add_axial_mesh(Camp::cauldron,
                       {0.0F, 0.32F, 0.0F},
                       {0.0F, 0.82F, 0.0F},
                       0.385F,
                       k_iron * 0.8F,
                       k_intact);
    for (const float side : {-1.0F, 1.0F}) {
      kit.add_axial_mesh(Basin::strand,
                         {side * 0.35F, 0.77F, 0.0F},
                         {side * 0.30F, k_beam, 0.0F},
                         0.022F,
                         k_iron,
                         k_intact);
    }
    kit.add_cylinder(
        {0.0F, 0.72F, 0.0F}, {0.0F, 0.745F, 0.0F}, 0.345F, k_pitch, k_intact);
  }
  add_market_amphora(kit, {0.34F, 0.0F, 0.66F}, k_clay, k_clay_band, 1.55F);
  add_market_amphora(kit, {0.56F, 0.0F, 0.58F}, k_clay * 0.9F, k_clay_band, 1.45F);
  // The pole with which it is tipped.
  add_pole(kit,
           {-0.30F, -0.04F, 0.78F},
           {-0.78F, 1.02F, 0.10F},
           0.030F,
           k_cut * 0.8F,
           6,
           k_sound);
  {
    // Tipped over, with what was in it soaking into the ground.
    BuildingPartMaterial const metal(kit, k_building_material_metal);
    kit.add_axial_mesh(Camp::cauldron,
                       {-0.62F, 0.24F, -0.30F},
                       {-0.18F, 0.30F, -0.44F},
                       0.34F,
                       k_iron * 0.8F,
                       k_wrecked);
  }
  add_scorch_patch(
      kit,
      {.center = {0.12F, 0.0F, -0.46F}, .radius = 0.55F, .seed = 610, .soot = k_soot});
  add_wreck(kit,
            {.half_width = 0.75F,
             .half_depth = 0.55F,
             .length = 0.80F,
             .radius = 0.05F,
             .timbers = 7},
            600);
  return kit;
}

// A cask of pitch on a bed of brushwood, with a burning rag in its bung.
auto build_barrel_desc() -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_incendiary_barrel");
  constexpr float k_foot = 0.07F;
  constexpr float k_height = 0.66F;
  constexpr float k_belly = 0.27F;
  const QVector3D foot{0.0F, k_foot, 0.0F};
  // It does not stand quite straight on the sticks.
  const QVector3D up = QVector3D(0.05F, 1.0F, 0.03F).normalized() * k_height;
  {
    BuildingPartMaterial const wood(kit, k_building_material_wood);
    kit.add_axial_mesh(
        cask_mesh, foot, foot + up, k_belly, {0.40F, 0.25F, 0.13F}, k_intact);
  }
  {
    BuildingPartMaterial const metal(kit, k_building_material_metal);
    for (const float at : {0.08F, 0.26F, 0.70F, 0.88F}) {
      kit.add_cylinder(foot + (up * at),
                       foot + (up * (at + 0.05F)),
                       (k_belly * cask_girth(at + 0.025F)) + 0.012F,
                       k_iron,
                       k_intact);
    }
  }
  {
    // Pitch has run over the head and down the staves.
    BuildingPartMaterial const pitch(kit, k_building_material_leather);
    kit.add_cylinder(
        foot + (up * 0.95F), foot + (up * 0.972F), k_belly * 0.70F, k_pitch, k_intact);
    for (int run = 0; run < 5; ++run) {
      const float angle = 1.31F * static_cast<float>(run);
      const QVector3D out{std::cos(angle), 0.0F, std::sin(angle)};
      const float length = 0.18F + (0.10F * decay_hash(run + 3));
      kit.add_cylinder(foot + (up * 1.0F) + (out * (k_belly * 0.77F)),
                       foot + (up * (1.0F - length)) + (out * (k_belly * 0.93F)),
                       0.026F,
                       k_pitch,
                       k_intact);
    }
  }
  const QVector3D bung = foot + (up * 0.96F) + QVector3D(0.05F, 0.0F, 0.02F);
  const QVector3D wick = bung + QVector3D(0.03F, 0.13F, 0.01F);
  {
    BuildingPartMaterial const rag(kit, k_building_material_cloth);
    kit.add_cylinder(bung, wick, 0.034F, k_hemp * 0.75F, k_intact);
  }
  kit.add_fire({.at = wick, .radius = 0.085F});
  for (int stick = 0; stick < 9; ++stick) {
    const float angle = 0.70F * static_cast<float>(stick);
    const QVector3D along{std::cos(angle), 0.0F, std::sin(angle)};
    const QVector3D aside{
        -along.z() * 0.16F * uneven(stick), 0.0F, along.x() * 0.16F * uneven(stick)};
    add_pole(kit,
             (along * -0.44F) + aside + QVector3D(0.0F, 0.015F, 0.0F),
             (along * 0.46F) + aside + QVector3D(0.0F, 0.075F, 0.0F),
             0.026F,
             k_brush,
             40 + stick);
  }
  add_market_amphora(kit, {-0.36F, 0.0F, 0.24F}, k_clay * 0.8F, k_pitch, 1.05F);
  add_scorch_patch(kit, {.radius = 0.62F, .count = 7, .seed = 710, .soot = k_soot});
  add_burst_cask(kit, k_belly, k_height);
  return kit;
}

} // namespace Render::GL::FieldDefence
