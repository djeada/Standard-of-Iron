#include "render/entity/tenement_shell.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "render/entity/building_decay.h"
#include "render/entity/garden_herbs.h"
#include "render/entity/pottery.h"

namespace Render::GL {

using namespace TenementLot;
using namespace TenementShellDims;

TenementShell::TenementShell(BuildingArchetypeDesc& desc,
                             BuildingState state,
                             int variant,
                             std::uint8_t wall_slot,
                             std::uint8_t dado_slot)
    : m_desc(desc)
    , m_state(state)
    , m_variant(variant)
    , m_traits(tenement_traits(variant))
    , m_top(tenement_wall_top(m_traits))
    , m_wall_slot(wall_slot)
    , m_dado_slot(dado_slot) {
}

void TenementShell::add_jar(const QVector3D& foot, float scale, const QVector3D& clay) {
  add_pottery(m_desc,
              VesselForm::WaterJar,
              foot,
              foot + QVector3D(0, .262F * scale, 0),
              .058F * scale,
              clay,
              clay * .63F,
              BuildingStateMask::All);
}

void TenementShell::add_planter(const QVector3D& foot,
                                const QVector3D& clay,
                                const QVector3D& leaf,
                                float top) {
  add_pottery(m_desc,
              VesselForm::Planter,
              foot,
              foot + QVector3D(0, .07F, 0),
              .045F,
              clay,
              {.28F, .19F, .12F},
              BuildingStateMask::All);
  BuildingPartMaterial const plant(m_desc, k_building_material_plant);
  m_desc.add_axial_mesh(garden_herbs,
                        foot + QVector3D(0.0F, 0.056F, 0.0F),
                        foot + QVector3D(0.0F, top, 0.0F),
                        0.062F,
                        leaf);
}

auto TenementShell::intact() const -> bool {
  return m_state == BuildingState::Normal;
}

auto TenementShell::storeys() const -> int {
  return m_state == BuildingState::Destroyed ? 1 : m_traits.storeys;
}

auto TenementShell::floor_y(int storey) const -> float {
  return Game::Visuals::Town::tenement_floor(storey);
}

auto TenementShell::ceiling_y(int storey) const -> float {
  return floor_y(storey + 1);
}

auto TenementShell::roll(int salt) const -> float {
  return decay_hash((m_variant * 977) + (salt * 131) + 19);
}

auto TenementShell::cap(float x) const -> float {
  const int bucket = static_cast<int>(std::floor((x + 2.0F) / 0.30F));
  switch (m_state) {
  case BuildingState::Damaged:
    if (x < k_break_x) {
      return std::numeric_limits<float>::max();
    }
    return floor_y(m_traits.storeys - 1) +
           ((m_traits.storeys > 1 ? k_upper_storey : k_ground_storey) *
            (0.26F + (0.52F * roll(bucket + 40))));
  case BuildingState::Destroyed:
    return k_pavement_top + (k_ground_storey * (0.26F + (0.46F * roll(bucket + 70))));
  case BuildingState::Normal:
  default:
    return std::numeric_limits<float>::max();
  }
}

void TenementShell::box(float x0,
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

void TenementShell::slot_box(
    float x0, float x1, float y0, float y1, float z0, float z1, std::uint8_t slot) {
  if (x1 - x0 < 1.0e-4F || y1 - y0 < 1.0e-4F || z1 - z0 < 1.0e-4F) {
    return;
  }

  const bool plaster = slot == m_wall_slot || slot == m_dado_slot;
  BuildingPartMaterial const material(
      m_desc, plaster ? k_building_material_limewash : m_desc.material());
  m_desc.add_palette_box(
      QVector3D((x0 + x1) * 0.5F, (y0 + y1) * 0.5F, (z0 + z1) * 0.5F),
      QVector3D((x1 - x0) * 0.5F, (y1 - y0) * 0.5F, (z1 - z0) * 0.5F),
      slot);
}

auto TenementShell::face(TenementSide side) -> float {
  return side == TenementSide::Front ? k_front : k_rear;
}

auto TenementShell::outward(TenementSide side) -> float {
  return side == TenementSide::Front ? 1.0F : -1.0F;
}

void TenementShell::trim(TenementSide side,
                         float x0,
                         float x1,
                         float y0,
                         float y1,
                         float proud,
                         float depth,
                         const QVector3D& color) {
  const float outer = face(side) + (outward(side) * proud);
  const float inner = outer - (outward(side) * depth);
  box(x0, x1, y0, y1, std::min(outer, inner), std::max(outer, inner), color);
}

void TenementShell::wall_piece(
    TenementSide side, float x0, float x1, float y0, float y1, bool dado) {
  const float z_outer = face(side);
  const float z_inner = z_outer - (outward(side) * k_wall);
  const float z0 = std::min(z_outer, z_inner);
  const float z1 = std::max(z_outer, z_inner);
  const auto lay_strip = [&](float from, float to) {
    const float top = std::min(y1, cap((from + to) * 0.5F));
    if (top <= y0) {
      return;
    }
    if (dado && y0 < k_dado_top) {
      slot_box(from, to, y0, std::min(top, k_dado_top), z0, z1, m_dado_slot);
      slot_box(from, to, k_dado_top, top, z0, z1, m_wall_slot);
    } else {
      slot_box(from, to, y0, top, z0, z1, m_wall_slot);
    }
  };
  if (intact() || (x1 - x0) <= 0.34F) {
    lay_strip(x0, x1);
    return;
  }
  const int strips = std::max(1, static_cast<int>(std::ceil((x1 - x0) / 0.30F)));
  const float step = (x1 - x0) / static_cast<float>(strips);
  for (int index = 0; index < strips; ++index) {
    lay_strip(x0 + (step * static_cast<float>(index)),
              x0 + (step * static_cast<float>(index + 1)));
  }
}

void TenementShell::wall_storey(TenementSide side,
                                int storey,
                                std::vector<TenementOpening> openings) {
  std::sort(
      openings.begin(),
      openings.end(),
      [](const TenementOpening& a, const TenementOpening& b) { return a.x0 < b.x0; });
  const float y0 = storey == 0 ? 0.0F : floor_y(storey);
  const float y1 = ceiling_y(storey);
  const bool dado = storey == 0 && side == TenementSide::Front;
  float cursor = -k_inner_half;
  for (const TenementOpening& opening : openings) {
    wall_piece(side, cursor, opening.x0, y0, y1, dado);
    wall_piece(side, opening.x0, opening.x1, y0, opening.y0, dado);
    wall_piece(side, opening.x0, opening.x1, opening.y1, y1, dado);
    cursor = opening.x1;
  }
  wall_piece(side, cursor, k_inner_half, y0, y1, dado);
}

auto TenementShell::side_lights(float sign,
                                int storey) const -> std::vector<TenementOpening> {
  // The street storey of a side wall is blind, and so is whatever fell down.
  bool const fallen = m_state == BuildingState::Destroyed ||
                      (!intact() && sign > 0.0F && storey >= m_traits.storeys - 1);
  if (storey <= 0 || fallen) {
    return {};
  }
  const float sill = floor_y(storey) + 0.30F;
  const float head = floor_y(storey) + 0.54F;
  const int pick = m_variant + storey + (sign > 0.0F ? 1 : 0);
  if ((pick % 3) == 0) {
    return {{k_mid_z - 0.13F, k_mid_z + 0.13F, sill, head}};
  }
  constexpr float k_apart = 0.52F;
  constexpr float k_half = 0.11F;
  return {{k_mid_z - k_apart - k_half, k_mid_z - k_apart + k_half, sill, head},
          {k_mid_z + k_apart - k_half, k_mid_z + k_apart + k_half, sill, head}};
}

void TenementShell::side_trim(float sign,
                              float z0,
                              float z1,
                              float y0,
                              float y1,
                              float proud,
                              float depth,
                              const QVector3D& color) {
  const float outer = sign * (k_half_width + proud);
  const float inner = outer - (sign * depth);
  box(std::min(outer, inner), std::max(outer, inner), y0, y1, z0, z1, color);
}

void TenementShell::side_slot_trim(float sign,
                                   float z0,
                                   float z1,
                                   float y0,
                                   float y1,
                                   float proud,
                                   float depth,
                                   std::uint8_t slot) {
  const float outer = sign * (k_half_width + proud);
  const float inner = outer - (sign * depth);
  slot_box(std::min(outer, inner), std::max(outer, inner), y0, y1, z0, z1, slot);
}

void TenementShell::add_side_wall(float sign) {
  const float x0 = sign > 0.0F ? k_inner_half : -k_half_width;
  const float x1 = sign > 0.0F ? k_half_width : -k_inner_half;
  const auto lay = [&](float y0, float y1, float z0, float z1) {
    slot_box(x0, x1, y0, y1, z0, z1, m_wall_slot);
  };
  // A storey of the wall, laid around its lights.
  const auto lay_storey = [&](int storey, float y0, float y1) {
    float cursor = k_rear;
    for (const TenementOpening& light : side_lights(sign, storey)) {
      lay(y0, y1, cursor, light.x0);
      lay(y0, light.y0, light.x0, light.x1);
      lay(light.y1, y1, light.x0, light.x1);
      cursor = light.x1;
    }
    lay(y0, y1, cursor, k_front);
  };
  const bool destroyed = m_state == BuildingState::Destroyed;
  const int standing =
      destroyed ? 0 : m_traits.storeys - (intact() || sign < 0.0F ? 0 : 1);
  for (int storey = 0; storey < standing; ++storey) {
    lay_storey(storey,
               storey == 0 ? 0.0F : floor_y(storey),
               storey == m_traits.storeys - 1 ? m_top : floor_y(storey + 1));
  }
  if (standing == m_traits.storeys) {
    return;
  }
  const float base = destroyed ? 0.0F : floor_y(m_traits.storeys - 1);
  constexpr int k_strips = 5;
  const float step = (k_front - k_rear) / static_cast<float>(k_strips);
  const float storey_height = destroyed ? k_ground_storey : k_upper_storey;
  for (int index = 0; index < k_strips; ++index) {
    const float rise =
        storey_height * (0.24F + (0.56F * roll(index + (sign > 0.0F ? 110 : 130))));
    slot_box(x0,
             x1,
             base,
             base + rise,
             k_rear + (step * static_cast<float>(index)),
             k_rear + (step * static_cast<float>(index + 1)),
             m_wall_slot);
  }
}

} // namespace Render::GL
