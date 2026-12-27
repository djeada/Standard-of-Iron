#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <numbers>
#include <utility>
#include <vector>

#include "render/creature/humanoid/asset/humanoid_body_primitives.h"
#include "render/geom/garment_shell.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"

namespace Render::Humanoid::humanoid_spec_detail {

// The unbatched material path reads the RGB fallback. The rigged path
// selects the equivalent surface from the vertex role at both detail levels.
constexpr void set_bone_surface(Creature::PrimitiveInstance& p) noexcept {
  p.color = QVector3D(0.74F, 0.69F, 0.57F);
  p.color_role = k_skeleton_bone_role;
}

constexpr auto make_skeleton_spine() noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = "skeleton_spine";
  p.shape = Creature::PrimitiveShape::Cylinder;
  p.params.anchor_bone = bone(HumanoidBone::Pelvis);
  p.params.head_offset = QVector3D(0.0F, 0.01F, -0.025F);
  p.params.tail_bone = bone(HumanoidBone::Chest);
  p.params.tail_offset = QVector3D(0.0F, -0.064F, -0.046F);
  p.params.radius = HP::NECK_RADIUS * 0.42F;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto make_skeleton_upper_spine() noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = "skeleton_upper_spine";
  p.shape = Creature::PrimitiveShape::Cylinder;
  p.params.anchor_bone = bone(HumanoidBone::Chest);
  p.params.head_offset = QVector3D(0.0F, -0.080F, -0.047F);
  p.params.tail_bone = bone(HumanoidBone::Chest);
  p.params.tail_offset = QVector3D(0.0F, 0.206F, -0.045F);
  p.params.radius = HP::NECK_RADIUS * 0.28F;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto make_skeleton_neck() noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = "skeleton_neck";
  p.shape = Creature::PrimitiveShape::Cylinder;
  p.params.anchor_bone = bone(HumanoidBone::Neck);
  p.params.head_offset = QVector3D(0.0F, -0.018F, -0.017F);
  p.params.tail_bone = bone(HumanoidBone::Head);
  p.params.tail_offset = QVector3D(0.0F, -HP::HEAD_RADIUS * 0.18F, -0.017F);
  p.params.radius = HP::NECK_RADIUS * 0.18F;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto make_skeleton_neck_base() noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = "skeleton_neck_base";
  p.shape = Creature::PrimitiveShape::Cylinder;
  p.params.anchor_bone = bone(HumanoidBone::Chest);
  p.params.head_offset = QVector3D(0.0F, 0.196F, -0.045F);
  p.params.tail_bone = bone(HumanoidBone::Neck);
  p.params.tail_offset = QVector3D(0.0F, 0.0F, -0.017F);
  p.params.radius = HP::NECK_RADIUS * 0.23F;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto make_skeleton_collar(bool left) noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = left ? "skeleton_collar_l" : "skeleton_collar_r";
  p.shape = Creature::PrimitiveShape::Cylinder;
  p.params.anchor_bone = bone(HumanoidBone::Chest);
  float const side = left ? -1.0F : 1.0F;
  p.params.head_offset = QVector3D(side * 0.012F, 0.237F, 0.113F);
  p.params.tail_bone = bone(left ? HumanoidBone::ShoulderL : HumanoidBone::ShoulderR);
  p.params.radius = HP::NECK_RADIUS * 0.26F;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto make_skeleton_sternum() noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = "skeleton_sternum";
  p.shape = Creature::PrimitiveShape::TaperedCylinder;
  p.params.anchor_bone = bone(HumanoidBone::Chest);
  p.params.head_offset = QVector3D(0.0F, 0.246F, 0.113F);
  p.params.tail_bone = bone(HumanoidBone::Chest);
  p.params.tail_offset = QVector3D(0.0F, -0.029F, 0.113F);
  p.params.radius = 0.021F;
  p.params.tail_radius = 0.009F;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

// One sweep around the chest. The ribs dip at the sides and rise again where
// they join the spine. The lowest pair stop short of the breastbone.
inline auto rib_mesh(bool floating,
                     unsigned int steps,
                     unsigned int sides) -> std::unique_ptr<Render::GL::Mesh> {
  std::vector<Render::GL::Vertex> vertices;
  std::vector<unsigned int> indices;
  vertices.reserve((steps + 3U) * sides);
  indices.reserve((steps + 1U) * sides * 6U);
  float const gap = floating ? 0.59F : 0.0F;
  for (unsigned int i = 0; i <= steps; ++i) {
    float const t = static_cast<float>(i) / static_cast<float>(steps);
    float const angle = gap + 2.0F * (std::numbers::pi_v<float> - gap) * t;
    float const x = std::sin(angle);
    float const z = std::cos(angle);
    float const y = -0.040F * x * x - 0.010F * z;
    for (unsigned int j = 0; j < sides; ++j) {
      float const u = static_cast<float>(j) / static_cast<float>(sides);
      float const roll = u * 2.0F * std::numbers::pi_v<float>;
      float const radial = std::cos(roll);
      float const vertical = std::sin(roll);
      QVector3D const n(x * radial / 0.055F, vertical / 0.013F, z * radial / 0.090F);
      auto const normal = n.normalized();
      vertices.push_back({{x * (1.0F + radial * 0.055F),
                           y + vertical * 0.013F,
                           z * (1.0F + radial * 0.090F)},
                          {normal.x(), normal.y(), normal.z()},
                          {t, u}});
      if (i < steps) {
        auto const a = i * sides + j;
        auto const b = i * sides + (j + 1U) % sides;
        indices.insert(indices.end(), {a, a + sides, b, b, a + sides, b + sides});
      }
    }
  }
  if (floating) {
    for (bool start : {true, false}) {
      auto const cap = static_cast<unsigned int>(vertices.size());
      for (unsigned int j = 0; j < sides; ++j) {
        auto edge = vertices[(start ? 0U : sides * steps) + j];
        edge.normal = {(start ? -1.0F : 1.0F) * std::cos(gap), 0.0F, std::sin(gap)};
        vertices.push_back(edge);
      }
      for (unsigned int j = 1; j + 1U < sides; ++j) {
        auto const a = cap + j;
        indices.insert(indices.end(), {cap, start ? a : a + 1U, start ? a + 1U : a});
      }
    }
  }
  return std::make_unique<Render::GL::Mesh>(vertices, indices);
}

inline auto make_skeleton_rib(std::size_t index,
                              bool minimal = false) -> Creature::PrimitiveInstance {
  struct Rib {
    const char* name;
    float height;
    float width;
  };
  static constexpr Rib ribs[] = {{"skeleton_rib_high", 0.228F, 0.182F},
                                 {"skeleton_rib_upper", 0.155F, 0.200F},
                                 {"skeleton_rib_mid", 0.082F, 0.205F},
                                 {"skeleton_rib_low", 0.009F, 0.182F},
                                 {"skeleton_rib_floating", -0.064F, 0.148F}};
  auto const& [name, y, width] = ribs[index];
  bool const floating = index + 1U == std::size(ribs);
  static const auto closed = rib_mesh(false, 16, 6);
  static const auto open = rib_mesh(true, 16, 6);
  static const auto coarse = rib_mesh(false, 8, 4);
  Creature::PrimitiveInstance p{};
  p.debug_name = name;
  p.shape = Creature::PrimitiveShape::Mesh;
  p.params.anchor_bone = bone(HumanoidBone::Chest);
  p.params.head_offset = QVector3D(0.0F, y, 0.034F);
  p.params.half_extents = QVector3D(width, 1.0F, 0.079F);
  p.custom_mesh = minimal ? coarse.get() : (floating ? open.get() : closed.get());
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

inline auto make_skeleton_pelvis(bool left) -> Creature::PrimitiveInstance {
  static const auto wing =
      Render::GL::make_garment_shell({{-0.060F, 0.029F, 0.025F, 0.015F},
                                      {-0.025F, 0.046F, 0.049F, 0.008F},
                                      {0.016F, 0.060F, 0.052F, -0.011F},
                                      {0.052F, 0.077F, 0.037F, -0.029F},
                                      {0.065F, 0.041F, 0.019F, -0.034F}},
                                     8,
                                     1,
                                     true);
  Creature::PrimitiveInstance p{};
  p.debug_name = left ? "skeleton_pelvis_l" : "skeleton_pelvis_r";
  p.shape = Creature::PrimitiveShape::Mesh;
  p.params.anchor_bone = bone(HumanoidBone::Pelvis);
  p.params.head_offset = QVector3D(left ? -0.081F : 0.081F, 0.0F, 0.0F);
  p.custom_mesh = wing.get();
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto make_skeleton_sacrum() noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = "skeleton_sacrum";
  p.shape = Creature::PrimitiveShape::OrientedSphere;
  p.params.anchor_bone = bone(HumanoidBone::Pelvis);
  p.params.head_offset = QVector3D(0.0F, 0.002F, -0.026F);
  p.params.half_extents = QVector3D(0.037F, 0.018F, 0.016F);
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

inline auto long_bone_mesh() -> std::unique_ptr<Render::GL::Mesh> {
  auto const shaft = Render::GL::make_garment_shell({{-0.5F, 0.86F, 0.85F},
                                                     {-0.444F, 1.022F, 0.915F},
                                                     {-0.315F, 0.727F, 0.713F},
                                                     {0.005F, 0.612F, 0.636F},
                                                     {0.332F, 0.730F, 0.644F},
                                                     {0.453F, 1.112F, 0.911F},
                                                     {0.5F, 0.837F, 0.820F}},
                                                    8,
                                                    1,
                                                    true);
  // cylinder_between uses a left-handed basis.
  auto triangles = shaft->get_indices();
  for (std::size_t i = 0; i < triangles.size(); i += 3U) {
    std::swap(triangles[i + 1U], triangles[i + 2U]);
  }
  return std::make_unique<Render::GL::Mesh>(shaft->get_vertices(), triangles);
}

inline auto make_skeleton_limb(const char* name,
                               HumanoidBone anchor,
                               HumanoidBone tail,
                               float radius) -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = name;
  p.shape = Creature::PrimitiveShape::Cylinder;
  p.params.anchor_bone = bone(anchor);
  p.params.tail_bone = bone(tail);
  p.params.radius = radius;
  static const auto shaft = long_bone_mesh();
  p.custom_mesh = shaft.get();
  p.span_skinning = Creature::SpanSkinning::AnchorRigid;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto
make_skeleton_joint(const char* name,
                    HumanoidBone anchor,
                    float radius) noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = name;
  p.shape = Creature::PrimitiveShape::Sphere;
  p.params.anchor_bone = bone(anchor);
  p.params.radius = radius;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto make_skeleton_hand(bool left) noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p = make_full_hand(left);
  p.debug_name = left ? "skeleton_hand_l" : "skeleton_hand_r";
  p.params.half_extents = QVector3D(
      HP::HAND_RADIUS * 0.80F, HP::HAND_RADIUS * 1.05F, HP::HAND_RADIUS * 0.34F);
  set_bone_surface(p);
  return p;
}

constexpr auto make_skeleton_foot(bool left) noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p = make_full_foot(left);
  p.shape = Creature::PrimitiveShape::OrientedSphere;
  p.params.head_offset =
      QVector3D(0.0F, HP::LOWER_LEG_R * 0.18F, HP::LOWER_LEG_R * 1.20F);
  p.debug_name = left ? "skeleton_foot_l" : "skeleton_foot_r";
  p.params.half_extents = QVector3D(
      HP::LOWER_LEG_R * 0.50F, HP::LOWER_LEG_R * 0.18F, HP::LOWER_LEG_R * 1.20F);
  set_bone_surface(p);
  return p;
}

// All facial landmarks live in the same frame at both viewing distances.
// The back of the vault pulls forward under the ears into a narrow maxilla.
inline constexpr float k_skull_scale = HP::HEAD_RADIUS * 1.14F;

// Each ring narrows and shifts forward under the temples. Raise a continuous
// orbital rim so the embers sit under the brow even at a grazing angle.
inline auto skull_mesh(bool minimal) -> std::unique_ptr<Render::GL::Mesh> {
  unsigned int const sides = minimal ? 8U : 36U;
  using Render::GL::GarmentSection;
  constexpr GarmentSection profile[] = {{-0.725F, 0.505F, 0.330F, 0.630F},
                                        {-0.57F, 0.586F, 0.480F, 0.534F},
                                        {-0.391F, 0.774F, 0.768F, 0.194F},
                                        {-0.302F, 0.871F, 0.824F, 0.054F},
                                        {-0.213F, 0.839F, 0.869F, -0.021F},
                                        {-0.045F, 0.854F, 0.943F, -0.081F},
                                        {0.082F, 0.932F, 1.007F, -0.103F},
                                        {0.192F, 0.942F, 1.044F, -0.104F},
                                        {0.298F, 0.950F, 1.073F, -0.102F},
                                        {0.404F, 0.947F, 1.075F, -0.108F},
                                        {0.601F, 0.921F, 1.058F, -0.130F},
                                        {0.761F, 0.867F, 1.001F, -0.111F},
                                        {0.894F, 0.776F, 0.922F, -0.102F},
                                        {1.018F, 0.663F, 0.802F, -0.092F},
                                        {1.120F, 0.510F, 0.637F, -0.096F},
                                        {1.223F, 0.205F, 0.269F, -0.096F},
                                        {1.245F, 0.005F, 0.005F, -0.096F}};
  std::vector<Render::GL::Vertex> vertices;
  std::vector<unsigned int> indices;
  vertices.reserve(sides * std::size(profile));
  indices.reserve(sides * std::size(profile) * 6U);
  auto bump = [](float t) {
    float const v = std::max(0.0F, 1.0F - t * t);
    return v * v;
  };
  unsigned int base = 0;
  for (std::size_t row = 0; row < std::size(profile); row += minimal ? 2U : 1U) {
    auto const& ring = profile[row];

    for (unsigned int j = 0; j < sides; ++j) {
      float const u = static_cast<float>(j) / static_cast<float>(sides);
      float const a = u * 2.0F * std::numbers::pi_v<float>;
      float y = ring.y;
      float x = ring.width * std::sin(a);
      float const forward = std::cos(a);
      float const d = std::abs(x);
      float z = ring.center_z + ring.depth * forward;
      if (forward > 0.0F) {
        float const brow = bump((y - 0.103F - 0.29F * d) / 0.203F);
        float const cheek = bump((y + 0.370F - 0.118F * d) / 0.184F);
        float const orbit = bump((y + 0.033F - 0.147F * (d - 0.435F)) / 0.354F) *
                            bump((d - 0.435F) / 0.417F);
        z += std::min(1.0F, 1.65F * forward) *
             (0.175F * brow + 0.157F * cheek * std::min(1.0F, d * 3.0F) -
              0.237F * orbit + 0.087F * bump(d / 0.218F) * bump((y + 0.108F) / 0.380F));
      }
      // A hollow temple over a raised cheek arch, with a bony knob
      // behind the jaw hinge. Keep this relief clear of the sockets.
      float const temple = bump((forward - 0.080F) / 0.506F);
      float const arch = bump((y + 0.190F + 0.195F * forward) / 0.159F);
      float const mastoid =
          bump((forward + 0.374F) / 0.314F) * bump((y + 0.286F) / 0.226F);
      x *= 1.0F + temple * (0.097F * arch - 0.145F * bump((y - 0.154F) / 0.467F));
      y -= 0.174F * mastoid;
      if (forward < 0.0F) {
        // Sweep the occipital crest down toward the ears.
        float const crest = bump((y - 0.130F + 0.315F * d) / 0.182F);
        z += forward * (0.074F * crest + 0.070F * bump(d / 0.31F) * bump(y / 0.437F));
      }
      // A shallow midline suture between the two parietal bones.
      float const vault = bump((y - 0.891F) / 0.628F) * bump((z + 0.321F) / 1.160F);
      x *= 1.0F + 0.067F * vault;
      y += vault * (0.041F * bump((d - 0.406F) / 0.400F) - 0.030F * bump(d / 0.113F));
      // Unwrap from the pole of the crown so the sutures and grain can
      // cross the vault without a seam down either temple.
      float const radius = std::max(0.001F, std::hypot(x, z + 0.10F));
      float const scale = 0.207F * std::atan2(radius, y - 0.20F) / radius;
      vertices.push_back(
          {{x, y, z}, {}, {40.5F + scale * x, 0.5F - scale * (z + 0.10F)}});
      if (base > 0U) {
        unsigned int const i = base + j, next = base + (j + 1) % sides;
        indices.insert(indices.end(),
                       {i - sides, next - sides, i, next - sides, next, i});
      }
    }
    base += sides;
  }
  for (unsigned int j = 1; j + 1 < sides; ++j) {
    auto const last = base - sides;
    indices.insert(indices.end(), {0U, j + 1, j, last, last + j, last + j + 1});
  }
  std::vector<QVector3D> normals(vertices.size());
  auto point = [&](unsigned int i) {
    auto const& p = vertices[i].position;
    return QVector3D(p[0], p[1], p[2]);
  };
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    auto const a = indices[i], b = indices[i + 1], c = indices[i + 2];
    auto const n = QVector3D::crossProduct(point(b) - point(a), point(c) - point(a));
    normals[a] += n;
    normals[b] += n;
    normals[c] += n;
  }
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    auto const n = normals[i].normalized();
    vertices[i].normal = {n.x(), n.y(), n.z()};
  }
  return std::make_unique<Render::GL::Mesh>(vertices, indices);
}

