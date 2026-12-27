#include "render/creature/gpu/rigged_mesh_bake.h"

#include <QDebug>
#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

#include "render/creature/part_graph.h"
#include "render/creature/pipeline/species_contract.h"
#include "render/creature/primitive_geometry.h"
#include "render/creature/skeleton.h"
#include "render/frame/render_archetype.h"
#include "render/geom/mesh.h"
#include "render/geom/parts.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"
#include "render/profiling/asset_counters.h"

namespace Render::Creature {

namespace {

template <typename Vector>
void reserve_for_append(Vector& values, std::size_t appended) {
  std::size_t const needed = values.size() + appended;
  if (needed > values.capacity()) {
    values.reserve(std::max(needed, values.capacity() * 2U));
  }
}

using Render::GL::Mesh;
using Render::GL::RiggedVertex;
using Render::GL::Vertex;

struct VertexBoneBlend {
  std::array<std::uint8_t, 4> indices{0, 0, 0, 0};
  std::array<float, 4> weights{1.0F, 0.0F, 0.0F, 0.0F};
};

struct LegChain {
  std::uint8_t shoulder{};
  std::uint8_t knee{};
  std::uint8_t foot{};
  QVector3D shoulder_pos;
  QVector3D knee_pos;
  QVector3D foot_pos;
};

auto is_two_bone_blend(PrimitiveShape shape) -> bool {
  switch (shape) {
  case PrimitiveShape::Cylinder:
  case PrimitiveShape::Capsule:
  case PrimitiveShape::OrientedCylinder:
  case PrimitiveShape::TaperedCylinder:
  case PrimitiveShape::BoneSpanMesh:
    return true;
  default:
    return false;
  }
}

auto bone_origin(std::span<const BoneWorldMatrix> bind_pose,
                 BoneIndex bone) -> QVector3D {
  if (bone == k_invalid_bone || bone >= bind_pose.size()) {
    return QVector3D{};
  }
  return bind_pose[bone].column(3).toVector3D();
}

auto make_single_blend(std::uint8_t bone) -> VertexBoneBlend {
  VertexBoneBlend blend;
  blend.indices = {bone, 0, 0, 0};
  blend.weights = {1.0F, 0.0F, 0.0F, 0.0F};
  return blend;
}

auto make_two_bone_blend(std::uint8_t a, std::uint8_t b, float t) -> VertexBoneBlend {
  t = std::clamp(t, 0.0F, 1.0F);
  VertexBoneBlend blend;
  blend.indices = {a, b, 0, 0};
  blend.weights = {1.0F - t, t, 0.0F, 0.0F};
  return blend;
}

auto projection_factor(const QVector3D& point,
                       const QVector3D& start,
                       const QVector3D& end) -> float {
  QVector3D const axis = end - start;
  float const denom = QVector3D::dotProduct(axis, axis);
  if (denom <= 1.0e-6F) {
    return 0.0F;
  }
  return std::clamp(QVector3D::dotProduct(point - start, axis) / denom, 0.0F, 1.0F);
}

auto point_to_segment_distance_sq(const QVector3D& point,
                                  const QVector3D& start,
                                  const QVector3D& end) -> float {
  float const t = projection_factor(point, start, end);
  QVector3D const closest = start + (end - start) * t;
  return (point - closest).lengthSquared();
}

auto select_leg_chain(const QVector3D& pos,
                      std::span<const LegChain> legs) -> const LegChain* {
  const LegChain* best = nullptr;
  float best_score = 1.0e9F;
  for (auto const& leg : legs) {
    float const dx = pos.x() - leg.foot_pos.x();
    float const dz = pos.z() - leg.shoulder_pos.z();
    float const dy = pos.y() - leg.shoulder_pos.y();
    float const x_limit =
        std::max(std::abs(leg.shoulder_pos.x()), std::abs(leg.foot_pos.x())) * 0.80F +
        0.12F;
    float const z_limit =
        std::abs(leg.shoulder_pos.z() - leg.foot_pos.z()) * 0.90F + 0.26F;
    if (std::abs(dx) > x_limit || std::abs(dz) > z_limit ||
        pos.y() > leg.shoulder_pos.y() + 0.12F) {
      continue;
    }
    float const score = dx * dx + dz * dz + dy * dy * 0.15F;
    if (score < best_score) {
      best_score = score;
      best = &leg;
    }
  }
  return best;
}

auto select_horse_leg_chain(const QVector3D& pos,
                            std::span<const LegChain> legs) -> const LegChain* {
  const LegChain* best = nullptr;
  float best_score = 1.0e9F;
  for (auto const& leg : legs) {
    if (pos.y() > leg.shoulder_pos.y() - 0.03F) {
      continue;
    }

    float const lateral_gate = std::abs(leg.shoulder_pos.x()) * 0.55F;
    if (std::abs(pos.x()) < lateral_gate) {
      continue;
    }

    float const dz = pos.z() - leg.shoulder_pos.z();
    float const z_limit =
        std::abs(leg.shoulder_pos.z() - leg.foot_pos.z()) * 0.60F + 0.10F;
    if (std::abs(dz) > z_limit) {
      continue;
    }

    float const upper_dist_sq =
        point_to_segment_distance_sq(pos, leg.shoulder_pos, leg.knee_pos);
    float const lower_dist_sq =
        point_to_segment_distance_sq(pos, leg.knee_pos, leg.foot_pos);
    float const leg_len = (leg.foot_pos - leg.shoulder_pos).length();
    float const dist_limit = leg_len * 0.14F + 0.03F;
    float const dist_limit_sq = dist_limit * dist_limit;
    float const score = std::min(upper_dist_sq, lower_dist_sq);
    if (score > dist_limit_sq) {
      continue;
    }

    if (score < best_score) {
      best_score = score;
      best = &leg;
    }
  }
  return best;
}

auto blend_leg_chain(const QVector3D& pos, const LegChain& leg) -> VertexBoneBlend {
  if (pos.y() >= leg.knee_pos.y()) {
    float const t = projection_factor(pos, leg.shoulder_pos, leg.knee_pos);
    return make_two_bone_blend(leg.shoulder, leg.knee, t);
  }
  float const t = projection_factor(pos, leg.knee_pos, leg.foot_pos);
  return make_two_bone_blend(leg.knee, leg.foot, t);
}

auto whole_mesh_bones(Pipeline::CreatureKind kind) noexcept
    -> const Pipeline::WholeMeshBones* {
  const Pipeline::SpeciesContract* contract = Pipeline::species_contract(kind);
  return contract != nullptr ? contract->whole_mesh_bones : nullptr;
}

auto horse_whole_mesh_blend(const QVector3D& pos,
                            std::span<const BoneWorldMatrix> bind_pose,
                            const Pipeline::WholeMeshBones& b) -> VertexBoneBlend {
  auto const root = b.root;
  QVector3D const root_pos = bone_origin(bind_pose, static_cast<BoneIndex>(b.root));
  QVector3D const neck_pos = bone_origin(bind_pose, static_cast<BoneIndex>(b.neck));
  QVector3D const head_pos = bone_origin(bind_pose, static_cast<BoneIndex>(b.head));

  std::array<LegChain, 4> const legs{{
      {b.legs[0].shoulder,
       b.legs[0].knee,
       b.legs[0].foot,
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[0].shoulder)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[0].knee)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[0].foot))},
      {b.legs[1].shoulder,
       b.legs[1].knee,
       b.legs[1].foot,
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[1].shoulder)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[1].knee)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[1].foot))},
      {b.legs[2].shoulder,
       b.legs[2].knee,
       b.legs[2].foot,
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[2].shoulder)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[2].knee)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[2].foot))},
      {b.legs[3].shoulder,
       b.legs[3].knee,
       b.legs[3].foot,
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[3].shoulder)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[3].knee)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[3].foot))},
  }};
  if (auto const* leg = select_horse_leg_chain(pos, legs); leg != nullptr) {
    return blend_leg_chain(pos, *leg);
  }

  float const neck_start = root_pos.z() + (neck_pos.z() - root_pos.z()) * 0.28F;
  if (pos.z() > neck_start) {
    if (pos.z() < neck_pos.z()) {
      float const t = projection_factor(pos, root_pos, neck_pos);
      return make_two_bone_blend(root, b.neck, t);
    }
    float const t = projection_factor(pos, neck_pos, head_pos);
    return make_two_bone_blend(b.neck, b.head, t);
  }

  return make_single_blend(root);
}

