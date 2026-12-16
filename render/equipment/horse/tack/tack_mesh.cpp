#include "render/equipment/horse/tack/tack_mesh.h"

#include <algorithm>
#include <array>

#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"
#include "render/geom/sheet_mesh.h"

namespace Render::GL {

auto make_tack_strap(std::span<const QVector3D> path,
                     const QVector3D& origin,
                     const QVector3D& width_axis,
                     float width,
                     float thickness,
                     std::size_t fixed_segments) -> std::unique_ptr<Mesh> {
  if (path.size() < 2U || fixed_segments >= path.size() - 1U) {
    return nullptr;
  }
  SheetGrid grid;
  grid.columns = 2;
  grid.rows = static_cast<int>(path.size());
  for (std::size_t i = 0; i < path.size(); ++i) {
    const auto tangent =
        path[std::min(i + 1U, path.size() - 1U)] - path[i == 0 ? 0 : i - 1U];
    const auto normal = QVector3D::normal(width_axis, tangent);
    const auto across = QVector3D::normal(tangent, normal);
    const auto centre = path[i] - origin + 0.5F * thickness * normal;
    // Keep the part gathered in the hand attached to the saddle.
    float const t = static_cast<float>(std::max(i, fixed_segments) - fixed_segments) /
                    static_cast<float>(path.size() - 1U - fixed_segments);
    for (float u : {0.0F, 1.0F}) {
      grid.positions.push_back(centre + (u - 0.5F) * width * across);
      grid.uvs.emplace_back(u, t);
    }
  }
  return make_thick_sheet_mesh(grid, false, thickness);
}

auto bridle_ring(float side) -> QVector3D {
  return horse_baseline_muzzle_frame().origin +
         QVector3D(side * 0.084F, 0.061F, -0.115F);
}

auto make_breastcollar(float width) -> std::unique_ptr<Mesh> {
  // Follow the shoulder, then dip below the base of the neck.
  std::array<QVector3D, 15> const path{{
      {-0.21F, 1.443F, 0.100F},
      {-0.263F, 1.377F, 0.232F},
      {-0.255F, 1.300F, 0.400F},
      {-0.247F, 1.262F, 0.505F},
      {-0.205F, 1.225F, 0.602F},
      {-0.164F, 1.200F, 0.666F},
      {-0.096F, 1.181F, 0.710F},
      {0.0F, 1.177F, 0.727F},
      {0.096F, 1.181F, 0.710F},
      {0.164F, 1.200F, 0.666F},
      {0.205F, 1.225F, 0.602F},
      {0.247F, 1.262F, 0.505F},
      {0.255F, 1.300F, 0.400F},
      {0.263F, 1.377F, 0.232F},
      {0.21F, 1.443F, 0.100F},
  }};
  return make_tack_strap(
      path, horse_baseline_chest_frame().origin, {0.0F, 1.0F, 0.46F}, width, 0.018F);
}

auto make_girth(float side) -> std::unique_ptr<Mesh> {
  std::array<QVector3D, 8> const path{{
      {side * 0.153F, 1.550F, 0.020F},
      {side * 0.230F, 1.474F, 0.043F},
      {side * 0.279F, 1.354F, 0.082F},
      {side * 0.289F, 1.224F, 0.091F},
      {side * 0.287F, 1.043F, 0.103F},
      {side * 0.224F, 0.925F, 0.107F},
      {side * 0.112F, 0.850F, 0.111F},
      {0.0F, 0.831F, 0.111F},
  }};
  return make_tack_strap(
      path, horse_baseline_barrel_frame().origin, {0.0F, 0.0F, 1.0F}, 0.062F, 0.014F);
}

void add_saddle_seat(RenderArchetypeBuilder& builder,
                     std::uint8_t slot,
                     float half_width,
                     float half_length,
                     float arch_height) {
  auto pad = [&](const QVector3D& centre, const QVector3D& radius) {
    builder.add_palette_mesh(get_unit_sphere(6, 12),
                             box_local_model(centre, radius),
                             slot,
                             nullptr,
                             1.0F,
                             4);
  };
  pad({0.0F, 0.022F, 0.0F}, {half_width, 0.047F, half_length});
  pad({0.0F, 0.056F, 0.0F}, {half_width * 0.74F, 0.034F, half_length * 0.75F});
  for (float side : {-1.0F, 1.0F}) {
    float const z = side * half_length * 0.75F;
    float const high = arch_height - (side > 0.0F ? 0.012F : 0.0F);
    pad({0.0F, high - 0.029F, z}, {half_width * 0.70F, 0.037F, 0.055F});
    builder.add_palette_cylinder({-0.60F * half_width, high, z},
                                 {0.60F * half_width, high, z},
                                 0.028F,
                                 slot,
                                 nullptr,
                                 1.0F,
                                 4);
    pad({side * 0.78F * half_width, 0.011F, -0.003F},
        {0.043F, 0.050F, half_length * 0.63F});
  }
}

} // namespace Render::GL
