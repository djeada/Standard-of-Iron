#include "render/creature/humanoid/asset/humanoid_face_mesh.h"

#include <QMatrix4x4>
#include <QVector2D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/humanoid/asset/humanoid_body_primitives.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"

namespace Render::Humanoid {

namespace {

using Render::GL::Vertex;

constexpr float k_two_pi = 2.0F * std::numbers::pi_v<float>;
constexpr std::uint8_t k_head_bone = static_cast<std::uint8_t>(HumanoidBone::Head);
constexpr std::uint8_t k_skin_role = 2;
constexpr unsigned int k_eye_segments = 16;
constexpr unsigned int k_detail_segments = 8;
constexpr unsigned int k_stroke_segments = 12;

constexpr float k_head_radius = Render::GL::HumanProportions::HEAD_RADIUS;
constexpr float k_eye_x = k_head_radius * 0.48F;
constexpr float k_eye_y = -k_head_radius * 0.68F;
constexpr QVector2D k_white_extent{0.0300F, 0.0210F};
constexpr QVector2D k_iris_extent{0.0165F, 0.0180F};
constexpr QVector2D k_pupil_extent{0.0105F, 0.0120F};
constexpr QVector2D k_catchlight_offset{-0.0056F, 0.0066F};
constexpr float k_catchlight_radius = 0.0044F;
constexpr float k_eye_rim_lift = 0.0010F;
constexpr float k_eye_bulge = 0.0016F;
constexpr float k_catchlight_lift = 0.0008F;

constexpr float k_lid_rise = 0.0188F;
constexpr QVector2D k_lid_extent{0.0320F, 0.0046F};
constexpr float k_lid_roll = 0.07F;
constexpr float k_lid_rim_lift = 0.0018F;
constexpr float k_lid_bulge = 0.0010F;

constexpr float k_brow_rise = k_head_radius * 0.39F;
constexpr QVector2D k_brow_extent{0.0320F, 0.0052F};
constexpr float k_brow_roll = 0.035F;
constexpr float k_brow_rim_lift = 0.0012F;
constexpr float k_brow_bulge = 0.0022F;

constexpr float k_skin_shade_uv = -5.0F;
constexpr QVector2D k_socket_extent{0.0420F, 0.0310F};
constexpr float k_socket_shade = 0.74F;
constexpr float k_socket_edge_shade = 1.0F;
constexpr QVector2D k_under_lip_extent{0.0150F, 0.0034F};
constexpr float k_under_lip_drop = 0.0098F;
constexpr float k_under_lip_shade = 0.88F;

constexpr float k_mouth_y = -k_head_radius * 1.23F;
constexpr QVector2D k_mouth_extent{0.0220F, 0.0030F};
constexpr float k_mouth_rim_lift = 0.0010F;
constexpr float k_mouth_bulge = 0.0006F;

struct Ellipsoid {
  QVector3D centre;
  QVector3D radii;
};

struct Feature {
  QVector2D centre;
  float roll = 0.0F;
  QVector2D extent;
  float rim_lift = 0.0F;
  float bulge = 0.0F;
};

// How far across a join the two shells' shading is blended, in metres.
constexpr float k_jaw_blend = 0.050F;
constexpr float k_brow_blend = 0.022F;
constexpr float k_nose_blend = 0.012F;

constexpr float k_hidden_margin = 0.96F;

struct HeadShell {
  Ellipsoid shape;
  float blend;
};

constexpr auto head_shell(const Render::Creature::PrimitiveInstance& part,
                          float blend) noexcept -> HeadShell {
  return {{part.params.head_offset, part.params.half_extents * 2.0F}, blend};
}

auto head_shells() noexcept -> const std::array<HeadShell, 4>& {
  static const std::array<HeadShell, 4> shells{
      head_shell(humanoid_spec_detail::make_full_cranium(), 0.0F),
      head_shell(humanoid_spec_detail::make_full_jaw(), k_jaw_blend),
      head_shell(humanoid_spec_detail::make_full_brow(), k_brow_blend),
      head_shell(humanoid_spec_detail::make_full_nose(), k_nose_blend)};
  return shells;
}

auto shell_level(const Ellipsoid& shell, const QVector3D& p) noexcept -> float {
  QVector3D const q = (p - shell.centre) / shell.radii;
  return q.length();
}

auto shell_distance(const Ellipsoid& shell, const QVector3D& p) noexcept -> float {
  QVector3D const d = p - shell.centre;
  float const k0 = (d / shell.radii).length();
  float const k1 = (d / (shell.radii * shell.radii)).length();
  if (k1 < 1.0e-6F) {
    return -std::min({shell.radii.x(), shell.radii.y(), shell.radii.z()});
  }
  return k0 * (k0 - 1.0F) / k1;
}

auto smooth_min(float a, float b, float k) noexcept -> float {
  if (k <= 0.0F) {
    return std::min(a, b);
  }
  float const h = std::max(k - std::abs(a - b), 0.0F) / k;
  return std::min(a, b) - (h * h * k * 0.25F);
}

auto head_distance(const QVector3D& p) noexcept -> float {
  auto const& shells = head_shells();
  float d = shell_distance(shells.front().shape, p);
  for (std::size_t i = 1; i < shells.size(); ++i) {
    d = smooth_min(d, shell_distance(shells[i].shape, p), shells[i].blend);
  }
  return d;
}

auto shell_surface(std::span<const Ellipsoid> shells,
                   QVector2D xy,
                   QVector3D& normal) noexcept -> QVector3D {
  float best_z = -1.0e9F;
  for (auto const& shell : shells) {
    float const nx = xy.x() / shell.radii.x();
    float const ny = (xy.y() - shell.centre.y()) / shell.radii.y();
    float const inside = 1.0F - (nx * nx) - (ny * ny);
    if (inside < 0.0F) {
      continue;
    }
    float const nz = std::sqrt(inside);
    float const z = shell.centre.z() + (shell.radii.z() * nz);
    if (z > best_z) {
      best_z = z;
      normal =
          QVector3D(nx / shell.radii.x(), ny / shell.radii.y(), nz / shell.radii.z())
              .normalized();
    }
  }
  if (best_z < -1.0e8F) {
    normal = QVector3D(0.0F, 0.0F, 1.0F);
    best_z = shells.front().centre.z();
  }
  return {xy.x(), xy.y(), best_z};
}

class FaceBuilder {
public:
  FaceBuilder(const Ellipsoid& cranium, const Ellipsoid& jaw)
      : m_shells{cranium, jaw} {}

