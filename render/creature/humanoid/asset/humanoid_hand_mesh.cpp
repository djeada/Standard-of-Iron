#include "render/creature/humanoid/asset/humanoid_hand_mesh.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/geom/mesh.h"

namespace Render::Humanoid {
namespace {

// Coordinates in the original ellipsoid, with the grip along +Y. A single
// rigid mesh keeps the fingers on the shaft during thrusts and shield rolls.
struct Section {
  QVector3D centre;
  float width;
  float depth;
};

class GripBuilder {
public:
  GripBuilder(bool left, bool skeletal)
      : m_side(left ? -1.0F : 1.0F)
      , m_skeletal(skeletal) {}

  auto make() -> std::unique_ptr<Render::GL::Mesh> {
    float const palm = m_skeletal ? 0.62F : 1.0F;
    sweep<9>({{{{0.06F, -0.75F, -0.22F}, 0.42F, 0.46F * palm},
               {{0.09F, -0.42F, -0.24F}, 0.72F, 0.61F * palm},
               {{0.16F, 0.21F, -0.18F}, 0.73F, 0.59F * palm},
               {{0.19F, 0.56F, -0.12F}, 0.64F, 0.47F * palm},
               {{0.16F, 0.71F, -0.09F}, 0.43F, 0.33F * palm}}},
             {1.0F, 0.0F, 0.0F});

    // The middle finger reaches furthest. The little finger starts lower
    // on the palm, and the fingertips curl back under the thumb.
    constexpr std::array<float, 4> lengths{0.94F, 1.0F, 0.95F, 0.78F};
    float const bone = m_skeletal ? 0.68F : 1.0F;
    for (unsigned int i = 0; i < lengths.size(); ++i) {
      float const y = 0.53F - 0.36F * static_cast<float>(i);
      float const reach = lengths[i];
      float const r = (0.15F + reach * 0.044F) * bone;
      sweep<6>({{{{0.56F, y, -0.15F}, r, r * 1.38F},
                 {{0.64F, y, 0.31F}, r * 1.08F, r * 1.42F},
                 {{0.24F, y - 0.025F, 0.65F * reach}, r, r * 1.19F},
                 {{-0.28F * reach, y - 0.035F, 0.66F * reach}, r, r * 1.15F},
                 {{-0.55F * reach, y - 0.05F, 0.31F}, r * 0.83F, r}}},
               {0.0F, 1.0F, 0.0F});
    }
    float const r = 0.23F * bone;
    sweep<7>({{{{-0.25F, 0.04F, -0.47F}, r * 1.45F, r * 1.36F},
               {{-0.56F, 0.35F, -0.31F}, r * 1.31F, r * 1.24F},
               {{-0.70F, 0.53F, 0.11F}, r * 1.08F, r},
               {{-0.63F, 0.40F, 0.58F}, r, r},
               {{-0.38F, 0.21F, 0.75F}, r * 0.81F, r * 0.89F}}},
             {0.0F, 1.0F, 0.0F});
    return std::make_unique<GL::Mesh>(m_vertices, m_indices);
  }

private:
  void point(QVector3D p, QVector3D n, float u, float v) {
    p.setX(p.x() * m_side);
    n.setX(n.x() * m_side);
    n.normalize();
    // The recessed sides of a finger receive less light than its crown.
    float const shade = 0.98F - 0.24F * n.y() * n.y();
    m_vertices.push_back({{p.x(), p.y(), p.z()},
                          {n.x(), n.y(), n.z()},
                          m_skeletal ? std::array{u, v} : std::array{-5.0F, shade}});
  }

  void triangle(unsigned int a, unsigned int b, unsigned int c) {
    if (m_side < 0.0F) {
      std::swap(b, c);
    }
    m_indices.insert(m_indices.end(), {a, b, c});
  }

  template <unsigned int Sides>
  void sweep(const std::array<Section, 5>& path, QVector3D across) {
    auto const first = static_cast<unsigned int>(m_vertices.size());
    for (unsigned int i = 0; i < path.size(); ++i) {
      auto const& ring = path[i];
      bool const start = i == 0;
      bool const end = i + 1 == path.size();
      auto const axis =
          (path[end ? i : i + 1].centre - path[start ? i : i - 1].centre).normalized();
      auto const v = QVector3D::crossProduct(axis, across).normalized();
      auto const u = QVector3D::crossProduct(v, axis);
      float const cap = start ? -0.52F : (end ? 0.52F : 0.0F);
      for (unsigned int j = 0; j < Sides; ++j) {
        float const t = static_cast<float>(j) / Sides;
        float const angle = 2.0F * std::numbers::pi_v<float> * t;
        auto const a = u * std::cos(angle);
        auto const b = v * std::sin(angle);
        point(ring.centre + a * ring.width + b * ring.depth,
              (a * ring.depth + b * ring.width).normalized() + axis * cap,
              t,
              static_cast<float>(i) * 0.25F);
      }
    }
    unsigned int const cap = static_cast<unsigned int>(m_vertices.size());
    auto const back = (path.front().centre - path[1].centre).normalized();
    auto const tip = (path.back().centre - path[3].centre).normalized();
    point(path.front().centre + back * (path.front().width * 0.54F), back, 0.5F, 0.0F);
    point(path.back().centre + tip * (path.back().width * 0.60F), tip, 0.5F, 1.0F);
    for (unsigned int j = 0; j < Sides; ++j) {
      unsigned int a = first + j;
      unsigned int b = first + (j + 1) % Sides;
      triangle(cap, b, a);
      for (unsigned int i = 1; i < path.size(); ++i) {
        triangle(a, b, a + Sides);
        triangle(b, b + Sides, a + Sides);
        a += Sides;
        b += Sides;
      }
      triangle(cap + 1, a, b);
    }
  }

  float m_side;
  bool m_skeletal;
  std::vector<GL::Vertex> m_vertices;
  std::vector<unsigned int> m_indices;
};

} // namespace

void fit_humanoid_grips(std::span<Creature::PrimitiveInstance> parts, bool skeletal) {
  static const std::array hands{GripBuilder(false, false).make(),
                                GripBuilder(true, false).make(),
                                GripBuilder(false, true).make(),
                                GripBuilder(true, true).make()};
  for (auto& part : parts) {
    auto const anchor = static_cast<HumanoidBone>(part.params.anchor_bone);
    if ((anchor == HumanoidBone::HandL || anchor == HumanoidBone::HandR) &&
        part.shape == Creature::PrimitiveShape::OrientedSphere) {
      bool const left = anchor == HumanoidBone::HandL;
      part.custom_mesh = hands[(skeletal ? 2U : 0U) + (left ? 1U : 0U)].get();
      if (skeletal) {
        part.params.half_extents.setZ(GL::HumanProportions::HAND_RADIUS * 0.72F);
      }
    }
  }
}
} // namespace Render::Humanoid
