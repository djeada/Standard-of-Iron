#include "render/entity/barracks_activity.h"

#include <array>

#include "render/entity/basin.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/town_dress.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

constexpr QVector3D k_sand{0.74F, 0.66F, 0.50F};
constexpr QVector3D k_straw{0.76F, 0.64F, 0.37F};
constexpr auto k_intact = k_building_state_mask_intact;

// A bundle of straw bound round a post in two places.
auto straw_man() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("barracks/straw-man"), [] {
        constexpr std::array<ProfileRing, 13> rings{{
            {0, .52F},
            {.03F, .78F},
            {.16F, .96F},
            {.27F, .80F},
            {.30F, .74F},
            {.34F, .80F},
            {.50F, 1},
            {.66F, .82F},
            {.70F, .74F},
            {.74F, .80F},
            {.88F, .86F},
            {.97F, .66F},
            {1, .44F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

// The drill ground: raked sand inside a worn kerb, and at its end the posts that a
// recruit has to beat before he meets a man.
void add_drill_ground(BuildingArchetypeDesc& desc,
                      const Dress::Style& style,
                      const BarracksGrounds& grounds) {
  BuildingPartLabel const label(desc, "drill_ground");
  const QVector3D centre = grounds.parade_centre;
  constexpr float k_foot = -0.26F;
  desc.add_box(centre + QVector3D(0.0F, (k_foot + k_parade_floor) * 0.5F, 0.0F),
               {grounds.parade_half_x - 0.04F,
                (k_parade_floor - k_foot) * 0.5F,
                grounds.parade_half_z - 0.04F},
               k_sand);
  {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    constexpr float k_top = 0.115F - k_foot;
    Dress::add_ring(desc,
                    {{-0.105F, 0.0F},
                     {0.0F, 0.0F},
                     {0.0F, k_top - 0.030F},
                     {-0.018F, k_top - 0.006F},
                     {-0.045F, k_top},
                     {-0.075F, k_top - 0.006F},
                     {-0.105F, k_top - 0.030F}},
                    centre + QVector3D(0.0F, k_foot, 0.0F),
                    grounds.parade_half_x,
                    grounds.parade_half_z,
                    style.stone);
  }
  for (const float z : {-0.72F, 0.0F, 0.72F}) {
    const QVector3D foot =
        centre + QVector3D(0.24F - grounds.parade_half_x, k_parade_floor, z);
    const auto up = [&](float y) {
      return foot + QVector3D(0.0F, y, 0.0F);
    };
    {
      BuildingPartMaterial const wood(desc, k_building_material_wood);
      desc.add_tapered_box(up(0.44F),
                           {0.042F, 0.44F, 0.042F},
                           BuildingTaper{.top_x = 0.80F, .top_z = 0.80F},
                           style.timber);
    }
    {
      BuildingPartMaterial const straw(desc, k_building_material_plant);
      desc.add_axial_mesh(straw_man, up(0.22F), up(0.78F), 0.112F, k_straw, k_intact);
    }
    Armoury::add_shield(desc,
                        style,
                        {.at = up(0.50F) + QVector3D(0.085F, 0.0F, 0.0F),
                         .height = 0.40F,
                         .facing = 90.0F},
                        BuildingStateMask::Normal);
  }
}

void add_smithy(BuildingArchetypeDesc& desc,
                const Dress::Style& style,
                const QVector3D& centre,
                BuildingState state) {
  BuildingPartLabel const label(desc, "smithy");
  constexpr float k_left = -1.02F;
  constexpr float k_right = 0.78F;
  constexpr float k_wall_z = 0.27F;
  constexpr float k_wall_half = 0.075F;
  const bool standing = state != BuildingState::Destroyed;
  Dress::add_paving(desc,
                    style,
                    {.x0 = centre.x() + k_left,
                     .x1 = centre.x() + k_right,
                     .z0 = centre.z() - 0.62F,
                     .z1 = centre.z() + k_wall_z,
                     .foot = -0.10F,
                     .top = 0.035F,
                     .across = 6,
                     .deep = 3,
                     .seed = 9});
  Dress::add_yard_wall(desc,
                       style,
                       {.axis = 0,
                        .across = centre.z() + k_wall_z,
                        .from = centre.x() + k_left,
                        .to = centre.x() + k_right,
                        .top = standing ? 0.56F : 0.24F,
                        .half = k_wall_half,
                        .broken = !standing});
  Armoury::add_forge(desc,
                     style,
                     {.foot = centre + BarracksSmithy::k_forge,
                      .scale = BarracksSmithy::k_forge_scale,
                      .flue_top = standing ? BarracksSmithy::k_flue_top : 1.02F,
                      .out = -1.0F,
                      .coals = standing,
                      .flame = false});
  if (!standing) {
    return;
  }
  Armoury::add_anvil(
      desc, style, centre + BarracksSmithy::k_anvil, BarracksSmithy::k_anvil_scale);
  const QVector3D tub = centre + BarracksSmithy::k_tub;
  constexpr float k_tub_radius = 0.12F;
  {
    BuildingPartMaterial const wood(desc, k_building_material_wood);
    desc.add_axial_mesh(Basin::tub,
                        tub,
                        tub + QVector3D(0.0F, BarracksSmithy::k_tub_height, 0.0F),
                        k_tub_radius,
                        style.timber);
  }
  Basin::add_round_pool(desc,
                        tub +
                            QVector3D(0.0F, BarracksSmithy::k_tub_height * 0.80F, 0.0F),
                        k_tub_radius,
                        style.timber * 0.5F,
                        BuildingStateMask::Normal);
}

} // namespace

void add_barracks_grounds(BuildingArchetypeDesc& desc,
                          const Dress::Style& style,
                          const BarracksGrounds& grounds,
                          BuildingState state) {
  add_drill_ground(desc, style, grounds);
  add_smithy(desc, style, grounds.smithy_centre, state);
}

} // namespace Render::GL