  void ring_band(const Feature& f,
                 QVector2D inner,
                 QVector2D outer,
                 QVector2D offset,
                 float extra_lift,
                 std::uint8_t role,
                 FaceFeatureTone tone,
                 unsigned int segments,
                 float inner_shade = 0.0F,
                 float outer_shade = 0.0F) {
    auto const first = static_cast<unsigned int>(m_vertices.size());
    bool const fan = inner.x() <= 0.0F;
    if (fan) {
      add(f, offset, extra_lift, role, tone, inner_shade);
    }
    for (unsigned int i = 0; i < segments; ++i) {
      float const angle =
          k_two_pi * static_cast<float>(i) / static_cast<float>(segments);
      QVector2D const dir(std::cos(angle), std::sin(angle));
      if (!fan) {
        add(f, offset + inner * dir, extra_lift, role, tone, inner_shade);
      }
      add(f, offset + outer * dir, extra_lift, role, tone, outer_shade);
    }
    for (unsigned int i = 0; i < segments; ++i) {
      unsigned int const j = (i + 1) % segments;
      if (fan) {
        triangle(first, first + 1 + i, first + 1 + j);
      } else {
        unsigned int const a = first + (2 * i);
        unsigned int const b = first + (2 * j);
        triangle(a, a + 1, b + 1);
        triangle(a, b + 1, b);
      }
    }
  }

  void disc(const Feature& f, std::uint8_t role, FaceFeatureTone tone) {
    ring_band(f, {}, f.extent, {}, 0.0F, role, tone, k_stroke_segments);
  }

  void skin_shade(const Feature& f, QVector2D inner, float centre, float edge) {
    ring_band(f,
              inner,
              f.extent,
              {},
              0.0F,
              k_skin_role,
              FaceFeatureTone::EyeWhite,
              k_eye_segments,
              centre,
              edge);
  }

  auto take() -> std::unique_ptr<Render::GL::Mesh> {
    return std::make_unique<Render::GL::Mesh>(m_vertices, m_indices);
  }

private:
  auto surface(QVector2D xy, QVector3D& normal) const -> QVector3D {
    return shell_surface(m_shells, xy, normal);
  }

