#include "render/entity/building_archetype_desc.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <type_traits>
#include <utility>

#include "render/entity/building_blocks.h"
#include "render/entity/building_decay.h"
#include "render/frame/material_classification.h"
#include "render/geom/primitives.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

using BuildingStateMaskInt = std::underlying_type_t<BuildingStateMask>;

auto state_mask_for(BuildingState state) -> BuildingStateMask {
  switch (state) {
  case BuildingState::Normal:
    return BuildingStateMask::Normal;
  case BuildingState::Damaged:
    return BuildingStateMask::Damaged;
  case BuildingState::Destroyed:
    return BuildingStateMask::Destroyed;
  }
  return BuildingStateMask::Normal;
}

auto state_index(BuildingState state) -> std::size_t {
  switch (state) {
  case BuildingState::Normal:
    return 0U;
  case BuildingState::Damaged:
    return 1U;
  case BuildingState::Destroyed:
    return 2U;
  }
  return 0U;
}

auto supports_state(BuildingStateMask mask, BuildingState state) -> bool {
  return (mask & state_mask_for(state)) != BuildingStateMask::None;
}

auto tapered_box_mesh(const BuildingTaper& taper) -> Mesh* {
  constexpr float k_steps = 64.0F;
  const std::array<float, 4> wanted{
      taper.bottom_x, taper.bottom_z, taper.top_x, taper.top_z};
  std::array<float, 4> reach{};
  std::uint64_t variant = 0;
  for (std::size_t i = 0; i < wanted.size(); ++i) {
    const float level = std::round(std::clamp(wanted[i], 0.0F, 1.0F) * k_steps);
    reach[i] = level / k_steps;
    variant = variant * 65U + static_cast<std::uint64_t>(level);
  }
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("building/tapered_box", variant), [reach] {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        const auto corner = [&](float sx, float sy, float sz) {
          const bool top = sy > 0.0F;
          return QVector3D(sx * reach[top ? 2 : 0], sy, sz * reach[top ? 3 : 1]);
        };
        // Where a face has closed into a ridge or a point, its coincident
        // corners are dropped.
        const auto face = [&](std::initializer_list<QVector3D> points) {
          std::vector<QVector3D> polygon;
          for (const QVector3D& point : points) {
            const bool repeated =
                std::any_of(polygon.begin(), polygon.end(), [&](const QVector3D& seen) {
                  return (seen - point).lengthSquared() < 1.0e-10F;
                });
            if (!repeated) {
              polygon.push_back(point);
            }
          }
          if (polygon.size() < 3) {
            return;
          }
          QVector3D normal =
              QVector3D::crossProduct(polygon[1] - polygon[0], polygon[2] - polygon[0])
                  .normalized();
          if (normal.lengthSquared() < 0.5F) {
            return;
          }
          QVector3D center;
          for (const QVector3D& point : polygon) {
            center += point;
          }
          if (QVector3D::dotProduct(normal, center) < 0.0F) {
            std::reverse(polygon.begin(), polygon.end());
            normal = -normal;
          }
          const auto base = static_cast<unsigned int>(vertices.size());
          for (const QVector3D& point : polygon) {
            vertices.push_back(
                {{point.x(), point.y(), point.z()},
                 {normal.x(), normal.y(), normal.z()},
                 {(point.x() + 1.0F) * 0.5F, (point.z() + 1.0F) * 0.5F}});
          }
          for (unsigned int i = 1; i + 1 < polygon.size(); ++i) {
            indices.insert(indices.end(), {base, base + i, base + i + 1});
          }
        };
        face({corner(-1, 1, -1), corner(-1, 1, 1), corner(1, 1, 1), corner(1, 1, -1)});
        face({corner(-1, -1, -1),
              corner(1, -1, -1),
              corner(1, -1, 1),
              corner(-1, -1, 1)});
        face({corner(-1, -1, 1), corner(1, -1, 1), corner(1, 1, 1), corner(-1, 1, 1)});
        face({corner(1, -1, -1),
              corner(-1, -1, -1),
              corner(-1, 1, -1),
              corner(1, 1, -1)});
        face({corner(1, -1, 1), corner(1, -1, -1), corner(1, 1, -1), corner(1, 1, 1)});
        face({corner(-1, -1, -1),
              corner(-1, -1, 1),
              corner(-1, 1, 1),
              corner(-1, 1, -1)});
        return std::make_unique<Mesh>(vertices, indices);
      });
}

