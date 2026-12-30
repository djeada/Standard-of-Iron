#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "render/backend/building_upload.h"
#include "render/cache/static_building_batch.h"
#include "render/cache/static_mesh_pack.h"
#include "render/frame/material_classification.h"
#include "render/frame/render_archetype.h"
#include "render/frame/unseen_submitter.h"
#include "render/geom/packed_corner.h"
#include "render/geom/primitives.h"

namespace {

using Render::GL::add_detail_levels;
using Render::GL::build_merged_building_mesh;
using Render::GL::BuildingInstanceGpu;
using Render::GL::DetailLevel;
using Render::GL::get_unit_cube;
using Render::GL::get_unit_cylinder;
using Render::GL::get_unit_sphere;
using Render::GL::MergedBuildingMesh;
using Render::GL::MergedBuildingVertex;
using Render::GL::Mesh;
using Render::GL::next_merged_mesh_id;
using Render::GL::OcclusionEye;
using Render::GL::RenderArchetype;
using Render::GL::RenderArchetypeBuilder;
using Render::GL::RenderArchetypeLod;
using Render::GL::RenderInstance;
using Render::GL::StaticBatchDraw;
using Render::GL::StaticBuildingBatch;
using Render::GL::Texture;
using Render::GL::unpack_color;
using Render::GL::unpack_direction;

auto fake_texture() -> Texture* {
  static int storage = 0;
  return reinterpret_cast<Texture*>(&storage);
}

auto two_part_archetype() -> RenderArchetype {
  RenderArchetypeBuilder builder("static_batch_test");
  builder.add_box(
      QVector3D(0.0F, 0.5F, 0.0F), QVector3D(2.0F, 1.0F, 2.0F), {0.6F, 0.5F, 0.4F});
  builder.add_palette_box(QVector3D(0.0F, 1.5F, 0.0F), QVector3D(1.0F, 1.0F, 1.0F), 0);
  builder.add_box(QVector3D(0.0F, 3.0F, 0.0F),
                  QVector3D(0.5F, 0.5F, 0.5F),
                  {1.0F, 1.0F, 1.0F},
                  nullptr,
                  0.4F);
  return std::move(builder).build();
}

auto instance_at(const RenderArchetype& archetype,
                 float x,
                 const std::array<QVector3D, 1>& palette) -> RenderInstance {
  RenderInstance instance;
  instance.archetype = &archetype;
  instance.world.translate(x, 0.0F, 0.0F);
  instance.palette = palette;
  instance.default_texture = fake_texture();
  return instance;
}

auto full_slice(const RenderArchetype& archetype)
    -> const Render::GL::RenderArchetypeSlice& {
  return archetype.lods[static_cast<std::size_t>(Render::GL::RenderArchetypeLod::Full)];
}

auto cube_vertex_count() -> std::size_t {
  return Render::GL::get_unit_cube()->get_vertices().size();
}

TEST(MergedBuildingMesh, VertexAndIndexCountsSumTheMergedParts) {
  const RenderArchetype archetype = two_part_archetype();
  const MergedBuildingMesh merged =
      Render::GL::build_merged_building_mesh(full_slice(archetype));

  const auto* cube = Render::GL::get_unit_cube();
  EXPECT_EQ(merged.vertices.size(), 2U * cube->get_vertices().size());
  EXPECT_EQ(merged.indices.size(), 2U * cube->get_indices().size());
  ASSERT_EQ(merged.levels.count(), 1U);
  EXPECT_EQ(merged.levels[0].index_count, merged.indices.size());
  ASSERT_EQ(merged.dynamic_draws.size(), 1U);
  EXPECT_FLOAT_EQ(merged.dynamic_draws.front()->alpha, 0.4F);
  for (std::size_t i = cube->get_indices().size(); i < merged.indices.size(); ++i) {
    EXPECT_GE(merged.indices[i], cube_vertex_count());
  }
}

TEST(MergedBuildingMesh, PartsAreBakedIntoArchetypeSpace) {
  const RenderArchetype archetype = two_part_archetype();
  const MergedBuildingMesh merged =
      Render::GL::build_merged_building_mesh(full_slice(archetype));
  const auto& draw = full_slice(archetype).draws[1];
  const auto& source = Render::GL::get_unit_cube()->get_vertices();

  for (std::size_t i = 0; i < source.size(); ++i) {
    const MergedBuildingVertex& vertex = merged.vertices[source.size() + i];
    const QVector3D expected = draw.local_model.map(
        QVector3D(source[i].position[0], source[i].position[1], source[i].position[2]));
    EXPECT_FLOAT_EQ(vertex.position[0], expected.x());
    EXPECT_FLOAT_EQ(vertex.position[1], expected.y());
    EXPECT_FLOAT_EQ(vertex.position[2], expected.z());
    const QVector3D source_normal(
        source[i].normal[0], source[i].normal[1], source[i].normal[2]);
    EXPECT_GT(QVector3D::dotProduct(unpack_direction(vertex.normal), source_normal),
              0.999F);
  }
  EXPECT_NEAR(merged.bounds_center.y(), 1.0F, 1e-5F);
}

TEST(MergedBuildingMesh, VerticesCarryPaletteSlotAndResolvedMaterials) {
  RenderArchetypeBuilder builder("merged_materials");
  const QVector3D wood(0.45F, 0.30F, 0.18F);
  builder.add_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), wood);
  builder.add_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), wood, nullptr, 1.0F, 3);
  builder.add_palette_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), 1);
  builder.add_palette_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), 5);
  const RenderArchetype archetype = std::move(builder).build();
  const MergedBuildingMesh merged =
      Render::GL::build_merged_building_mesh(full_slice(archetype));
  const std::size_t stride = cube_vertex_count();
  ASSERT_EQ(merged.vertices.size(), 4U * stride);

  const auto& classified = merged.vertices[0].material;
  EXPECT_EQ(classified[0], -1);
  EXPECT_EQ(classified[1], Render::resolve_material_id(0, wood));
  EXPECT_EQ(classified[2],
            Render::resolve_material_id(0, Render::GL::unseen_surface_color(wood)));
  EXPECT_EQ(classified[3], 0);

  const auto& fixed_material = merged.vertices[stride].material;
  EXPECT_EQ(fixed_material[1], 3);
  EXPECT_EQ(fixed_material[2], 3);

  EXPECT_EQ(merged.vertices[2 * stride].material[0], 1);
  EXPECT_EQ(merged.vertices[3 * stride].material[0], -1);
}

