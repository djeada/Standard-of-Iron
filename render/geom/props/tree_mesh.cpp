#include "render/geom/props/tree_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "render/math/render_constants.h"

namespace Render::GL::BackendPipelines {
namespace {

constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

auto noise(unsigned seed) -> float {
  seed ^= seed >> 16U;
  seed *= 0x7FEB352DU;
  seed ^= seed >> 15U;
  seed *= 0x846CA68BU;
  seed ^= seed >> 16U;
  return static_cast<float>(seed & 0xFFFFU) / 65535.0F;
}

class TreeBuilder {
public:
  TreeMesh mesh;

  void triangle(unsigned a, unsigned b, unsigned c) {
    mesh.indices.insert(mesh.indices.end(),
                        {static_cast<std::uint16_t>(a),
                         static_cast<std::uint16_t>(b),
                         static_cast<std::uint16_t>(c)});
  }

  void stem(const QVector3D& from,
            const QVector3D& to,
            float base_radius,
            float tip_radius,
            unsigned seed) {
    constexpr unsigned k_sides = 8;
    const QVector3D axis = (to - from).normalized();
    const QVector3D tangent =
        QVector3D::crossProduct(axis, QVector3D(0.0F, 0.0F, 1.0F)).normalized();
    const QVector3D bitangent = QVector3D::crossProduct(tangent, axis);
    const auto start = static_cast<unsigned>(mesh.vertices.size());
    const float taper = (base_radius - tip_radius) / (to - from).length();
    for (unsigned ring = 0; ring < 2; ++ring) {
      const QVector3D center = ring == 0 ? from : to;
      const float radius = ring == 0 ? base_radius : tip_radius;
      for (unsigned i = 0; i < k_sides; ++i) {
        const float u = static_cast<float>(i) / k_sides;
        const QVector3D radial =
            tangent * std::cos(u * k_tau) + bitangent * std::sin(u * k_tau);
        const float ridge = 0.92F + 0.16F * noise(seed + i * 37U);
        mesh.vertices.push_back({center + radial * radius * ridge,
                                 (radial + axis * taper).normalized(),
                                 u,
                                 0.06F + std::clamp(center.y(), 0.0F, 1.4F) * 0.16F,
                                 0.0F});
      }
    }
    for (unsigned i = 0; i < k_sides; ++i) {
      const unsigned next = (i + 1U) % k_sides;
      triangle(start + i, start + k_sides + i, start + next);
      triangle(start + next, start + k_sides + i, start + k_sides + next);
    }

    for (unsigned ring = 0; ring < 2; ++ring) {
      const auto cap = static_cast<unsigned>(mesh.vertices.size());
      const auto first = start + ring * k_sides;
      for (unsigned i = 0; i < k_sides; ++i) {
        RingVertex v = mesh.vertices[first + i];
        v.normal = ring == 0 ? -axis : axis;
        mesh.vertices.push_back(v);
      }
      for (unsigned i = 1; i + 1U < k_sides; ++i) {
        if (ring == 0) {
          triangle(cap, cap + i, cap + i + 1U);
        } else {
          triangle(cap, cap + i + 1U, cap + i);
        }
      }
    }
  }