inline auto make_skeleton_skull(bool minimal) -> Creature::PrimitiveInstance {
  static const auto full = skull_mesh(false);
  static const auto coarse = skull_mesh(true);
  Creature::PrimitiveInstance p{};
  p.debug_name = minimal ? "skeleton_minimal_skull" : "skeleton_skull";
  p.shape = Creature::PrimitiveShape::Mesh;
  p.params.anchor_bone = bone(HumanoidBone::Head);
  p.params.half_extents = QVector3D(1.0F, 1.0F, 1.0F) * k_skull_scale;
  p.custom_mesh = minimal ? coarse.get() : full.get();
  set_bone_surface(p);
  p.lod_mask = minimal ? Creature::k_lod_minimal : Creature::k_lod_full;
  return p;
}

inline auto make_skeleton_jaw() -> Creature::PrimitiveInstance {
  static const auto jaw =
      Render::GL::make_garment_shell({{-1.235F, 0.27F, 0.214F, 0.685F},
                                      {-1.172F, 0.490F, 0.382F, 0.570F},
                                      {-1.035F, 0.628F, 0.438F, 0.552F},
                                      {-0.970F, 0.550F, 0.389F, 0.555F}},
                                     12,
                                     1,
                                     true);
  auto p = make_skeleton_skull(false);
  p.debug_name = "skeleton_jaw";
  p.custom_mesh = jaw.get();
  return p;
}