auto building_material(const BuildingPartDesc& part) -> int {
  if (part.material_id != 0) {
    return part.material_id;
  }
  if (part.palette_slot != k_render_archetype_fixed_color_slot) {

    return 0;
  }

  return Render::classify_material_id(part.color) == Render::k_material_wood
             ? k_building_material_wood
             : k_building_material_stone;
}

auto turned_box_model(const BuildingPartDesc& part) -> QMatrix4x4 {
  QMatrix4x4 model;
  model.translate(part.point_a);
  model.rotate(part.euler_deg.z(), 0.0F, 0.0F, 1.0F);
  model.rotate(part.euler_deg.y(), 0.0F, 1.0F, 0.0F);
  model.rotate(part.euler_deg.x(), 1.0F, 0.0F, 0.0F);
  model.scale(part.point_b);
  return model;
}

auto is_block(const BuildingPartDesc& part) -> bool {
  return part.kind == BuildingPartKind::Box ||
         part.kind == BuildingPartKind::PaletteBox ||
         part.kind == BuildingPartKind::RotatedBox ||
         part.kind == BuildingPartKind::PaletteRotatedBox;
}

auto block_of(const BuildingPartDesc& part) -> BuildingBlock {
  BuildingBlock block{.center = part.point_a, .axes = {}, .half = part.point_b};
  const QMatrix4x4 model = turned_box_model(part);
  for (int axis = 0; axis < 3; ++axis) {
    block.axes[axis] = model.column(axis).toVector3D().normalized();
  }
  return block;
}

void add_part_to_builder(RenderArchetypeBuilder& builder,
                         const BuildingPartDesc& part,
                         const QVector3D& color,
                         Mesh* box) {
  const auto mesh = [&](Mesh* geometry, const QMatrix4x4& model) {
    if (part.palette_slot == k_render_archetype_fixed_color_slot) {
      builder.add_mesh(geometry,
                       model,
                       color,
                       part.texture,
                       part.alpha,
                       part.material_id,
                       part.material);
    } else {
      builder.add_palette_mesh(geometry,
                               model,
                               part.palette_slot,
                               part.texture,
                               part.alpha,
                               part.material_id,
                               part.material);
    }
  };
  switch (part.kind) {
  case BuildingPartKind::Box:
  case BuildingPartKind::PaletteBox:
    mesh(box, box_local_model(part.point_a, part.point_b));
    break;
  case BuildingPartKind::RotatedBox:
  case BuildingPartKind::PaletteRotatedBox:
    mesh(box, turned_box_model(part));
    break;
  case BuildingPartKind::TaperedBox:
    mesh(tapered_box_mesh(part.taper), turned_box_model(part));
    break;
  case BuildingPartKind::AxialMesh:
    mesh(part.mesh_source(),
         cylinder_local_model(part.point_a, part.point_b, part.radius));
    break;
  case BuildingPartKind::Cylinder:
    builder.add_cylinder(part.point_a,
                         part.point_b,
                         part.radius,
                         color,
                         part.texture,
                         part.alpha,
                         part.material_id,
                         part.material);
    break;
  case BuildingPartKind::Cone:
    builder.add_cone(part.point_a,
                     part.point_b,
                     part.radius,
                     color,
                     part.texture,
                     part.alpha,
                     part.material_id,
                     part.material);
    break;
  case BuildingPartKind::PaletteCylinder:
    builder.add_palette_cylinder(part.point_a,
                                 part.point_b,
                                 part.radius,
                                 part.palette_slot,
                                 part.texture,
                                 part.alpha,
                                 part.material_id,
                                 part.material);
    break;
  }
}

struct StandingPart {
  const BuildingPartDesc* part;
  int seed;
  BlockJoints joints;
};