auto elephant_whole_mesh_blend(const QVector3D& pos,
                               std::span<const BoneWorldMatrix> bind_pose,
                               const Pipeline::WholeMeshBones& b) -> VertexBoneBlend {
  auto const root = b.root;
  auto const head = b.head;
  auto const trunk_tip = b.trunk_tip;
  QVector3D const root_pos = bone_origin(bind_pose, static_cast<BoneIndex>(b.root));
  QVector3D const head_pos = bone_origin(bind_pose, static_cast<BoneIndex>(b.head));
  QVector3D const trunk_pos =
      bone_origin(bind_pose, static_cast<BoneIndex>(b.trunk_tip));

  std::array<LegChain, 4> const legs{{
      {b.legs[0].shoulder,
       b.legs[0].knee,
       b.legs[0].foot,
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[0].shoulder)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[0].knee)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[0].foot))},
      {b.legs[1].shoulder,
       b.legs[1].knee,
       b.legs[1].foot,
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[1].shoulder)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[1].knee)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[1].foot))},
      {b.legs[2].shoulder,
       b.legs[2].knee,
       b.legs[2].foot,
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[2].shoulder)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[2].knee)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[2].foot))},
      {b.legs[3].shoulder,
       b.legs[3].knee,
       b.legs[3].foot,
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[3].shoulder)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[3].knee)),
       bone_origin(bind_pose, static_cast<BoneIndex>(b.legs[3].foot))},
  }};
  if (auto const* leg = select_leg_chain(pos, legs); leg != nullptr) {
    return blend_leg_chain(pos, *leg);
  }

  float const head_start = root_pos.z() + (head_pos.z() - root_pos.z()) * 0.45F;
  if (pos.z() > head_start) {
    float const trunk_axis_dist_sq =
        point_to_segment_distance_sq(pos, head_pos, trunk_pos);
    float const trunk_gate_radius = 0.03F + (trunk_pos - head_pos).length() * 0.12F;
    if (pos.y() < head_pos.y() - 0.08F && pos.z() > head_pos.z() + 0.02F &&
        trunk_axis_dist_sq <= trunk_gate_radius * trunk_gate_radius) {
      float const t = projection_factor(pos, head_pos, trunk_pos);
      float const tip_weight = t * t;
      return make_two_bone_blend(head, trunk_tip, tip_weight);
    }
    float const t = projection_factor(pos, root_pos, head_pos);
    return make_two_bone_blend(root, head, t);
  }

  return make_single_blend(root);
}

