#include "render/entity/camp_tents.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_outlines.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Camp {
namespace {

constexpr QVector3D k_inside{0.085F, 0.068F, 0.055F};

auto stake() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("camp/stake"), [] {
        constexpr std::array<ProfileRing, 4> rings{{
            {0, 1},
            {.80F, .94F},
            {.86F, .86F},
            {1, .05F},
        }};
        return turned_profile(rings, 7);
      });
  return mesh;
}

// One side of the cloth from the pegs up to the ridge: it stands up a little at the
// foot and sinks between there and the pole.
auto slope(float half, float ridge, float side) -> BuildingOutline {
  constexpr int k_pieces = 6;
  constexpr float k_skirt = 0.14F;
  constexpr float k_sag = 0.075F;
  BuildingOutline points{{side * half, 0.0F}};
  for (int i = 0; i <= k_pieces; ++i) {
    const float t = static_cast<float>(i) / k_pieces;
    const float in = 4.0F * k_sag * t * (1.0F - t);
    points.emplace_back(side * half * 0.95F * std::max(0.0F, 1.0F - t - (in * 0.55F)),
                        ridge * (k_skirt + ((1.0F - k_skirt) * t) - (in * 0.45F)));
  }
  return points;
}

} // namespace

void add_ridge_tent(BuildingArchetypeDesc& desc,
                    const RidgeTent& tent,
                    BuildingStateMask states) {
  const auto placed = [&](BuildingOutline outline) {
    for (QVector2D& point : outline) {
      point += QVector2D(tent.foot.x(), tent.foot.y());
    }
    return outline;
  };
  const float z = tent.foot.z();
  const float front = z + (tent.out * tent.length);
  {
    BuildingPartMaterial const leather(desc, k_building_material_leather);
    // Three breadths of hide, sewn together.
    constexpr int k_breadths = 3;
    BuildingOutline cover = slope(tent.half, tent.ridge, 1.0F);
    BuildingOutline far = slope(tent.half, tent.ridge, -1.0F);
    far.pop_back();
    cover.insert(cover.end(), far.rbegin(), far.rend());
    cover = placed(cover);
    const float breadth = 2.0F * tent.length / k_breadths;
    for (int i = 0; i < k_breadths; ++i) {
      const float from = z - tent.length + (breadth * static_cast<float>(i));
      desc.add_extrusion(cover,
                         {2, from, from + breadth},
                         weathered(tent.hide, tent.seed + i, 0.07F),
                         states);
    }
    // The way in is dark between its flaps, which are folded back over the front.
    const float h = tent.half;
    const float r = tent.ridge;
    desc.add_extrusion(
        placed({{-h * 0.40F, 0.0F}, {h * 0.40F, 0.0F}, {0.0F, r * 0.80F}}),
        {2, front - (tent.out * 0.01F), front + (tent.out * h * 0.02F)},
        k_inside,
        states);
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_extrusion(
          placed({{side * h * 0.38F, 0.0F},
                  {side * h * 0.70F, 0.0F},
                  {side * h * 0.50F, r * 0.24F},
                  {side * h * 0.13F, r * 0.76F},
                  {side * h * 0.01F, r * 0.80F}}),
          {2, front - (tent.out * 0.01F), front + (tent.out * h * 0.075F)},
          tent.hem,
          states);
    }
  }
  BuildingPartMaterial const wood(desc, k_building_material_wood);
  const float pole = tent.half * 0.05F;
  const float reach = tent.length + (tent.half * 0.14F);
  const QVector3D ridge = tent.foot + QVector3D(0.0F, tent.ridge + (pole * 0.4F), 0.0F);
  desc.add_cylinder(ridge - QVector3D(0.0F, 0.0F, reach),
                    ridge + QVector3D(0.0F, 0.0F, reach),
                    pole,
                    tent.pole,
                    states);
}

void add_palisade(BuildingArchetypeDesc& desc, const Palisade& palisade) {
  const QVector2D run = palisade.to - palisade.from;
  const float length = run.length();
  const int count =
      std::max(1, static_cast<int>(std::lround(length / (palisade.radius * 1.86F))));
  const auto place = [&](float share, float y) {
    const QVector2D at = palisade.from + (run * share);
    return QVector3D(at.x(), y, at.y());
  };
  BuildingPartMaterial const wood(desc, k_building_material_wood);
  const float height = palisade.top - palisade.foot;
  for (int i = 0; i < count; ++i) {
    const int seed = palisade.seed + i;
    const bool gone = decay_hash(seed * 3) < palisade.lost;
    if (gone && i % 3 == 0) {
      continue;
    }
    const float share = (static_cast<float>(i) + 0.5F) / static_cast<float>(count);
    // No two are cut to the same length.
    const float tall = height * (0.94F + (0.06F * decay_hash(seed))) *
                       (gone ? 0.35F + (0.3F * decay_hash(seed + 7)) : 1.0F);
    desc.add_axial_mesh(stake,
                        place(share, palisade.foot),
                        place(share, palisade.foot + tall),
                        palisade.radius * (0.94F + (0.10F * decay_hash(seed + 31))),
                        weathered(palisade.timber, seed, 0.09F));
  }
  if (palisade.lost > 0.0F) {
    return;
  }
  const bool along_x = std::abs(run.x()) > std::abs(run.y());
  const float rail = palisade.radius * 0.55F;
  const QVector3D half = along_x
                             ? QVector3D(length * 0.5F, rail, palisade.radius * 1.35F)
                             : QVector3D(palisade.radius * 1.35F, rail, length * 0.5F);
  desc.add_box(place(0.5F, palisade.foot + (height * 0.62F)), half, palisade.rail);
}

} // namespace Render::GL::Camp