  // A single tapered sweep keeps the wood grain and normals continuous at bends.
  void olive_limb(const QVector3D& base,
                  const QVector3D& bend,
                  const QVector3D& tip,
                  float radius,
                  float end_radius,
                  unsigned seed) {
    constexpr unsigned k_sides = 8;
    constexpr unsigned k_rings = 5;
    const auto start = static_cast<unsigned>(mesh.vertices.size());
    for (unsigned ring = 0; ring < k_rings; ++ring) {
      const float t = static_cast<float>(ring) / (k_rings - 1U);
      const float u = 1.0F - t;
      const QVector3D center = base * (u * u) + bend * (2.0F * t * u) + tip * (t * t);
      const QVector3D axis = ((bend - base) * u + (tip - bend) * t).normalized();
      const QVector3D side =
          QVector3D::crossProduct(axis, {0.0F, 0.0F, 1.0F}).normalized();
      const QVector3D across = QVector3D::crossProduct(side, axis);
      const float width = end_radius + (radius - end_radius) * u * (0.7F + 0.3F * u);
      for (unsigned i = 0; i < k_sides; ++i) {
        const float uv = static_cast<float>(i) / k_sides;
        const float angle = k_tau * uv + 0.42F * t;
        const QVector3D radial = side * std::cos(angle) + across * std::sin(angle);
        const float ridge = 0.85F + 0.27F * noise(seed + i * 19U);
        QVector3D position = center + radial * (width * ridge);
        if (ring == 0U && base.y() < 0.0F) {
          position.setY(base.y());
        }
        mesh.vertices.push_back({position,
                                 (radial + axis * 0.10F).normalized(),
                                 uv,
                                 0.06F + std::max(0.0F, center.y()) * 0.16F,
                                 0.0F});
        if (ring > 0) {
          const unsigned v = start + ring * k_sides + i;
          const unsigned next = start + ring * k_sides + (i + 1U) % k_sides;
          triangle(v - k_sides, v, next - k_sides);
          triangle(next - k_sides, v, next);
        }
      }
    }
    for (unsigned end = 0; end < 2; ++end) {
      const bool top = end == 1U;
      const unsigned first = start + (top ? (k_rings - 1U) * k_sides : 0U);
      const QVector3D normal = (top ? tip - bend : base - bend).normalized();
      const auto cap = static_cast<unsigned>(mesh.vertices.size());
      mesh.vertices.push_back(
          {top ? tip : base, normal, 0.5F, mesh.vertices[first].v, 0.0F});
      for (unsigned i = 0; i < k_sides; ++i) {
        const unsigned a = first + i;
        const unsigned b = first + (i + 1U) % k_sides;
        triangle(cap, top ? b : a, top ? a : b);
      }
    }
  }

  // The mass of a bough: a lumpy, closed cloud of leaf, flatter underneath,
  // paler where it faces the sky. From any distance an olive is these clouds;
  // the loose blades of olive_crown only break their outline.
  void leaf_cloud(const QVector3D& center, const QVector3D& radii, unsigned seed) {
    constexpr unsigned k_bands = 7;
    constexpr unsigned k_sides = 11;
    const auto start = static_cast<unsigned>(mesh.vertices.size());
    for (unsigned band = 0; band <= k_bands; ++band) {
      const float latitude =
          (static_cast<float>(band) / k_bands - 0.5F) * (k_tau * 0.5F);
      const bool pole = band == 0U || band == k_bands;
      for (unsigned i = 0; i < k_sides; ++i) {
        const float longitude = k_tau * i / k_sides + band * 0.37F;
        const QVector3D dir(std::cos(latitude) * std::cos(longitude),
                            std::sin(latitude),
                            std::cos(latitude) * std::sin(longitude));
        const unsigned key = seed + band * 131U + (pole ? 0U : i * 17U);
        // A pole is one point: lobes that vary with longitude would stretch it
        // into a ragged ring of sliver triangles that face every which way.
        const float lobes = pole ? 0.0F
                                 : std::sin(3.0F * longitude + noise(seed) * k_tau) *
                                       std::cos(2.0F * latitude);
        const float lump = 0.90F + 0.14F * noise(key) + 0.10F * lobes;
        const float underside = dir.y() < 0.0F ? 0.58F : 1.0F;
        const QVector3D reach(radii.x() * dir.x() * lump,
                              radii.y() * dir.y() * lump * underside,
                              radii.z() * dir.z() * lump);
        const QVector3D position = center + reach;
        const QVector3D normal = QVector3D(dir.x() / radii.x(),
                                           dir.y() / (radii.y() * underside),
                                           dir.z() / radii.z())
                                     .normalized();
        const float tone =
            std::clamp(0.30F + 0.34F * dir.y() + 0.46F * noise(key + 7U), 0.02F, 1.0F);
        mesh.vertices.push_back({position,
                                 normal,
                                 longitude / k_tau,
                                 0.58F + std::max(0.0F, position.y()) * 0.30F,
                                 tone});
      }
    }
    for (unsigned band = 0; band < k_bands; ++band) {
      for (unsigned i = 0; i < k_sides; ++i) {
        const unsigned a = start + band * k_sides + i;
        const unsigned b = start + band * k_sides + (i + 1U) % k_sides;
        // The first and last bands close on a pole, where one of each quad's
        // two triangles collapses to a line.
        if (band != 0U) {
          triangle(a, a + k_sides, b);
        }
        if (band + 1U != k_bands) {
          triangle(b, a + k_sides, b + k_sides);
        }
      }
    }
  }