constexpr auto make_skull_span(const char* name,
                               QVector3D start,
                               QVector3D end,
                               float radius,
                               float tip) noexcept -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = name;
  p.shape = Creature::PrimitiveShape::TaperedCylinder;
  p.params.anchor_bone = bone(HumanoidBone::Head);
  p.params.tail_bone = bone(HumanoidBone::Head);
  p.params.head_offset = start * k_skull_scale;
  p.params.tail_offset = end * k_skull_scale;
  p.params.radius = radius * k_skull_scale;
  p.params.tail_radius = tip * k_skull_scale;
  set_bone_surface(p);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

inline auto make_skeleton_ramus(bool left) -> Creature::PrimitiveInstance {
  static const auto hinge =
      Render::GL::make_garment_shell({{-1.043F, 0.050F, 0.055F, 0.505F},
                                      {-1.003F, 0.104F, 0.262F, 0.335F},
                                      {-0.906F, 0.116F, 0.281F, 0.205F},
                                      {-0.557F, 0.099F, 0.171F, 0.048F},
                                      {-0.336F, 0.157F, 0.217F, 0.068F},
                                      {-0.206F, 0.094F, 0.114F, 0.076F}},
                                     8,
                                     1,
                                     true);
  auto p = make_skeleton_skull(false);
  p.debug_name = left ? "skeleton_ramus_l" : "skeleton_ramus_r";
  p.params.head_offset = QVector3D(left ? -0.504F : 0.504F, 0.0F, 0.0F) * k_skull_scale;
  p.custom_mesh = hinge.get();
  return p;
}

