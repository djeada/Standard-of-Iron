#include "render/entity/home_yard.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "render/entity/basin.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/garden_herbs.h"
#include "render/entity/pottery.h"

namespace Render::GL {
namespace {

constexpr std::array<QVector3D, 4> k_leaf_greens{QVector3D(0.17F, 0.37F, 0.13F),
                                                 QVector3D(0.30F, 0.46F, 0.16F),
                                                 QVector3D(0.11F, 0.28F, 0.12F),
                                                 QVector3D(0.38F, 0.50F, 0.20F)};
constexpr QVector3D k_earth{0.30F, 0.23F, 0.16F};
constexpr QVector3D k_clay{0.62F, 0.36F, 0.23F};
constexpr QVector3D k_slip{0.42F, 0.24F, 0.16F};

auto leaf(int salt) -> QVector3D {
  const auto index = static_cast<std::size_t>(decay_hash(salt) * 3.99F);
  return weathered(k_leaf_greens[index % k_leaf_greens.size()], salt, 0.10F);
}

} // namespace

void add_herb_bed(BuildingArchetypeDesc& desc,
                  const Dress::Style& style,
                  const HerbBed& bed) {
  BuildingPartLabel const label(desc, "herb_bed");
  constexpr float k_wall = 0.034F;
  constexpr float k_lip = 0.006F;
  const QVector3D earth = bed.foot + QVector3D(0.0F, bed.kerb * 0.80F, 0.0F);
  {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    Dress::add_ring(desc,
                    Basin::wall_section(bed.kerb, k_wall, k_lip),
                    bed.foot,
                    bed.half_x - k_lip,
                    bed.half_z - k_lip,
                    style.stone,
                    k_building_state_mask_intact);
    desc.add_box((bed.foot + earth) * 0.5F,
                 {bed.half_x - k_wall, bed.kerb * 0.40F, bed.half_z - k_wall},
                 k_earth,
                 k_building_state_mask_intact);
  }
  const bool along_x = bed.half_x > bed.half_z;
  const float length = std::max(bed.half_x, bed.half_z) - 0.075F;
  const float breadth = std::min(bed.half_x, bed.half_z) - k_wall;
  const int plants = std::max(3, static_cast<int>(std::lround(length * 2.0F / 0.095F)));
  BuildingPartMaterial const herb(desc, k_building_material_plant);
  for (int i = 0; i < plants; ++i) {
    const int salt = (bed.seed * 41) + (i * 7);
    const float along =
        length *
        ((2.0F * static_cast<float>(i) / static_cast<float>(plants - 1)) - 1.0F);
    const float across = breadth * (i % 2 == 0 ? -0.34F : 0.34F);
    const QVector3D root = earth + (along_x ? QVector3D(along, 0.0F, across)
                                            : QVector3D(across, 0.0F, along));
    const float height = bed.growth * (0.62F + (0.38F * decay_hash(salt)));
    desc.add_axial_mesh(garden_herbs,
                        root,
                        root + QVector3D(0.0F, height, 0.0F),
                        0.062F + (0.022F * decay_hash(salt + 3)),
                        leaf(salt + 5),
                        k_building_state_mask_intact);
  }
}

void add_home_yard(BuildingArchetypeDesc& desc,
                   const Dress::Style& style,
                   float footing,
                   int seed) {
  add_herb_bed(desc, style, {.foot = {footing + 0.105F, 0.0F, -0.10F}, .seed = seed});
  BuildingPartLabel const label(desc, "water_jars");
  const auto jar = [&](float x, float z, float size) {
    const QVector3D foot(x, 0.0F, footing + z);
    add_pottery(desc,
                VesselForm::WaterJar,
                foot,
                foot + QVector3D(0.0F, 0.30F * size, 0.0F),
                0.072F * size,
                k_clay,
                k_slip,
                k_building_state_mask_intact);
  };
  jar(0.62F, 0.085F, 0.95F);
  jar(0.77F, 0.070F, 0.72F);
}

} // namespace Render::GL