TEST(MergedBuildingMesh, APartWithATextureOfItsOwnIsDrawnByItself) {
  RenderArchetypeBuilder builder("merged_textures");
  builder.add_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), {0.5F, 0.5F, 0.5F});
  builder.add_box(
      QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), {0.5F, 0.5F, 0.5F}, fake_texture());
  builder.add_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), {0.5F, 0.5F, 0.5F});
  const RenderArchetype archetype = std::move(builder).build();
  const MergedBuildingMesh merged =
      Render::GL::build_merged_building_mesh(full_slice(archetype));

  EXPECT_EQ(merged.vertices.size(), 2U * cube_vertex_count());
  ASSERT_EQ(merged.dynamic_draws.size(), 1U);
  EXPECT_EQ(merged.dynamic_draws.front()->texture, fake_texture());
}

TEST(MergedBuildingMesh, AuthoredTimberCarriesItsGrainFrame) {
  using Render::GL::k_grain_frame_offset;
  using Render::GL::k_grain_member_stride;
  const QVector3D timber_colour{0.46F, 0.38F, 0.30F};
  RenderArchetypeBuilder builder("timber_frame");
  builder.set_timber(true);
  builder.add_box(QVector3D(0.0F, 1.0F, 0.0F),
                  QVector3D(0.1F, 1.0F, 0.3F),
                  timber_colour,
                  nullptr,
                  1.0F,
                  Render::k_material_wood);
  builder.add_cylinder(QVector3D(0.0F, 0.0F, 2.0F),
                       QVector3D(0.0F, 2.0F, 2.0F),
                       0.1F,
                       timber_colour,
                       nullptr,
                       1.0F,
                       Render::k_material_wood);
  builder.set_timber(false);
  builder.add_box(QVector3D(0.0F, 1.0F, -2.0F),
                  QVector3D(0.1F, 1.0F, 0.3F),
                  timber_colour,
                  nullptr,
                  1.0F,
                  Render::k_material_wood);
  const RenderArchetype archetype = std::move(builder).build();
  const MergedBuildingMesh merged =
      Render::GL::build_merged_building_mesh(full_slice(archetype));

  const auto& cube = Render::GL::get_unit_cube()->get_vertices();
  const std::size_t cylinder_count = merged.vertices.size() - (2U * cube.size());
  ASSERT_GT(cylinder_count, 0U);

  auto along_of = [&](const MergedBuildingVertex& vertex) {
    const float encoded = vertex.tex_coord[1] - k_grain_frame_offset;
    const float member = std::floor((encoded / k_grain_member_stride) + 0.5F);
    return encoded - (member * k_grain_member_stride);
  };

  for (std::size_t i = 0; i < cube.size(); ++i) {
    const MergedBuildingVertex& vertex = merged.vertices[i];
    ASSERT_GT(vertex.tex_coord[1], k_grain_frame_offset * 0.5F);
    EXPECT_NEAR(along_of(vertex), vertex.position[1] - 1.0F, 1.0e-3F)
        << "a tall plank's grain runs up its height";
    const QVector3D normal = unpack_direction(vertex.normal);
    if (std::abs(normal.y()) > 0.9F) {
      EXPECT_LE(vertex.tex_coord[0], -3.0F) << "top and bottom are end grain";
      EXPECT_GE(vertex.tex_coord[0], -4.0F);
    } else {
      EXPECT_GE(vertex.tex_coord[0], 0.0F) << "side faces are sawn";
      EXPECT_LE(vertex.tex_coord[0], 0.6F + 1.0e-4F);
    }
  }

  for (std::size_t i = cube.size(); i < cube.size() + cylinder_count; ++i) {
    const MergedBuildingVertex& vertex = merged.vertices[i];
    EXPECT_NEAR(along_of(vertex), vertex.position[1] - 1.0F, 1.0e-3F);
    const QVector3D normal = unpack_direction(vertex.normal);
    const float lower = std::abs(normal.y()) > 0.9F ? -4.0F : -2.0F;
    EXPECT_GE(vertex.tex_coord[0], lower);
    EXPECT_LE(vertex.tex_coord[0], lower + 1.0F);
  }

  for (std::size_t i = 0; i < cube.size(); ++i) {
    const MergedBuildingVertex& vertex =
        merged.vertices[cube.size() + cylinder_count + i];
    EXPECT_EQ(vertex.tex_coord, cube[i].tex_coord)
        << "wood picked by colour alone keeps the mesh UVs";
  }
}

