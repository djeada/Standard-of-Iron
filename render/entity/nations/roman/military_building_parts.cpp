#include "render/entity/nations/roman/military_building_parts.h"

#include <cmath>
#include <string>

#include "render/entity/building_ornaments.h"
#include "render/entity/nation_motifs.h"

namespace Render::GL::Roman::MilitaryBuilding {

namespace Pal = BuildingPalette;

void add_roman_brazier(Author& a, const QVector3D& at, BuildingStateMask states) {
  {
    BuildingPartMaterial const metal(a.desc(), k_building_material_metal);
    for (int leg = 0; leg < 3; ++leg) {
      const float angle = static_cast<float>(leg) * 2.0944F + 0.4F;
      a.rod(at + QVector3D(std::cos(angle) * 0.16F, 0.0F, std::sin(angle) * 0.16F),
            at + QVector3D(std::cos(angle) * 0.10F, 0.72F, std::sin(angle) * 0.10F),
            0.018F,
            Pal::k_bronze,
            states);
    }
    a.rod(at + QVector3D(0.0F, 0.68F, 0.0F),
          at + QVector3D(0.0F, 0.80F, 0.0F),
          0.17F,
          Pal::k_bronze,
          states);
    a.rod(at + QVector3D(0.0F, 0.80F, 0.0F),
          at + QVector3D(0.0F, 0.84F, 0.0F),
          0.19F,
          Pal::k_gold * 0.82F,
          states);
  }
  {
    BuildingPartLabel const flame(a.desc(), std::string(Motif::k_fire_label));
    a.cone(at + QVector3D(0.0F, 0.82F, 0.0F),
           at + QVector3D(0.0F, 1.12F, 0.0F),
           Motif::k_fire_radius * 1.45F,
           k_fire,
           k_normal);
  }
}

void add_scutum(
    Author& a, const QVector3D& at, float yaw, float lean, BuildingStateMask states) {
  const float rad = yaw / k_deg;
  const QVector3D out(std::sin(rad), 0.0F, std::cos(rad));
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
