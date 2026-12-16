#include "render/equipment/armor/sheet_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>

namespace Render::GL {

auto make_garment_sash(const Mesh& shell,
                       unsigned radial,
                       float waist_y,
                       float hip_angle,
                       float shoulder_angle,
                       float half_angle) -> std::unique_ptr<Mesh> {
  const auto& vertices = shell.get_vertices();
  if (radial < 3 || vertices.empty() || vertices.size() % radial != 0) {
    return nullptr;
  }
  float const shoulder_y = vertices.back().position[1];
  if (shoulder_y <= waist_y) {
    return nullptr;
  }
  SheetGrid grid;
  grid.columns = 5;
  for (std::size_t start = 0; start < vertices.size(); start += radial) {
    float const y = vertices[start].position[1];
    if (y < waist_y - 0.0001F) {
      continue;
    }
    ++grid.rows;
    float const v = std::clamp((y - waist_y) / (shoulder_y - waist_y), 0.0F, 1.0F);
    float const center = std::lerp(hip_angle, shoulder_angle, v);
    for (int col = 0; col < grid.columns; ++col) {
      float const u = static_cast<float>(col) / (grid.columns - 1);
      float const angle = std::clamp(
          center + (0.5F - u) * 2.0F * half_angle, 0.0F, std::numbers::pi_v<float>);
      float const sample = angle * radial / (2.0F * std::numbers::pi_v<float>);
      auto const segment = static_cast<unsigned>(sample);
      const auto& a = vertices[start + segment].position;
      const auto& b = vertices[start + segment + 1].position;
      float const t = sample - static_cast<float>(segment);
      float const lift = 0.003F + 0.005F * std::sin(u * std::numbers::pi_v<float>);
      grid.positions.emplace_back(std::lerp(a[0], b[0], t) + lift * std::cos(angle),
                                  y,
                                  std::lerp(a[2], b[2], t) + lift * std::sin(angle));
      grid.uvs.emplace_back(u, v);
    }
  }
  return make_thick_sheet_mesh(grid, false, 0.003F);
}

} // namespace Render::GL
