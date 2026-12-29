#include "render/creature/humanoid/asset/humanoid_spec.h"

#include <QMatrix4x4>
#include <QQuaternion>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <mutex>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/gpu/rigged_mesh_cache.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/humanoid/asset/humanoid_body_primitives.h"
#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/creature/humanoid/asset/humanoid_hand_mesh.h"
#include "render/creature/humanoid/asset/humanoid_skeleton_primitives.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/body_frame_resolver.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"
#include "render/creature/spec.h"
#include "render/frame/submitter.h"
#include "render/geom/garment_shell.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"

namespace Render::Humanoid {

using namespace humanoid_spec_detail;

namespace {

void fill_humanoid_role_colors_impl(
    const Render::GL::HumanoidVariant& v,
    std::array<QVector3D, k_humanoid_role_count>& out) noexcept {
  out[Cloth - 1] = v.palette.cloth;
  out[Skin - 1] = v.palette.skin;
  out[Leather - 1] = v.palette.leather;
  out[LeatherDark - 1] = v.palette.leather_dark;
  out[Wood - 1] = v.palette.wood;
  out[Metal - 1] = v.palette.metal;
  out[ClothDark - 1] = v.palette.cloth * 0.48F + QVector3D(0.27F, 0.23F, 0.20F) * 0.36F;
  auto const& hair = v.facial_hair;
  QVector3D const grey(0.72F, 0.71F, 0.69F);
  out[Hair - 1] = (hair.color * (1.0F - hair.greyness)) + (grey * hair.greyness);
}

constexpr int k_smooth_limb_slices = 32;

auto smooth_limb_mesh(float tail_radius,
                      float head_slope,
                      float tail_slope,
                      bool cap_head,
                      bool cap_tail,
                      unsigned int slices) -> std::unique_ptr<Render::GL::Mesh> {
  constexpr unsigned int k_stacks = 4;
  unsigned int const row = slices + 1;
  std::vector<Render::GL::Vertex> vertices;
  std::vector<unsigned int> indices;
  vertices.reserve((k_stacks + 3) * row + 2);
  indices.reserve((k_stacks * 2 + 2) * slices * 3);

  float const a = 2.0F - 2.0F * tail_radius + head_slope + tail_slope;
  float const b = -3.0F + 3.0F * tail_radius - 2.0F * head_slope - tail_slope;
  for (unsigned int stack = 0; stack <= k_stacks; ++stack) {
    float const t = static_cast<float>(stack) / k_stacks;
    float const radius = ((a * t + b) * t + head_slope) * t + 1.0F;
    float const slope = (3.0F * a * t + 2.0F * b) * t + head_slope;
    for (unsigned int slice = 0; slice <= slices; ++slice) {
      float const u = static_cast<float>(slice) / slices;
      float const angle = slice == slices ? 0.0F : 2.0F * std::numbers::pi_v<float> * u;
      float const x = std::cos(angle);
      float const z = std::sin(angle);
      QVector3D const normal = QVector3D(x, -slope, z).normalized();
      vertices.push_back({{radius * x, t - 0.5F, radius * z},
                          {normal.x(), normal.y(), normal.z()},
                          {u, t}});
    }
  }
  for (unsigned int stack = 0; stack < k_stacks; ++stack) {
    for (unsigned int slice = 0; slice < slices; ++slice) {
      auto const a0 = stack * row + slice;
      indices.insert(indices.end(),
                     {a0, a0 + row, a0 + 1, a0 + 1, a0 + row, a0 + row + 1});
    }
  }

  auto append_cap = [&](bool tail) {
    auto const center = static_cast<unsigned int>(vertices.size());
    float const y = tail ? 0.5F : -0.5F;
    float const ny = tail ? 1.0F : -1.0F;
    vertices.push_back({{0.0F, y, 0.0F}, {0.0F, ny, 0.0F}, {0.5F, 0.5F}});
    for (unsigned int slice = 0; slice <= slices; ++slice) {
      auto const& side = vertices[(tail ? k_stacks * row : 0) + slice];
      vertices.push_back({side.position, {0.0F, ny, 0.0F}, side.tex_coord});
    }
    for (unsigned int slice = 0; slice < slices; ++slice) {
      auto const first = center + slice + 1;
      indices.insert(indices.end(),
                     {center, tail ? first + 1 : first, tail ? first : first + 1});
    }
  };
  if (cap_head) {
    append_cap(false);
  }
  if (cap_tail) {
    append_cap(true);
  }

  for (std::size_t i = 0; i < indices.size(); i += 3) {
    std::swap(indices[i + 1], indices[i + 2]);
  }
  return std::make_unique<Render::GL::Mesh>(vertices, indices);
}

auto make_tunic_body(unsigned int radial,
                     unsigned int subdivisions,
                     bool feminine = false) -> std::unique_ptr<Render::GL::Mesh> {
  float constexpr height = HP::NECK_BASE_Y - HP::WAIST_Y;
  // Continue the shoulder line out to the sleeve heads. The garment and
  // its belt use the same falloff from chest to pelvis during a bend.
  using Profile = std::initializer_list<Render::GL::GarmentSection>;
  Profile const dress{{-0.015F, 0.167F, 0.103F},
                      {0.105F, 0.132F, 0.084F},
                      {0.166F, 0.134F, 0.087F, 0.002F, 0.003F},
                      {0.272F, 0.145F, 0.097F, 0.007F, 0.005F},
                      {0.327F, 0.155F, 0.106F, 0.011F, 0.005F},
                      {0.388F, 0.162F, 0.098F, 0.007F, 0.004F},
                      {0.419F, 0.187F, 0.091F, 0.004F, 0.003F},
                      {0.442F, 0.193F, 0.084F, 0.003F, 0.002F},
                      {0.462F, 0.169F, 0.076F, 0.002F},
                      {0.482F, 0.105F, 0.064F},
                      {0.504F, 0.057F, 0.053F}};
  Profile const tunic{
      {-0.015F, 0.174F, 0.104F},
      {0.105F, 0.158F, 0.098F},
      {0.166F, 0.161F, 0.101F, 0.002F, 0.004F},
      {0.28F, 0.184F, 0.106F, 0.008F, 0.006F},
      {0.352F, 0.197F, 0.118F, 0.008F, 0.005F},
      {0.397F, 0.210F, 0.111F, 0.006F, 0.004F},
      {0.457F, 0.269F, 0.105F, 0.005F, 0.004F},
      {0.487F, 0.265F, 0.096F, 0.004F, 0.003F},
      {0.516F, 0.182F, 0.077F, 0.002F},
      {height - 0.007F, HP::NECK_RADIUS * 1.76F, HP::NECK_RADIUS * 1.58F}};
  auto shell = Render::GL::make_garment_shell(feminine ? dress : tunic,
                                              radial,
                                              subdivisions,
                                              true,
                                              8,
                                              Render::GL::GarmentDetail::Tunic);
  auto vertices = shell->get_vertices();
  auto const& bind = humanoid_bind_palette()[bone(HumanoidBone::Spine)];
  for (auto& vertex : vertices) {
    auto const& p = vertex.position;
    float const y = bind.mapVector({p[0], p[1], p[2]}).y();
    float const t =
        std::clamp((y - k_tunic_waist) / (k_tunic_chest - k_tunic_waist), 0.0F, 1.0F);
    float const chest = t * t * (3.0F - 2.0F * t);
    vertex.bone_indices = {bone(HumanoidBone::Pelvis), bone(HumanoidBone::Chest), 0, 0};
    vertex.bone_weights = {1.0F - chest, chest, 0.0F, 0.0F};
  }
  return std::make_unique<Render::GL::Mesh>(vertices, shell->get_indices());
}

auto make_shoe(unsigned int radial, bool left) -> std::unique_ptr<Render::GL::Mesh> {
  // The foot bone pivots at the ankle. Keep the sole flat between the
  // heel and toe contacts used by the gait, then draw the instep back.
  constexpr float sole = -HP::FOOT_Y_OFFSET_DEFAULT;
  auto shell = Render::GL::make_garment_shell({{sole,
                                                HP::SOLE_HALF_WIDTH,
                                                HP::SOLE_HALF_LENGTH,
                                                HP::SOLE_CENTER_Z},
                                               {sole + 0.013F, 0.058F, 0.114F, 0.0525F},
                                               {sole + 0.018F, 0.054F, 0.109F, 0.0525F},
                                               {0.016F, 0.052F, 0.102F, 0.047F},
                                               {0.035F, 0.048F, 0.072F, 0.019F},
                                               {0.060F, 0.046F, 0.053F, 0.004F},
                                               {0.077F, 0.047F, 0.049F, 0.0F}},
                                              radial,
                                              1,
                                              true,
                                              0,
                                              Render::GL::GarmentDetail::Shoe);
  // The foot is level in the bind pose, but the shin leans forward.
  // Fit the opening around that axis, and flex just the instep on toe-off.
  auto const foot = bone(left ? HumanoidBone::FootL : HumanoidBone::FootR);
  auto const shin = bone(left ? HumanoidBone::KneeL : HumanoidBone::KneeR);
  auto const bind = humanoid_bind_palette();
  auto const shin_axis = (bind[foot].inverted() * bind[shin]).mapVector({0, -1, 0});
  auto const tilt = QQuaternion::rotationTo({0, 1, 0}, shin_axis);
  auto vertices = shell->get_vertices();
  for (auto& vertex : vertices) {
    float const t = std::clamp((vertex.position[1] - 0.016F) / 0.044F, 0.0F, 1.0F);
    auto const rotation = QQuaternion::nlerp(QQuaternion{}, tilt, t);
    auto rotate = [&](auto& value) {
      auto const v = rotation.rotatedVector({value[0], value[1], value[2]});
      value = {v.x(), v.y(), v.z()};
    };
    rotate(vertex.position);
    rotate(vertex.normal);
    vertex.bone_indices = {
        static_cast<std::uint8_t>(foot), static_cast<std::uint8_t>(shin), 0, 0};
    vertex.bone_weights = {1.0F - t, t, 0.0F, 0.0F};
  }
  return std::make_unique<Render::GL::Mesh>(vertices, shell->get_indices());
}

template <unsigned int Radial>
void fit_shoes(std::span<Creature::PrimitiveInstance> parts) {
  static auto const left = make_shoe(Radial, true);
  static auto const right = make_shoe(Radial, false);
  for (auto& part : parts) {
    if (part.shape == Creature::PrimitiveShape::Mesh &&
        (part.params.anchor_bone == bone(HumanoidBone::FootL) ||
         part.params.anchor_bone == bone(HumanoidBone::FootR))) {
      part.custom_mesh = part.params.anchor_bone == bone(HumanoidBone::FootL)
                             ? left.get()
                             : right.get();
      part.mesh_skinning = Creature::MeshSkinning::Authored;
    }
  }
}

auto build_tunic_hem_mesh(bool feminine,
                          bool minimal) -> std::unique_ptr<Render::GL::Mesh> {
  // A single pleated panel from the cinched waist down to the knees.
  // The bind thighs slope forward, with the knees in front of the pelvis.
  auto shell = Render::GL::make_garment_shell(
      {
          {feminine ? -0.570F : -0.334F,
           feminine ? 0.312F : 0.277F,
           0.183F,
           feminine ? 0.146F : 0.098F,
           0.023F},
          {feminine ? -0.360F : -0.242F,
           feminine ? 0.284F : 0.264F,
           0.179F,
           feminine ? 0.105F : 0.069F,
           0.018F},
          {-0.132F,
           feminine ? 0.223F : 0.245F,
           feminine ? 0.156F : 0.170F,
           0.037F,
           0.012F},
          {-0.040F,
           feminine ? 0.202F : 0.227F,
           feminine ? 0.140F : 0.155F,
           0.009F,
           0.004F},
          {0.035F,
           feminine ? 0.170F : 0.187F,
           feminine ? 0.115F : 0.127F,
           0.0F,
           0.005F},
          {0.100F, feminine ? 0.134F : 0.160F, feminine ? 0.085F : 0.099F},
          {0.124F, feminine ? 0.131F : 0.157F, feminine ? 0.083F : 0.097F},
      },
      minimal ? 16U : 48U,
      minimal ? 1U : 3U,
      false,
      minimal ? 4U : 12U,
      Render::GL::GarmentDetail::Hem);
  auto vertices = shell->get_vertices();
  for (auto& vertex : vertices) {
    float const y = vertex.position[1];
    // Hold the waist in place. Blend the left and right sides across the
    // middle to let the fabric span a stride instead of splitting it.
    float const t = std::clamp((0.026F - y) / 0.103F, 0.0F, 1.0F);
    float const side = std::clamp(vertex.position[0] / 0.104F, -1.0F, 1.0F);
    float const right = 0.5F + 0.25F * side * (3.0F - side * side);
    float const legs = t * t * (3.0F - 2.0F * t) * (0.75F + 0.245F * side * side);
    vertex.bone_indices = {bone(HumanoidBone::Pelvis),
                           bone(HumanoidBone::HipL),
                           bone(HumanoidBone::HipR),
                           0};
    vertex.bone_weights = {1.0F - legs, legs * (1.0F - right), legs * right, 0.0F};
  }
  return std::make_unique<Render::GL::Mesh>(vertices, shell->get_indices());
}

void fit_tunic_hem(Creature::PrimitiveInstance& part, bool feminine = false) {
  static const auto full = build_tunic_hem_mesh(false, false);
  static const auto coarse = build_tunic_hem_mesh(false, true);
  static const auto full_dress = build_tunic_hem_mesh(true, false);
  static const auto coarse_dress = build_tunic_hem_mesh(true, true);
  bool const minimal = part.lod_mask == Creature::k_lod_minimal;
  part.shape = Creature::PrimitiveShape::Mesh;
  part.params.head_offset = QVector3D();
  part.params.half_extents = QVector3D(1.0F, 1.0F, 1.0F);
  part.custom_mesh = feminine ? (minimal ? coarse_dress.get() : full_dress.get())
                              : (minimal ? coarse.get() : full.get());
  part.color_role = Cloth;
  part.mesh_skinning = Creature::MeshSkinning::Authored;
}

auto face_primitive(Render::GL::Mesh* mesh,
                    bool minimal = false) -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = minimal ? "humanoid_minimal_face" : "humanoid_full_face";
  p.shape = Creature::PrimitiveShape::Mesh;
  p.params.anchor_bone = bone(HumanoidBone::Head);
  p.params.half_extents = QVector3D(1.0F, 1.0F, 1.0F);
  p.custom_mesh = mesh;
  p.mesh_skinning = Creature::MeshSkinning::Authored;
  p.color_role = Skin;
  p.lod_mask = minimal ? Creature::k_lod_minimal : Creature::k_lod_full;
  return p;
}

struct SmoothBodyParts {
  std::array<Creature::PrimitiveInstance, k_full_parts.size() + 1> parts{};
  std::vector<std::unique_ptr<Render::GL::Mesh>> meshes;