struct DecodedPart {
  QVector3D color;
  int material_id = 0;
};

auto decode_like_building_merged_vert(const MergedBuildingVertex& vertex,
                                      const BuildingInstanceGpu& record)
    -> DecodedPart {
  const int slot = vertex.material[0];
  const bool unseen = record.state[1] > 0.5F;
  const float* palette = slot <= 0   ? record.palette0
                         : slot == 1 ? record.palette1
                         : slot == 2 ? record.palette2
                                     : record.palette3;
  const int base = vertex.material[3];
  DecodedPart out;
  if (slot >= 0 && palette[3] >= 0.0F) {
    out.color = QVector3D(palette[0], palette[1], palette[2]);
    out.material_id = base;
    if (out.material_id % 10 == 0) {
      out.material_id += static_cast<int>(palette[3]);
    }
  } else {
    const QVector3D fixed = unpack_color(vertex.color);
    out.color = unseen ? Render::GL::unseen_surface_color(fixed) : fixed;
    out.material_id = unseen ? vertex.material[2] : vertex.material[1];
  }
  if (base < 10) {
    out.material_id += static_cast<int>(record.state[0]);
  }
  return out;
}

TEST(MergedBuildingMesh, DecodedVerticesMatchTheDynamicPathForEveryInstanceState) {
  RenderArchetypeBuilder builder("merged_parity");
  builder.add_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), {0.45F, 0.30F, 0.18F});
  builder.add_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), {0.9F, 0.9F, 0.85F});
  builder.add_box(
      QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), {0.2F, 0.2F, 0.22F}, nullptr, 1.0F, 1);
  builder.add_box(
      QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), {0.5F, 0.5F, 0.5F}, nullptr, 1.0F, 12);
  builder.add_palette_box(QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), 0);
  builder.add_palette_box(
      QVector3D(), QVector3D(1.0F, 1.0F, 1.0F), 1, nullptr, 1.0F, 2);
  const RenderArchetype archetype = std::move(builder).build();
  const auto& draws = full_slice(archetype).draws;
  const MergedBuildingMesh merged =
      Render::GL::build_merged_building_mesh(full_slice(archetype));
  const std::size_t stride = cube_vertex_count();
  ASSERT_EQ(merged.vertices.size(), draws.size() * stride);

  const std::array<QVector3D, 2> two{QVector3D(0.8F, 0.1F, 0.1F),
                                     QVector3D(0.3F, 0.5F, 0.9F)};
  const std::array<QVector3D, 1> one{QVector3D(0.1F, 0.6F, 0.2F)};
  for (const std::span<const QVector3D> palette : {std::span<const QVector3D>(two),
                                                   std::span<const QVector3D>(one),
                                                   std::span<const QVector3D>()}) {
    for (const bool unseen : {false, true}) {
      for (const int damage : {0, 10, 20}) {
        RenderInstance instance;
        instance.archetype = &archetype;
        instance.palette = palette;
        instance.unseen = unseen;
        instance.damage_material_id = damage;
        const BuildingInstanceGpu record = Render::GL::pack_building_instance(instance);
        for (std::size_t part = 0; part < draws.size(); ++part) {
          const auto resolved = Render::GL::resolve_render_draw(instance, draws[part]);
          const DecodedPart decoded =
              decode_like_building_merged_vert(merged.vertices[part * stride], record);
          // A screen has steps of 0.004.
          EXPECT_NEAR(decoded.color.x(), resolved.color.x(), 2.0e-3F) << part;
          EXPECT_NEAR(decoded.color.y(), resolved.color.y(), 2.0e-3F) << part;
          EXPECT_NEAR(decoded.color.z(), resolved.color.z(), 2.0e-3F) << part;
          EXPECT_EQ(decoded.material_id,
                    Render::resolve_material_id(resolved.material_id, resolved.color))
              << "part " << part << " unseen " << unseen << " damage " << damage;
        }
      }
    }
  }
}

