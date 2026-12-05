#pragma once

#include <QVector3D>

#include <cstdint>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/nations/roman/building_palette.h"

// Colours, the part writer and the props shared by the castra and the fabrica.
namespace Render::GL::Roman::MilitaryBuilding {

inline constexpr auto k_all = BuildingStateMask::All;
inline constexpr auto k_intact = k_building_state_mask_intact;
inline constexpr auto k_normal = BuildingStateMask::Normal;
inline constexpr auto k_ruin = BuildingStateMask::Destroyed;
inline constexpr std::uint8_t k_team_slot = 0;
inline constexpr float k_deg = 57.29578F;

inline const QVector3D k_turf{0.37F, 0.34F, 0.22F};
inline const QVector3D k_turf_dark{0.26F, 0.29F, 0.17F};
inline const QVector3D k_earth{0.44F, 0.37F, 0.28F};
inline const QVector3D k_ditch{0.23F, 0.19F, 0.14F};
inline const QVector3D k_leather{0.56F, 0.40F, 0.24F};
inline const QVector3D k_leather_dark{0.36F, 0.25F, 0.16F};
inline const QVector3D k_shadow{0.08F, 0.07F, 0.06F};
inline const QVector3D k_scutum{0.58F, 0.14F, 0.11F};
inline const QVector3D k_iron{0.24F, 0.24F, 0.25F};
inline const QVector3D k_iron_bright{0.46F, 0.46F, 0.48F};
inline const QVector3D k_iron_hot{0.96F, 0.44F, 0.10F};
inline const QVector3D k_charcoal{0.10F, 0.09F, 0.09F};
inline const QVector3D k_brick{0.56F, 0.29F, 0.20F};
inline const QVector3D k_brick_dark{0.41F, 0.20F, 0.15F};
inline const QVector3D k_fire{0.98F, 0.50F, 0.12F};

class Author {
public:
  explicit Author(BuildingArchetypeDesc& desc)
      : m_desc(&desc) {}
  void box(const QVector3D& c,
           const QVector3D& h,
           const QVector3D& color,
           BuildingStateMask s = k_all) {
    m_desc->add_box(c, h, color, s);
  }
  void span(float x0,
            float x1,
            float y0,
            float y1,
            float z0,
            float z1,
            const QVector3D& color,
            BuildingStateMask s = k_all) {
    m_desc->add_box(QVector3D((x0 + x1) * 0.5F, (y0 + y1) * 0.5F, (z0 + z1) * 0.5F),
                    QVector3D((x1 - x0) * 0.5F, (y1 - y0) * 0.5F, (z1 - z0) * 0.5F),
                    color,
                    s);
  }
  void turned(const QVector3D& c,
              const QVector3D& h,
              const QVector3D& e,
              const QVector3D& color,
              BuildingStateMask s = k_all) {
    m_desc->add_rotated_box(c, h, e, color, s);
  }
  void rod(const QVector3D& a,
           const QVector3D& b,
           float r,
           const QVector3D& color,
           BuildingStateMask s = k_all) {
    m_desc->add_cylinder(a, b, r, color, s);
  }
  void cone(const QVector3D& a,
            const QVector3D& b,
            float r,
            const QVector3D& color,
            BuildingStateMask s = k_all) {
    m_desc->add_cone(a, b, r, color, s);
  }
  auto desc() -> BuildingArchetypeDesc& { return *m_desc; }

private:
  BuildingArchetypeDesc* m_desc;
};

// A Roman bronze tripod brazier with glowing embers (matching barracks & marketplace).
void add_roman_brazier(Author& a,
                       const QVector3D& at,
                       BuildingStateMask states = k_intact);

void add_scutum(Author& a,
                const QVector3D& at,
                float yaw,
                float lean,
                BuildingStateMask states = k_intact);

} // namespace Render::GL::Roman::MilitaryBuilding
