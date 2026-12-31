#include <QCoreApplication>
#include <QTemporaryDir>

#include <cstddef>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "render/cache/mesh_pack.h"
#include "render/cache/static_mesh_pack.h"
#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_library.h"
#include "render/geom/packed_corner.h"

namespace {

using namespace Render::GL;

auto sample_mesh() -> MergedBuildingMesh {
  MergedBuildingMesh mesh;
  mesh.name = "a/normal";
  for (int i = 0; i < 4; ++i) {
    mesh.vertices.push_back(MergedBuildingVertex{
        .position = {static_cast<float>(i), 1.0F, 2.0F},
        .normal = pack_direction({0.0F, 1.0F, 0.0F}),
        .tex_coord = {0.25F, 0.75F},
        .color = pack_color({0.1F, 0.2F, 0.3F}),
        .material = {-1, 1, 2, 3},
    });
  }
  mesh.indices = {0U, 1U, 2U, 2U, 1U, 3U};
  mesh.levels = DetailLevels(3U);
  mesh.levels.add_coarser(
      {.first_index = 3U, .index_count = 3U, .closed_count = 3U, .error = 0.25F});
  measure_extent(mesh);
  return mesh;
}

// A pack in a folder of its own.
class StaticMeshPackFile : public ::testing::Test {
protected:
  void SetUp() override { ASSERT_TRUE(folder.isValid()); }

  auto write(const MergedBuildingMesh& mesh) -> bool {
    return write_static_mesh_pack({.file = file()}, std::span(&mesh, 1), error);
  }
  auto open() -> std::optional<Render::MeshPack::Archive> {
    return Render::MeshPack::Archive::open(
        file(), k_static_mesh_pack_magic, sizeof(MergedBuildingVertex), error);
  }
  [[nodiscard]] auto file() const -> std::filesystem::path {
    return std::filesystem::path(folder.path().toStdString()) / "sample.smpk";
  }

  QTemporaryDir folder;
  std::string error;
};

} // namespace

TEST_F(StaticMeshPackFile, KeepsEverythingAboutAModel) {
  const MergedBuildingMesh written = sample_mesh();
  ASSERT_TRUE(write(written)) << error;
  const auto pack = open();
  ASSERT_TRUE(pack.has_value()) << error;
  ASSERT_EQ(pack->table().size(), 1U);

  const auto& [name, entry] = *pack->table().begin();
  EXPECT_EQ(name, written.name);
  ASSERT_EQ(entry.levels.size(), 2U);
  EXPECT_EQ(entry.levels[0].index_count, 3U);
  EXPECT_EQ(entry.levels[1].first_index, 3U);
  EXPECT_EQ(entry.levels[1].closed_count, 3U);
  EXPECT_FLOAT_EQ(entry.levels[1].error, 0.25F);
  EXPECT_FLOAT_EQ(entry.extent.centre[0], 1.5F);
  EXPECT_FLOAT_EQ(entry.extent.half_size[0], 1.5F);
  EXPECT_FLOAT_EQ(entry.extent.radius, 1.5F);

  const auto shape = pack->unpack<MergedBuildingVertex>(entry, error);
  ASSERT_TRUE(shape.has_value()) << error;
  EXPECT_EQ(shape->indices, written.indices);
  ASSERT_EQ(shape->corners.size(), written.vertices.size());
  for (std::size_t i = 0; i < shape->corners.size(); ++i) {
    EXPECT_EQ(shape->corners[i].position, written.vertices[i].position) << i;
    EXPECT_EQ(shape->corners[i].normal, written.vertices[i].normal) << i;
    EXPECT_EQ(shape->corners[i].tex_coord, written.vertices[i].tex_coord) << i;
    EXPECT_EQ(shape->corners[i].color, written.vertices[i].color) << i;
    EXPECT_EQ(shape->corners[i].material, written.vertices[i].material) << i;
  }
}

TEST_F(StaticMeshPackFile, AModelThatIsNotWholeIsNotServed) {
  ASSERT_TRUE(write(sample_mesh())) << error;
  std::filesystem::resize_file(file(), std::filesystem::file_size(file()) - 1U);
  EXPECT_FALSE(open().has_value());

  MergedBuildingMesh broken = sample_mesh();
  broken.indices.back() = 99U;
  ASSERT_TRUE(write(broken)) << error;
  const auto pack = open();
  ASSERT_TRUE(pack.has_value()) << error;
  EXPECT_FALSE(
      pack->unpack<MergedBuildingVertex>(pack->table().begin()->second, error));
}

