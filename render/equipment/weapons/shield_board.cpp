#include "render/equipment/weapons/shield_board.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "render/geom/equipment_uv.h"

namespace Render::GL {
namespace {

constexpr int k_columns = 14;
constexpr int k_rows = 20;
constexpr float k_paint_lift = 0.004F;
constexpr float k_pi = std::numbers::pi_v<float>;

// `value` to the power of `exponent`, keeping its sign.
auto signed_power(float value, float exponent) -> float {
  return std::copysign(std::pow(std::abs(value), exponent), value);
}

} // namespace

ShieldBoard::ShieldBoard(const QVector2D& half_size,
                         float squareness,
                         Depth front,
                         Depth back)
    : m_half_size(half_size)
    , m_squareness(squareness)
    , m_front(std::move(front))
    , m_back(std::move(back)) {
}

auto ShieldBoard::half_width_at(float y) const -> float {
  float const up = std::min(1.0F, std::abs(y) / m_half_size.y());
  return m_half_size.x() *
         std::pow(1.0F - std::pow(up, m_squareness), 1.0F / m_squareness);
}

auto ShieldBoard::face_point(float x, float y, float lift) const -> QVector3D {
  return {x, y, m_front(x, y) + lift};
}

auto ShieldBoard::paint() const -> ShieldInlay {
  return ShieldInlay([board = *this](float x, float y) {
    return board.face_point(x, y, k_paint_lift);
  });
}

void ShieldBoard::forge_planks(WeaponForge& forge,
                               std::uint8_t face,
                               std::uint8_t back) const {
  // Rows crowd towards the top and bottom, where the outline turns fastest.
  auto const row_y = [&](int row) {
    return -m_half_size.y() * std::cos(k_pi * static_cast<float>(row) / k_rows);
  };
  auto const sheet = [&](const Depth& depth, bool front) {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    constexpr float k_step = 0.004F;
    const float origin =
        front ? EquipmentUv::k_shield_face : EquipmentUv::k_shield_back;
    for (int row = 0; row <= k_rows; ++row) {
      float const y = row_y(row);
      for (int column = 0; column <= k_columns; ++column) {
        float const u = 2.0F * static_cast<float>(column) / k_columns - 1.0F;
        float const x = u * half_width_at(y);
        QVector3D normal(
            -(depth(x + k_step, y) - depth(x - k_step, y)) / (2.0F * k_step),
            -(depth(x, y + k_step) - depth(x, y - k_step)) / (2.0F * k_step),
            1.0F);
        normal.normalize();
        normal *= front ? 1.0F : -1.0F;
        const float across = origin + 0.5F * (1.0F + x / m_half_size.x());
        vertices.push_back({{x, y, depth(x, y)},
                            {normal.x(), normal.y(), normal.z()},
                            {across, y / m_half_size.y()}});
        if (row == 0 || column == 0) {
          continue;
        }
        auto const d = static_cast<unsigned int>(row * (k_columns + 1) + column);
        auto const b = d - (k_columns + 1);
        auto const c = d - 1;
        auto const a = b - 1;
        if (front) {
          indices.insert(indices.end(), {a, b, d, a, d, c});
        } else {
          indices.insert(indices.end(), {a, d, b, a, c, d});
        }
      }
    }
    return Mesh(vertices, indices);
  };
  forge.weld(face, sheet(m_front, true));
  forge.weld(back, sheet(m_back, false));
}

void ShieldBoard::forge_rim(WeaponForge& forge,
                            std::uint8_t slot,
                            float thickness,
                            float from,
                            float to) const {
  constexpr int k_full_circle = 36;
  int const steps = std::max(
      4, static_cast<int>(std::ceil((to - from) / (2.0F * k_pi) * k_full_circle)));
  std::vector<ForgeCut> cuts;
  for (int i = 0; i <= steps; ++i) {
    float const angle =
        std::lerp(from, to, static_cast<float>(i) / static_cast<float>(steps));
    float const x =
        m_half_size.x() * signed_power(std::cos(angle), 2.0F / m_squareness);
    float const y =
        m_half_size.y() * signed_power(std::sin(angle), 2.0F / m_squareness);
    float const middle = 0.5F * (m_front(x, y) + m_back(x, y));
    float const deep = 0.5F * (m_front(x, y) - m_back(x, y)) + thickness * 0.4F;
    cuts.push_back({{x, y, middle}, thickness, deep});
  }
  forge.draw_out(slot, ForgeStock::Round, cuts);
}

void ShieldBoard::forge_spine(WeaponForge& forge, std::uint8_t slot) const {
  constexpr int k_steps = 12;
  std::vector<ForgeCut> cuts;
  for (int i = 0; i <= k_steps; ++i) {
    float const t = 2.0F * static_cast<float>(i) / k_steps - 1.0F;
    float const swell = std::pow(1.0F - std::abs(t), 1.4F);
    cuts.push_back({face_point(0.0F, 0.93F * m_half_size.y() * t),
                    0.011F + 0.034F * swell,
                    0.010F + 0.030F * swell});
  }
  forge.draw_out(slot, ForgeStock::Round, cuts);
}

void ShieldBoard::forge_winged_boss(WeaponForge& forge,
                                    std::uint8_t slot,
                                    const QVector2D& half_size) const {
  auto const cut = [&](float along, float height, float proud) {
    return ForgeCut{
        face_point(half_size.x() * along, 0.0F), half_size.y() * height, proud};
  };
  forge.draw_out(slot,
                 ForgeStock::Round,
                 {cut(-1.0F, 1.00F, 0.010F),
                  cut(-0.55F, 0.78F, 0.014F),
                  cut(-0.34F, 0.86F, 0.040F),
                  cut(0.0F, 1.00F, 0.062F),
                  cut(0.34F, 0.86F, 0.040F),
                  cut(0.55F, 0.78F, 0.014F),
                  cut(1.0F, 1.00F, 0.010F)});
}

} // namespace Render::GL