  SmoothBodyParts() {
    std::copy(k_full_parts.begin(), k_full_parts.end(), parts.begin());
    meshes.push_back(make_tunic_body(32, 3));
    parts.front().custom_mesh = meshes.back().get();
    fit_shoes<16>(parts);
    fit_humanoid_grips(parts, false);
    meshes.push_back(build_humanoid_face_mesh());
    parts.back() = face_primitive(meshes.back().get());
    struct HeadShellPart {
      std::string_view name;
      HumanoidHeadShell shell;
    };
    for (auto const& shell :
         {HeadShellPart{"humanoid_full_cranium", HumanoidHeadShell::Cranium},
          HeadShellPart{"humanoid_full_jaw", HumanoidHeadShell::Jaw}}) {
      for (auto& part : parts) {
        if (std::string_view(part.debug_name) == shell.name) {
          meshes.push_back(build_humanoid_head_shell_mesh(shell.shell));
          part.custom_mesh = meshes.back().get();
        }
      }
    }
    for (auto& part : parts) {
      if (part.params.anchor_bone == bone(HumanoidBone::Pelvis) &&
          std::string_view(part.debug_name) == "humanoid_full_pelvis_block") {
        fit_tunic_hem(part);
      }
    }
    for (auto& proximal : parts) {
      if (proximal.shape != Creature::PrimitiveShape::TaperedCylinder ||
          proximal.params.anchor_bone != proximal.params.tail_bone) {
        continue;
      }
      for (auto& distal : parts) {
        if (distal.shape != Creature::PrimitiveShape::TaperedCylinder ||
            distal.params.anchor_bone != proximal.params.anchor_bone ||
            distal.params.anchor_bone == distal.params.tail_bone) {
          continue;
        }
        auto const anchor = static_cast<HumanoidBone>(proximal.params.anchor_bone);
        float const length =
            anchor == HumanoidBone::UpperArmL || anchor == HumanoidBone::UpperArmR
                ? HP::UPPER_ARM_LEN
            : anchor == HumanoidBone::ForearmL || anchor == HumanoidBone::ForearmR
                ? HP::FORE_ARM_LEN
            : anchor == HumanoidBone::HipL || anchor == HumanoidBone::HipR
                ? HP::UPPER_LEG_LEN
                : HP::LOWER_LEG_LEN;
        float const first_length = proximal.params.tail_offset.y();
        float const second_length = length - first_length;
        float const first_slope =
            (proximal.params.tail_radius - proximal.params.radius) / first_length;
        float const second_slope =
            (distal.params.tail_radius - distal.params.radius) / second_length;

        float const join_slope =
            first_slope * second_slope > 0.0F
                ? 2.0F * first_slope * second_slope / (first_slope + second_slope)
                : 0.0F;
        auto const slices = static_cast<unsigned int>(
            Render::GL::bake_radial_segments(std::max({proximal.params.radius,
                                                       proximal.params.tail_radius,
                                                       distal.params.radius,
                                                       distal.params.tail_radius}),
                                             k_smooth_limb_slices));
        auto attach = [&](Creature::PrimitiveInstance& part,
                          float span,
                          float start_slope,
                          float end_slope,
                          bool first) {
          float const radius = part.params.radius;
          meshes.push_back(smooth_limb_mesh(part.params.tail_radius / radius,
                                            start_slope * span / radius,
                                            end_slope * span / radius,
                                            first,
                                            !first,
                                            slices));
          part.custom_mesh = meshes.back().get();
        };
        attach(proximal, first_length, first_slope, join_slope, true);
        attach(distal, second_length, join_slope, second_slope, false);
        break;
      }
    }
  }
};

auto smooth_minimal_parts() {
  std::array<Creature::PrimitiveInstance, k_minimal_parts.size() + 1> parts{};
  std::copy(k_minimal_parts.begin(), k_minimal_parts.end(), parts.begin());
  static const auto face = build_humanoid_face_mesh(HumanoidHeadStyle::Man, true);
  parts.back() = face_primitive(face.get(), true);
  static const auto tunic = make_tunic_body(12, 1);
  parts.front().custom_mesh = tunic.get();
  fit_shoes<8>(parts);
  static const auto head = build_humanoid_head_shell_mesh(HumanoidHeadShell::Minimal);

  constexpr int k_radial_segments = 12;
  constexpr int k_latitude_segments = 8;
  for (auto& part : parts) {
    if (std::string_view(part.debug_name) == "humanoid_full_pelvis_block") {
      fit_tunic_hem(part);
      continue;
    }
    switch (part.shape) {
    case Creature::PrimitiveShape::Sphere:
      // Fill the outside of the bend even when the limbs use one segment.
      part.custom_mesh = Render::GL::get_unit_sphere(5, 8);
      break;
    case Creature::PrimitiveShape::OrientedSphere:
      part.custom_mesh =
          std::string_view(part.debug_name) == "humanoid_full_cranium"
              ? head.get()
              : Render::GL::get_unit_sphere(k_latitude_segments, k_radial_segments);
      break;
    case Creature::PrimitiveShape::Cylinder:
    case Creature::PrimitiveShape::OrientedCylinder:
      part.custom_mesh = Render::GL::get_unit_cylinder(k_radial_segments);
      break;
    case Creature::PrimitiveShape::TaperedCylinder:
      part.custom_mesh = Render::GL::get_unit_tapered_cylinder(
          1.0F, part.params.tail_radius / part.params.radius, k_radial_segments);
      break;
    default:
      break;
    }
  }
  return parts;
}

} // namespace