// The parts of a building that are there in this state, and where its blocks touch one
// another. From afar they are plain boxes.
auto standing_parts(const BuildingArchetypeDesc& desc,
                    BuildingState state,
                    bool distant) -> std::vector<StandingPart> {
  std::vector<StandingPart> standing;
  std::vector<BuildingBlock> blocks;
  std::vector<std::size_t> block_at;
  int seed = 0;
  for (const auto& part : desc.parts()) {
    ++seed;
    if (!supports_state(part.states, state) ||
        (distant && !keep_distant_building_part(part))) {
      continue;
    }
    if (!distant && is_block(part)) {
      blocks.push_back(block_of(part));
      block_at.push_back(standing.size());
    }
    standing.push_back({.part = &part, .seed = seed});
  }
  const std::vector<BlockJoints> joints = joints_of(blocks);
  for (std::size_t i = 0; i < blocks.size(); ++i) {
    standing[block_at[i]].joints = joints[i];
  }
  return standing;
}

} // namespace

auto operator|(BuildingStateMask lhs, BuildingStateMask rhs) -> BuildingStateMask {
  return static_cast<BuildingStateMask>(static_cast<BuildingStateMaskInt>(lhs) |
                                        static_cast<BuildingStateMaskInt>(rhs));
}

auto operator&(BuildingStateMask lhs, BuildingStateMask rhs) -> BuildingStateMask {
  return static_cast<BuildingStateMask>(static_cast<BuildingStateMaskInt>(lhs) &
                                        static_cast<BuildingStateMaskInt>(rhs));
}

BuildingArchetypeDesc::BuildingArchetypeDesc(std::string name)
    : m_name(std::move(name)) {
}

void BuildingArchetypeDesc::set_label(std::string label) {
  m_label = std::move(label);
}

auto BuildingArchetypeDesc::make_part(BuildingPartKind kind,
                                       const QVector3D& a,
                                       const QVector3D& b,
                                       BuildingStateMask states,
                                       std::source_location origin) const
    -> BuildingPartDesc {
  BuildingPartDesc part;
  part.kind = kind;
  part.name = m_label;
  part.material_id = m_material;
  part.origin = origin;
  part.point_a = a;
  part.point_b = b;
  part.states = states;
  return part;
}

