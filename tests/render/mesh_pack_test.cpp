#include <QTemporaryDir>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "render/cache/mesh_pack.h"

namespace {

using Render::MeshPack::Archive;
using Render::MeshPack::Model;

constexpr std::uint32_t k_family = 0x54534554U;

struct Corner {
  std::array<float, 2> position{};
  std::uint32_t mark{0};

  auto operator==(const Corner&) const -> bool = default;
};

auto model_of(std::string name, std::uint32_t corners) -> Model<Corner> {
  Model<Corner> model;
  model.name = std::move(name);
  std::mt19937 random(corners);
  for (std::uint32_t i = 0; i < corners; ++i) {
    model.shape.corners.push_back({.position = {static_cast<float>(i), -0.5F},
                                   .mark = static_cast<std::uint32_t>(random())});
  }
  // From one end of the list to the other and back, as no real model would.
  for (std::uint32_t i = 0; i < corners; ++i) {
    model.shape.indices.push_back(i % 2U == 0U ? i : corners - i);
  }
  return model;
}

class MeshPackTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(folder.isValid());
    file = std::filesystem::path(folder.path().toStdString()) / "test.pack";
    models = {model_of("large", 5000U), model_of("small", 3U)};
    ASSERT_TRUE(
        Render::MeshPack::write<Corner>({.file = file}, k_family, models, error))
        << error;
  }

  auto open() -> std::optional<Archive> {
    return Archive::open(file, k_family, sizeof(Corner), error);
  }

  QTemporaryDir folder;
  std::filesystem::path file;
  std::vector<Model<Corner>> models;
  std::string error;
};

TEST_F(MeshPackTest, EveryModelComesBackAsItWas) {
  const auto pack = open();
  ASSERT_TRUE(pack.has_value()) << error;
  ASSERT_EQ(pack->table().size(), models.size());
  for (const auto& model : models) {
    const auto entry = pack->table().find(model.name);
    ASSERT_NE(entry, pack->table().end()) << model.name;
    const auto shape = pack->unpack<Corner>(entry->second, error);
    ASSERT_TRUE(shape.has_value()) << error;
    EXPECT_TRUE(shape->corners == model.shape.corners) << model.name;
    EXPECT_EQ(shape->indices, model.shape.indices) << model.name;
  }
}

TEST_F(MeshPackTest, TwoLevelsKeepTheSmallerFrameForEachModel) {
  Render::MeshPack::Target target{
      .file = file, .sidecar = file.string() + ".sha256", .compression_level = 19};
  const auto write = [&] {
    return Render::MeshPack::write<Corner>(target, k_family, models, error);
  };
  ASSERT_TRUE(write()) << error;
  const auto high = open();
  ASSERT_TRUE(high.has_value()) << error;
  target.compression_level = 6;
  ASSERT_TRUE(write()) << error;
  const auto low = open();
  ASSERT_TRUE(low.has_value()) << error;

  // Use the same sidecar. Adding the second level must invalidate the old pack.
  target.alternate_compression_level = 19;
  ASSERT_TRUE(write()) << error;
  const auto best = open();
  ASSERT_TRUE(best.has_value()) << error;
  for (const auto& model : models) {
    const auto& entry = best->table().at(model.name);
    EXPECT_EQ(entry.packed_bytes,
              std::min(low->table().at(model.name).packed_bytes,
                       high->table().at(model.name).packed_bytes));
    const auto shape = best->unpack<Corner>(entry, error);
    ASSERT_TRUE(shape.has_value()) << error;
    EXPECT_EQ(shape->corners, model.shape.corners);
    EXPECT_EQ(shape->indices, model.shape.indices);
  }
}

TEST_F(MeshPackTest, TheSameModelUnderSeveralNamesIsStoredOnce) {
  const auto before = std::filesystem::file_size(file);
  models.push_back(models.front());
  models.back().name = "large, too";
  models.back().levels = {{.index_count = 3U, .error = 0.5F}};
  ASSERT_TRUE(Render::MeshPack::write<Corner>({.file = file}, k_family, models, error))
      << error;
  EXPECT_LT(std::filesystem::file_size(file), before + 200U);

  const auto pack = open();
  ASSERT_TRUE(pack.has_value()) << error;
  const auto& large = pack->table().at("large");
  const auto& other = pack->table().at("large, too");
  EXPECT_EQ(large.offset, other.offset);
  EXPECT_NE(large.offset, pack->table().at("small").offset);
  EXPECT_TRUE(large.levels.empty()) << "what the table says is each one's own";
  ASSERT_EQ(other.levels.size(), 1U);
  EXPECT_TRUE(pack->unpack<Corner>(other, error)->corners == models[0].shape.corners);
}

TEST_F(MeshPackTest, APackOfAnotherMakeIsRefused) {
  EXPECT_FALSE(Archive::open(file, k_family + 1U, sizeof(Corner), error).has_value());
  EXPECT_FALSE(Archive::open(file, k_family, sizeof(Corner) + 4U, error).has_value());
  EXPECT_FALSE(Archive::open(file.string() + ".gone", k_family, sizeof(Corner), error));
  EXPECT_TRUE(open().has_value());
}

TEST_F(MeshPackTest, ACutOffPackIsRefusedWhereverItEnds) {
  const auto whole = std::filesystem::file_size(file);
  for (const auto kept :
       {whole - 1U, whole / 2U, std::uintmax_t{60U}, std::uintmax_t{10U}}) {
    std::filesystem::resize_file(file, kept);
    EXPECT_FALSE(open().has_value()) << kept << " bytes of " << whole;
  }
}

} // namespace