  void add(const Feature& f,
           QVector2D local,
           float extra_lift,
           std::uint8_t role,
           FaceFeatureTone tone,
           float shade = 0.0F) {
    float const c = std::cos(f.roll);
    float const s = std::sin(f.roll);
    QVector2D xy = f.centre + QVector2D((c * local.x()) - (s * local.y()),
                                        (s * local.x()) + (c * local.y()));
    QVector2D const unit(local.x() / f.extent.x(), local.y() / f.extent.y());
    if (role == k_humanoid_hair_role) {
      xy.setY(xy.y() + 0.0038F * (1.0F - unit.x() * unit.x()));
    } else if (tone == FaceFeatureTone::Mouth) {
      xy.setY(xy.y() + 0.0014F * unit.x() * unit.x());
    }
    float const t = std::clamp(1.0F - unit.lengthSquared(), 0.0F, 1.0F);
    QVector3D normal;
    QVector3D const skin = surface(xy, normal);
    QVector3D const p = skin + (normal * (f.rim_lift + (f.bulge * t) + extra_lift));
    normal = humanoid_head_normal(skin);
    Vertex v{};
    v.position = {p.x(), p.y(), p.z()};
    v.normal = {normal.x(), normal.y(), normal.z()};
    // Fractional coordinates leave the tone intact when rounded. All layers
    // of an eye share one coordinate system so their seams move together.
    if (role == k_humanoid_hair_role) {
      v.tex_coord = {-6.0F + 0.25F * unit.x(), unit.y()};
    } else if (shade > 0.0F) {
      v.tex_coord = {k_skin_shade_uv, shade};
    } else if (tone == FaceFeatureTone::Mouth) {
      v.tex_coord = {k_face_feature_uv + 0.25F * unit.y(),
                     static_cast<float>(tone) + 0.25F * unit.x()};
    } else {
      float const across =
          (xy.x() - std::copysign(k_eye_x, xy.x())) / k_white_extent.x();
      float const height = (xy.y() - k_eye_y) / k_white_extent.y();
      v.tex_coord = {k_face_feature_uv + 0.25F * (height - 0.16F * across * across),
                     static_cast<float>(tone) + 0.25F * across};
    }
    v.color_role = role;
    v.bone_indices = {k_head_bone, 0U, 0U, 0U};
    v.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
    m_vertices.push_back(v);
  }

  void triangle(unsigned int a, unsigned int b, unsigned int c) {
    auto pos = [this](unsigned int i) {
      auto const& p = m_vertices[i].position;
      return QVector3D(p[0], p[1], p[2]);
    };
    auto const& n = m_vertices[a].normal;
    QVector3D const face = QVector3D::crossProduct(pos(b) - pos(a), pos(c) - pos(a));
    if (QVector3D::dotProduct(face, QVector3D(n[0], n[1], n[2])) < 0.0F) {
      std::swap(b, c);
    }
    m_indices.insert(m_indices.end(), {a, b, c});
  }

  std::array<Ellipsoid, 2> m_shells;
  std::vector<Vertex> m_vertices;
  std::vector<unsigned int> m_indices;
};

} // namespace

auto humanoid_head_normal(const QVector3D& position) noexcept -> QVector3D {
  constexpr float k_step = 2.0e-4F;
  QVector3D const gradient(head_distance(position + QVector3D(k_step, 0.0F, 0.0F)) -
                               head_distance(position - QVector3D(k_step, 0.0F, 0.0F)),
                           head_distance(position + QVector3D(0.0F, k_step, 0.0F)) -
                               head_distance(position - QVector3D(0.0F, k_step, 0.0F)),
                           head_distance(position + QVector3D(0.0F, 0.0F, k_step)) -
                               head_distance(position - QVector3D(0.0F, 0.0F, k_step)));
  if (gradient.lengthSquared() < 1.0e-16F) {
    return {0.0F, 0.0F, 1.0F};
  }
  return gradient.normalized();
}

auto build_humanoid_head_shell_mesh(HumanoidHeadShell shell)
    -> std::unique_ptr<Render::GL::Mesh> {
  auto const& shells = head_shells();
  auto const self = static_cast<std::size_t>(shell);
  Ellipsoid const& shape = shells[self].shape;

  // The tessellation the baker would have picked for this ellipsoid, so the
  // head costs the triangles it always did.
  QMatrix4x4 model;
  model.scale(shape.radii);
  Render::GL::Mesh const* const unit =
      Render::GL::bake_tessellated_mesh(Render::GL::get_unit_sphere(), model);

  std::vector<Vertex> vertices = unit->get_vertices();
  std::vector<bool> hidden(vertices.size(), false);
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    auto& v = vertices[i];
    QVector3D const p =
        shape.centre +
        (QVector3D(v.position[0], v.position[1], v.position[2]) * shape.radii);
    // The baker maps unit normals through the inverse scale; pre-scale so the
    // head's normal is what comes out.
    QVector3D const n = (humanoid_head_normal(p) * shape.radii).normalized();
    v.normal = {n.x(), n.y(), n.z()};
    // Store warmth in head space, so colour stays attached through a turn.
    float const x = (std::abs(p.x()) - 0.077F) / 0.045F;
    float const y = (p.y() + 0.092F) / 0.027F;
    float const cheek = std::clamp(1.0F - x * x - y * y, 0.0F, 1.0F);
    float const warmth = shell == HumanoidHeadShell::Nose ? 0.64F : cheek;
    v.tex_coord = {-4.0F, p.z() > 0.05F ? warmth : 0.0F};
    for (std::size_t other = 0; other < shells.size(); ++other) {
      if (other != self && shell_level(shells[other].shape, p) < k_hidden_margin) {
        hidden[i] = true;
        break;
      }
    }
  }