// Where the corners of every triangle of one version lie and which color they have.
// Which way round a triangle is wound and which comes first does not matter, and those
// without any area cannot be seen.
using DrawnCorner = std::tuple<float, float, float, std::uint32_t>;
using DrawnTriangle = std::array<DrawnCorner, 3>;

auto drawn_triangles(const MergedBuildingMesh& mesh,
                     const DetailLevel& level) -> std::vector<DrawnTriangle> {
  std::vector<DrawnTriangle> triangles;
  for (std::uint32_t i = 0; i + 2U < level.index_count; i += 3U) {
    DrawnTriangle triangle;
    std::array<QVector3D, 3> at;
    for (std::uint32_t corner = 0; corner < 3U; ++corner) {
      const MergedBuildingVertex& vertex =
          mesh.vertices[mesh.indices[level.first_index + i + corner]];
      at[corner] = {vertex.position[0], vertex.position[1], vertex.position[2]};
      triangle[corner] = {at[corner].x(), at[corner].y(), at[corner].z(), vertex.color};
    }
    if (QVector3D::crossProduct(at[1] - at[0], at[2] - at[0]).length() < 1.0e-7F) {
      continue;
    }
    std::sort(triangle.begin(), triangle.end());
    triangles.push_back(triangle);
  }
  std::sort(triangles.begin(), triangles.end());
  return triangles;
}

auto surface_of(const std::vector<DrawnTriangle>& triangles) -> float {
  const auto place = [](const DrawnCorner& corner) {
    return QVector3D(std::get<0>(corner), std::get<1>(corner), std::get<2>(corner));
  };
  float surface = 0.0F;
  for (const DrawnTriangle& triangle : triangles) {
    const QVector3D from = place(triangle[0]);
    surface += 0.5F * QVector3D::crossProduct(place(triangle[1]) - from,
                                              place(triangle[2]) - from)
                          .length();
  }
  return surface;
}

// A floor, a row of columns, a jar and a roof.
auto porch() -> MergedBuildingMesh {
  RenderArchetypeBuilder builder("porch");
  const auto put = [&](Mesh* mesh, QVector3D at, QVector3D size, QVector3D color) {
    QMatrix4x4 local;
    local.translate(at);
    local.scale(size);
    builder.add_mesh(mesh, local, color);
  };
  const QVector3D stone(0.8F, 0.8F, 0.75F);
  const QVector3D clay(0.7F, 0.3F, 0.2F);
  put(get_unit_cube(), {0.0F, 0.1F, 0.0F}, {8.0F, 0.2F, 3.0F}, stone);
  for (int column = 0; column < 4; ++column) {
    const float x = -3.0F + (2.0F * static_cast<float>(column));
    put(get_unit_cylinder(20), {x, 1.6F, 1.2F}, {0.2F, 2.8F, 0.2F}, stone);
  }
  put(get_unit_sphere(12, 16), {2.0F, 0.5F, 0.0F}, {0.3F, 0.4F, 0.3F}, clay);
  put(get_unit_cube(), {0.0F, 3.1F, 0.0F}, {8.4F, 0.2F, 3.4F}, clay);
  const RenderArchetype archetype = std::move(builder).build();
  return build_merged_building_mesh(
      archetype.lods[static_cast<std::size_t>(RenderArchetypeLod::Full)]);
}

