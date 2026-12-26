#include <QMatrix4x4>
#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <utility>

#include "game/core/component_core.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "render/creature/elephant/dimensions.h"
#include "render/creature/elephant/prepare.h"
#include "render/frame/banner_shader_scope.h"
#include "render/frame/draw_context.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/material_classification.h"
#include "render/frame/nation_materials.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"
#include "render/geom/sheet_mesh.h"

namespace Render::Elephant {

namespace {

enum HowdahSlot : std::uint8_t {
  k_howdah_cloth = 0,
  k_howdah_trim = 1,
  k_howdah_wood = 2,
  k_howdah_wood_dark = 3,
  k_howdah_bronze = 4,
  k_howdah_ivory = 5,
  k_howdah_slot_count = 6,
};

constexpr float k_howdah_half_width = 0.30F;
constexpr float k_howdah_half_length = 0.40F;
constexpr float k_howdah_wall_height = 0.30F;
constexpr float k_howdah_floor_y = 0.05F;
constexpr float k_howdah_board = 0.030F;
constexpr float k_caparison_back = -0.505F;
constexpr float k_caparison_hem_front = 0.36F;
constexpr float k_caparison_hem_center =
    (k_caparison_back + k_caparison_hem_front) * 0.5F;
constexpr float k_caparison_scallop = (k_caparison_hem_front - k_caparison_back) / 3.0F;
constexpr float k_pole_height = 0.96F;
constexpr float k_flag_width = 0.43F;
constexpr float k_flag_height = 0.245F;

// Team colors and promotion change the palette. Keep the surface finish tied
// to the part, with woven trim on the caparison and gilt ribs on the canopy.
auto finish_howdah(GL::RenderArchetypeBuilder& builder,
                   int trim_material) -> GL::RenderArchetype {
  const std::array<int, k_howdah_slot_count> materials{k_material_cloth,
                                                       trim_material,
                                                       k_material_wood,
                                                       k_material_wood,
                                                       k_material_metal,
                                                       k_material_cloth};
  auto model = std::move(builder).build();
  for (auto& lod : model.lods) {
    for (auto& draw : lod.draws) {
      if (draw.palette_slot < materials.size()) {
        draw.material_id = materials[draw.palette_slot];
      }
    }
  }
  return model;
}

// Rounded shoulder, then a soft fold down either flank. The lower edge
// runs in three shallow scallops between the woven ornaments.
auto make_caparison(bool binding) -> std::unique_ptr<Render::GL::Mesh> {
  Render::GL::SheetGrid grid;
  constexpr int intervals = 18;
  grid.columns = intervals + 1;
  constexpr std::array<QVector2D, 6> section{{{0.0F, 0.015F},
                                              {0.205F, 0.014F},
                                              {0.314F, -0.024F},
                                              {0.362F, -0.134F},
                                              {0.375F, -0.322F},
                                              {0.394F, -0.532F}}};
  constexpr int half = static_cast<int>(section.size()) - 1;
  grid.rows = 2 * half + 1;
  for (int r = -half; r <= half; ++r) {
    auto const point = section[static_cast<std::size_t>(std::abs(r))];
    const float side = r < 0 ? -1.0F : 1.0F;
    const float drop = static_cast<float>(std::abs(r)) / half;
    // The front edge falls behind the ears, which sweep back as they flap.
    const float front =
        std::lerp(0.43F, k_caparison_hem_front, std::min(1.0F, 2.0F * drop));
    for (int c = 0; c <= intervals; ++c) {
      const float u = static_cast<float>(c) / intervals;
      const float scallop = std::sin(u * 3.0F * std::numbers::pi_v<float>);
      const float wave = scallop * scallop * drop * drop;
      const float x = side * (point.x() + 0.012F * wave);
      const float z = std::lerp(k_caparison_back, front, u);
      const float y = point.y() - 0.044F * wave;
      grid.positions.emplace_back(x, y, z);
      grid.uvs.emplace_back(u, drop);
    }
  }
  if (!binding) {
    return Render::GL::make_thick_sheet_mesh(grid, false, 0.026F);
  }

  Render::GL::SheetGrid hem;
  hem.columns = grid.columns;
  hem.rows = 2;
  for (float dy : {0.0F, 0.044F}) {
    for (int c = 0; c < grid.columns; ++c) {
      const auto i = grid.index(c, grid.rows - 1);
      const auto& p = grid.positions[i];
      hem.positions.emplace_back(p.x() + 0.006F, p.y() + dy, p.z());
      hem.uvs.push_back(grid.uvs[i]);
    }
  }
  return Render::GL::make_thick_sheet_mesh(hem, true, 0.014F);
}

auto howdah_archetype() -> const Render::GL::RenderArchetype& {
  static const Render::GL::RenderArchetype k_archetype = [] {
    using Render::GL::box_local_model;
    Render::GL::RenderArchetypeBuilder builder{"elephant_howdah"};
    auto* cube = Render::GL::get_unit_cube();
    static const auto cloth = make_caparison(false);
    static const auto trim = make_caparison(true);
    builder.add_palette_mesh(cloth.get(), {}, k_howdah_cloth);
    for (float side : {-1.0F, 1.0F}) {
      QMatrix4x4 orient;
      if (side < 0.0F) {
        orient.translate(0.0F, 0.0F, 2.0F * k_caparison_hem_center);
        orient.rotate(180.0F, 0.0F, 1.0F, 0.0F);
      }
      builder.add_palette_mesh(trim.get(), orient, k_howdah_trim);
      for (float const step : {-1.0F, 0.0F, 1.0F}) {
        QMatrix4x4 motif;
        motif.translate(side * 0.392F,
                        -0.344F,
                        k_caparison_hem_center + step * k_caparison_scallop);
        motif.rotate(45.0F, 1.0F, 0.0F, 0.0F);
        builder.add_palette_mesh(
            cube, motif * box_local_model({}, {0.013F, 0.072F, 0.072F}), k_howdah_trim);
        builder.add_palette_mesh(cube,
                                 motif * box_local_model({}, {0.016F, 0.043F, 0.043F}),
                                 k_howdah_ivory);
      }
    }

    float const wall_y = k_howdah_floor_y + k_howdah_wall_height * 0.5F;
    builder.add_palette_box(QVector3D(0.0F, k_howdah_floor_y, 0.0F),
                            QVector3D(k_howdah_half_width + 0.03F,
                                      k_howdah_board,
                                      k_howdah_half_length + 0.03F),
                            k_howdah_wood_dark);
    for (float const side : {-1.0F, 1.0F}) {
      builder.add_palette_box(
          QVector3D(side * k_howdah_half_width, wall_y, 0.0F),
          QVector3D(0.026F, k_howdah_wall_height * 0.5F, k_howdah_half_length),
          k_howdah_wood);
      builder.add_palette_box(
          QVector3D(0.0F, wall_y, side * k_howdah_half_length),
          QVector3D(k_howdah_half_width, k_howdah_wall_height * 0.5F, 0.026F),
          k_howdah_wood);
      builder.add_palette_box(QVector3D(side * k_howdah_half_width,
                                        k_howdah_floor_y + k_howdah_wall_height,
                                        0.0F),
                              QVector3D(0.034F, 0.016F, k_howdah_half_length + 0.02F),
                              k_howdah_bronze);
      builder.add_palette_box(QVector3D(0.0F,
                                        k_howdah_floor_y + k_howdah_wall_height,
                                        side * k_howdah_half_length),
                              QVector3D(k_howdah_half_width + 0.02F, 0.016F, 0.034F),
                              k_howdah_bronze);
      for (float const z : {-0.28F, 0.0F, 0.28F}) {
        builder.add_palette_box(
            QVector3D(side * k_howdah_half_width,
                      k_howdah_floor_y + k_howdah_wall_height + 0.050F,
                      z),
            QVector3D(0.028F, 0.045F, 0.070F),
            k_howdah_wood);
      }
      for (float const x : {-0.17F, 0.17F}) {
        builder.add_palette_box(
            QVector3D(x,
                      k_howdah_floor_y + k_howdah_wall_height + 0.050F,
                      side * k_howdah_half_length),
            QVector3D(0.070F, 0.045F, 0.028F),
            k_howdah_wood);
      }
      for (float const z : {-0.19F, 0.19F}) {
        // Seat the bronze rim in the wall and round the central inlay.
        QVector3D const boss(side * (k_howdah_half_width + 0.024F), wall_y, z);
        const auto face = boss + QVector3D(side * 0.026F, 0.0F, 0.0F);
        builder.add_palette_cylinder(boss, face, 0.105F, k_howdah_bronze);
        builder.add_palette_mesh(GL::get_unit_sphere(6, 10),
                                 box_local_model(face, {0.016F, 0.045F, 0.045F}),
                                 k_howdah_cloth);
      }
      for (float const corner : {-1.0F, 1.0F}) {
        QVector3D const foot(side * k_howdah_half_width,
                             k_howdah_floor_y,
                             corner * k_howdah_half_length);
        builder.add_palette_cylinder(
            foot,
            foot + QVector3D(0.0F, k_howdah_wall_height + 0.11F, 0.0F),
            0.034F,
            k_howdah_wood_dark);
      }
    }

    QVector3D const pole_foot(
        k_howdah_half_width, k_howdah_floor_y, -k_howdah_half_length);
    QVector3D const pole_top = pole_foot + QVector3D(0.0F, k_pole_height, 0.0F);
    builder.add_palette_cylinder(pole_foot, pole_top, 0.016F, k_howdah_wood_dark);
    builder.add_palette_mesh(Render::GL::get_unit_sphere(5, 8),
                             box_local_model(pole_top, {0.029F, 0.041F, 0.029F}),
                             k_howdah_trim);
    return finish_howdah(builder, k_material_cloth);
  }();
  return k_archetype;
}

auto veteran_canopy() -> const GL::RenderArchetype& {
  static const auto canopy = [] {
    GL::RenderArchetypeBuilder builder{"elephant_gilded_canopy"};
    constexpr float width = 0.40F;
    constexpr float depth = 0.50F;
    constexpr float eave = 0.56F;
    constexpr float rise = 0.24F;
    const QVector3D apex(0.0F, eave + rise, 0.0F);
    // Rotate the four-sided roof so its corners meet the bronze hip ribs.
    QMatrix4x4 roof;
    roof.translate(0.0F, eave + rise * 0.5F, 0.0F);
    // Match cylinder_local_model's handedness so the cone faces outwards.
    roof.scale(-width * std::numbers::sqrt2_v<float>,
               rise,
               depth * std::numbers::sqrt2_v<float>);
    roof.rotate(45.0F, 0.0F, 1.0F, 0.0F);
    builder.add_palette_mesh(GL::get_unit_cone(4), roof, k_howdah_cloth);
    for (float side : {-1.0F, 1.0F}) {
      // Draped cloth valance trimmed with a slender bronze cornice band.
      builder.add_palette_box(
          {side * width, eave - 0.025F, 0.0F}, {0.012F, 0.036F, depth}, k_howdah_cloth);
      builder.add_palette_box({side * width, eave + 0.008F, 0.0F},
                              {0.015F, 0.016F, depth},
                              k_howdah_bronze);
      builder.add_palette_box(
          {0.0F, eave - 0.025F, side * depth}, {width, 0.036F, 0.012F}, k_howdah_cloth);
      builder.add_palette_box({0.0F, eave + 0.008F, side * depth},
                              {width, 0.016F, 0.015F},
                              k_howdah_bronze);
      for (float end : {-1.0F, 1.0F}) {
        const QVector3D foot(
            side * k_howdah_half_width, 0.0F, end * k_howdah_half_length);
        builder.add_palette_cylinder(
            foot, foot + QVector3D(0.0F, eave, 0.0F), 0.022F, k_howdah_bronze);
        builder.add_palette_mesh(
            GL::get_unit_sphere(5, 8),
            GL::box_local_model(foot + QVector3D(0.0F, 0.03F, 0.0F),
                                {0.034F, 0.024F, 0.034F}),
            k_howdah_bronze);
        builder.add_palette_mesh(
            GL::get_unit_sphere(5, 8),
            GL::box_local_model(foot + QVector3D(0.0F, eave - 0.025F, 0.0F),
                                {0.032F, 0.022F, 0.032F}),
            k_howdah_bronze);
        const QVector3D corner(side * width, eave, end * depth);
        builder.add_palette_cylinder(corner, apex, 0.014F, k_howdah_trim);
        builder.add_palette_mesh(
            GL::get_unit_sphere(5, 8),
            GL::box_local_model(corner - QVector3D(0.0F, 0.055F, 0.0F),
                                {0.024F, 0.048F, 0.024F}),
            k_howdah_trim);
      }
    }
    builder.add_palette_mesh(GL::get_unit_sphere(6, 10),
                             GL::box_local_model(apex, {0.042F, 0.042F, 0.042F}),
                             k_howdah_bronze);
    const auto spire = GL::cylinder_local_model(apex + QVector3D(0.0F, 0.02F, 0.0F),
                                                apex + QVector3D(0.0F, 0.13F, 0.0F),
                                                0.028F);
    builder.add_palette_mesh(GL::get_unit_cone(8), spire, k_howdah_bronze);
    return finish_howdah(builder, k_material_metal);
  }();
  return canopy;
}

} // namespace

auto howdah_floor(const QMatrix4x4& howdah) -> QMatrix4x4 {
  auto floor = howdah;
  floor.translate(0.0F, k_howdah_floor_y + k_howdah_board, 0.0F);
  return floor;
}

void submit_howdah(const Render::GL::DrawContext& ctx,
                   const Render::GL::ElephantProfile& profile,
                   const QMatrix4x4& world,
                   Render::GL::ISubmitter& out) {
  QVector3D team = profile.variant.howdah_fabric_color;
  if (ctx.entity != nullptr && ctx.world != nullptr &&
      ctx.world->has<Engine::Core::UnitComponent>(ctx.entity->get_id())) {
    team = Render::entity_color(*ctx.entity);
  }
  const float promotion = Render::equipment_progress(ctx.entity);
  const auto& metal = profile.variant.howdah_metal_color;
  constexpr QVector3D k_antique_bronze{0.84F, 0.68F, 0.36F};
  std::array<QVector3D, k_howdah_slot_count> const palette{
      team * 0.40F + profile.variant.howdah_fabric_color * 0.13F,
      Render::GL::Nation::k_carthage_materials.accent,
      profile.variant.howdah_wood_color * 0.78F,
      profile.variant.howdah_wood_color * 0.42F,
      metal + (k_antique_bronze - metal) * (0.65F * promotion),
      Render::GL::Nation::k_punic_ivory,
  };
  Render::GL::RenderInstance instance;
  instance.archetype = &howdah_archetype();
  instance.world = world;
  instance.palette = palette;
  Render::GL::submit_render_instance(out, instance);
  if (promotion > 0.0F) {
    instance.archetype = &veteran_canopy();
    instance.world.translate(0.0F, k_howdah_floor_y + k_howdah_wall_height, 0.0F);
    instance.world.scale(1.0F, promotion, 1.0F);
    Render::GL::submit_render_instance(out, instance);
  }

  // The left edge of the banner mesh is pinned to the corner post.
  QMatrix4x4 pennant = world;
  pennant.translate(k_howdah_half_width,
                    k_howdah_floor_y + k_pole_height - 0.034F - k_flag_height * 0.5F,
                    -k_howdah_half_length - k_flag_width * 0.5F);
  if (ctx.resources && ctx.resources->banner_mesh() && ctx.resources->banner_shader()) {
    pennant.rotate(90.0F, 0.0F, 1.0F, 0.0F);
    pennant.rotate(90.0F, 1.0F, 0.0F, 0.0F);
    pennant.scale(k_flag_width, 0.39F, k_flag_height);
    Render::GL::BannerShaderScope const shader(out, ctx.resources->banner_shader());
    out.banner(ctx.resources->banner_mesh(),
               pennant,
               palette[k_howdah_cloth],
               palette[k_howdah_trim]);
  } else {
    pennant.scale(0.006F, k_flag_height * 0.5F, k_flag_width * 0.5F);
    out.mesh(Render::GL::get_unit_cube(), pennant, palette[k_howdah_cloth]);
  }
}

} // namespace Render::Elephant
