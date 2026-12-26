#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>

#include "game/core/component.h"
#include "game/visuals/team_colors.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_state.h"
#include "render/entity/garden_herbs.h"
#include "render/entity/nations/carthage/barracks_authoring.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/turned_profile.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"
#include "render/geom/shared_geometry_cache.h"
#include "render/math/math_utils.h"

namespace Render::GL::Carthage {

using namespace barracks_detail;

namespace {

constexpr auto k_mask_intact = k_building_state_mask_intact;
constexpr auto k_mask_normal = BuildingStateMask::Normal;
constexpr QVector3D k_snow{0.86F, 0.89F, 0.94F};

// The local Y axis follows the stem. A folded section carries the blade
// up to the middle of the frond, then narrows to a drooping point.
auto palm_frond() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("barracks/palm_frond"), [] {
        LeafMesh leaves;
        // Slight breaks along the edges suggest individual pairs of leaflets.
        constexpr std::array<float, 8> width{
            .08F, .66F, 1, .60F, .83F, .38F, .48F, .03F};
        std::array<QVector3D, 3> prev;
        for (unsigned i = 0; i < width.size(); ++i) {
          const float t = static_cast<float>(i) / (width.size() - 1);
          const float lift = 4.F * t * (1.F - t);
          const std::array<QVector3D, 3> next{{
              {-width[i], t - .5F, lift},
              {0, t - .5F, lift + width[i] * .38F},
              {width[i], t - .5F, lift},
          }};
          if (i > 0) {
            for (unsigned j = 0; j < 3; ++j) {
              const auto k = (j + 1) % 3;
              leaves.face(prev[j], next[j], prev[k]);
              leaves.face(next[j], next[k], prev[k]);
            }
          }
          prev = next;
        }
        return leaves.build();
      });
  return mesh;
}

auto fir_boughs() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("barracks/fir"), [] {
        constexpr std::array<ProfileRing, 5> rings{{
            {0, .66F},
            {.08F, 1},
            {.20F, .76F},
            {.61F, .41F},
            {1, .035F},
        }};
        return turned_profile(rings, 9);
      });
  return mesh;
}

void add_palm(BuildingArchetypeDesc& desc,
              const CarthagePalette& c,
              const QVector3D& base,
              float height,
              float lean_x,
              int seed) {
  BuildingPartMaterial const timber(desc, k_building_material_wood);
  constexpr int k_segments = 4;
  QVector3D from = base;
  for (int i = 0; i < k_segments; ++i) {
    const float t0 = static_cast<float>(i) / k_segments;
    const float t1 = static_cast<float>(i + 1) / k_segments;
    const QVector3D to(base.x() + lean_x * t1 * t1,
                       base.y() + height * t1,
                       base.z() + 0.04F * std::sin(static_cast<float>(seed + i)));
    desc.add_cylinder(from,
                      to,
                      0.078F - 0.014F * t0,
                      weathered(c.palm_trunk, seed + i, 0.03F),
                      k_mask_intact);
    from = to;
  }
  BuildingPartMaterial const plant(desc, k_building_material_plant);
  const QVector3D crown = from;
  for (int i = 0; i < 13; ++i) {
    const float yaw = i * 2.4F + .29F * seed;
    const float reach = .58F - .023F * i;
    const QVector3D tip(std::sin(yaw) * reach, -.36F + .05F * i, std::cos(yaw) * reach);
    // The lower, older leaves weather more than the fresh green crown.
    const auto color = i < 6 ? weathered(c.frond_dark, seed + i, .12F) : c.frond;
    desc.add_axial_mesh(palm_frond, crown, crown + tip, .095F, color, k_mask_intact);
  }
  for (float side : {-1.F, 1.F}) {
    desc.add_axial_mesh(fir_boughs,
                        crown + QVector3D(.08F * side, -.055F, 0),
                        crown + QVector3D(.125F * side, -.22F, 0),
                        .054F,
                        c.date,
                        k_mask_normal);
  }
}

void add_fir(BuildingArchetypeDesc& desc,
             const CarthagePalette& c,
             const QVector3D& base,
             float height,
             int seed) {
  const QVector3D needle{0.13F, 0.24F, 0.17F};
  const QVector3D needle_dark{0.09F, 0.18F, 0.13F};
  {
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    desc.add_cylinder(base,
                      base + QVector3D(0, height * .32F, 0),
                      .069F,
                      weathered(c.wood_dark, seed, .03F),
                      k_mask_intact);
  }
  BuildingPartMaterial const foliage(desc, k_building_material_plant);
  const auto at = [&](float t) {
    return base + QVector3D(0, height * t, 0);
  };
  for (int tier = 0; tier < 4; ++tier) {
    const float low = .18F + .14F * tier;
    const float high = low + .38F - .025F * tier;
    const float radius = .43F - .074F * tier;
    desc.add_axial_mesh(fir_boughs,
                        at(low),
                        at(high),
                        radius,
                        tier % 2 == 0 ? needle : needle_dark,
                        k_mask_intact);
    desc.add_axial_mesh(fir_boughs,
                        at(low + .052F),
                        at(high + .016F),
                        radius * .865F,
                        k_snow,
                        k_mask_intact);
  }
}

auto build_barracks_greenery_desc_impl(bool cold_climate) -> BuildingArchetypeDesc {
  CarthagePalette const c = make_palette(QVector3D(1.0F, 1.0F, 1.0F));
  BuildingArchetypeDesc desc(cold_climate ? "carthage_barracks_firs"
                                          : "carthage_barracks_palms");
  for (float side : {-1.F, 1.F}) {
    const bool front = side > 0.F;
    const QVector3D base =
        front ? QVector3D(1.74F, 0, 1.44F) : QVector3D(-1.80F, 0, -.42F);
    // Carry the planting bed up through the steps to the platform surface.
    {
      BuildingPartMaterial const curb(desc, k_building_material_stone);
      desc.add_box(base + QVector3D(0, .125F, 0),
                   {.155F, .125F, .155F},
                   c.sandstone_light,
                   k_mask_intact);
      desc.add_box(base + QVector3D(0, .252F, 0),
                   {.124F, .008F, .124F},
                   cold_climate ? k_snow : BuildingPalette::k_earth_dark,
                   k_mask_intact);
    }
    if (cold_climate) {
      add_fir(desc, c, base, front ? 1.85F : 2.10F, front ? 3 : 7);
    } else {
      add_palm(
          desc, c, base, front ? 2.05F : 2.30F, front ? -.10F : .08F, front ? 3 : 7);
    }
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    desc.add_tapered_box(base + QVector3D(0, .085F, 0),
                         {.132F, .085F, .132F},
                         BuildingTaper{.top_x = .49F, .top_z = .49F},
                         c.wood_dark,
                         BuildingStateMask::Destroyed);
  }
  return desc;
}

} // namespace

auto build_barracks_palms_desc(BuildingState) -> BuildingArchetypeDesc {
  return build_barracks_greenery_desc_impl(false);
}

auto build_barracks_firs_desc(BuildingState) -> BuildingArchetypeDesc {
  return build_barracks_greenery_desc_impl(true);
}

} // namespace Render::GL::Carthage