TEST(MergedBuildingMesh, CoarserVersionsLeaveTheWholeHouseAsItWas) {
  MergedBuildingMesh house = porch();
  const std::vector<DrawnTriangle> whole = drawn_triangles(house, house.levels[0]);
  ASSERT_FALSE(whole.empty());

  add_detail_levels(house);

  ASSERT_GT(house.levels.count(), 1U);
  EXPECT_TRUE(drawn_triangles(house, house.levels[0]) == whole);
}

TEST(MergedBuildingMesh, NoVersionReachesBeyondTheHouse) {
  MergedBuildingMesh house = porch();
  const float surface = surface_of(drawn_triangles(house, house.levels[0]));
  add_detail_levels(house);

  for (const DetailLevel& level : house.levels.all()) {
    const std::vector<DrawnTriangle> drawn = drawn_triangles(house, level);
    EXPECT_LT(surface_of(drawn), surface * 1.05F) << level.error;
    const QVector3D reach = house.bounds_half_size +
                            QVector3D(level.error, level.error, level.error) * 1.01F +
                            QVector3D(1.0e-4F, 1.0e-4F, 1.0e-4F);
    for (const DrawnTriangle& triangle : drawn) {
      for (const auto& [x, y, z, color] : triangle) {
        const QVector3D from_middle = QVector3D(x, y, z) - house.bounds_center;
        for (int axis = 0; axis < 3; ++axis) {
          ASSERT_LE(std::abs(from_middle[axis]), reach[axis]) << level.error;
        }
      }
    }
  }
}

TEST(StaticBuildingBatch, InstanceCarriesFourPaletteSlots) {
  const RenderArchetype archetype = two_part_archetype();
  const std::array<QVector3D, 4> palette{QVector3D(0.8F, 0.1F, 0.1F),
                                         QVector3D(0.9F, 0.8F, 0.6F),
                                         QVector3D(0.6F, 0.2F, 0.15F),
                                         QVector3D(0.2F, 0.4F, 0.5F)};
  const std::array<QVector3D, 1> first{palette[0]};
  RenderInstance instance = instance_at(archetype, 0.0F, first);
  instance.palette = palette;
  const BuildingInstanceGpu record = Render::GL::pack_building_instance(instance);
  const std::array<const float*, 4> entries{
      record.palette0, record.palette1, record.palette2, record.palette3};
  for (std::size_t slot = 0; slot < entries.size(); ++slot) {
    EXPECT_FLOAT_EQ(entries[slot][0], palette[slot].x()) << slot;
    EXPECT_FLOAT_EQ(entries[slot][1], palette[slot].y()) << slot;
    EXPECT_FLOAT_EQ(entries[slot][2], palette[slot].z()) << slot;
    EXPECT_GE(entries[slot][3], 0.0F) << "slot " << slot << " must read as set";
  }
  EXPECT_EQ(Render::GL::k_merged_building_palette_capacity, entries.size());

  EXPECT_EQ(offsetof(BuildingInstanceGpu, state), 5U * 4U * sizeof(float));
  EXPECT_EQ(offsetof(BuildingInstanceGpu, palette2), 6U * 4U * sizeof(float));
}

TEST(StaticBuildingBatch, InstancePacksWorldPaletteUnseenAndDamage) {
  const RenderArchetype archetype = two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  RenderInstance instance = instance_at(archetype, 10.0F, palette);

  BuildingInstanceGpu seen = Render::GL::pack_building_instance(instance);
  EXPECT_FLOAT_EQ(seen.model_col0[3], 10.0F);
  EXPECT_FLOAT_EQ(seen.palette0[0], 0.8F);
  EXPECT_FLOAT_EQ(seen.palette0[3],
                  static_cast<float>(Render::classify_material_id(palette[0])));
  EXPECT_LT(seen.palette1[3], 0.0F);
  EXPECT_FLOAT_EQ(seen.state[0], 0.0F);
  EXPECT_FLOAT_EQ(seen.state[1], 0.0F);

  instance.unseen = true;
  instance.damage_material_id = 20;
  BuildingInstanceGpu unseen = Render::GL::pack_building_instance(instance);
  const QVector3D expected = Render::GL::unseen_surface_color(palette[0]);
  EXPECT_FLOAT_EQ(unseen.palette0[0], expected.x());
  EXPECT_FLOAT_EQ(unseen.palette0[3],
                  static_cast<float>(Render::classify_material_id(expected)));
  EXPECT_FLOAT_EQ(unseen.state[0], 20.0F);
  EXPECT_FLOAT_EQ(unseen.state[1], 1.0F);
}