auto resolve_mesh_blend(const PrimitiveInstance& prim,
                        const QVector3D& world_pos,
                        std::span<const BoneWorldMatrix> bind_pose) -> VertexBoneBlend {
  switch (prim.mesh_skinning) {
  case MeshSkinning::HorseWhole:
    if (const auto* bones = whole_mesh_bones(Pipeline::CreatureKind::Horse)) {
      return horse_whole_mesh_blend(world_pos, bind_pose, *bones);
    }
    break;
  case MeshSkinning::ElephantWhole:
    if (const auto* bones = whole_mesh_bones(Pipeline::CreatureKind::Elephant)) {
      return elephant_whole_mesh_blend(world_pos, bind_pose, *bones);
    }
    break;
  case MeshSkinning::Rigid:
  default:
    break;
  }
  return make_single_blend(static_cast<std::uint8_t>(prim.params.anchor_bone));
}

auto transform_normal(const QMatrix3x3& m, const QVector3D& n) -> QVector3D {
  QVector3D const mapped(m(0, 0) * n.x() + m(0, 1) * n.y() + m(0, 2) * n.z(),
                         m(1, 0) * n.x() + m(1, 1) * n.y() + m(1, 2) * n.z(),
                         m(2, 0) * n.x() + m(2, 1) * n.y() + m(2, 2) * n.z());
  float const len_sq =
      mapped.x() * mapped.x() + mapped.y() * mapped.y() + mapped.z() * mapped.z();
  if (len_sq <= 1e-20F) {
    return QVector3D{0.0F, 1.0F, 0.0F};
  }
  float const inv_len = 1.0F / std::sqrt(len_sq);
  return QVector3D{mapped.x() * inv_len, mapped.y() * inv_len, mapped.z() * inv_len};
}

