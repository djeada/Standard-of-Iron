#pragma once

#include <QVector3D>

#include <cstdint>

#include "render/entity/building_archetype_desc.h"

namespace Render::GL {

struct MarketGoodsPalette {
  QVector3D clay;
  QVector3D clay_dark;
  QVector3D wicker;
  QVector3D wicker_dark;
  QVector3D burlap;
  QVector3D timber;
  QVector3D timber_dark;
  QVector3D metal;
  QVector3D rope;
};

void add_market_amphora(BuildingArchetypeDesc& desc,
                        const QVector3D& base,
                        const QVector3D& clay,
                        const QVector3D& band,
                        float scale = 1.0F,
                        bool slender = false);

void add_market_basket(BuildingArchetypeDesc& desc,
                       const QVector3D& base,
                       float radius,
                       const MarketGoodsPalette& palette,
                       const QVector3D& goods_a,
                       const QVector3D& goods_b);

void add_market_sack(BuildingArchetypeDesc& desc,
                     const QVector3D& base,
                     float radius,
                     float height,
                     const MarketGoodsPalette& palette,
                     const QVector3D& content,
                     bool open,
                     BuildingStateMask mask = BuildingStateMask::Normal);

// A tied sack in the colours of its instance.
void add_stock_sack(BuildingArchetypeDesc& desc,
                    const QVector3D& base,
                    float radius,
                    float height,
                    std::uint8_t cloth_slot,
                    std::uint8_t rope_slot);

void add_market_crate(BuildingArchetypeDesc& desc,
                      const QVector3D& center,
                      const QVector3D& half,
                      const MarketGoodsPalette& palette,
                      bool lidded);

void add_market_fruit(BuildingArchetypeDesc& desc,
                      const QVector3D& centre,
                      float radius,
                      const QVector3D& colour);

// What a shop shows behind its door: a few large things of one trade. `spot` is on the
// floor in the middle of the opening.
void add_shop_wares(BuildingArchetypeDesc& desc,
                    const QVector3D& spot,
                    const MarketGoodsPalette& palette,
                    int trade);

} // namespace Render::GL