constexpr auto make_skeleton_face_cavity(const char* name,
                                         const QVector3D& offset,
                                         const QVector3D& radii) noexcept
    -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = name;
  p.shape = Creature::PrimitiveShape::OrientedSphere;
  p.params.anchor_bone = bone(HumanoidBone::Head);
  p.params.head_offset = offset * k_skull_scale;
  p.params.half_extents = radii * (0.5F * k_skull_scale);
  p.color_role = k_skeleton_cavity_role;
  p.color = QVector3D(0.014F, 0.010F, 0.014F);
  p.lod_mask = Creature::k_lod_full;
  return p;
}

constexpr auto make_skeleton_eye(bool left) noexcept -> Creature::PrimitiveInstance {
  return make_skeleton_face_cavity(left ? "skeleton_eye_socket_l"
                                        : "skeleton_eye_socket_r",
                                   {left ? -0.435F : 0.435F, -0.018F, 0.647F},
                                   {0.355F, 0.311F, 0.126F});
}

constexpr auto
make_skeleton_eye_ember(bool left) noexcept -> Creature::PrimitiveInstance {
  auto p = make_skeleton_eye(left);
  p.debug_name = left ? "skeleton_eye_ember_l" : "skeleton_eye_ember_r";
  p.params.head_offset += QVector3D(0.0F, 0.0F, 0.120F) * k_skull_scale;
  p.params.half_extents = QVector3D(0.055F, 0.049F, 0.040F) * k_skull_scale;
  p.color_role = k_skeleton_ember_role;
  p.color = QVector3D(1.0F, 0.22F, 0.035F);
  return p;
}

