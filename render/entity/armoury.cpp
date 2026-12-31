#include "render/entity/armoury.h"

#include <array>
#include <cmath>
#include <numbers>
#include <string>

#include "render/entity/building_outlines.h"
#include "render/entity/market_lot.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Armoury {
namespace {

constexpr QVector3D k_brick{0.56F, 0.29F, 0.20F};
constexpr QVector3D k_brick_dark{0.25F, 0.12F, 0.09F};
constexpr QVector3D k_coals{0.14F, 0.13F, 0.13F};
constexpr QVector3D k_iron{0.36F, 0.36F, 0.38F};

auto boss() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("armoury/boss"), [] {
        constexpr std::array<ProfileRing, 6> rings{{
            {0, 1},
            {.18F, 1},
            {.26F, .72F},
            {.62F, .62F},
            {.90F, .34F},
            {1, .04F},
        }};
        return turned_profile(rings, 10);
      });
  return mesh;
}

// The field of a round shield, swelling out inside its rim.
auto dome() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("armoury/dome"), [] {
        constexpr std::array<ProfileRing, 7> rings{{
            {0, .90F},
            {.30F, .89F},
            {.52F, .78F},
            {.72F, .61F},
            {.88F, .40F},
            {.97F, .18F},
            {1, .02F},
        }};
        return turned_profile(rings, 20);
      });
  return mesh;
}

auto rim() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("armoury/rim"), [] {
        constexpr std::array<ProfileRing, 6> rings{{
            {0, .92F},
            {.25F, 1},
            {.70F, 1},
            {1, .95F},
            {.95F, .87F},
            {.55F, .85F},
        }};
        return turned_profile(rings, 20);
      });
  return mesh;
}

} // namespace

void add_shield(BuildingArchetypeDesc& desc,
                const Dress::Style& style,
                const Shield& shield,
                BuildingStateMask states) {
  const float turn = shield.facing * std::numbers::pi_v<float> / 180.0F;
  const QVector3D out(std::sin(turn), 0.0F, std::cos(turn));
  const QVector3D along(out.z(), 0.0F, -out.x());
  const float h = shield.height;
  const auto metal_mesh =
      [&](BuildingMeshSource& source, float from, float to, float r) {
        BuildingPartMaterial const metal(desc, k_building_material_metal);
        desc.add_axial_mesh(source,
                            shield.at + (out * from),
                            shield.at + (out * to),
                            r,
                            Carthage::BuildingPalette::k_bronze,
                            states);
      };
  if (style.punic()) {
    const float radius = h * 0.5F;
    if (shield.metal_facing) {
      BuildingPartMaterial const metal(desc, k_building_material_metal);
      desc.add_axial_mesh(dome,
                          shield.at,
                          shield.at + (out * (h * 0.17F)),
                          radius,
                          *shield.metal_facing,
                          states);
    } else {
      BuildingPartMaterial const leather(desc, k_building_material_leather);
      desc.add_palette_axial_mesh(dome,
                                  shield.at,
                                  shield.at + (out * (h * 0.17F)),
                                  radius,
                                  k_lot_team_slot,
                                  states);
    }
    metal_mesh(rim, 0.0F, h * 0.085F, radius);
    metal_mesh(boss, h * 0.13F, h * 0.23F, h * 0.13F);
    return;
  }
  const float bow = h * 0.110F;
  const float skin = h * 0.034F;
  const float half = h * 0.275F;
  BuildingOutline shell;
  const auto bend = [&](float reach, float width, float from, float to) {
    for (const QVector2D& point : Outline::arc({0, 0}, {reach, width}, from, to, 10)) {
      const QVector3D place = shield.at + (out * point.x()) + (along * point.y());
      shell.emplace_back(place.x(), place.z());
    }
  };
  bend(bow + skin, half, -90.0F, 90.0F);
  bend(bow, half * 0.98F, 88.0F, -88.0F);
  const ExtrusionRun run{1, shield.at.y() - (h * 0.5F), shield.at.y() + (h * 0.5F)};
  if (shield.metal_facing) {
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    desc.add_extrusion(shell, run, *shield.metal_facing, states);
  } else {
    BuildingPartMaterial const leather(desc, k_building_material_leather);
    desc.add_palette_extrusion(shell, run, k_lot_team_slot, states);
  }
  metal_mesh(boss, bow + (skin * 0.4F), bow + (h * 0.105F), h * 0.12F);
}

