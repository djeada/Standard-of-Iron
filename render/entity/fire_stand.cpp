#include "render/entity/fire_stand.h"

#include <QMatrix4x4>
#include <QQuaternion>
#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <span>
#include <vector>

#include "render/entity/turned_profile.h"
#include "render/geom/mesh.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::FireStand {
namespace {

// A place on the way down a leg: how high, how far out, and half its size there.
struct Station {
  float height;
  float radius;
  float half_width;
  float half_depth;
};

class Casting {
public:
  void add(const Mesh& part) {
    const auto first = static_cast<unsigned>(m_vertices.size());
    const auto& vertices = part.get_vertices();
    m_vertices.insert(m_vertices.end(), vertices.begin(), vertices.end());
    for (const unsigned index : part.get_indices()) {
      m_indices.push_back(first + index);
    }
  }

  // A turned part stood between two points, `radius` wide.
  void
  add(const Mesh& part, const QVector3D& foot, const QVector3D& head, float radius) {
    const QVector3D along = head - foot;
    QMatrix4x4 place;
    place.translate((foot + head) * 0.5F);
    place.rotate(QQuaternion::rotationTo(QVector3D(0.0F, 1.0F, 0.0F), along));
    place.scale(radius, along.length(), radius);
    const QMatrix4x4 lean = place.inverted().transposed();
    const auto first = m_vertices.size();
    add(part);
    for (std::size_t i = first; i < m_vertices.size(); ++i) {
      Vertex& at = m_vertices[i];
      const QVector3D p =
          place.map(QVector3D(at.position[0], at.position[1], at.position[2]));
      const QVector3D n =
          lean.mapVector(QVector3D(at.normal[0], at.normal[1], at.normal[2]))
              .normalized();
      at.position = {p.x(), p.y(), p.z()};
      at.normal = {n.x(), n.y(), n.z()};
    }
  }

  // A forged strap that follows a path up (x) and out (y) from the wall.
  void add_strap(std::span<const QVector2D> path, float half_width, float half_depth) {
    const auto across = [&](std::size_t i) {
      const QVector2D way =
          (path[std::min(i + 1, path.size() - 1)] - path[i == 0 ? 0 : i - 1])
              .normalized();
      return QVector3D(0.0F, -way.y(), way.x()) * half_depth;
    };
    const auto ring = [&](std::size_t i) -> std::array<QVector3D, 4> {
      const QVector3D at(0.0F, path[i].x(), path[i].y());
      const QVector3D side(half_width, 0.0F, 0.0F);
      const QVector3D face = across(i);
      return {at - face + side, at + face + side, at + face - side, at - face - side};
    };
    const auto foot = ring(0);
    add_face(foot[3], foot[2], foot[1], foot[0]);
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
      const auto low = ring(i);
      const auto high = ring(i + 1);
      for (std::size_t edge = 0; edge < 4; ++edge) {
        const std::size_t next = (edge + 1) % 4;
        add_face(low[edge], low[next], high[next], high[edge]);
      }
    }
    const auto head = ring(path.size() - 1);
    add_face(head[0], head[1], head[2], head[3]);
  }

  void add_leg(std::span<const Station> stations, float angle) {
    const QVector3D out(std::cos(angle), 0.0F, std::sin(angle));
    const QVector3D side(-out.z(), 0.0F, out.x());
    const auto corner = [&](const Station& at, std::size_t index) {
      constexpr std::array<QVector2D, 4> k_corners{
          QVector2D(-1, -1), QVector2D(1, -1), QVector2D(1, 1), QVector2D(-1, 1)};
      const QVector2D& to = k_corners[index % k_corners.size()];
      return (out * (at.radius + (to.x() * at.half_depth))) +
             (side * (to.y() * at.half_width)) +
             QVector3D(0.0F, at.height - 0.5F, 0.0F);
    };
    for (std::size_t i = 0; i + 1 < stations.size(); ++i) {
      for (std::size_t edge = 0; edge < 4; ++edge) {
        add_face(corner(stations[i], edge),
                 corner(stations[i], edge + 1),
                 corner(stations[i + 1], edge + 1),
                 corner(stations[i + 1], edge));
      }
    }
  }

  [[nodiscard]] auto build() const -> std::unique_ptr<Mesh> {
    return std::make_unique<Mesh>(m_vertices, m_indices);
  }

private:
  // Wound from within, like every mesh that is laid between two points.
  void add_face(const QVector3D& a,
                const QVector3D& b,
                const QVector3D& c,
                const QVector3D& d) {
    const QVector3D n = QVector3D::crossProduct(d - a, b - a).normalized();
    const auto first = static_cast<unsigned>(m_vertices.size());
    for (const QVector3D& at : {a, b, c, d}) {
      m_vertices.push_back(
          {{at.x(), at.y(), at.z()}, {n.x(), n.y(), n.z()}, {at.x(), at.y() + 0.5F}});
    }
    m_indices.insert(m_indices.end(),
                     {first, first + 1, first + 3, first + 3, first + 1, first + 2});
  }

  std::vector<Vertex> m_vertices;
  std::vector<unsigned> m_indices;
};