void BuildingArchetypeDesc::add_box(const QVector3D& center,
                                    const QVector3D& scale,
                                    const QVector3D& color,
                                    BuildingStateMask states,
                                    std::source_location origin) {
  auto part = make_part(BuildingPartKind::Box, center, scale, states, origin);
  part.color = color;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_palette_box(const QVector3D& center,
                                            const QVector3D& scale,
                                            std::uint8_t palette_slot,
                                            BuildingStateMask states,
                                            std::source_location origin) {
  auto part = make_part(BuildingPartKind::PaletteBox, center, scale, states, origin);
  part.palette_slot = palette_slot;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_palette_rotated_box(const QVector3D& center,
                                                    const QVector3D& scale,
                                                    const QVector3D& euler_deg,
                                                    std::uint8_t palette_slot,
                                                    BuildingStateMask states,
                                                    std::source_location origin) {
  auto part =
      make_part(BuildingPartKind::PaletteRotatedBox, center, scale, states, origin);
  part.euler_deg = euler_deg;
  part.palette_slot = palette_slot;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_rotated_box(const QVector3D& center,
                                            const QVector3D& scale,
                                            const QVector3D& euler_deg,
                                            const QVector3D& color,
                                            BuildingStateMask states,
                                            std::source_location origin) {
  auto part = make_part(BuildingPartKind::RotatedBox, center, scale, states, origin);
  part.euler_deg = euler_deg;
  part.color = color;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_tapered_box(const QVector3D& center,
                                            const QVector3D& scale,
                                            const BuildingTaper& taper,
                                            const QVector3D& color,
                                            BuildingStateMask states,
                                            const QVector3D& euler_deg,
                                            std::source_location origin) {
  auto part = make_part(BuildingPartKind::TaperedBox, center, scale, states, origin);
  part.euler_deg = euler_deg;
  part.taper = taper;
  part.color = color;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_palette_tapered_box(const QVector3D& center,
                                                    const QVector3D& scale,
                                                    const BuildingTaper& taper,
                                                    std::uint8_t palette_slot,
                                                    BuildingStateMask states,
                                                    std::source_location origin) {
  auto part = make_part(BuildingPartKind::TaperedBox, center, scale, states, origin);
  part.taper = taper;
  part.palette_slot = palette_slot;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_cylinder(const QVector3D& start,
                                         const QVector3D& end,
                                         float radius,
                                         const QVector3D& color,
                                         BuildingStateMask states,
                                         std::source_location origin) {
  auto part = make_part(BuildingPartKind::Cylinder, start, end, states, origin);
  part.color = color;
  part.radius = radius;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_cone(const QVector3D& base,
                                     const QVector3D& tip,
                                     float radius,
                                     const QVector3D& color,
                                     BuildingStateMask states,
                                     std::source_location origin) {
  auto part = make_part(BuildingPartKind::Cone, base, tip, states, origin);
  part.color = color;
  part.radius = radius;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_axial_mesh(BuildingMeshSource& source,
                                           const QVector3D& start,
                                           const QVector3D& end,
                                           float radius,
                                           const QVector3D& color,
                                           BuildingStateMask states,
                                           std::source_location origin) {
  auto part = make_part(BuildingPartKind::AxialMesh, start, end, states, origin);
  part.mesh_source = &source;
  part.color = color;
  part.radius = radius;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_palette_cylinder(const QVector3D& start,
                                                 const QVector3D& end,
                                                 float radius,
                                                 std::uint8_t palette_slot,
                                                 BuildingStateMask states,
                                                 std::source_location origin) {
  auto part = make_part(BuildingPartKind::PaletteCylinder, start, end, states, origin);
  part.radius = radius;
  part.palette_slot = palette_slot;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::scale_uniformly(float factor) {
  for (auto& part : m_parts) {
    part.point_a *= factor;
    part.point_b *= factor;
    part.radius *= factor;
  }
  for (auto& piece : m_continuations) {
    piece.at *= factor;
  }
}

auto keep_distant_building_part(const BuildingPartDesc& part) -> bool {
  // At 12 pixels per metre most of the fine trim and pegs fall below
  // a pixel. Keep structural faces (including thin walls), painted panels
  // and team colors. Dimensions on boxes are half-extents.
  if (part.palette_slot != k_render_archetype_fixed_color_slot) {
    return true;
  }
  switch (part.kind) {
  case BuildingPartKind::Box:
  case BuildingPartKind::RotatedBox:
  case BuildingPartKind::TaperedBox: {
    const auto& d = part.point_b;
    const auto face = 4.0F * std::max({d.x() * d.y(), d.y() * d.z(), d.z() * d.x()});
    const int wide_axes = static_cast<int>(d.x() >= 0.055F) +
                          static_cast<int>(d.y() >= 0.055F) +
                          static_cast<int>(d.z() >= 0.055F);
    return wide_axes >= 2 && face >= 0.065F;
  }
  case BuildingPartKind::PaletteBox:
  case BuildingPartKind::PaletteRotatedBox:
  case BuildingPartKind::PaletteCylinder:
    return true;
  case BuildingPartKind::Cylinder:
  case BuildingPartKind::Cone:
  case BuildingPartKind::AxialMesh:
    return part.radius >= 0.065F &&
           (part.radius >= 0.18F ||
            (part.point_a - part.point_b).lengthSquared() >= 0.12F);
  }
  return true;
}

auto build_building_archetype(const BuildingArchetypeDesc& desc,
                              BuildingState state,
                              RenderArchetypeLod lod) -> RenderArchetype {
  RenderArchetypeBuilder builder(desc.name());
  const bool distant = lod == RenderArchetypeLod::Minimal;
  builder.use_lod(lod);
  builder.set_max_distance(std::numeric_limits<float>::infinity());
  for (const auto& [part, seed, joints] : standing_parts(desc, state, distant)) {
    BuildingPartDesc surfaced = *part;
    surfaced.material_id = building_material(*part);
    if (is_block(*part) || part->kind == BuildingPartKind::TaperedBox) {
      BuildingBlock block = block_of(*part);
      reach_into_neighbours(block, joints.sides);
      run_on(block, desc.continuations());
      surfaced.point_a = block.center;
      surfaced.point_b = block.half;
    }
    builder.set_timber(part->material_id % 10 == k_building_material_wood);
    add_part_to_builder(builder,
                        surfaced,
                        decayed_color(part->color, state, seed),
                        distant ? get_unit_cube()
                                : building_block_mesh(surfaced.point_b,
                                                      surfaced.material_id,
                                                      joints.edges));
  }

  return std::move(builder).build();
}

auto BuildingArchetypeSet::for_state(BuildingState state) const
    -> const RenderArchetype& {
  return states[state_index(state)];
}

} // namespace Render::GL