struct EnclosingSolid {
  QMatrix4x4 to_unit;
  Render::GL::UnitSolid solid;
  std::uint8_t bone{0};
};

constexpr float k_enclosure_margin = 0.999F;

void add_enclosing_solid(const Mesh& mesh,
                         const QMatrix4x4& model,
                         std::uint8_t bone,
                         std::vector<EnclosingSolid>& solids) {
  Render::GL::UnitSolid const solid = Render::GL::unit_solid_of(&mesh);
  if (solid.kind == Render::GL::UnitSolidKind::None) {
    return;
  }
  bool invertible = false;
  QMatrix4x4 const to_unit = model.inverted(&invertible);
  if (invertible) {
    solids.push_back({.to_unit = to_unit, .solid = solid, .bone = bone});
  }
}

auto encloses(const EnclosingSolid& s, const std::array<float, 3>& position) -> bool {
  QVector3D const q = s.to_unit.map(QVector3D(position[0], position[1], position[2]));
  float const limit = s.solid.inradius * k_enclosure_margin;
  if (s.solid.kind == Render::GL::UnitSolidKind::Ball) {
    return q.lengthSquared() < limit * limit;
  }
  return (q.x() * q.x()) + (q.z() * q.z()) < limit * limit &&
         std::abs(q.y()) < 0.5F * k_enclosure_margin;
}

auto rigid_bone(const RiggedVertex& v) -> int {
  return v.bone_weights[0] >= k_enclosure_margin ? v.bone_indices[0] : -1;
}

void drop_enclosed_triangles(BakedRiggedMeshCpu& out,
                             const std::vector<EnclosingSolid>& solids) {
  if (solids.empty()) {
    return;
  }
  std::vector<std::uint32_t> kept;
  kept.reserve(out.indices.size());
  for (std::size_t i = 0; i + 2 < out.indices.size(); i += 3) {
    auto const& a = out.vertices[out.indices[i]];
    auto const& b = out.vertices[out.indices[i + 1]];
    auto const& c = out.vertices[out.indices[i + 2]];
    int const bone = rigid_bone(a);
    bool const rigid = bone >= 0 && rigid_bone(b) == bone && rigid_bone(c) == bone;
    bool const hidden =
        rigid &&
        std::any_of(solids.begin(), solids.end(), [&](const EnclosingSolid& s) {
          return s.bone == bone && encloses(s, a.position_bone_local) &&
                 encloses(s, b.position_bone_local) &&
                 encloses(s, c.position_bone_local);
        });
    if (!hidden) {
      kept.insert(kept.end(), {out.indices[i], out.indices[i + 1], out.indices[i + 2]});
    }
  }
  if (kept.size() == out.indices.size()) {
    return;
  }
  std::vector<std::uint32_t> remap(out.vertices.size(), 0U);
  for (std::uint32_t const index : kept) {
    remap[index] = 1U;
  }
  std::vector<RiggedVertex> vertices;
  vertices.reserve(out.vertices.size());
  for (std::size_t i = 0; i < out.vertices.size(); ++i) {
    if (remap[i] != 0U) {
      remap[i] = static_cast<std::uint32_t>(vertices.size());
      vertices.push_back(out.vertices[i]);
    }
  }
  for (std::uint32_t& index : kept) {
    index = remap[index];
  }
  out.vertices = std::move(vertices);
  out.indices = std::move(kept);
}

