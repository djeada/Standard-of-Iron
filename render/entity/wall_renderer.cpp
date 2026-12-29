#include "render/entity/wall_renderer.h"

#include "render/entity/building_render_common.h"
#include "render/entity/masonry_wall_renderer.h"
#include "render/entity/nations/carthage/wall_renderer.h"
#include "render/entity/nations/iberians/wall_renderer.h"
#include "render/entity/nations/roman/wall_renderer.h"
#include "render/entity/registry.h"
#include "render/frame/submitter.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"

namespace Render::GL {

namespace {

// Field works share the same small kit across nations. The placement ghost
// uses this geometry too, including the direction of the crossing timbers.
struct FieldWorks {
  const DrawContext& ctx;
  ISubmitter& out;

  void pole(QVector3D a, QVector3D b, float radius, QVector3D colour) const {
    out.mesh(get_unit_cylinder(8),
             Render::Geom::cylinder_between(ctx.model, a, b, radius),
             colour,
             nullptr,
             ctx.alpha_multiplier);
  }

  void point(QVector3D a, QVector3D b, float radius, QVector3D colour) const {
    out.mesh(get_unit_cone(8),
             Render::Geom::cone_from_to(ctx.model, a, b, radius),
             colour,
             nullptr,
             ctx.alpha_multiplier);
  }
};

const QVector3D k_timber{0.42F, 0.23F, 0.09F};
const QVector3D k_cut_wood{0.81F, 0.60F, 0.32F};
const QVector3D k_iron{0.18F, 0.20F, 0.23F};
const QVector3D k_steel{0.70F, 0.78F, 0.83F};
const QVector3D k_ember{1.00F, 0.35F, 0.04F};

void draw_barricade(const DrawContext& ctx, ISubmitter& out) {
  FieldWorks kit{ctx, out};
  kit.pole({-1.9F, 0.64F, 0}, {1.9F, 0.64F, 0}, 0.18F, k_timber);
  for (float x : {-1.5F, -0.5F, 0.5F, 1.5F}) {
    for (float side : {-1.0F, 1.0F}) {
      float const offset = x + side * 0.12F;
      QVector3D const tip{offset, 1.23F, side * 0.35F};
      kit.pole({offset, 0, -side * 0.42F}, tip, 0.13F, k_timber);
      kit.point(tip, {offset, 1.56F, side * 0.55F}, 0.13F, k_cut_wood);
    }
    kit.pole({x - 0.08F, 0.64F, 0}, {x + 0.08F, 0.64F, 0}, 0.23F, k_cut_wood);
  }
  draw_building_selection_overlay(out, ctx, {1.95F, 0.70F});
}

void draw_spikes(const DrawContext& ctx, ISubmitter& out) {
  FieldWorks kit{ctx, out};
  for (float z : {-0.30F, 0.30F}) {
    kit.pole({-1.2F, 0.09F, z}, {1.2F, 0.09F, z}, 0.09F, k_timber);
    for (float x : {-1.0F, -0.5F, 0.0F, 0.5F, 1.0F}) {
      kit.point({x, 0.11F, z}, {x, 0.79F, z * 1.6F}, 0.15F, k_steel);
    }
  }
  draw_building_selection_overlay(out, ctx, {1.25F, 0.70F});
}

void draw_snare(const DrawContext& ctx, ISubmitter& out) {
  FieldWorks kit{ctx, out};
  const QVector3D cord{0.31F, 0.84F, 0.88F};
  for (float x : {-0.62F, 0.62F}) {
    for (float z : {-0.62F, 0.62F}) {
      kit.pole({x, 0, z}, {x, 0.41F, z}, 0.09F, k_timber);
      kit.pole({x, 0.22F, z}, {0, 0.13F, 0}, 0.04F, cord);
    }
    kit.pole({x, 0.22F, -0.62F}, {x, 0.22F, 0.62F}, 0.04F, cord);
    kit.pole({-0.62F, 0.22F, x}, {0.62F, 0.22F, x}, 0.04F, cord);
  }
  draw_building_selection_overlay(out, ctx, {0.9F, 0.9F});
}

void draw_barrel(const DrawContext& ctx, ISubmitter& out) {
  FieldWorks kit{ctx, out};
  kit.pole({0, 0, 0}, {0, 1.1F, 0}, 0.43F, {0.70F, 0.11F, 0.04F});
  for (float h : {0.15F, 0.87F}) {
    kit.pole({0, h, 0}, {0, h + 0.11F, 0}, 0.46F, k_iron);
  }
  kit.pole({0, 1.1F, 0}, {0.15F, 1.32F, 0}, 0.055F, k_cut_wood);
  kit.point({0.15F, 1.32F, 0}, {0.13F, 1.55F, 0}, 0.095F, k_ember);
  draw_building_selection_overlay(out, ctx, {0.6F, 0.6F});
}

void draw_oil(const DrawContext& ctx, ISubmitter& out) {
  FieldWorks kit{ctx, out};
  for (float x : {-0.55F, 0.55F}) {
    for (float z : {-0.55F, 0.55F}) {
      kit.pole({x, 0, z}, {x * 0.5F, 0.95F, z * 0.5F}, 0.11F, k_timber);
    }
  }
  kit.pole({0, 0.76F, 0}, {0, 1.08F, 0}, 0.50F, k_iron);
  kit.pole({0, 1.00F, 0}, {0, 1.52F, 0}, 0.68F, k_iron);
  kit.pole({0, 1.45F, 0}, {0, 1.56F, 0}, 0.75F, k_steel);
  kit.pole({0, 1.55F, 0}, {0, 1.58F, 0}, 0.63F, k_ember);
  for (float x : {-0.32F, 0.0F, 0.32F}) {
    const float top = x == 0.0F ? 2.26F : 1.96F;
    kit.point({x, 1.58F, 0}, {x - 0.12F, top, 0}, 0.19F, {1.0F, 0.68F, 0.06F});
  }
  draw_building_selection_overlay(out, ctx, {0.9F, 0.9F});
}

} // namespace

void register_wall_renderer(EntityRendererRegistry& registry) {
  for (const char* nation : {"roman", "carthage", "iron_sepulcher"}) {
    register_building_renderer(registry, nation, "barricade", draw_barricade);
    register_building_renderer(registry, nation, "burning_oil", draw_oil);
    register_building_renderer(registry, nation, "snare_trap", draw_snare);
    register_building_renderer(registry, nation, "spikes", draw_spikes);
    register_building_renderer(registry, nation, "incendiary_barrel", draw_barrel);
  }
  Roman::register_wall_renderer(registry);
  Carthage::register_wall_renderer(registry);
  Iberians::register_wall_renderer(registry);
  register_masonry_wall_renderers(registry);
  register_nation_variant_renderer(registry,
                                   "wall_segment",
                                   building_renderer_key("roman", "wall_segment"),
                                   building_renderer_key("carthage", "wall_segment"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_isolated",
      building_renderer_key("roman", "wall_segment_isolated"),
      building_renderer_key("carthage", "wall_segment_isolated"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_end",
      building_renderer_key("roman", "wall_segment_end"),
      building_renderer_key("carthage", "wall_segment_end"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_straight",
      building_renderer_key("roman", "wall_segment_straight"),
      building_renderer_key("carthage", "wall_segment_straight"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_corner",
      building_renderer_key("roman", "wall_segment_corner"),
      building_renderer_key("carthage", "wall_segment_corner"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_tee",
      building_renderer_key("roman", "wall_segment_tee"),
      building_renderer_key("carthage", "wall_segment_tee"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_cross",
      building_renderer_key("roman", "wall_segment_cross"),
      building_renderer_key("carthage", "wall_segment_cross"));
  register_nation_variant_renderer(registry,
                                   "wall_gate",
                                   building_renderer_key("roman", "wall_gate"),
                                   building_renderer_key("carthage", "wall_gate"));
}

} // namespace Render::GL