constexpr auto make_skeleton_tooth(int index) noexcept -> Creature::PrimitiveInstance {
  float const x = (static_cast<float>(index) - 3.5F) * 0.124F;
  float const z = 0.979F - 1.024F * x * x;
  bool const canine = index == 1 || index == 6;
  return make_skull_span(canine ? "skeleton_canine" : "skeleton_incisor",
                         {x, -0.681F, z - 0.040F},
                         {x, canine ? -0.992F : -0.908F, z},
                         0.067F,
                         canine ? 0.023F : 0.052F);
}

constexpr auto make_skeleton_mouth() noexcept -> Creature::PrimitiveInstance {
  return make_skeleton_face_cavity(
      "skeleton_mouth_cavity", {0.0F, -0.847F, 0.598F}, {0.497F, 0.195F, 0.326F});
}

inline auto
make_skeleton_parts(bool minimal) -> std::vector<Creature::PrimitiveInstance> {
  std::vector<Creature::PrimitiveInstance> parts{
      make_skeleton_spine(),
      make_skeleton_upper_spine(),
      make_skeleton_neck_base(),
      make_skeleton_collar(true),
      make_skeleton_collar(false),
      make_skeleton_sternum(),
      make_skeleton_rib(0, minimal),
      make_skeleton_rib(2, minimal),
      make_skeleton_rib(3, minimal),
      make_skeleton_sacrum(),
      make_skeleton_pelvis(true),
      make_skeleton_pelvis(false),
      make_skeleton_limb("skeleton_upper_arm_l",
                         HumanoidBone::UpperArmL,
                         HumanoidBone::ForearmL,
                         HP::UPPER_ARM_R * 0.62F),
      make_skeleton_limb("skeleton_upper_arm_r",
                         HumanoidBone::UpperArmR,
                         HumanoidBone::ForearmR,
                         HP::UPPER_ARM_R * 0.62F),
      make_skeleton_limb("skeleton_forearm_l",
                         HumanoidBone::ForearmL,
                         HumanoidBone::HandL,
                         HP::FORE_ARM_R * 0.58F),
      make_skeleton_limb("skeleton_forearm_r",
                         HumanoidBone::ForearmR,
                         HumanoidBone::HandR,
                         HP::FORE_ARM_R * 0.58F),
      make_skeleton_limb("skeleton_thigh_l",
                         HumanoidBone::HipL,
                         HumanoidBone::KneeL,
                         HP::UPPER_LEG_R * 0.56F),
      make_skeleton_limb("skeleton_thigh_r",
                         HumanoidBone::HipR,
                         HumanoidBone::KneeR,
                         HP::UPPER_LEG_R * 0.56F),
      make_skeleton_limb("skeleton_calf_l",
                         HumanoidBone::KneeL,
                         HumanoidBone::FootL,
                         HP::LOWER_LEG_R * 0.56F),
      make_skeleton_limb("skeleton_calf_r",
                         HumanoidBone::KneeR,
                         HumanoidBone::FootR,
                         HP::LOWER_LEG_R * 0.56F),
      make_skeleton_neck(),
      make_skeleton_skull(minimal),
      make_skeleton_jaw(),
      make_skeleton_ramus(true),
      make_skeleton_ramus(false),
      make_skeleton_eye(true),
      make_skeleton_eye(false),
      make_skeleton_mouth(),
      make_skeleton_eye_ember(true),
      make_skeleton_eye_ember(false),
  };
  if (minimal) {
    // Keep the eye lights and silhouette, using four-sided shafts and sockets.
    for (auto& p : parts) {
      p.lod_mask = Creature::k_lod_minimal;
      if (p.shape == Creature::PrimitiveShape::OrientedSphere) {
        p.custom_mesh = Render::GL::get_unit_sphere(4, 4);
      } else if (p.shape == Creature::PrimitiveShape::Cylinder) {
        p.custom_mesh = Render::GL::get_unit_cylinder(4);
      }
    }
    return parts;
  }
  parts.insert(
      parts.end(),
      {
          make_skeleton_rib(1),
          make_skeleton_rib(4),
          make_skeleton_joint(
              "skeleton_shoulder_l", HumanoidBone::ShoulderL, HP::UPPER_ARM_R * 0.68F),
          make_skeleton_joint(
              "skeleton_shoulder_r", HumanoidBone::ShoulderR, HP::UPPER_ARM_R * 0.68F),
          make_skeleton_joint(
              "skeleton_elbow_l", HumanoidBone::ForearmL, HP::FORE_ARM_R * 0.62F),
          make_skeleton_joint(
              "skeleton_elbow_r", HumanoidBone::ForearmR, HP::FORE_ARM_R * 0.62F),
          make_skeleton_hand(true),
          make_skeleton_hand(false),
          make_skeleton_joint(
              "skeleton_hip_l", HumanoidBone::HipL, HP::UPPER_LEG_R * 0.58F),
          make_skeleton_joint(
              "skeleton_hip_r", HumanoidBone::HipR, HP::UPPER_LEG_R * 0.58F),
          make_skeleton_joint(
              "skeleton_knee_l", HumanoidBone::KneeL, HP::LOWER_LEG_R * 0.56F),
          make_skeleton_joint(
              "skeleton_knee_r", HumanoidBone::KneeR, HP::LOWER_LEG_R * 0.56F),
          make_skeleton_foot(true),
          make_skeleton_foot(false),
          make_skeleton_face_cavity("skeleton_nasal_cavity",
                                    {0.0F, -0.477F, 0.983F},
                                    {0.138F, 0.168F, 0.090F}),
          make_skeleton_tooth(0),
          make_skeleton_tooth(1),
          make_skeleton_tooth(2),
          make_skeleton_tooth(3),
          make_skeleton_tooth(4),
          make_skeleton_tooth(5),
          make_skeleton_tooth(6),
          make_skeleton_tooth(7),
      });
  return parts;
}

} // namespace Render::Humanoid::humanoid_spec_detail
