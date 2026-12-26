#pragma once

#include <QVector3D>

#include <cstdint>

#include "render/entity/building_archetype_desc.h"

namespace Render::GL {

class LotParts {
public:
  explicit LotParts(BuildingArchetypeDesc& desc)
      : m_desc(desc) {}

  [[nodiscard]] auto desc() -> BuildingArchetypeDesc& { return m_desc; }

  void box(float x0,
           float x1,
           float y0,
           float y1,
           float z0,
           float z1,
           const QVector3D& color) {
    if (x1 - x0 < 1.0e-4F || y1 - y0 < 1.0e-4F || z1 - z0 < 1.0e-4F) {
      return;
    }
    m_desc.add_box(QVector3D((x0 + x1) * 0.5F, (y0 + y1) * 0.5F, (z0 + z1) * 0.5F),
                   QVector3D((x1 - x0) * 0.5F, (y1 - y0) * 0.5F, (z1 - z0) * 0.5F),
                   color);
  }

  void slot(float x0,
            float x1,
            float y0,
            float y1,
            float z0,
            float z1,
            std::uint8_t palette_slot,
            int material = k_building_material_stone) {
    if (x1 - x0 < 1.0e-4F || y1 - y0 < 1.0e-4F || z1 - z0 < 1.0e-4F) {
      return;
    }
    BuildingPartMaterial const scope(m_desc, material);
    m_desc.add_palette_box(
        QVector3D((x0 + x1) * 0.5F, (y0 + y1) * 0.5F, (z0 + z1) * 0.5F),
        QVector3D((x1 - x0) * 0.5F, (y1 - y0) * 0.5F, (z1 - z0) * 0.5F),
        palette_slot);
  }

  // Cut the gable to both pitches and keep the wall's palette slot.
  void gable(float x0,
             float x1,
             float eave,
             float rise,
             float rear,
             float front,
             std::uint8_t palette_slot,
             int material) {
    if (x1 <= x0 || rise <= 0.F || front <= rear) {
      return;
    }
    BuildingPartMaterial const scope(m_desc, material);
    m_desc.add_palette_tapered_box(
        {(x0 + x1) * .5F, eave + rise * .5F, (front + rear) * .5F},
        {(x1 - x0) * .5F, rise * .5F, (front - rear) * .5F},
        BuildingTaper{.top_z = 0.F},
        palette_slot);
  }

  // A shaded opening above the stored grain. Slats and frame scale together
  // from granaries to warehouses. The wall faces +Z.
  void vent(const QVector3D& center,
            float half_width,
            float half_height,
            const QVector3D& timber,
            BuildingStateMask states = k_building_state_mask_intact) {
    BuildingPartMaterial const wood(m_desc, k_building_material_wood);
    m_desc.add_box(center,
                   {half_width, half_height, half_height * .08F},
                   timber * .28F,
                   states);
    for (float side : {-1.F, 1.F}) {
      m_desc.add_box(center + QVector3D(side * half_width, 0, half_height * .14F),
                     {half_height * .10F, half_height * 1.08F, half_height * .16F},
                     timber * .80F,
                     states);
    }
    for (int i = 0; i < 4; ++i) {
      float const offset = (static_cast<float>(i) - 1.5F) * half_height * .56F;
      m_desc.add_rotated_box(center + QVector3D(0, offset, half_height * .18F),
                             {half_width, half_height * .10F, half_height * .18F},
                             {26, 0, 0},
                             timber,
                             states);
    }
  }

  void cylinder(const QVector3D& from,
                const QVector3D& to,
                float radius,
                const QVector3D& color) {
    m_desc.add_cylinder(from, to, radius, color);
  }

  void
  post(float x, float z, float y0, float y1, float radius, const QVector3D& color) {
    m_desc.add_cylinder(QVector3D(x, y0, z), QVector3D(x, y1, z), radius, color);
  }

private:
  BuildingArchetypeDesc& m_desc;
};

} // namespace Render::GL
