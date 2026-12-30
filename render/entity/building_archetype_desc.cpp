#include "render/entity/building_archetype_desc.h"

#include <QtMath>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <type_traits>
#include <utility>

#include "render/entity/building_blocks.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_extrusion.h"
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

constexpr float k_worn_edge = 0.012F;

auto is_masonry(int material) -> bool {
  return material == k_building_material_stone ||
         material == k_building_material_limewash ||
         material == k_building_material_ceramic;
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
                         Mesh* box,
                         bool distant) {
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
  case BuildingPartKind::Extrusion:
    mesh(building_extrusion_mesh(part.outline,
                                 part.axis,
                                 part.point_b,
                                 is_masonry(part.material_id) ? k_worn_edge : 0.0F,
                                 part.mitre),
         turned_box_model(part));
    break;
  case BuildingPartKind::Cloth: {
    QMatrix4x4 model;
    model.translate(part.point_a);
    mesh(building_sheet_mesh(part.sheet, {}, distant), model);
    break;
  }
  case BuildingPartKind::Water:
    mesh(part.mesh_source(), box_local_model(part.point_a, part.point_b));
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

auto edges_of(BuildingSheet& sheet) -> std::array<QVector3D*, 4> {
  return {&sheet.back_from, &sheet.back_to, &sheet.front_from, &sheet.front_to};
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
  // What is made of thin parts only, like a row of stakes, is not thinned out.
  if (distant && standing.empty()) {
    return standing_parts(desc, state, false);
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

void BuildingArchetypeDesc::add_water(BuildingMeshSource& source,
                                      const QVector3D& middle,
                                      float half_x,
                                      float half_z,
                                      const QVector3D& floor,
                                      BuildingStateMask states,
                                      std::source_location origin) {
  auto part = make_part(
      BuildingPartKind::Water, middle, {half_x, 0.001F, half_z}, states, origin);
  part.mesh_source = &source;
  part.material_id = k_building_material_water;
  part.color = floor;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_palette_axial_mesh(BuildingMeshSource& source,
                                                   const QVector3D& start,
                                                   const QVector3D& end,
                                                   float radius,
                                                   std::uint8_t palette_slot,
                                                   BuildingStateMask states,
                                                   std::source_location origin) {
  auto part = make_part(BuildingPartKind::AxialMesh, start, end, states, origin);
  part.mesh_source = &source;
  part.palette_slot = palette_slot;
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

auto BuildingArchetypeDesc::make_extrusion(const BuildingOutline& outline,
                                           const ExtrusionRun& run,
                                           BuildingStateMask states,
                                           std::source_location origin) const
    -> BuildingPartDesc {
  QVector2D low = outline.front();
  QVector2D high = low;
  for (const QVector2D& point : outline) {
    low = {std::min(low.x(), point.x()), std::min(low.y(), point.y())};
    high = {std::max(high.x(), point.x()), std::max(high.y(), point.y())};
  }
  const QVector2D middle = (low + high) * 0.5F;
  const QVector2D half = (high - low) * 0.5F;
  const ExtrusionAxes axes = extrusion_axes(run.axis);
  QVector3D center;
  QVector3D reach;
  center[axes.across] = middle.x();
  center[axes.up] = middle.y();
  center[axes.along] = (run.from + run.to) * 0.5F;
  reach[axes.across] = half.x();
  reach[axes.up] = half.y();
  reach[axes.along] = std::abs(run.to - run.from) * 0.5F;
  auto part = make_part(BuildingPartKind::Extrusion, center, reach, states, origin);
  part.axis = run.axis;
  part.mitre = run.mitre;
  part.outline.reserve(outline.size());
  for (const QVector2D& point : outline) {
    part.outline.push_back((point - middle) / half);
  }
  return part;
}

void BuildingArchetypeDesc::add_extrusion(const BuildingOutline& outline,
                                          const ExtrusionRun& run,
                                          const QVector3D& color,
                                          BuildingStateMask states,
                                          std::source_location origin) {
  auto part = make_extrusion(outline, run, states, origin);
  part.color = color;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_palette_extrusion(const BuildingOutline& outline,
                                                  const ExtrusionRun& run,
                                                  std::uint8_t palette_slot,
                                                  BuildingStateMask states,
                                                  std::source_location origin) {
  auto part = make_extrusion(outline, run, states, origin);
  part.palette_slot = palette_slot;
  m_parts.push_back(std::move(part));
}

auto BuildingArchetypeDesc::make_cloth(const BuildingSheet& sheet,
                                       BuildingStateMask states,
                                       std::source_location origin) const
    -> BuildingPartDesc {
  const auto [middle, half] = building_sheet_bounds(sheet);
  auto part = make_part(BuildingPartKind::Cloth, middle, half, states, origin);
  part.material_id = k_building_material_cloth;
  part.sheet = sheet;
  for (QVector3D* edge : edges_of(part.sheet)) {
    *edge -= middle;
  }
  return part;
}

void BuildingArchetypeDesc::add_cloth(const BuildingSheet& sheet,
                                      const QVector3D& dye,
                                      BuildingStateMask states,
                                      std::source_location origin) {
  auto part = make_cloth(sheet, states, origin);
  part.color = dye;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::add_palette_cloth(const BuildingSheet& sheet,
                                              std::uint8_t palette_slot,
                                              BuildingStateMask states,
                                              std::source_location origin) {
  auto part = make_cloth(sheet, states, origin);
  part.palette_slot = palette_slot;
  m_parts.push_back(std::move(part));
}

void BuildingArchetypeDesc::scale_uniformly(float factor) {
  for (auto& part : m_parts) {
    for (QVector3D* edge : edges_of(part.sheet)) {
      *edge *= factor;
    }
    for (float* length :
         {&part.sheet.sag, &part.sheet.droop, &part.sheet.fall, &part.sheet.ripple}) {
      *length *= factor;
    }
    part.point_a *= factor;
    part.point_b *= factor;
    part.radius *= factor;
  }
  for (auto& fire : m_fires) {
    fire.at *= factor;
    fire.radius *= factor;
  }
  for (auto& piece : m_continuations) {
    piece.at *= factor;
  }
}

namespace {

// The angles of a part that leaned by `euler_deg` before all was turned to -x. Turned
// with it, its own x axis ends up along z and its z axis along -x.
auto turned_lean(const QVector3D& euler_deg) -> QVector3D {
  QMatrix4x4 lean;
  lean.rotate(-90.0F, 0.0F, 1.0F, 0.0F);
  lean.rotate(euler_deg.z(), 0.0F, 0.0F, 1.0F);
  lean.rotate(euler_deg.y(), 0.0F, 1.0F, 0.0F);
  lean.rotate(euler_deg.x(), 1.0F, 0.0F, 0.0F);
  lean.rotate(90.0F, 0.0F, 1.0F, 0.0F);
  return {qRadiansToDegrees(std::atan2(lean(2, 1), lean(2, 2))),
          qRadiansToDegrees(std::asin(std::clamp(-lean(2, 0), -1.0F, 1.0F))),
          qRadiansToDegrees(std::atan2(lean(1, 0), lean(0, 0)))};
}

} // namespace

void BuildingArchetypeDesc::turn_to_minus_x() {
  const auto turned = [](const QVector3D& at) {
    return QVector3D(-at.z(), at.y(), at.x());
  };
  for (auto& fire : m_fires) {
    fire.at = turned(fire.at);
  }
  for (auto& part : m_parts) {
    part.point_a = turned(part.point_a);
    switch (part.kind) {
    case BuildingPartKind::Cylinder:
    case BuildingPartKind::PaletteCylinder:
    case BuildingPartKind::Cone:
    case BuildingPartKind::AxialMesh:
      part.point_b = turned(part.point_b);
      continue;
    case BuildingPartKind::Cloth:
      for (QVector3D* edge : edges_of(part.sheet)) {
        *edge = turned(*edge);
      }
      break;
    case BuildingPartKind::Extrusion:
      if (part.axis == 0) {
        part.mitre = -part.mitre;
        for (QVector2D& point : part.outline) {
          point.setX(-point.x());
        }
      } else if (part.axis == 1) {
        for (QVector2D& point : part.outline) {
          point = {-point.y(), point.x()};
        }
      }
      part.axis = part.axis == 1 ? 1 : 2 - part.axis;
      break;
    default:
      break;
    }
    part.point_b = {part.point_b.z(), part.point_b.y(), part.point_b.x()};
    std::swap(part.taper.bottom_x, part.taper.bottom_z);
    std::swap(part.taper.top_x, part.taper.top_z);
    part.euler_deg = turned_lean(part.euler_deg);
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
  case BuildingPartKind::TaperedBox:
  case BuildingPartKind::Cloth:
  case BuildingPartKind::Water:
  case BuildingPartKind::Extrusion: {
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
    if (is_block(*part) || part->kind == BuildingPartKind::TaperedBox ||
        part->kind == BuildingPartKind::Extrusion) {
      BuildingBlock block = block_of(*part);
      reach_into_neighbours(block, joints.sides);
      run_on(block, desc.continuations());
      surfaced.point_a = block.center;
      surfaced.point_b = block.half;
    }
    builder.set_timber(part->material_id % 10 == k_building_material_wood);
    add_part_to_builder(
        builder,
        surfaced,
        decayed_color(part->color, state, seed),
        distant
            ? get_unit_cube()
            : building_block_mesh(surfaced.point_b, surfaced.material_id, joints.edges),
        distant);
  }

  return std::move(builder).build();
}

auto BuildingArchetypeSet::for_state(BuildingState state) const
    -> const RenderArchetype& {
  return states[state_index(state)];
}

} // namespace Render::GL