  void olive_crown(const QVector3D& center,
                   const QVector3D& radii,
                   float yaw,
                   unsigned seed,
                   unsigned sprays = 8) {
    // Opposite pairs of blades share an arching twig. Outer shoots droop
    // under their own weight and the younger central shoots turn upward.
    const QVector3D forward(std::cos(yaw), 0.0F, std::sin(yaw));
    const QVector3D across(-forward.z(), 0.0F, forward.x());
    for (unsigned spray = 0; spray < sprays; ++spray) {
      const unsigned key = seed + spray * 31U;
      const float angle = 2.39996F * spray + noise(seed) * k_tau;
      const float level = (spray + 0.5F) / static_cast<float>(sprays);
      const QVector3D tip = (forward * (radii.x() * std::cos(angle)) +
                             across * (radii.z() * std::sin(angle))) *
                            (1.15F - 0.47F * level);
      const QVector3D dir = tip.normalized();
      const QVector3D side(-dir.z(), 0.0F, dir.x());
      const auto spine = [&](float t) {
        const float lift = radii.y() * t * (2.6F * level + 0.30F - 1.45F * t);
        return center + tip * t + QVector3D(0.0F, lift, 0.0F);
      };
      const auto rib = static_cast<unsigned>(mesh.vertices.size());
      for (unsigned station = 0; station < 3; ++station) {
        const float t = station * 0.5F;
        for (int hand : {-1, 1}) {
          mesh.vertices.push_back({spine(t) + side * (hand * (0.006F - 0.003F * t)),
                                   {0.0F, 1.0F, 0.0F},
                                   yaw / k_tau,
                                   0.82F,
                                   -1.0F});
        }
        if (station > 0) {
          const unsigned v = rib + station * 2U;
          triangle(v - 2U, v - 1U, v);
          triangle(v, v - 1U, v + 1U);
        }
      }
      const float tone = noise(key);
      for (unsigned pair = 0; pair < 2; ++pair) {
        const float t = 0.18F + pair * 0.39F;
        const float spread = 0.56F + 0.58F * noise(key + pair + 1U);
        for (int hand : {-1, 1}) {
          olive_leaf(spine(t),
                     dir + side * (hand * spread),
                     0.34F * level - 0.35F * t,
                     0.116F + 0.036F * noise(key + pair),
                     tone,
                     hand * (0.32F + 0.80F * noise(key + pair + 3U)),
                     false);
        }
      }
      olive_leaf(spine(0.83F),
                 dir,
                 level * 0.48F - 0.47F,
                 0.103F,
                 tone,
                 (tone - 0.5F) * 1.35F,
                 true);
    }
  }

  // A closed spray has a full shoulder, a narrow tip and a slight bend.
  // The asymmetric section gives each bough a sunlit ridge and shaded underside.
  void spray(const QVector3D& base,
             const QVector3D& tip,
             const QVector3D& bend,
             float width,
             float thickness,
             unsigned seed,
             unsigned sides = 5U) {
    const QVector3D axis = (tip - base).normalized();
    const QVector3D side =
        QVector3D::crossProduct(axis, {0.0F, 1.0F, 0.0F}).normalized();
    const QVector3D up = QVector3D::crossProduct(side, axis);
    const auto start = static_cast<unsigned>(mesh.vertices.size());
    auto vertex = [&](const QVector3D& p, const QVector3D& n, float weight) {
      mesh.vertices.push_back({p,
                               n,
                               std::atan2(p.z(), p.x()) / k_tau + 0.5F,
                               0.44F + p.y() * 0.40F,
                               weight});
    };
    vertex(base, -axis, 0.15F);
    for (unsigned ring = 0; ring < 2; ++ring) {
      const float t = ring == 0 ? 0.36F : 0.72F;
      const float taper = ring == 0 ? 1.0F : 0.66F;
      const QVector3D center = base + (tip - base) * t + bend * (4.0F * t * (1.0F - t));
      for (unsigned i = 0; i < sides; ++i) {
        const float angle = k_tau * i / sides + 0.31F;
        const float x = std::cos(angle);
        const float y = std::sin(angle);
        const float radius = taper * (0.88F + 0.24F * noise(seed + i * 19U));
        const QVector3D p =
            center + (side * (width * x) + up * (thickness * y)) * radius;
        const QVector3D n = (side * (thickness * x) + up * (width * y) +
                             axis * (ring == 0 ? -0.018F : 0.028F))
                                .normalized();
        vertex(p, n, t);
      }
    }
    const auto end = static_cast<unsigned>(mesh.vertices.size());
    vertex(tip, axis, 1.0F);
    for (unsigned i = 0; i < sides; ++i) {
      const unsigned a = start + 1U + i;
      const unsigned b = start + 1U + (i + 1U) % sides;
      triangle(start, a, b);
      triangle(a, a + sides, b);
      triangle(b, a + sides, b + sides);
      triangle(a + sides, end, b + sides);
    }
  }