void apply_skeleton_proportion_pose(Render::GL::HumanoidPose& io_pose) noexcept {
  QVector3D const cervical_axis = io_pose.head_pos - io_pose.neck_base;

  io_pose.head_pos = io_pose.neck_base + cervical_axis * 0.70F;
}

auto humanoid_creature_spec() noexcept -> const Creature::CreatureSpec& {
  static const SmoothBodyParts full;
  static const auto minimal = smooth_minimal_parts();
  static const Creature::CreatureSpec spec = [] {
    Creature::CreatureSpec s;
    s.species_name = "humanoid";
    s.topology = humanoid_topology();
    s.lod_minimal = Creature::PartGraph{
        std::span<const Creature::PrimitiveInstance>(minimal),
    };
    s.lod_full = Creature::PartGraph{
        std::span<const Creature::PrimitiveInstance>(full.parts),
    };

    return s;
  }();
  return spec;
}

namespace {

struct BodyVariantSpec {
  std::string species_name;
  std::unique_ptr<Render::GL::Mesh> full_beard;
  std::unique_ptr<Render::GL::Mesh> minimal_beard;
  std::vector<std::unique_ptr<Render::GL::Mesh>> owned_meshes;
  std::vector<Creature::PrimitiveInstance> full_parts;
  std::vector<Creature::PrimitiveInstance> minimal_parts;
  Creature::CreatureSpec spec;
};

auto beard_primitive(Render::GL::Mesh* mesh,
                     std::uint8_t lod_mask) -> Creature::PrimitiveInstance {
  Creature::PrimitiveInstance p{};
  p.debug_name = "humanoid_beard";
  p.shape = Creature::PrimitiveShape::Mesh;
  p.params.anchor_bone = bone(HumanoidBone::Head);
  p.params.half_extents = QVector3D(k_beard_head_silhouette_radius,
                                    k_beard_head_silhouette_radius,
                                    k_beard_head_silhouette_radius);
  p.custom_mesh = mesh;
  p.mesh_skinning = Creature::MeshSkinning::Authored;
  p.color_role = Hair;
  p.lod_mask = lod_mask;
  return p;
}

auto build_body_variant_spec(HumanoidBodyVariant variant)
    -> std::unique_ptr<BodyVariantSpec> {
  auto out = std::make_unique<BodyVariantSpec>();
  auto const& base = humanoid_creature_spec();
  out->species_name =
      std::string(base.species_name) + std::string(body_variant_name_suffix(variant));
  out->full_beard = build_humanoid_beard_mesh(variant, Creature::CreatureLOD::Full);
  out->minimal_beard =
      build_humanoid_beard_mesh(variant, Creature::CreatureLOD::Minimal);
  out->full_parts.assign(base.lod_full.primitives.begin(),
                         base.lod_full.primitives.end());
  out->minimal_parts.assign(base.lod_minimal.primitives.begin(),
                            base.lod_minimal.primitives.end());
  if (variant == HumanoidBodyVariant::BalearicSlinger) {
    for (auto* parts : {&out->full_parts, &out->minimal_parts}) {
      for (auto& part : *parts) {
        if (part.params.anchor_bone == bone(HumanoidBone::Head)) {
          part.params.head_offset *= k_slinger_head_scale;
          part.params.half_extents *= k_slinger_head_scale;
        }
        // Sleeveless island tunic: bare, lean shoulders and upper arms
        // instead of the line infantry's padded cloth sleeves.
        std::string_view const name(part.debug_name);
        bool const shoulder = name.find("deltoid") != std::string_view::npos;
        if (shoulder || name.find("upper_arm") != std::string_view::npos) {
          part.color_role = Skin;
        }
        if (shoulder) {
          part.params.half_extents *= k_slinger_shoulder_scale;
        }
      }
    }
  }
  if (variant == HumanoidBodyVariant::Woman) {
    out->owned_meshes.push_back(make_tunic_body(32, 3, true));
    auto* const full_tunic = out->owned_meshes.back().get();
    out->owned_meshes.push_back(make_tunic_body(12, 1, true));
    auto* const minimal_tunic = out->owned_meshes.back().get();
    out->owned_meshes.push_back(build_humanoid_face_mesh(HumanoidHeadStyle::Woman));
    auto* const woman_face = out->owned_meshes.back().get();
    out->owned_meshes.push_back(
        build_humanoid_face_mesh(HumanoidHeadStyle::Woman, true));
    auto* const woman_minimal_face = out->owned_meshes.back().get();
    out->owned_meshes.push_back(build_humanoid_head_shell_mesh(
        HumanoidHeadShell::Cranium, HumanoidHeadStyle::Woman));
    auto* const woman_cranium = out->owned_meshes.back().get();
    out->owned_meshes.push_back(build_humanoid_head_shell_mesh(
        HumanoidHeadShell::Jaw, HumanoidHeadStyle::Woman));
    auto* const woman_jaw = out->owned_meshes.back().get();
    out->owned_meshes.push_back(build_humanoid_head_shell_mesh(
        HumanoidHeadShell::Minimal, HumanoidHeadStyle::Woman));
    auto* const woman_minimal_head = out->owned_meshes.back().get();

    // Keep the shared animation and hand targets. Each sleeve starts at
    // the inset shoulder and blends onto the existing arm at the elbow.
    constexpr float cap_scale = 0.76F;
    constexpr float sleeve_top = HP::UPPER_ARM_R * 1.28F * cap_scale;
    constexpr float sleeve_end = HP::UPPER_ARM_R * 0.90F * 0.83F;
    // Two end rings keep the sleeve straight as the arm lifts. The woven
    // cuff shares its UVs so it cannot lift off the cloth in a wide gesture.
    static const auto sleeve = [] {
      constexpr float end = sleeve_end / sleeve_top;
      auto const tube =
          Render::GL::make_garment_shell({{-0.5F, 1.0F, 1.0F}, {0.5F, end, end}},
                                         18,
                                         1,
                                         true,
                                         0,
                                         Render::GL::GarmentDetail::Hem);
      auto vertices = tube->get_vertices();
      for (auto& vertex : vertices) {
        vertex.tex_coord[1] = 1.0F - vertex.tex_coord[1];
      }
      return std::make_unique<Render::GL::Mesh>(vertices, tube->get_indices());
    }();
    auto shoulder_offset = [](bool left) {
      return QVector3D(left ? 0.061F : -0.061F, -0.035F, 0.0F);
    };
    auto apply_woman_parts = [&](std::vector<Creature::PrimitiveInstance>& parts,
                                 bool minimal) {
      std::erase_if(parts, [](auto const& part) {
        return part.debug_name == "humanoid_full_upper_arm_l_bot" ||
               part.debug_name == "humanoid_full_upper_arm_r_bot" ||
               part.debug_name.starts_with("humanoid_sleeve_trim_");
      });
      for (auto& part : parts) {
        std::string_view const name(part.debug_name);
        if (name == "humanoid_full_chest") {
          part.custom_mesh = minimal ? minimal_tunic : full_tunic;
        } else if (name == "humanoid_full_pelvis_block") {
          fit_tunic_hem(part, true);
        } else if (name == "humanoid_full_neck") {
          auto const wn = make_woman_neck();
          part.params = wn.params;
          if (minimal) {
            part.custom_mesh = Render::GL::get_unit_tapered_cylinder(
                1.0F, part.params.tail_radius / part.params.radius, 12);
          }
        } else if (name == "humanoid_full_cranium") {
          part.params = make_woman_cranium().params;
          part.custom_mesh = minimal ? woman_minimal_head : woman_cranium;
        } else if (name == "humanoid_full_jaw") {
          part.params = make_woman_jaw().params;
          part.custom_mesh = woman_jaw;
        } else if (name == "humanoid_full_ear_l") {
          part.params = make_woman_ear(true).params;
        } else if (name == "humanoid_full_ear_r") {
          part.params = make_woman_ear(false).params;
        } else if (name == "humanoid_full_face") {
          part.custom_mesh = woman_face;
        } else if (name == "humanoid_minimal_face") {
          part.custom_mesh = woman_minimal_face;
        } else if (name.find("deltoid") != std::string_view::npos) {
          part.params.head_offset =
              shoulder_offset(part.params.anchor_bone == bone(HumanoidBone::ShoulderL));
          part.params.half_extents *= cap_scale;
        } else if (name.find("upper_arm") != std::string_view::npos) {
          bool const left = part.params.anchor_bone == bone(HumanoidBone::UpperArmL);
          part.params.tail_bone = part.params.anchor_bone;
          part.params.anchor_bone =
              bone(left ? HumanoidBone::ShoulderL : HumanoidBone::ShoulderR);
          part.params.head_offset = shoulder_offset(left);
          part.params.tail_offset = QVector3D(0.0F, HP::UPPER_ARM_LEN, 0.0F);
          part.params.radius = sleeve_top;
          part.params.tail_radius = sleeve_end;
          part.span_skinning = Creature::SpanSkinning::LinearBlend;
          part.custom_mesh = sleeve.get();
        } else if (name.find("forearm") != std::string_view::npos ||
                   name.find("elbow") != std::string_view::npos ||
                   name.find("wrist_wrap") != std::string_view::npos) {
          part.params.radius *= 0.83F;
          part.params.tail_radius *= 0.83F;
        } else if (name.find("hand") != std::string_view::npos) {
          part.params.half_extents *= 0.84F;
        } else if (name.find("thigh") != std::string_view::npos) {
          part.params.radius *= 0.88F;
          part.params.tail_radius *= 0.88F;
        } else if (name.find("knee") != std::string_view::npos ||
                   name.find("calf") != std::string_view::npos ||
                   name.find("ankle") != std::string_view::npos) {
          part.params.radius *= 0.86F;
          part.params.tail_radius *= 0.86F;
        }
        if (part.params.anchor_bone == bone(HumanoidBone::Head)) {
          part.params.head_offset =
              part.params.head_offset * k_woman_head_scale + k_woman_head_offset;
          part.params.half_extents *= k_woman_head_scale;
        }
        if (minimal && part.shape == Creature::PrimitiveShape::TaperedCylinder &&
            part.params.radius > 0.0F && part.params.tail_radius > 0.0F) {
          part.custom_mesh = Render::GL::get_unit_tapered_cylinder(
              1.0F, part.params.tail_radius / part.params.radius, 12);
        }
      }
    };
    apply_woman_parts(out->full_parts, false);
    apply_woman_parts(out->minimal_parts, true);
  }
  if (out->full_beard != nullptr) {
    out->full_parts.push_back(
        beard_primitive(out->full_beard.get(), Creature::k_lod_full));
  }
  if (out->minimal_beard != nullptr) {
    out->minimal_parts.push_back(
        beard_primitive(out->minimal_beard.get(), Creature::k_lod_minimal));
  }
  out->spec = base;
  out->spec.species_name = out->species_name;
  out->spec.body_variant = static_cast<std::uint8_t>(variant);
  out->spec.lod_full = Creature::PartGraph{std::span<const Creature::PrimitiveInstance>(
      out->full_parts.data(), out->full_parts.size())};
  out->spec.lod_minimal =
      Creature::PartGraph{std::span<const Creature::PrimitiveInstance>(
          out->minimal_parts.data(), out->minimal_parts.size())};
  return out;
}

} // namespace