auto baked_two_part_archetype() -> RenderArchetype {
  RenderArchetype archetype = two_part_archetype();
  MergedBuildingMesh merged = build_merged_building_mesh(
      archetype.lods[static_cast<std::size_t>(RenderArchetypeLod::Full)]);
  merged.id = next_merged_mesh_id();
  archetype.merged_full = std::make_shared<const MergedBuildingMesh>(std::move(merged));
  return archetype;
}

TEST(BuildingUpload, AllVisibleRowsUseTheOriginalStorage) {
  const RenderArchetype house = baked_two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;
  batch.begin_frame();
  ASSERT_TRUE(batch.place(instance_at(house, 10.0F, palette)));
  ASSERT_TRUE(batch.place(instance_at(house, 20.0F, palette)));
  batch.finish_frame();

  std::vector<BuildingInstanceGpu> scratch;
  const auto rows = Render::GL::visible_building_rows(batch, scratch);
  ASSERT_EQ(rows.size(), 2U);
  EXPECT_EQ(rows.data(), batch.instances().data());
  EXPECT_TRUE(scratch.empty());
}

TEST(BuildingUpload, VisibleRowsSkipOccludedAndOffscreenCastersInDrawOrder) {
  // Bake the more distant group first so storage order differs from draw order.
  const RenderArchetype shops = baked_two_part_archetype();
  RenderArchetype house = baked_two_part_archetype();
  house.cover.bounds = {.min = {-2.0F, -0.5F, -2.0F}, .max = {2.0F, 1.5F, 2.0F}};
  house.cover.solids = {{.filled = house.cover.bounds, .shell = house.cover.bounds}};
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;
  batch.begin_frame();
  RenderInstance behind = instance_at(house, 0.0F, palette);
  behind.world.translate(0.0F, 0.0F, 20.0F);
  ASSERT_TRUE(batch.place(behind));
  ASSERT_TRUE(batch.place(instance_at(shops, 60.0F, palette)));
  ASSERT_TRUE(batch.place_shadow(instance_at(shops, 90.0F, palette)));
  ASSERT_TRUE(batch.place(instance_at(shops, 20.0F, palette)));
  ASSERT_TRUE(batch.place(instance_at(house, 0.0F, palette)));
  ASSERT_TRUE(batch.place(instance_at(house, 5.0F, palette), 0.5F));
  const OcclusionEye eye{.position = {0.0F, 0.5F, -10.0F},
                         .forward = {0.0F, 0.0F, 1.0F}};
  batch.finish_frame({}, &eye);
  ASSERT_EQ(batch.hidden_count(), 2U);

  std::vector<BuildingInstanceGpu> scratch;
  const auto rows = Render::GL::visible_building_rows(batch, scratch);
  ASSERT_EQ(rows.size(), 4U);
  EXPECT_FLOAT_EQ(rows[0].model_col0[3], 0.0F);
  EXPECT_FLOAT_EQ(rows[0].model_col2[3], 0.0F);
  EXPECT_FLOAT_EQ(rows[1].model_col0[3], 20.0F);
  EXPECT_FLOAT_EQ(rows[2].model_col0[3], 60.0F);
  EXPECT_FLOAT_EQ(rows[3].model_col0[3], 5.0F);
  EXPECT_TRUE(rows[3].is_ghost());
  EXPECT_EQ(batch.instances().size(), 6U);

  batch.begin_frame();
  ASSERT_TRUE(batch.place_shadow(behind));
  batch.finish_frame();
  EXPECT_TRUE(Render::GL::visible_building_rows(batch, scratch).empty());
}

TEST(BuildingUpload, ShadowTransformPreservesTheFullAffineTransform) {
  RenderInstance building;
  building.world.translate(13.0F, -5.0F, 27.0F);
  building.world.rotate(37.0F, 1.0F, 2.0F, 3.0F);
  building.world.scale(2.0F, 3.0F, 4.0F);
  const auto transform =
      Render::GL::shadow_transform(Render::GL::pack_building_instance(building));
  for (int col = 0; col < 3; ++col) {
    for (int row = 0; row < 3; ++row) {
      EXPECT_FLOAT_EQ(transform[4 * col + row], building.world(row, col));
    }
    EXPECT_FLOAT_EQ(transform[4 * col + 3], building.world(col, 3));
  }
}