auto cast_tripod() -> std::unique_ptr<Mesh> {
  constexpr std::array<ProfileRing, 10> k_bowl{{
      {.70F, .12F},
      {.725F, .34F},
      {.775F, .64F},
      {.85F, .87F},
      {.91F, .95F},
      {.935F, .96F},
      {.95F, 1.0F},
      {1.0F, 1.0F},
      {1.0F, .88F},
      {.94F, .80F},
  }};
  constexpr std::array<ProfileRing, 5> k_hoop{{
      {.36F, .56F},
      {.36F, .70F},
      {.42F, .70F},
      {.42F, .56F},
      {.36F, .56F},
  }};
  constexpr std::array<Station, 7> k_leg{{
      {.0F, .92F, .20F, .13F},
      {.055F, .90F, .19F, .13F},
      {.12F, .79F, .13F, .085F},
      {.32F, .65F, .115F, .075F},
      {.54F, .60F, .115F, .075F},
      {.72F, .68F, .125F, .075F},
      {.84F, .80F, .13F, .07F},
  }};
  Casting casting;
  casting.add(*turned_profile(k_bowl, 14));
  casting.add(*turned_profile(k_hoop, 14, false));
  for (int leg = 0; leg < 3; ++leg) {
    casting.add_leg(k_leg,
                    std::numbers::pi_v<float> *
                        (0.5F + (static_cast<float>(leg) * 2.0F / 3.0F)));
  }
  return casting.build();
}

// The torch leans out through the middle of its two rings.
const QVector3D k_torch_way = QVector3D(0.0F, 1.0F, 0.30F).normalized();
constexpr QVector3D k_torch_foot{0.0F, -0.098F, 0.046F};
constexpr float k_torch_length = 0.36F;

auto on_torch(float along) -> QVector3D {
  return k_torch_foot + (k_torch_way * (along * k_torch_length));
}

auto forge_sconce() -> std::unique_ptr<Mesh> {
  constexpr std::array<ProfileRing, 7> k_ring{{
      {.0F, .74F},
      {.0F, .96F},
      {.25F, 1.0F},
      {.75F, 1.0F},
      {1.0F, .96F},
      {1.0F, .74F},
      {.0F, .74F},
  }};
  // The iron on the wall ends in a curl at the top and a leaf at the bottom.
  constexpr std::array<QVector2D, 8> k_back{{{-.150F, .012F},
                                             {-.132F, .006F},
                                             {-.060F, .006F},
                                             {.050F, .006F},
                                             {.074F, .010F},
                                             {.088F, .022F},
                                             {.082F, .034F},
                                             {.070F, .032F}}};
  constexpr std::array<QVector2D, 5> k_upper{
      {{.030F, .004F}, {.018F, .022F}, {.014F, .044F}, {.020F, .060F}, {.032F, .068F}}};
  constexpr std::array<QVector2D, 3> k_lower{
      {{-.110F, .004F}, {-.104F, .020F}, {-.088F, .036F}}};
  Casting casting;
  casting.add_strap(k_back, 0.015F, 0.005F);
  casting.add_strap(k_upper, 0.007F, 0.005F);
  casting.add_strap(k_lower, 0.007F, 0.005F);
  const auto ring = turned_profile(k_ring, 10, false);
  casting.add(*ring, on_torch(0.38F), on_torch(0.44F), 0.024F);
  casting.add(*ring, on_torch(0.02F), on_torch(0.08F), 0.020F);
  return casting.build();
}

// A bundle of pitch pine, bound twice below the charred head.
auto bind_torch() -> std::unique_ptr<Mesh> {
  constexpr std::array<ProfileRing, 14> k_bundle{{
      {.0F, .34F},
      {.03F, .42F},
      {.40F, .50F},
      {.62F, .58F},
      {.635F, .68F},
      {.66F, .68F},
      {.675F, .60F},
      {.72F, .66F},
      {.735F, .78F},
      {.76F, .78F},
      {.775F, .74F},
      {.86F, 1.0F},
      {.95F, .92F},
      {1.0F, .55F},
  }};
  Casting casting;
  casting.add(*turned_profile(k_bundle, 9), on_torch(0.0F), on_torch(1.0F), 0.031F);
  return casting.build();
}

} // namespace

auto sconce() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("fire_stand/sconce"), forge_sconce);
  return mesh;
}

auto torch() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("fire_stand/torch"), bind_torch);
  return mesh;
}

auto tripod() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("fire_stand/tripod"), cast_tripod);
  return mesh;
}

auto thymiaterion() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("fire_stand/thymiaterion"), [] {
        constexpr std::array<ProfileRing, 24> rings{{
            {0, .90F},     {.030F, .92F}, {.055F, .80F}, {.085F, .50F}, {.130F, .30F},
            {.200F, .21F}, {.345F, .18F}, {.350F, .60F}, {.365F, .64F}, {.395F, .52F},
            {.430F, .28F}, {.470F, .19F}, {.595F, .17F}, {.600F, .52F}, {.615F, .56F},
            {.645F, .44F}, {.680F, .24F}, {.740F, .20F}, {.790F, .34F}, {.850F, .72F},
            {.915F, .93F}, {1.0F, 1.0F},  {1.0F, .88F},  {.94F, .80F},
        }};
        return turned_profile(rings, 12);
      });
  return mesh;
}

auto bowl() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("fire_stand/bowl"), [] {
        constexpr std::array<ProfileRing, 12> rings{{
            {0, .50F},
            {.10F, .48F},
            {.18F, .30F},
            {.30F, .30F},
            {.42F, .56F},
            {.62F, .86F},
            {.80F, .97F},
            {.86F, .97F},
            {.90F, 1.0F},
            {1.0F, 1.0F},
            {1.0F, .88F},
            {.86F, .80F},
        }};
        return turned_profile(rings, 14);
      });
  return mesh;
}

auto coals() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("fire_stand/coals"), [] {
        constexpr std::array<ProfileRing, 4> rings{{
            {0, 1.0F},
            {.45F, .86F},
            {.80F, .52F},
            {1, .12F},
        }};
        return turned_profile(rings, 9);
      });
  return mesh;
}

} // namespace Render::GL::FireStand