  // A triangle wholly inside another shell is never seen.
  auto const& source = unit->get_indices();
  std::vector<unsigned int> indices;
  indices.reserve(source.size());
  for (std::size_t i = 0; i + 2 < source.size(); i += 3) {
    if (hidden[source[i]] && hidden[source[i + 1]] && hidden[source[i + 2]]) {
      continue;
    }
    indices.insert(indices.end(), {source[i], source[i + 1], source[i + 2]});
  }
  return std::make_unique<Render::GL::Mesh>(vertices, indices);
}

auto humanoid_face_layout() noexcept -> HumanoidFaceLayout {
  return {.eye_centre = {k_eye_x, k_eye_y},
          .eye_extent = k_white_extent,
          .mouth_centre = {0.0F, k_mouth_y},
          .mouth_extent = k_mouth_extent,
          .feature_lift = k_eye_rim_lift + k_eye_bulge + k_catchlight_lift};
}

auto humanoid_face_point(QVector2D xy) noexcept -> HumanoidFacePoint {
  constexpr auto cranium = humanoid_spec_detail::make_full_cranium();
  constexpr auto jaw = humanoid_spec_detail::make_full_jaw();
  std::array<Ellipsoid, 2> const shells{
      Ellipsoid{cranium.params.head_offset, cranium.params.half_extents * 2.0F},
      Ellipsoid{jaw.params.head_offset, jaw.params.half_extents * 2.0F}};
  HumanoidFacePoint point;
  point.position = shell_surface(shells, xy, point.normal);
  return point;
}

auto build_humanoid_face_mesh(const QVector3D& cranium_centre,
                              const QVector3D& cranium_radii,
                              const QVector3D& jaw_centre,
                              const QVector3D& jaw_radii)
    -> std::unique_ptr<Render::GL::Mesh> {
  FaceBuilder face({cranium_centre, cranium_radii}, {jaw_centre, jaw_radii});
  for (float const side : {-1.0F, 1.0F}) {
    Feature const eye{.centre = {side * k_eye_x, k_eye_y},
                      .extent = k_white_extent,
                      .rim_lift = k_eye_rim_lift,
                      .bulge = k_eye_bulge};
    face.ring_band(eye,
                   {},
                   k_pupil_extent,
                   {},
                   0.0F,
                   k_skin_role,
                   FaceFeatureTone::Pupil,
                   k_eye_segments);
    face.ring_band(eye,
                   k_pupil_extent,
                   k_iris_extent,
                   {},
                   0.0F,
                   k_skin_role,
                   FaceFeatureTone::Iris,
                   k_eye_segments);
    face.ring_band(eye,
                   k_iris_extent,
                   k_white_extent,
                   {},
                   0.0F,
                   k_skin_role,
                   FaceFeatureTone::EyeWhite,
                   k_eye_segments);
    Feature const socket{
        .centre = eye.centre, .extent = k_socket_extent, .rim_lift = k_eye_rim_lift};
    face.skin_shade(socket, k_white_extent, k_socket_shade, k_socket_edge_shade);
    QVector2D const catchlight(k_catchlight_radius, k_catchlight_radius);
    face.ring_band(eye,
                   {},
                   catchlight,
                   k_catchlight_offset,
                   k_catchlight_lift,
                   k_skin_role,
                   FaceFeatureTone::Catchlight,
                   k_detail_segments);

    Feature const lid{.centre = {side * k_eye_x, k_eye_y + k_lid_rise},
                      .roll = -side * k_lid_roll,
                      .extent = k_lid_extent,
                      .rim_lift = k_lid_rim_lift,
                      .bulge = k_lid_bulge};
    face.disc(lid, k_skin_role, FaceFeatureTone::Lid);

    Feature const brow{.centre = {side * k_eye_x, k_eye_y + k_brow_rise},
                       .roll = side * k_brow_roll,
                       .extent = k_brow_extent,
                       .rim_lift = k_brow_rim_lift,
                       .bulge = k_brow_bulge};
    face.disc(brow, k_humanoid_hair_role, FaceFeatureTone::EyeWhite);
  }
  Feature const mouth{.centre = {0.0F, k_mouth_y},
                      .extent = k_mouth_extent,
                      .rim_lift = k_mouth_rim_lift,
                      .bulge = k_mouth_bulge};
  face.disc(mouth, k_skin_role, FaceFeatureTone::Mouth);
  Feature const under_lip{.centre = {0.0F, k_mouth_y - k_under_lip_drop},
                          .extent = k_under_lip_extent,
                          .rim_lift = k_mouth_rim_lift};
  face.skin_shade(under_lip, {}, k_under_lip_shade, k_socket_edge_shade);
  return face.take();
}

} // namespace Render::Humanoid