TEST(StaticBuildingBatch, UnbakedBuildingsAreNeverMergedWhileRendering) {
  const RenderArchetype archetype = two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;
  batch.begin_frame();
  EXPECT_FALSE(batch.place(instance_at(archetype, 0.0F, palette)));
  EXPECT_FALSE(batch.place_shadow(instance_at(archetype, 0.0F, palette)));
  batch.finish_frame();
  EXPECT_EQ(archetype.merged_full, nullptr);
  EXPECT_TRUE(batch.draws().empty());
}

TEST(StaticBuildingBatch, OffscreenCastersFollowVisibleBuildingsInTheSameDraw) {
  const RenderArchetype house = baked_two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;
  batch.begin_frame();
  ASSERT_TRUE(batch.place_shadow(instance_at(house, 5.0F, palette)));
  ASSERT_TRUE(batch.place(instance_at(house, 20.0F, palette)));
  const OcclusionEye eye{.position = {0.0F, 1.0F, 0.0F}};
  batch.finish_frame({}, &eye);

  ASSERT_EQ(batch.draws().size(), 1U);
  const StaticBatchDraw& draw = batch.draws().front();
  EXPECT_EQ(draw.count, 2U);
  EXPECT_EQ(draw.seen, 1U);
  ASSERT_EQ(batch.instances().size(), 2U);
  EXPECT_FLOAT_EQ(batch.instances()[0].model_col0[3], 20.0F);
  EXPECT_FLOAT_EQ(batch.instances()[1].model_col0[3], 5.0F);
  EXPECT_FALSE(batch.instances()[1].is_ghost());
  EXPECT_FALSE(batch.shadow_hidden(1, {0.6F, 0.8F, 0.0F}, 0.2F, 0.0F));
}

TEST(StaticBuildingBatch, ShadowOnlyDrawsExcludeGhostsAndUnseenBuildings) {
  const RenderArchetype house = baked_two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;
  batch.begin_frame();
  RenderInstance ghost = instance_at(house, 10.0F, palette);
  ghost.alpha_multiplier = 0.5F;
  EXPECT_FALSE(batch.place_shadow(ghost));
  RenderInstance unseen = instance_at(house, 15.0F, palette);
  unseen.unseen = true;
  EXPECT_FALSE(batch.place_shadow(unseen));
  ASSERT_TRUE(batch.place_shadow(instance_at(house, 20.0F, palette)));
  batch.finish_frame();
  ASSERT_EQ(batch.draws().size(), 1U);
  EXPECT_EQ(batch.draws()[0].count, 1U);
  EXPECT_EQ(batch.draws()[0].seen, 0U);

  batch.begin_frame();
  ASSERT_TRUE(batch.place(instance_at(house, 20.0F, palette)));
  batch.finish_frame();
  ASSERT_EQ(batch.draws().size(), 1U);
  EXPECT_EQ(batch.draws()[0].count, 1U);
  EXPECT_EQ(batch.draws()[0].seen, 1U);
}

TEST(StaticBuildingBatch, BakedBuildingsJoinOnTheirFirstFrameAndGroupByArchetype) {
  const RenderArchetype first = baked_two_part_archetype();
  const RenderArchetype second = baked_two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;

  batch.begin_frame();
  for (std::uint32_t id = 1; id <= 4; ++id) {
    const RenderArchetype& archetype = (id % 2U == 0U) ? first : second;
    EXPECT_TRUE(
        batch.place(instance_at(archetype, static_cast<float>(id) * 20.0F, palette)));
  }
  batch.finish_frame();

  ASSERT_NE(first.merged_full, nullptr);
  ASSERT_NE(second.merged_full, nullptr);
  ASSERT_EQ(batch.draws().size(), 2U);
  EXPECT_NE(batch.draws()[0].mesh, batch.draws()[1].mesh);
  EXPECT_EQ(batch.instances().size(), 4U);
  EXPECT_EQ(batch.bounds().size(), 4U);
  for (const StaticBatchDraw& draw : batch.draws()) {
    EXPECT_EQ(draw.count, 2U);
    EXPECT_EQ(draw.default_texture, fake_texture());
  }
  EXPECT_EQ(batch.draws()[1].first, 2U);

  batch.begin_frame();
  batch.finish_frame();
  EXPECT_TRUE(batch.draws().empty());
  EXPECT_TRUE(batch.instances().empty());
}