  void olive_leaf(const QVector3D& base,
                  QVector3D direction,
                  float lift,
                  float length,
                  float tone,
                  float roll,
                  bool terminal) {
    direction.normalize();
    const QVector3D along = (direction + QVector3D(0.0F, lift, 0.0F)).normalized();
    const QVector3D side(-direction.z(), 0.0F, direction.x());
    const QVector3D across =
        side * std::cos(roll) + QVector3D::crossProduct(side, along) * std::sin(roll);
    const QVector3D up = QVector3D::crossProduct(across, along).normalized();
    const QVector3D shoulder = base + along * (length * 0.42F) - up * (length * 0.053F);
    const auto start = static_cast<unsigned>(mesh.vertices.size());
    const auto blade_vertex = [&](const QVector3D& p, const QVector3D& normal) {
      mesh.vertices.push_back({p,
                               normal,
                               std::atan2(base.z(), base.x()) / k_tau + 0.5F,
                               0.58F + p.y() * 0.30F,
                               tone});
    };
    const QVector3D left = (up + across * 0.34F).normalized();
    const QVector3D right = (up - across * 0.34F).normalized();
    blade_vertex(base, up);
    blade_vertex(shoulder + across * (length * 0.17F), left);
    blade_vertex(base + along * length, (up + along * 0.22F).normalized());
    blade_vertex(shoulder - across * (length * 0.15F) - along * (length * 0.06F),
                 right);
    if (terminal) {
      // The exposed end of the shoot has a longer, recurved blade.
      const QVector3D neck = base + along * (length * 0.72F) + up * (length * 0.02F);
      blade_vertex(neck + across * (length * 0.11F), left);
      blade_vertex(neck - across * (length * 0.11F), right);
      triangle(start, start + 1U, start + 4U);
      triangle(start, start + 4U, start + 5U);
      triangle(start, start + 5U, start + 3U);
      triangle(start + 4U, start + 2U, start + 5U);
    } else {
      triangle(start, start + 1U, start + 2U);
      triangle(start, start + 2U, start + 3U);
    }
  }
};

} // namespace

auto build_pine_tree_mesh() -> TreeMesh {
  TreeBuilder tree;
  tree.stem({0.0F, -0.02F, 0.0F}, {0.018F, 0.38F, -0.012F}, 0.082F, 0.052F, 11U);
  tree.stem({0.018F, 0.38F, -0.012F}, {0.0F, 1.32F, 0.0F}, 0.052F, 0.009F, 13U);

  for (unsigned tier = 0; tier < 7; ++tier) {
    const float level = static_cast<float>(tier) / 7.0F;
    const unsigned arms = 7U - tier / 2U;
    for (unsigned arm = 0; arm < arms; ++arm) {
      const unsigned seed = tier * 97U + arm * 17U;
      const float yaw = k_tau * arm / arms + tier * 2.40F + 0.28F * noise(seed);
      const QVector3D dir(std::cos(yaw), 0.0F, std::sin(yaw));
      const QVector3D side(-dir.z(), 0.0F, dir.x());
      const float span = (0.49F - 0.33F * level) * (0.84F + 0.27F * noise(seed + 1U));
      const float y = 0.38F + 0.133F * tier + noise(seed + 2U) * 0.092F;
      const QVector3D base(0.01F, y, 0.0F);
      const float lift = -0.13F + 0.17F * level + noise(seed + 4U) * 0.084F;
      const QVector3D tip = base + dir * span + QVector3D(0.0F, lift, 0.0F);
      const QVector3D bend(0.0F, 0.038F * (1.0F - level), 0.0F);
      tree.spray(base, tip, bend, span * 0.28F, span * 0.20F, seed);
      // Short sprays rise out of the branch shoulders, overlapping the
      // next whorl. The lower tips droop while new growth turns upward.
      if ((tier + arm) % 2U == 0U || tier >= 4U) {
        const auto fork = base + (tip - base) * 0.19F;
        const auto shoot =
            fork + dir * (span * 0.33F) +
            side * (span * (noise(seed + 6U) - 0.5F) * 0.46F) +
            QVector3D(0.0F, 0.125F - 0.045F * level + 0.065F * noise(seed + 7U), 0.0F);
        tree.spray(
            fork, shoot, bend * 0.5F, span * 0.245F, span * 0.17F, seed + 8U, 4U);
      }
      for (int hand : {-1, 1}) {
        if (hand > 0 && (tier >= 4U || arm % 2U == 0U)) {
          continue;
        }
        const auto fork = base + (tip - base) * 0.26F + bend * 0.7F;
        float const spread = span * (0.25F + 0.17F * noise(seed + 10U));
        const auto end = tip - dir * (span * 0.14F) + side * (spread * hand) +
                         QVector3D(0.0F, (noise(seed + 3U) - 0.5F) * 0.11F, 0.0F);
        tree.spray(fork, end, bend * 0.5F, span * 0.16F, span * 0.105F, seed + 5U, 4U);
      }
    }
  }
  tree.spray({0.0F, 1.17F, 0.0F}, {0.025F, 1.42F, 0.0F}, {}, 0.073F, 0.077F, 61U);
  return std::move(tree.mesh);
}

auto build_cypress_tree_mesh() -> TreeMesh {
  TreeBuilder tree;
  tree.stem({0.0F, -0.018F, 0.0F}, {0.016F, 0.58F, 0.0F}, 0.062F, 0.032F, 17U);
  tree.spray({0.016F, 0.20F, 0.0F}, {0.035F, 1.64F, -0.020F}, {}, 0.161F, 0.146F, 31U);
  // Upright lateral sprays nest against the leader, with daylight between
  // their tips instead of a single continuous outline.
  for (unsigned i = 0; i < 16; ++i) {
    const float level = static_cast<float>(i) / 16.0F;
    const float yaw = 2.39996F * i;
    const QVector3D dir(std::cos(yaw), 0.0F, std::sin(yaw));
    const float y = 0.22F + 0.80F * level;
    const float reach = (0.128F + 0.030F * noise(37U + i)) * (1.0F - 0.63F * level);
    const QVector3D base = dir * 0.035F + QVector3D(0.0F, y, 0.0F);
    const QVector3D tip = dir * reach + QVector3D(0.0F, y + 0.50F, 0.0F);
    tree.spray(base, tip, dir * 0.029F, 0.075F, 0.068F, i * 37U);
  }
  return std::move(tree.mesh);
}

auto build_olive_tree_mesh() -> TreeMesh {
  TreeBuilder tree;
  const QVector3D root(0.032F, -0.008F, 0.015F);
  const QVector3D elbow_low(-0.042F, 0.23F, -0.026F);
  const QVector3D fork(-0.12F, 0.36F, 0.055F);
  tree.olive_limb(root, elbow_low, fork, 0.118F, 0.058F, 11U);

  // Unequal scaffolding limbs each carry a cloud of leaf, and a last cloud
  // closes the crown over the fork, so the tree reads as one rounded, silver
  // head on a short twisted bole.
  for (unsigned branch = 0; branch < 5; ++branch) {
    const unsigned seed = 211U + branch * 73U;
    const float angle = branch * k_tau / 5.0F + noise(seed) * 0.35F;
    const QVector3D dir(std::cos(angle), 0.0F, std::sin(angle));
    const QVector3D side(-dir.z(), 0.0F, dir.x());
    const float reach = 0.31F + noise(seed + 1U) * 0.13F;
    const float y = 0.67F + noise(seed + 2U) * 0.35F;
    const QVector3D elbow = fork + dir * (reach * 0.92F) + side * 0.085F +
                            QVector3D(0.0F, 0.02F + noise(seed + 4U) * 0.15F, 0.0F);
    const QVector3D tip = dir * reach + QVector3D(0.0F, y, 0.0F);
    const float inset = 0.28F + 0.21F * noise(seed + 8U);
    const QVector3D base = fork * (1.0F - inset) + elbow_low * inset;
    tree.olive_limb(base, elbow, tip, 0.048F + 0.014F * noise(seed), 0.007F, seed);
    const float girth = 0.92F + 0.22F * noise(seed + 13U);
    tree.leaf_cloud(tip - dir * 0.05F + QVector3D(0.0F, 0.01F, 0.0F),
                    QVector3D(0.245F, 0.167F, 0.235F) * girth,
                    seed + 3U);
    // Held inside the olive's 0.80 footprint: blades set beyond the tip reached
    // 0.88 from the trunk.
    tree.olive_crown(
        tip - dir * 0.03F, QVector3D(0.31F, 0.125F, 0.27F), angle, seed + 5U, 4U);
    for (int twig = -1; twig <= 1; twig += 2) {
      const QVector3D end = tip - dir * 0.13F + side * (0.16F * twig) +
                            QVector3D(0.0F, 0.055F + noise(seed + 7U) * 0.065F, 0.0F);
      const QVector3D junction = (base + elbow * 2.0F + tip) * 0.25F;
      tree.olive_limb(junction, end - dir * 0.082F, end, 0.032F, 0.006F, seed + 11U);
      // Flat enough that the highest twig stays under the olive's 1.25 height.
      tree.leaf_cloud(
          end, QVector3D(0.178F, 0.123F, 0.168F), seed + (twig < 0 ? 17U : 27U));
      tree.olive_crown(end,
                       QVector3D(0.24F, 0.097F, 0.20F),
                       angle + twig * 0.6F,
                       seed + (twig < 0 ? 19U : 29U),
                       3U);
    }
  }
  tree.leaf_cloud(QVector3D(fork.x() * 0.4F, 0.97F, fork.z() * 0.4F),
                  QVector3D(0.322F, 0.211F, 0.30F),
                  997U);
  return std::move(tree.mesh);
}

auto build_palm_tree_mesh() -> TreeMesh {
  constexpr int k_trunk_segments = Geometry::olive_tree_segments;
  constexpr float k_pi = 3.14159265F;
  constexpr float k_two_pi = 6.28318530718F;
  constexpr int k_frond_count = 14;
  constexpr int k_frond_stations = 10;
  constexpr int k_dead_frond_count = 4;

  constexpr float k_leaf_v = 0.60F;
  constexpr float k_dead_v = 0.30F;

  constexpr float k_fibre_material = 0.5F;
  constexpr float k_dead_frond_material = 1.0F;
  constexpr float k_live_frond_material = 2.0F;
  constexpr float k_frond_edge_material = 0.5F;

  RingLoftBuilder loft(k_trunk_segments);
  loft.reserve(16);

  struct TrunkRing {
    float radius;
    float y;
    float normal_up;
    float v;
    QVector2D offset;
  };
  constexpr std::array<TrunkRing, 9> k_trunk{{
      {0.092F, -0.015F, -0.34F, 0.04F, QVector2D(0.0F, 0.0F)},
      {0.088F, 0.22F, -0.04F, 0.10F, QVector2D(0.010F, 0.004F)},
      {0.076F, 0.46F, 0.02F, 0.16F, QVector2D(0.026F, 0.011F)},
      {0.066F, 0.68F, 0.06F, 0.22F, QVector2D(0.044F, 0.018F)},
      {0.058F, 0.86F, 0.10F, 0.28F, QVector2D(0.058F, 0.023F)},
      {0.052F, 0.98F, 0.14F, 0.34F, QVector2D(0.066F, 0.026F)},
      {0.048F, 1.06F, 0.18F, 0.40F, QVector2D(0.070F, 0.027F)},
      {0.044F, 1.12F, 0.26F, 0.46F, QVector2D(0.072F, 0.028F)},
      {0.040F, 1.16F, 0.34F, 0.50F, QVector2D(0.073F, 0.028F)},
  }};
  std::vector<int> trunk_chain;
  trunk_chain.reserve(k_trunk.size());
  for (const TrunkRing& ring : k_trunk) {
    trunk_chain.push_back(loft.add_ring(
        {ring.radius, ring.y, ring.normal_up, ring.v, 0.0F, ring.offset}));
  }
  for (std::size_t i = 1; i < trunk_chain.size(); ++i) {
    loft.connect(trunk_chain[i - 1U], trunk_chain[i]);
  }
  loft.cap(trunk_chain.front(), -0.04F, QVector2D(0.0F, 0.0F), 0.0F, 0.0F, false);

  const QVector3D crown(
      k_trunk.back().offset.x(), k_trunk.back().y, k_trunk.back().offset.y());

  {
    const QVector2D cc(crown.x(), crown.z());
    const int h0 = loft.add_ring(
        {0.070F, crown.y() + 0.012F, -0.20F, k_leaf_v, k_fibre_material, cc});
    const int h1 = loft.add_ring(
        {0.105F, crown.y() + 0.06F, 0.10F, k_leaf_v + 0.06F, k_fibre_material, cc});
    const int h2 = loft.add_ring(
        {0.080F, crown.y() + 0.15F, 0.55F, k_leaf_v + 0.12F, k_fibre_material, cc});
    loft.connect(trunk_chain.back(), h0);
    loft.connect(h0, h1);
    loft.connect(h1, h2);
    loft.cap(h2, crown.y() + 0.24F, cc, k_leaf_v + 0.18F, k_fibre_material, true);
  }

  for (const float yaw : {0.9F, 3.6F}) {
    const QVector2D cc(crown.x() + std::cos(yaw) * 0.12F,
                       crown.z() + std::sin(yaw) * 0.12F);
    const int d0 = loft.add_ring(
        {0.030F, crown.y() - 0.30F, -0.60F, k_dead_v, k_fibre_material, cc});
    const int d1 = loft.add_ring(
        {0.060F, crown.y() - 0.20F, -0.10F, k_dead_v, k_fibre_material, cc});
    const int d2 = loft.add_ring(
        {0.045F, crown.y() - 0.08F, 0.40F, k_dead_v, k_fibre_material, cc});
    loft.connect(d0, d1);
    loft.connect(d1, d2);
    loft.cap(d0, crown.y() - 0.35F, cc, k_dead_v, k_fibre_material, false);
    loft.cap(d2, crown.y() - 0.02F, cc, k_dead_v, k_fibre_material, true);
  }

  std::vector<RingVertex> vertices;
  constexpr int k_vertices_per_frond =
      2 * k_frond_stations + 8 * (k_frond_stations - 1);
  vertices.reserve(loft.vertices().size() +
                   (k_frond_count + k_dead_frond_count) * k_vertices_per_frond);
  vertices.insert(vertices.end(), loft.vertices().begin(), loft.vertices().end());
  std::vector<std::uint16_t> indices = loft.indices();
  // Match the trunk and crown winding to their outward radial normals.
  for (std::size_t i = 0; i < indices.size(); i += 3) {
    std::swap(indices[i + 1], indices[i + 2]);
  }

  const auto first_frond_vertex = static_cast<std::uint16_t>(vertices.size());

  auto add_frond = [&](float yaw,
                       float length,
                       float rise,
                       float droop,
                       float width,
                       float base_lift,
                       float v_base,
                       float v_span,
                       float frond_u,
                       float material) {
    const QVector3D dir(std::cos(yaw), 0.0F, std::sin(yaw));
    const QVector3D side(-std::sin(yaw), 0.0F, std::cos(yaw));
    auto spine = [&](float t) {
      const float lift = base_lift + rise * std::sin(t * 1.9F) - droop * t * t * t;
      const float sweep = 0.065F * std::sin(yaw * 3.0F) * t * t;
      return crown + dir * (length * t) + side * sweep + QVector3D(0.0F, lift, 0.0F);
    };
    auto vertex = [&](const QVector3D& pos, float t, float across) {
      const float edge_material = material + across * k_frond_edge_material;
      vertices.push_back({pos, {}, frond_u, v_base + t * v_span, edge_material});
    };
    const auto rib = static_cast<std::uint16_t>(vertices.size());
    for (int station = 0; station < k_frond_stations; ++station) {
      const float t = static_cast<float>(station) / (k_frond_stations - 1);
      const float half_rib = width * (0.17F - t * 0.14F);
      vertex(spine(t) + side * half_rib, t, 0.10F);
      vertex(spine(t) - side * half_rib, t, 0.10F);
      if (station > 0) {
        const auto a = static_cast<std::uint16_t>(rib + 2 * (station - 1));
        indices.insert(indices.end(),
                       {a,
                        std::uint16_t(a + 2),
                        std::uint16_t(a + 3),
                        a,
                        std::uint16_t(a + 3),
                        std::uint16_t(a + 1)});
      }
    }
    // Each pair sweeps forward from the rib. Air shows through the tips,
    // while the overlapping bases keep the frond readable from a distance.
    for (int pair = 0; pair < k_frond_stations - 1; ++pair) {
      for (int hand : {-1, 1}) {
        const float t = 0.035F + (pair + (hand > 0 ? 0.23F : 0.0F)) *
                                     (0.88F / (k_frond_stations - 1));
        const float fan = std::sin((0.15F + 0.80F * t) * k_pi);
        // Leaflets on the sunward side and at the tip vary in length.
        const float growth =
            0.89F + 0.21F * noise(pair * 17U + (hand > 0 ? 5U : 0U) +
                                  static_cast<unsigned>(frond_u * 197.0F));
        const float span = width * (0.35F + 1.05F * fan) * growth;
        const QVector3D root = spine(t);
        const QVector3D shoulder = spine(t + 0.05F) + side * (span * hand * 0.44F);
        const QVector3D end = spine(t + 0.13F) + side * (span * hand) -
                              QVector3D(0.0F, span * (0.46F + 0.42F * t), 0.0F);
        const auto a = static_cast<std::uint16_t>(vertices.size());
        const QVector3D half_blade = dir * (length * 0.041F * fan);
        vertex(root, t, 0.0F);
        vertex(shoulder - half_blade, t + 0.02F, 0.47F);
        vertex(end, t + 0.13F, 1.0F);
        vertex(shoulder + half_blade, t + 0.08F, 0.47F);
        const auto left = static_cast<std::uint16_t>(a + (hand > 0 ? 1 : 3));
        const auto right = static_cast<std::uint16_t>(a + (hand > 0 ? 3 : 1));
        indices.insert(indices.end(),
                       {a, left, std::uint16_t(a + 2), a, std::uint16_t(a + 2), right});
      }
    }
  };

  for (int f = 0; f < k_frond_count; ++f) {
    const float frond_u = static_cast<float>(f) / static_cast<float>(k_frond_count);
    const float wobble = std::sin(static_cast<float>(f) * 2.399963F);
    const float ring = (f % 2 == 0) ? 1.0F : 0.0F;
    const float yaw = frond_u * k_two_pi + wobble * 0.14F;
    add_frond(yaw,
              0.70F + wobble * 0.07F - ring * 0.08F,
              0.22F + wobble * 0.07F + ring * 0.14F,
              0.54F + wobble * 0.16F - ring * 0.16F,
              0.138F,
              0.08F + ring * 0.05F,
              k_leaf_v,
              0.34F,
              frond_u,
              k_live_frond_material);
  }
  for (int f = 0; f < k_dead_frond_count; ++f) {
    const float frond_u =
        (static_cast<float>(f) + 0.5F) / static_cast<float>(k_dead_frond_count);
    const float wobble = std::sin(static_cast<float>(f) * 1.7F + 0.6F);
    add_frond(frond_u * k_two_pi + wobble * 0.2F,
              0.30F + wobble * 0.04F,
              0.0F,
              0.62F,
              0.070F,
              -0.03F,
              k_dead_v,
              0.0F,
              frond_u,
              k_dead_frond_material);
  }

  for (std::size_t i = first_frond_vertex; i < vertices.size(); ++i) {
    vertices[i].normal = QVector3D(0.0F, 0.0F, 0.0F);
  }
  for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
    if (indices[i] < first_frond_vertex) {
      continue;
    }
    const QVector3D& p0 = vertices[indices[i]].position;
    const QVector3D& p1 = vertices[indices[i + 1]].position;
    const QVector3D& p2 = vertices[indices[i + 2]].position;
    const QVector3D face = QVector3D::crossProduct(p1 - p0, p2 - p0);
    vertices[indices[i]].normal += face;
    vertices[indices[i + 1]].normal += face;
    vertices[indices[i + 2]].normal += face;
  }
  for (std::size_t i = first_frond_vertex; i < vertices.size(); ++i) {
    const QVector3D normal = vertices[i].normal;
    vertices[i].normal =
        normal.isNull() ? QVector3D(0.0F, 1.0F, 0.0F) : normal.normalized();
  }
  return {std::move(vertices), std::move(indices)};
}

} // namespace Render::GL::BackendPipelines