void append_primitive_vertices(const PrimitiveInstance& prim,
                               const Mesh& unit_mesh,
                               const QMatrix4x4& unit_model,
                               std::span<const BoneWorldMatrix> bind_pose,
                               BakedRiggedMeshCpu& out,
                               std::vector<EnclosingSolid>& solids) {

  auto const normal_matrix = unit_model.normalMatrix();
  auto const& src_verts = unit_mesh.get_vertices();
  auto const& src_idx = unit_mesh.get_indices();
  if (src_verts.empty() || src_idx.empty()) {
    return;
  }

  auto const base_vertex = static_cast<std::uint32_t>(out.vertices.size());
  auto const anchor = static_cast<std::uint8_t>(prim.params.anchor_bone);
  bool const span = is_two_bone_blend(prim.shape);
  bool const two_bone = span && prim.span_skinning == SpanSkinning::LinearBlend;
  if (!span && prim.shape != PrimitiveShape::Mesh && prim.alpha >= 1.0F) {
    add_enclosing_solid(unit_mesh, unit_model, anchor, solids);
  }
  auto const tail =
      two_bone ? static_cast<std::uint8_t>(prim.params.tail_bone) : anchor;

  reserve_for_append(out.vertices, src_verts.size());
  for (Vertex const& v : src_verts) {
    QVector3D const local_pos{v.position[0], v.position[1], v.position[2]};
    QVector3D const local_norm{v.normal[0], v.normal[1], v.normal[2]};
    QVector3D const world_pos = unit_model.map(local_pos);
    QVector3D const world_norm = transform_normal(normal_matrix, local_norm);

    RiggedVertex rv;
    rv.position_bone_local = {world_pos.x(), world_pos.y(), world_pos.z()};
    rv.normal_bone_local = {world_norm.x(), world_norm.y(), world_norm.z()};
    rv.tex_coord = v.tex_coord;
    rv.color_role = prim.color_role;
    if (prim.shape == PrimitiveShape::Mesh && v.color_role != 0U) {
      rv.color_role = v.color_role;
    }

    if (two_bone) {
      float t = v.position[1] + 0.5F;
      t = std::clamp(t, 0.0F, 1.0F);
      rv.bone_indices = {anchor, tail, 0, 0};
      rv.bone_weights = {1.0F - t, t, 0.0F, 0.0F};
    } else if (prim.shape == PrimitiveShape::Mesh &&
               prim.mesh_skinning == MeshSkinning::Authored) {
      rv.bone_indices = v.bone_indices;
      rv.bone_weights = v.bone_weights;
    } else if (prim.shape == PrimitiveShape::Mesh &&
               prim.mesh_skinning != MeshSkinning::Rigid) {
      VertexBoneBlend const blend = resolve_mesh_blend(prim, world_pos, bind_pose);
      rv.bone_indices = blend.indices;
      rv.bone_weights = blend.weights;
    } else {
      rv.bone_indices = {anchor, 0, 0, 0};
      rv.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
    }

    out.vertices.push_back(rv);
  }

  reserve_for_append(out.indices, src_idx.size());
  for (unsigned int const idx : src_idx) {
    out.indices.push_back(base_vertex + static_cast<std::uint32_t>(idx));
  }
}

constexpr float k_minimal_detail_cutoff = 0.02F;

auto draw_world_extent(const std::vector<Render::GL::Vertex>& vertices,
                       const QMatrix4x4& model) noexcept -> float {
  QVector3D lo(std::numeric_limits<float>::max(),
               std::numeric_limits<float>::max(),
               std::numeric_limits<float>::max());
  QVector3D hi = -lo;
  for (Render::GL::Vertex const& v : vertices) {
    lo.setX(std::min(lo.x(), v.position[0]));
    lo.setY(std::min(lo.y(), v.position[1]));
    lo.setZ(std::min(lo.z(), v.position[2]));
    hi.setX(std::max(hi.x(), v.position[0]));
    hi.setY(std::max(hi.y(), v.position[1]));
    hi.setZ(std::max(hi.z(), v.position[2]));
  }
  QVector3D world_lo = lo;
  QVector3D world_hi = hi;
  bool first = true;
  for (int corner = 0; corner < 8; ++corner) {
    const QVector3D local((corner & 1) != 0 ? hi.x() : lo.x(),
                          (corner & 2) != 0 ? hi.y() : lo.y(),
                          (corner & 4) != 0 ? hi.z() : lo.z());
    const QVector3D world = model.map(local);
    if (first) {
      world_lo = world;
      world_hi = world;
      first = false;
      continue;
    }
    world_lo.setX(std::min(world_lo.x(), world.x()));
    world_lo.setY(std::min(world_lo.y(), world.y()));
    world_lo.setZ(std::min(world_lo.z(), world.z()));
    world_hi.setX(std::max(world_hi.x(), world.x()));
    world_hi.setY(std::max(world_hi.y(), world.y()));
    world_hi.setZ(std::max(world_hi.z(), world.z()));
  }
  const QVector3D span = world_hi - world_lo;
  return std::max({span.x(), span.y(), span.z()});
}

