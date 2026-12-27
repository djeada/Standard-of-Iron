#include "render/entity/nations/roman/military_building_parts.h"

#include <cmath>

namespace Render::GL::Roman::MilitaryBuilding {

namespace Pal = BuildingPalette;

void add_scutum(
    Author& a, const QVector3D& at, float yaw, float lean, BuildingStateMask states) {
  const float rad = yaw / k_deg;
  const float angle = lean / k_deg;
  const QVector3D out(std::sin(rad) * std::cos(angle),
                      std::sin(angle),
                      std::cos(rad) * std::cos(angle));
  a.turned(at,
           QVector3D(0.24F, 0.40F, 0.025F),
           QVector3D(-lean, yaw, 0.0F),
           k_scutum,
           states);
  a.turned(at + out * 0.028F,
           QVector3D(0.25F, 0.022F, 0.014F),
           QVector3D(-lean, yaw, 0.0F),
           Pal::k_gold,
           BuildingStateMask::Normal);
  a.turned(at + out * 0.028F,
           QVector3D(0.025F, 0.38F, 0.014F),
           QVector3D(-lean, yaw, 0.0F),
           Pal::k_gold,
           BuildingStateMask::Normal);
  a.rod(at + out * 0.03F,
        at + out * 0.075F,
        0.072F,
        Pal::k_bronze,
        BuildingStateMask::Normal);
}

} // namespace Render::GL::Roman::MilitaryBuilding