TEST(StaticMeshPack, CatalogNamesAreTheBuildingNames) {
  for (const auto& entry : building_archetype_catalog()) {
    EXPECT_EQ(entry.build(BuildingState::Normal).name(), entry.name)
        << "the renderer looks the building up by its catalog name";
  }
}

TEST(StaticMeshPack, PrefersBakedAssetsBesideTheExecutable) {
  const std::filesystem::path executable_assets =
      std::filesystem::path(QCoreApplication::applicationDirPath().toStdString()) /
      "assets/meshes";
  ASSERT_TRUE(std::filesystem::is_directory(executable_assets));
  EXPECT_EQ(find_baked_mesh_directory("assets/meshes").lexically_normal(),
            executable_assets.lexically_normal());
}

TEST(StaticMeshPack, ShippedBuildingPackHasEveryCatalogBuilding) {
  auto& library = StaticMeshLibrary::instance();
  for (const auto& entry : building_archetype_catalog()) {
    for (const BuildingState state :
         {BuildingState::Normal, BuildingState::Damaged, BuildingState::Destroyed}) {
      EXPECT_NE(library.find(building_mesh_key(entry.name, state)), nullptr)
          << building_mesh_key(entry.name, state) << " is not baked";
    }
  }
}

TEST(StaticMeshPack, ShippedBuildingPackMatchesTheCatalog) {
  std::string error;
  const auto shipped = Render::MeshPack::Archive::open(
      "assets/meshes/" + std::string(k_building_mesh_pack),
      k_static_mesh_pack_magic,
      sizeof(MergedBuildingVertex),
      error);
  ASSERT_TRUE(shipped.has_value())
      << "assets/meshes/buildings.smpk " << error << "; build bake_creature_assets";

  const std::vector<MergedBuildingMesh> fresh = bake_building_meshes();
  EXPECT_EQ(shipped->table().size(), fresh.size());
  std::set<std::string> names;
  for (const MergedBuildingMesh& mesh : fresh) {
    EXPECT_TRUE(names.insert(mesh.name).second) << "duplicate " << mesh.name;
    const auto found = shipped->table().find(mesh.name);
    ASSERT_NE(found, shipped->table().end()) << mesh.name;
    EXPECT_EQ(found->second.corner_count, mesh.vertices.size()) << mesh.name;
    EXPECT_EQ(found->second.index_count, mesh.indices.size()) << mesh.name;
    EXPECT_TRUE(mesh.dynamic_draws.empty()) << mesh.name;
    EXPECT_FALSE(mesh.empty()) << mesh.name;
  }
}

TEST(StaticMeshPack, LibraryServesTheShippedBakeAndAddedMeshes) {
  auto& library = StaticMeshLibrary::instance();
  const auto home =
      library.find(building_mesh_key("roman_home", BuildingState::Normal));
  ASSERT_NE(home, nullptr) << "the library opens assets/meshes on first use";
  EXPECT_FALSE(home->empty());
  EXPECT_GT(home->bounds_radius, 0.0F);

  library.add("static_mesh_pack_test/sample", sample_mesh());
  const auto sample = library.find("static_mesh_pack_test/sample");
  ASSERT_NE(sample, nullptr);
  EXPECT_NE(sample->id, home->id);
  EXPECT_EQ(library.find("static_mesh_pack_test/missing"), nullptr);
}

TEST(StaticMeshPack, CornersAreInMemoryOnlyAsLongAsSomebodyHoldsThem) {
  auto& library = StaticMeshLibrary::instance();
  const auto name = building_mesh_key("roman_home", BuildingState::Normal);
  const auto home = library.find(name);
  ASSERT_NE(home, nullptr);
  EXPECT_TRUE(home->vertices.empty());
  EXPECT_TRUE(home->indices.empty());

  auto whole = library.load(name);
  ASSERT_NE(whole, nullptr);
  EXPECT_EQ(whole->id, home->id);
  EXPECT_FALSE(whole->vertices.empty());
  EXPECT_GE(whole->indices.size(), home->levels[0].index_count);

  const std::weak_ptr<const MergedBuildingMesh> held = whole;
  whole.reset();
  EXPECT_TRUE(held.expired());
}