void apply_drape_blend(const AttachmentDrapeBlend& drape,
                       std::uint8_t socket_bone,
                       const QVector3D& bind_pos,
                       Render::GL::RiggedVertex& rv) {
  float const span = drape.top_y - drape.bottom_y;
  if (span <= 1e-5F) {
    return;
  }
  float t = std::clamp((drape.top_y - bind_pos.y()) / span, 0.0F, 1.0F);
  t = t * t * (3.0F - 2.0F * t);
  if (t <= 0.0F) {
    return;
  }
  float const half = std::max(1e-4F, drape.leg_crossfade_half_width);
  float const lateral = std::clamp(bind_pos.x() / half, -1.0F, 1.0F);
  float const leg_share = std::clamp(
      drape.leg_share + drape.leg_share_at_side * lateral * lateral, 0.0F, 1.0F);

  float side = 0.5F + 0.5F * lateral;
  side = side * side * (3.0F - 2.0F * side);
  float const to_legs = t * leg_share;
  rv.bone_indices = {socket_bone,
                     static_cast<std::uint8_t>(drape.pelvis_bone & 0xFFU),
                     static_cast<std::uint8_t>(drape.leg_l_bone & 0xFFU),
                     static_cast<std::uint8_t>(drape.leg_r_bone & 0xFFU)};
  rv.bone_weights = {1.0F - t, t - to_legs, to_legs * (1.0F - side), to_legs * side};
}

void append_static_attachment(const StaticAttachmentSpec& spec,
                              CreatureLOD lod,
                              BakedRiggedMeshCpu& out,
                              std::vector<EnclosingSolid>& solids) {
  if (spec.archetype == nullptr) {
    return;
  }

  const bool coarse = lod == CreatureLOD::Minimal;
  constexpr auto minimal =
      static_cast<std::size_t>(Render::GL::RenderArchetypeLod::Minimal);
  auto const& lods = spec.archetype->lods;
  // Custom sculpts (hair, draped fabric) can provide an inexpensive silhouette.
  // Standard equipment still gets the reduced unit meshes below.
  auto const& slice =
      coarse && !lods[minimal].draws.empty() ? lods[minimal] : lods.front();

  for (const Render::GL::RenderArchetypeDraw& draw : slice.draws) {
    QMatrix4x4 scale_mat;
    if (spec.uniform_scale != 1.0F) {
      scale_mat.scale(spec.uniform_scale);
    }
    const QMatrix4x4 attach_model = spec.local_offset * scale_mat * draw.local_model;

    Mesh* src = coarse ? Render::GL::coarse_unit_mesh_for(draw.mesh) : draw.mesh;
    if (src == nullptr) {
      continue;
    }
    src = Render::GL::bake_tessellated_mesh(src, attach_model);
    auto const& src_verts = src->get_vertices();
    auto const& src_idx = src->get_indices();
    if (src_verts.empty() || src_idx.empty()) {
      continue;
    }

    if (coarse &&
        draw_world_extent(src_verts, attach_model) < k_minimal_detail_cutoff) {
      continue;
    }

    std::uint8_t role = 0;
    if (draw.palette_slot != Render::GL::k_render_archetype_fixed_color_slot) {
      const auto slot = static_cast<std::size_t>(draw.palette_slot);
      if (slot < spec.palette_role_remap.size()) {
        role = spec.palette_role_remap[slot];
      }
    } else {
      role = spec.override_color_role;
    }

    auto const base_vertex = static_cast<std::uint32_t>(out.vertices.size());
    auto const bone = static_cast<std::uint8_t>(spec.socket_bone_index & 0xFFU);
    auto const normal_matrix = attach_model.normalMatrix();
    if (!spec.drape.enabled && !spec.span_end_bone &&
        spec.bow.part == BowAttachment::Part::None && draw.alpha >= 1.0F) {
      add_enclosing_solid(*src, attach_model, bone, solids);
    }

    reserve_for_append(out.vertices, src_verts.size());
    for (Render::GL::Vertex const& v : src_verts) {
      QVector3D const local_pos{v.position[0], v.position[1], v.position[2]};
      QVector3D const local_norm{v.normal[0], v.normal[1], v.normal[2]};
      QVector3D const baked_pos = attach_model.map(local_pos);
      QVector3D const baked_norm = transform_normal(normal_matrix, local_norm);

      RiggedVertex rv;
      rv.position_bone_local = {baked_pos.x(), baked_pos.y(), baked_pos.z()};
      rv.normal_bone_local = {baked_norm.x(), baked_norm.y(), baked_norm.z()};
      rv.tex_coord = v.tex_coord;
      rv.color_role = role;
      rv.bone_indices = {bone, 0, 0, 0};
      rv.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
      if (spec.bow.part != BowAttachment::Part::None) {
        // The skinning shader flexes a bow in the grip's bind frame. Limb
        // ends and string tips share a weight. Only the middle ring moves
        // with the arrow (see bow_position in creature_data.glsl).
        auto const& bow = spec.bow;
        float const height = draw.local_model.map(local_pos).y();
        float t = std::clamp(height / std::max(bow.half_height, 0.001F), -1.0F, 1.0F);
        if (bow.part == BowAttachment::Part::String) {
          t = std::abs(t) < 0.5F ? 2.0F : std::copysign(1.0F, t);
        } else if (bow.part == BowAttachment::Part::Arrow) {
          t = 3.0F;
        }
        rv.tex_coord = {-20.0F - bow.brace, t};
      } else if (spec.drape.enabled) {
        apply_drape_blend(spec.drape, bone, baked_pos, rv);
      } else if (spec.span_end_bone) {
        float const t = std::clamp(v.tex_coord[1], 0.0F, 1.0F);
        rv.bone_indices[1] = static_cast<std::uint8_t>(*spec.span_end_bone);
        rv.bone_weights = {1.0F - t, t, 0.0F, 0.0F};
      }
      out.vertices.push_back(rv);
    }

    reserve_for_append(out.indices, src_idx.size());
    for (unsigned int const idx : src_idx) {
      out.indices.push_back(base_vertex + static_cast<std::uint32_t>(idx));
    }
  }
}

} // namespace

