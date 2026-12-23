#include "render/geom/sculpt/creepers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ranges>

#include "render/geom/sculpt/field.h"

namespace Render::GL::Sculpt {

namespace {

class Dice {
public:
  explicit Dice(std::uint32_t seed)
      : m_state((seed * 2654435761U) + 12345U) {}

  // Between -1 and 1.
  auto roll() -> float {
    m_state = (m_state * 1664525U) + 1013904223U;
    return (static_cast<float>((m_state >> 8U) & 0xFFFFU) / 32767.5F) - 1.0F;
  }

private:
  std::uint32_t m_state;
};

auto slope(const Field& solid, const QVector3D& p) -> QVector3D {
  constexpr float k_step = 0.004F;
  return unit({solid(p + QVector3D(k_step, 0.0F, 0.0F)) -
                   solid(p - QVector3D(k_step, 0.0F, 0.0F)),
               solid(p + QVector3D(0.0F, k_step, 0.0F)) -
                   solid(p - QVector3D(0.0F, k_step, 0.0F)),
               solid(p + QVector3D(0.0F, 0.0F, k_step)) -
                   solid(p - QVector3D(0.0F, 0.0F, k_step))});
}

} // namespace

void append_ivy(Mesh& mesh, const Field& wall, const Ivy& ivy) {
  Dice dice(ivy.seed);
  std::size_t const first = mesh.vertices.size();
  int hung = 0;
  for (int attempt = 0; attempt < ivy.leaves * 8 && hung < ivy.leaves; ++attempt) {
    QVector3D const offset(dice.roll(), dice.roll(), dice.roll());
    float const away = length_of(offset);
    // Fewer leaves towards the edge, so the plant frays instead of ending.
    if (away > 1.0F || away * away > 0.62F + (0.38F * dice.roll())) {
      continue;
    }
    QVector3D at = ivy.centre + (offset * ivy.reach);
    QVector3D out;
    for (int step = 0; step < 5; ++step) {
      out = slope(wall, at);
      at -= out * wall(at);
    }
    if (std::abs(wall(at)) > 0.006F || at.y() < 0.015F ||
        length_of(at - ivy.centre) > ivy.reach * 1.25F) {
      continue;
    }
    // Leaves hang down the face and lift their tips off it.
    QVector3D const down = QVector3D(0.45F * dice.roll(), -1.0F, 0.45F * dice.roll());
    QVector3D const along_wall = unit(down - (out * QVector3D::dotProduct(down, out)));
    float const size = ivy.leaf * (1.0F + (0.30F * dice.roll()));
    QVector3D const across = QVector3D::crossProduct(out, along_wall);
    QVector3D const lifted = at + (out * (0.012F + (0.010F * (1.0F + dice.roll()))));
    // A heart folded along its midrib: two triangles are all a leaf needs.
    QVector3D const root = lifted - (along_wall * size * 0.42F);
    QVector3D const tip = lifted + (along_wall * size * 0.62F) + (out * size * 0.24F);
    QVector3D const wing = lifted - (along_wall * size * 0.10F) - (out * size * 0.05F);
    std::array<QVector3D, 4> const outline{
        root, wing + (across * size * 0.52F), tip, wing - (across * size * 0.52F)};
    if (std::ranges::any_of(outline, [&ivy](const QVector3D& corner) {
          return std::abs(corner.x()) > ivy.limit_x ||
                 std::abs(corner.z()) > ivy.limit_z;
        })) {
      continue;
    }
    auto const base = static_cast<std::uint16_t>(mesh.vertices.size());
    QVector3D const facing_out =
        unit(out + (along_wall * 0.30F) + (across * 0.35F * dice.roll()));
    for (QVector3D const& corner : outline) {
      mesh.vertices.emplace_back(corner, facing_out);
    }
    for (int const corner : {0, 2, 1, 0, 3, 2}) {
      mesh.indices.push_back(static_cast<std::uint16_t>(base + corner));
    }
    ++hung;
  }
  weather(mesh, first, Material::Leaf, wall);
}

} // namespace Render::GL::Sculpt
