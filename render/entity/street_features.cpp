#include "render/entity/street_features.h"

#include <algorithm>

#include "render/entity/building_decay.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_goods.h"

namespace Render::GL {
namespace {

constexpr QVector3D k_void{0.11F, 0.095F, 0.08F};

// A slab lying on the wall, starting and ending `from` and `to` in front of it.
void slab(BuildingArchetypeDesc& desc,
          const WallSpot& spot,
          float x0,
          float x1,
          float y0,
          float y1,
          float from,
          float to,
          const QVector3D& color) {
  const float a = spot.face + (spot.out * from);
  const float b = spot.face + (spot.out * to);
  LotParts(desc).box(x0, x1, y0, y1, std::min(a, b), std::max(a, b), color);
}

} // namespace

void add_notice_board(BuildingArchetypeDesc& desc,
                      const WallSpot& spot,
                      const StreetFeatureLook& look,
                      int seed) {
  constexpr float k_half_w = 0.17F;
  const float low = spot.foot + 0.38F;
  const float high = low + 0.25F;
  constexpr QVector3D k_board{0.90F, 0.88F, 0.82F};
  constexpr QVector3D k_ink{0.42F, 0.10F, 0.08F};
  {
    BuildingPartMaterial const timber(desc, k_building_material_wood);
    slab(desc,
         spot,
         spot.x - k_half_w - 0.018F,
         spot.x + k_half_w + 0.018F,
         low - 0.018F,
         high + 0.018F,
         0.0F,
         0.016F,
         look.timber_dark);
  }
  slab(desc,
       spot,
       spot.x - k_half_w,
       spot.x + k_half_w,
       low,
       high,
       0.016F,
       0.021F,
       k_board);
  for (int line = 0; line < 5; ++line) {
    const float y = high - 0.035F - (0.042F * static_cast<float>(line));
    const float length = line == 0 ? 0.16F : 0.20F + (0.10F * decay_hash(seed + line));
    const float left = line == 0 ? spot.x - 0.08F : spot.x - k_half_w + 0.02F;
    const float tall = line == 0 ? 0.013F : 0.007F;
    slab(desc, spot, left, left + length, y - tall, y + tall, 0.021F, 0.024F, k_ink);
  }
}

void add_lamp_niche(BuildingArchetypeDesc& desc,
                    const WallSpot& spot,
                    const StreetFeatureLook& look) {
  constexpr float k_half_w = 0.10F;
  const float sill = spot.foot + 0.40F;
  const float head = sill + 0.24F;
  slab(desc,
       spot,
       spot.x - k_half_w - 0.035F,
       spot.x + k_half_w + 0.035F,
       sill - 0.035F,
       sill,
       0.0F,
       0.075F,
       look.stone_shade);
  for (const float side : {-1.0F, 1.0F}) {
    const float jamb = spot.x + (side * (k_half_w + 0.0175F));
    slab(desc,
         spot,
         jamb - 0.0175F,
         jamb + 0.0175F,
         sill,
         head,
         0.0F,
         0.045F,
         look.stone);
  }
  slab(desc,
       spot,
       spot.x - k_half_w - 0.05F,
       spot.x + k_half_w + 0.05F,
       head,
       head + 0.045F,
       0.0F,
       0.065F,
       look.stone);
  slab(desc,
       spot,
       spot.x - k_half_w,
       spot.x + k_half_w,
       sill,
       head,
       0.0F,
       0.004F,
       k_void);
  add_market_amphora(desc,
                     QVector3D(spot.x, sill, spot.face + (spot.out * 0.042F)),
                     look.clay,
                     look.clay_dark,
                     0.40F);
}

} // namespace Render::GL