TEST(StaticBuildingBatch, PreviewsAndGhostsDrawTheBakedMesh) {
  const RenderArchetype archetype = baked_two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;
  batch.begin_frame();
  RenderInstance preview = instance_at(archetype, 0.0F, palette);
  preview.default_texture = nullptr;
  EXPECT_TRUE(batch.place(preview));
  EXPECT_TRUE(batch.place(instance_at(archetype, 10.0F, palette), 0.5F));
  batch.finish_frame();
  ASSERT_EQ(batch.instances().size(), 2U);
  float opaque = -1.0F;
  float ghost = -1.0F;
  for (const BuildingInstanceGpu& record : batch.instances()) {
    (record.model_col0[3] > 5.0F ? ghost : opaque) = record.state[2];
  }
  EXPECT_FLOAT_EQ(opaque, 0.0F);
  EXPECT_FLOAT_EQ(ghost, 0.5F);
}

TEST(StaticBuildingBatch, GhostsDrawSeparatelyAfterTheOpaqueBuildings) {
  const RenderArchetype archetype = baked_two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;
  batch.begin_frame();
  EXPECT_TRUE(batch.place(instance_at(archetype, 10.0F, palette), 0.5F));
  EXPECT_TRUE(batch.place(instance_at(archetype, 0.0F, palette)));
  EXPECT_TRUE(batch.place(instance_at(archetype, 20.0F, palette)));
  batch.finish_frame();

  ASSERT_EQ(batch.draws().size(), 2U);
  const StaticBatchDraw& opaque = batch.draws()[0];
  const StaticBatchDraw& ghost = batch.draws()[1];
  EXPECT_FALSE(opaque.ghost);
  EXPECT_EQ(opaque.count, 2U);
  EXPECT_TRUE(ghost.ghost);
  EXPECT_EQ(ghost.count, 1U);
  EXPECT_EQ(ghost.first, 2U);
  EXPECT_FLOAT_EQ(batch.instances()[ghost.first].state[2], 0.5F);
}

// What is painted first covers what stands behind it before that is painted at all.
TEST(StaticBuildingBatch, WhatStandsNearestIsDrawnFirstAndGhostsLast) {
  const RenderArchetype house = baked_two_part_archetype();
  const RenderArchetype tower = baked_two_part_archetype();
  const std::array<QVector3D, 1> palette{QVector3D(0.8F, 0.1F, 0.1F)};
  StaticBuildingBatch batch;
  const auto order_seen_from = [&](float x) {
    batch.begin_frame();
    EXPECT_TRUE(batch.place(instance_at(house, 60.0F, palette)));
    EXPECT_TRUE(batch.place(instance_at(house, 20.0F, palette)));
    EXPECT_TRUE(batch.place(instance_at(tower, 40.0F, palette)));
    EXPECT_TRUE(batch.place(instance_at(tower, x, palette), 0.5F));
    const OcclusionEye eye{.position = {x, 1.0F, 0.0F}};
    batch.finish_frame({}, &eye);
    std::vector<float> places;
    for (const std::uint32_t index : batch.front_to_back()) {
      const StaticBatchDraw& draw = batch.draws()[index];
      for (std::uint32_t i = 0; i < draw.count; ++i) {
        places.push_back(batch.instances()[draw.first + i].model_col0[3]);
      }
    }
    return places;
  };
  EXPECT_EQ(order_seen_from(0.0F), (std::vector<float>{20.0F, 60.0F, 40.0F, 0.0F}))
      << "a kind of building takes its turn when its nearest one does";
  EXPECT_EQ(order_seen_from(100.0F), (std::vector<float>{60.0F, 20.0F, 40.0F, 100.0F}));
  EXPECT_EQ(order_seen_from(41.0F), (std::vector<float>{40.0F, 60.0F, 20.0F, 41.0F}));
}

TEST(StaticBuildingBatch, UnseenSubmitterMarksForwardedInstances) {
  struct Capture final : Render::GL::ISubmitter {
    RenderInstance last;
    void render_instance(const RenderInstance& instance) override { last = instance; }
    void mesh(Render::GL::Mesh*,
              const QMatrix4x4&,
              const QVector3D&,
              Texture*,
              float,
              int) override {}
    void cylinder(
        const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
    void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
    void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
    void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {}
    void healing_beam(const QVector3D&,
                      const QVector3D&,
                      const QVector3D&,
                      float,
                      float,
                      float,
                      float) override {}
    void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {
    }
    void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {
    }
    void
    stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {}
    void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {}
  };

  Capture capture;
  Render::GL::UnseenSubmitter unseen(capture);
  RenderInstance instance;
  instance.damage_material_id = 10;
  unseen.render_instance(instance);

  EXPECT_TRUE(capture.last.unseen);
  EXPECT_EQ(capture.last.damage_material_id, 10);
}

} // namespace