auto bake_rigged_mesh_cpu(const BakeInput& in) -> BakedRiggedMeshCpu {
  Render::Profiling::count_asset(Render::Profiling::AssetCounter::RiggedMeshBake);
  BakedRiggedMeshCpu out;
  std::vector<EnclosingSolid> solids;
  if (in.graph != nullptr) {
    for (PrimitiveInstance const& prim : in.graph->primitives) {
      if (prim.shape == PrimitiveShape::None) {
        continue;
      }
      Mesh* unit_mesh = Render::Creature::primitive_unit_mesh(prim, in.lod);
      if (unit_mesh == nullptr) {
        continue;
      }
      BoneIndex const anchor = prim.params.anchor_bone;
      BoneIndex const tail = prim.params.tail_bone;
      if (anchor == k_invalid_bone || anchor >= in.bind_pose.size()) {
        continue;
      }
      bool const needs_tail = primitive_needs_tail(prim.shape);
      if (needs_tail && (tail == k_invalid_bone || tail >= in.bind_pose.size())) {
        continue;
      }
      QMatrix4x4 const& anchor_m = in.bind_pose[anchor];
      QMatrix4x4 const& tail_m = (tail != k_invalid_bone && tail < in.bind_pose.size())
                                     ? in.bind_pose[tail]
                                     : anchor_m;
      QMatrix4x4 unit_model;
      if (!primitive_unit_model(prim, anchor_m, tail_m, unit_model)) {
        continue;
      }
      append_primitive_vertices(
          prim,
          *Render::GL::bake_tessellated_mesh(unit_mesh, unit_model),
          unit_model,
          in.bind_pose,
          out,
          solids);
    }
  }

  for (StaticAttachmentSpec const& spec : in.attachments) {
    if (!in.bind_pose.empty() &&
        (spec.socket_bone_index >= in.bind_pose.size() ||
         (spec.span_end_bone && *spec.span_end_bone >= in.bind_pose.size()))) {
      continue;
    }
    append_static_attachment(spec, in.lod, out, solids);
  }

  drop_enclosed_triangles(out, solids);
  return out;
}

auto bake_rigged_mesh(const BakeInput& in) -> std::unique_ptr<Render::GL::RiggedMesh> {
  BakedRiggedMeshCpu cpu = bake_rigged_mesh_cpu(in);
  return std::make_unique<Render::GL::RiggedMesh>(std::move(cpu.vertices),
                                                  std::move(cpu.indices));
}

} // namespace Render::Creature
