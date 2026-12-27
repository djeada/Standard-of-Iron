#include "render/creature/elephant/elephant_manifest.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "render/creature/elephant/elephant_source_asset.h"
#include "render/creature/elephant/elephant_spec.h"
#include "render/creature/elephant/loop_subdivision.h"

namespace Render::Elephant {

namespace {

// The source shares its dark material between the tail tuft and two
// nearly edge-on eye discs. Turn the discs slightly toward the front and
// give them a rounded surface and a local coordinate for the catchlight.
void shape_eyes(Render::Creature::Quadruped::CustomMeshNode& mesh,
                const QMatrix4x4& frame) {
  const auto inverse = frame.inverted();
  for (auto& vertex : mesh.vertices) {
    auto const& p = vertex.position;
    auto const point = frame.map(QVector3D(p[0], p[1], p[2]));
    if (point.z() <= 0.0F) {
      continue;
    }
    float const side = point.x() < 0.0F ? -1.0F : 1.0F;
    // The exported head is centred 9.5 mm to the right of the origin.
    const QVector3D centre{0.0095F + side * 0.2513F, 1.2131F, 0.6314F};
    auto const delta = point - centre;
    float const u = (side * delta.x() * 0.676F - delta.z() * 0.737F) / 0.0251F;
    float const v = delta.y() / 0.0302F;
    const QVector3D outward{side * 0.51F, 0.0F, 0.86F};
    const QVector3D tangent{side * 0.86F, 0.0F, -0.51F};
    auto const bulge = 0.010F * std::max(0.0F, 1.0F - u * u - v * v);
    auto const eye = centre + QVector3D(-side * 0.011F, 0.004F + 0.035F * v, 0.009F) +
                     tangent * (0.041F * u) + bulge * outward;
    auto const local = inverse.map(eye);
    auto const normal =
        inverse
            .mapVector(outward + 0.52F * u * tangent + QVector3D(0.0F, 0.55F * v, 0.0F))
            .normalized();
    vertex.position = {local.x(), local.y(), local.z()};
    vertex.normal = {normal.x(), normal.y(), normal.z()};
    vertex.tex_coord = {-8.0F + u, v};
  }
}

void shape_tusks(Render::Creature::Quadruped::CustomMeshNode& mesh,
                 const QMatrix4x4& frame,
                 int levels) {
  const auto inverse = frame.inverted();
  for (auto& vertex : mesh.vertices) {
    auto const& p = vertex.position;
    auto point = frame.map(QVector3D(p[0], p[1], p[2]));
    if (point.z() <= 1.0F) {
      continue;
    }
    // The last ring lies almost flat along the tusk in the export. Turn it
    // across the shaft and taper it inside the optional metal cap.
    float const across = (point.z() - 1.12F) / 0.055F;
    point.setX(0.0095F + (point.x() - 0.0095F) * 0.955F);
    point.setY(0.852F + 0.012F * across);
    point.setZ(1.20F - 0.012F * across);
    auto const local = inverse.map(point);
    vertex.position = {local.x(), local.y(), local.z()};
  }
  Render::CreatureMesh::loop_refine_skinned_mesh(
      mesh.vertices,
      mesh.indices,
      {.levels = std::min(levels, 1),
       .volume_keep = 0.24F,
       .bone_count = static_cast<int>(k_elephant_source_bone_count)});
  // Bend the refined shaft so the intermediate ring follows the curve.
  // Transform the normals by the inverse transpose of the bend.
  for (auto& vertex : mesh.vertices) {
    auto const& p = vertex.position;
    auto point = frame.map(QVector3D(p[0], p[1], p[2]));
    float const dz = point.z() - 1.04F;
    if (dz <= 0.0F) {
      continue;
    }
    auto const& n = vertex.normal;
    auto normal = frame.mapVector(QVector3D(n[0], n[1], n[2]));
    constexpr float bend = 1.30F;
    point.setY(point.y() + bend * dz * dz);
    normal.setZ(normal.z() - 2.0F * bend * dz * normal.y());
    auto const local = inverse.map(point);
    normal = inverse.mapVector(normal).normalized();
    vertex.position = {local.x(), local.y(), local.z()};
    vertex.normal = {normal.x(), normal.y(), normal.z()};
  }
}

auto refine_mesh_nodes(int levels)
    -> std::vector<Render::Creature::Quadruped::MeshNode> {
  auto const source = elephant_source_mesh_nodes();
  auto const bind = elephant_source_bind_palette();
  std::vector<Render::Creature::Quadruped::MeshNode> out(source.begin(), source.end());
  for (auto& node : out) {
    auto* mesh = std::get_if<Render::Creature::Quadruped::CustomMeshNode>(&node.data);
    if (mesh == nullptr) {
      continue;
    }
    if (node.debug_name == "elephant.production.eyes") {
      shape_eyes(*mesh, bind[node.anchor_bone]);
      continue;
    }
    if (node.debug_name == "elephant.production.tusks") {
      shape_tusks(*mesh, bind[node.anchor_bone], levels);
      continue;
    }
    if (node.debug_name != "elephant.production.skin") {
      continue;
    }
    Render::CreatureMesh::loop_refine_skinned_mesh(
        mesh->vertices,
        mesh->indices,
        {.levels = levels,
         .volume_keep = k_elephant_full_volume_keep,
         .bone_count = static_cast<int>(k_elephant_source_bone_count),
         .sole_band = k_elephant_full_sole_band,
         .height_plane = bind[node.anchor_bone].row(1)});
  }
  return out;
}

auto refined_full_mesh_nodes() noexcept
    -> std::span<const Render::Creature::Quadruped::MeshNode> {
  static const auto nodes = refine_mesh_nodes(k_elephant_full_subdivision_levels);
  return nodes;
}

auto smoothed_minimal_mesh_nodes() noexcept
    -> std::span<const Render::Creature::Quadruped::MeshNode> {
  static const auto nodes = refine_mesh_nodes(0);
  return nodes;
}

} // namespace

auto elephant_runtime_manifest() noexcept
    -> const Render::Creature::CreatureRuntimeManifest& {
  static const Render::Creature::CreatureRuntimeManifest manifest = [] {
    Render::Creature::CreatureRuntimeManifest m;
    m.species_name = "elephant";
    m.species_id = Render::Creature::Bpat::k_species_elephant;
    m.bpat_file_name = "elephant.bpat";
    m.topology = &elephant_topology();
    m.lod_full.primitive_name = "elephant.full.body";
    m.lod_full.anchor_bone =
        static_cast<Render::Creature::BoneIndex>(ElephantBone::Root);
    m.lod_full.mesh_skinning = Render::Creature::MeshSkinning::Authored;
    m.lod_full.color_role = k_elephant_role_skin;
    m.lod_full.material_id = k_elephant_material_id;
    m.lod_full.lod_mask = Render::Creature::k_lod_full;
    m.lod_full.mesh_nodes = refined_full_mesh_nodes();
    m.lod_minimal.primitive_name = "elephant.minimal.whole";
    m.lod_minimal.anchor_bone =
        static_cast<Render::Creature::BoneIndex>(ElephantBone::Root);
    m.lod_minimal.mesh_skinning = Render::Creature::MeshSkinning::Authored;
    m.lod_minimal.color_role = k_elephant_role_skin;
    m.lod_minimal.material_id = k_elephant_material_id;
    m.lod_minimal.lod_mask = Render::Creature::k_lod_minimal;
    m.lod_minimal.mesh_nodes = smoothed_minimal_mesh_nodes();
    m.bind_palette = &elephant_bind_palette;
    m.creature_spec = &elephant_creature_spec;
    return m;
  }();
  return manifest;
}

} // namespace Render::Elephant
