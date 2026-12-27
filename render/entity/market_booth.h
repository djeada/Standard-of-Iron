#pragma once

#include <QVector3D>

#include <cstdint>

#include "render/entity/building_archetype_desc.h"

namespace Render::GL {

// A seller's booth: a counter under a cloth thrown over a ridge pole, closed behind.
struct MarketBooth {
  float x{0.0F};
  float z{0.0F};
  // The counter runs along z and faces along x, or runs along x and faces z.
  bool along_z{false};
  float front{1.0F};
  float ground{0.0F};
  float counter_top{0.27F};
  float eave{0.66F};
  float ridge{0.88F};
  float half_run{0.44F};
  float half_depth{0.32F};
  std::uint8_t cloth_slot{3};
  // Its tent, see BuildingSheet.
  bool dyed{false};
  int seed{0};
  QVector3D timber;
  QVector3D timber_dark;

  // A point of the booth: u along the counter, w outward to the customer.
  [[nodiscard]] auto at(float u, float y, float w) const -> QVector3D {
    return along_z ? QVector3D(x + (front * w), y, z + u)
                   : QVector3D(x + u, y, z + (front * w));
  }
  // Where the middle of its counter lies.
  [[nodiscard]] auto counter_w() const -> float { return half_depth - 0.105F; }
};

void add_market_booth(BuildingArchetypeDesc& desc, const MarketBooth& booth);

} // namespace Render::GL