void add_banner(BuildingArchetypeDesc& desc,
                const Dress::Style& style,
                const Banner& banner,
                BuildingStateMask states) {
  // Wool on a bar, with a woven border over its hem.
  const float away = banner.face + (banner.out * banner.half * 0.19F);
  const auto at = [&](float side, float y) {
    const float along = banner.at + (side * banner.half);
    return banner.axis == 2 ? QVector3D(along, y, away) : QVector3D(away, y, along);
  };
  const float fall = banner.length * 0.16F;
  const float foot = banner.top - banner.length + fall;
  desc.add_palette_cloth({.back_from = at(-1.0F, banner.top),
                          .back_to = at(1.0F, banner.top),
                          .front_from = at(-0.97F, foot),
                          .front_to = at(0.97F, foot),
                          .sag = 0.0F,
                          .droop = 0.0F,
                          .fall = fall,
                          .ripple = banner.half * 0.07F,
                          .folds = 2,
                          .seed = 71,
                          .dyed = true},
                         k_lot_team_slot,
                         states);
  BuildingPartMaterial const wood(desc, k_building_material_wood);
  const float half = banner.half * 1.24F;
  const float across = banner.face + (banner.out * banner.half * 0.18F);
  const float deep = banner.half * 0.18F;
  const float bar = banner.half * 0.13F;
  desc.add_box(banner.axis == 2 ? QVector3D(banner.at, banner.top, across)
                                : QVector3D(across, banner.top, banner.at),
               banner.axis == 2 ? QVector3D(half, bar, deep)
                                : QVector3D(deep, bar, half),
               style.timber_dark,
               states);
}

void add_forge(BuildingArchetypeDesc& desc,
               const Dress::Style& style,
               const Forge& forge) {
  const float s = forge.scale;
  const float half = 0.60F * s;
  const float deep = 0.44F * s;
  const float wall = 0.16F * s;
  const float x = forge.foot.x();
  const float foot = forge.foot.y();
  const float z = forge.foot.z();
  const float top = foot + (k_forge_top * s);
  {
    BuildingPartMaterial const brick(desc, k_building_material_stone);
    const float front = z + (forge.out * deep);
    const std::array fuel{
        Outline::Opening{x - (0.27F * s), x + (0.27F * s), foot + (0.51F * s)}};
    desc.add_extrusion(
        Outline::wall(x - half, x + half, foot, top, fuel, Outline::Head::Arch),
        {2, front - (forge.out * wall), front},
        k_brick);
    desc.add_box({x, (foot + top) * 0.5F, z - (forge.out * wall * 0.5F)},
                 {half, (top - foot) * 0.5F, deep - (wall * 0.5F)},
                 k_brick_dark);
    desc.add_box({x, top + (0.035F * s), z},
                 {half + (0.05F * s), 0.035F * s, deep + (0.05F * s)},
                 style.stone);
  }
  const float bed = foot + (k_forge_bed * s);
  if (forge.coals) {
    Dress::add_heap(desc, {x, bed, z}, 0.34F * s, 0.13F * s, k_coals);
  }
  if (forge.flame) {
    desc.add_fire({.at = {x, bed + (0.06F * s), z}, .radius = 0.29F * s});
  }
  const float flue = 0.235F * s;
  const float hood = foot + (1.33F * s);
  const float throat = foot + (2.03F * s);
  const float mouth = half - (0.02F * s);
  {
    BuildingPartMaterial const brick(desc, k_building_material_stone);
    desc.add_tapered_box({x, (hood + throat) * 0.5F, z},
                         {mouth, (throat - hood) * 0.5F, deep},
                         BuildingTaper{.top_x = flue / mouth, .top_z = flue / deep},
                         k_brick);
    // It hangs on the wall behind the hearth.
    desc.add_box({x, (top + hood) * 0.5F, z - (forge.out * (deep - (0.06F * s)))},
                 {mouth, (hood - top) * 0.5F, 0.06F * s},
                 k_brick);
  }
  Dress::add_flue(desc,
                  style,
                  {.foot = {x, throat - (0.01F * s), z},
                   .half = flue,
                   .top = forge.flue_top,
                   .crown = 0.20F * s,
                   .flare = 0.085F * s});
}

void add_anvil(BuildingArchetypeDesc& desc,
               const Dress::Style& style,
               const QVector3D& foot,
               float scale) {
  const float s = scale;
  const float block = 0.40F * s;
  {
    BuildingPartMaterial const wood(desc, k_building_material_wood);
    desc.add_tapered_box(foot + QVector3D(0.0F, block * 0.5F, 0.0F),
                         {0.21F * s, block * 0.5F, 0.17F * s},
                         BuildingTaper{.top_x = 0.84F, .top_z = 0.84F},
                         style.timber_dark);
  }
  // Foot, waist, face and horn, seen from the side.
  BuildingOutline iron{{-0.15F, 0.0F},
                       {0.15F, 0.0F},
                       {0.15F, 0.035F},
                       {0.075F, 0.075F},
                       {0.070F, 0.120F},
                       {0.155F, 0.150F},
                       {0.255F, 0.180F},
                       {0.345F, 0.232F},
                       {0.335F, 0.245F},
                       {-0.205F, 0.245F},
                       {-0.205F, 0.170F},
                       {-0.080F, 0.130F},
                       {-0.075F, 0.075F},
                       {-0.15F, 0.035F}};
  for (QVector2D& point : iron) {
    point = (point * s) + QVector2D(foot.x(), foot.y() + block);
  }
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  desc.add_extrusion(
      iron, {2, foot.z() - (0.075F * s), foot.z() + (0.075F * s)}, k_iron);
}

} // namespace Render::GL::Armoury