auto humanoid_creature_spec_for_body_variant(std::uint8_t body_variant) noexcept
    -> const Creature::CreatureSpec* {
  if (body_variant == 0U || body_variant >= k_humanoid_body_variant_count) {
    return &humanoid_creature_spec();
  }
  static const auto variants = [] {
    std::array<std::unique_ptr<BodyVariantSpec>, k_humanoid_body_variant_count> built{};
    for (std::size_t i = 1; i < built.size(); ++i) {
      built[i] = build_body_variant_spec(static_cast<HumanoidBodyVariant>(i));
    }
    return built;
  }();
  return &variants[body_variant]->spec;
}

auto skeleton_humanoid_creature_spec() noexcept -> const Creature::CreatureSpec& {
  static const auto minimal_parts = make_skeleton_parts(true);
  static const auto full_parts = [] {
    auto parts = make_skeleton_parts(false);
    fit_humanoid_grips(parts, true);
    return parts;
  }();
  static const Creature::CreatureSpec spec = [] {
    Creature::CreatureSpec s;
    s.species_name = "skeleton_humanoid";
    s.topology = humanoid_topology();
    s.lod_minimal = Creature::PartGraph{
        std::span<const Creature::PrimitiveInstance>(minimal_parts),
    };
    s.lod_full = Creature::PartGraph{
        std::span<const Creature::PrimitiveInstance>(full_parts),
    };
    return s;
  }();
  return spec;
}

} // namespace Render::Humanoid

