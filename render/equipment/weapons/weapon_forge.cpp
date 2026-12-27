#include "render/equipment/weapons/weapon_forge.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <ranges>

#include "render/geom/equipment_uv.h"

namespace Render::GL {
namespace {

constexpr int k_round_sides = 10;
// Faces that meet at less than 40 degrees are shaded as one surface.
constexpr float k_smooth_cos = 0.766F;
constexpr int k_metal_material = 3;

// The faces of one part before they are shaded. Faces of different `side` keep
// a hard edge between them.
struct Facets {
  struct Face {
    std::array<unsigned int, 3> corners;
    QVector3D area;
    int side;
  };

  std::vector<QVector3D> points;
  std::vector<Face> faces;

  void add(unsigned int a, unsigned int b, unsigned int c, int side) {
    auto const area =
        QVector3D::crossProduct(points[b] - points[a], points[c] - points[a]);
    if (area.lengthSquared() > 1.0e-16F) {
      faces.push_back({{a, b, c}, area, side});
    }
  }

  [[nodiscard]] auto normal_at(unsigned int corner,
                               const Face& face) const -> QVector3D {
    QVector3D sum;
    auto const facing = face.area.normalized();
    for (auto const& other : faces) {
      bool const shares =
          std::ranges::find(other.corners, corner) != other.corners.end();
      if (shares && other.side == face.side &&
          QVector3D::dotProduct(other.area.normalized(), facing) > k_smooth_cos) {
        sum += other.area;
      }
    }
    return sum.normalized();
  }
};

// The corners of a section, once round, for a reach and a depth of one.
auto section_of(ForgeStock stock) -> std::vector<QVector2D> {
  switch (stock) {
  case ForgeStock::Blade:
    return {{1.0F, 0.0F}, {0.0F, 1.0F}, {-1.0F, 0.0F}, {0.0F, -1.0F}};
  case ForgeStock::Band:
    return {{1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}, {-1.0F, -1.0F}};
  case ForgeStock::Round:
    break;
  }
  std::vector<QVector2D> round;
  for (int j = 0; j < k_round_sides; ++j) {
    float const angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(j) /
                        static_cast<float>(k_round_sides);
    round.emplace_back(std::cos(angle), std::sin(angle));
  }
  return round;
}

auto direction_at(std::span<const ForgeCut> cuts, std::size_t i) -> QVector3D {
  auto const& before = cuts[i > 0 ? i - 1 : 0];
  auto const& after = cuts[std::min(i + 1, cuts.size() - 1)];
  return (after.at - before.at).normalized();
}

} // namespace

void WeaponForge::draw_out(std::uint8_t slot,
                           ForgeStock stock,
                           std::span<const ForgeCut> cuts) {
  auto const section = section_of(stock);
  auto const sides = static_cast<unsigned int>(section.size());
  Facets facets;
  std::vector<QVector2D> left;
  std::vector<QVector2D> right;
  auto const across_view = QVector3D::crossProduct({0.0F, 1.0F, 0.0F}, m_through);
  auto const flat = [&](const QVector3D& p) {
    return QVector2D(QVector3D::dotProduct(p, across_view), p.y());
  };

  for (std::size_t i = 0; i < cuts.size(); ++i) {
    auto const& cut = cuts[i];
    auto const along = direction_at(cuts, i);
    auto const across = QVector3D::crossProduct(along, m_through).normalized();
    auto const through = QVector3D::crossProduct(across, along);
    for (auto const& corner : section) {
      facets.points.push_back(cut.at + across * (corner.x() * cut.reach) +
                              through * (corner.y() * cut.depth));
    }
    right.push_back(flat(cut.at + across * cut.reach));
    left.push_back(flat(cut.at - across * cut.reach));
  }

  auto const last = static_cast<unsigned int>(cuts.size() - 1) * sides;
  for (unsigned int j = 0; j < sides; ++j) {
    unsigned int const next = (j + 1) % sides;
    int const side = stock == ForgeStock::Round ? 0 : static_cast<int>(j);
    for (unsigned int ring = 0; ring < last; ring += sides) {
      facets.add(ring + j, ring + sides + j, ring + next, side);
      facets.add(ring + next, ring + sides + j, ring + sides + next, side);
    }
    if (j > 0 && next > 0) {
      facets.add(0, j, next, -1);
      facets.add(last, last + next, last + j, -2);
    }
  }

  auto& part = m_parts[slot];
  std::vector<std::vector<unsigned int>> shaded(facets.points.size());
  for (auto const& face : facets.faces) {
    for (unsigned int const corner : face.corners) {
      auto const& p = facets.points[corner];
      auto const n = facets.normal_at(corner, face);
      auto& known = shaded[corner];
      auto const same = std::ranges::find_if(known, [&](unsigned int index) {
        auto const& m = part.vertices[index].normal;
        return QVector3D::dotProduct(n, {m[0], m[1], m[2]}) > 0.9995F;
      });
      if (same != known.end()) {
        part.indices.push_back(*same);
        continue;
      }
      known.push_back(static_cast<unsigned int>(part.vertices.size()));
      part.indices.push_back(known.back());
      // Each of the four bevels spans ridge to edge, even on a curved
      // falcata. Leave the stud and socket sharing its palette slot unmarked.
      std::array<float, 2> uv{};
      if (stock == ForgeStock::Blade) {
        uv = {EquipmentUv::k_blade + std::abs(section[corner % sides].x()),
              static_cast<float>(corner / sides) / static_cast<float>(cuts.size() - 1)};
      }
      part.vertices.push_back({{p.x(), p.y(), p.z()}, {n.x(), n.y(), n.z()}, uv});
    }
  }

  right.insert(right.end(), left.rbegin(), left.rend());
  m_outlines.push_back({slot, std::move(right)});
}

void WeaponForge::bead(std::uint8_t slot,
                       const QVector3D& at,
                       const QVector3D& half_size) {
  constexpr int k_steps = 6;
  std::array<ForgeCut, k_steps + 1> cuts;
  for (int i = 0; i <= k_steps; ++i) {
    float const angle = std::numbers::pi_v<float> * static_cast<float>(i) / k_steps;
    float const round = i == 0 || i == k_steps ? 0.0F : std::sin(angle);
    cuts[static_cast<std::size_t>(i)] = {
        at - QVector3D(0.0F, std::cos(angle) * half_size.y(), 0.0F),
        half_size.x() * round,
        half_size.z() * round};
  }
  draw_out(slot, ForgeStock::Round, cuts);
}

void WeaponForge::weld(std::uint8_t slot, const Mesh& mesh, const QVector3D& offset) {
  auto& part = m_parts[slot];
  auto const first = static_cast<unsigned int>(part.vertices.size());
  for (Vertex vertex : mesh.get_vertices()) {
    vertex.position[0] += offset.x();
    vertex.position[1] += offset.y();
    vertex.position[2] += offset.z();
    part.vertices.push_back(vertex);
  }
  for (unsigned int const index : mesh.get_indices()) {
    part.indices.push_back(first + index);
  }
}

auto WeaponForge::finish(const std::string& name) && -> ForgedWeapon {
  ForgedWeapon weapon;
  RenderArchetypeBuilder builder{name};
  for (auto const& [slot, part] : m_parts) {
    weapon.meshes.push_back(std::make_unique<Mesh>(part.vertices, part.indices));
    builder.add_palette_mesh(weapon.meshes.back().get(),
                             QMatrix4x4{},
                             slot,
                             nullptr,
                             1.0F,
                             k_metal_material);
  }
  weapon.archetype = std::move(builder).build();
  weapon.outlines = std::move(m_outlines);
  return weapon;
}

} // namespace Render::GL