namespace Render::Humanoid {

namespace {

auto build_humanoid_bind_palette() -> std::array<QMatrix4x4, k_bone_count> {
  Render::GL::VariationParams variation{};
  variation.height_scale = 1.0F;
  variation.bulk_scale = 1.0F;
  variation.stance_width = 1.0F;
  variation.arm_swing_amp = 1.0F;
  variation.walk_speed_mult = 1.0F;
  variation.posture_slump = 0.0F;
  variation.shoulder_tilt = 0.0F;

  Render::GL::HumanoidPose pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      0, 0.0F, false, variation, pose);

  std::array<QMatrix4x4, k_bone_count> palette{};
  BonePalette tmp{};
  evaluate_skeleton(pose, QVector3D(1.0F, 0.0F, 0.0F), tmp);
  for (std::size_t i = 0; i < k_bone_count; ++i) {
    palette[i] = tmp[i];
  }
  return palette;
}

} // namespace

auto humanoid_bind_palette() noexcept -> std::span<const QMatrix4x4> {
  static const std::array<QMatrix4x4, k_bone_count> palette =
      build_humanoid_bind_palette();
  return {palette.data(), palette.size()};
}

auto humanoid_bind_body_frames() noexcept -> const Render::GL::BodyFrames& {
  static const Render::GL::BodyFrames frames = []() -> Render::GL::BodyFrames {
    Render::GL::VariationParams variation{};
    variation.height_scale = 1.0F;
    variation.bulk_scale = 1.0F;
    variation.stance_width = 1.0F;
    variation.arm_swing_amp = 1.0F;
    variation.walk_speed_mult = 1.0F;
    variation.posture_slump = 0.0F;
    variation.shoulder_tilt = 0.0F;

    Render::GL::HumanoidPose pose{};
    Render::GL::HumanoidRendererBase::compute_locomotion_pose(
        0, 0.0F, false, variation, pose);

    HumanoidBodyMetrics metrics{};
    compute_humanoid_body_metrics(pose, QVector3D(1.0F, 1.0F, 1.0F), 1.0F, metrics);
    compute_humanoid_head_frame(pose, metrics);
    compute_humanoid_body_frames(pose, metrics);
    return pose.body_frames;
  }();
  return frames;
}

void fill_humanoid_role_colors(
    const Render::GL::HumanoidVariant& variant,
    std::array<QVector3D, k_humanoid_role_count>& out_roles) noexcept {
  fill_humanoid_role_colors_impl(variant, out_roles);
}

} // namespace Render::Humanoid
