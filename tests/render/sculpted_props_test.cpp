#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <ranges>
#include <span>
#include <string_view>

#include "game/map/map_definition.h"
#include "render/cache/static_mesh_pack.h"
#include "render/geom/props/sculpted_props.h"
#include "render/geom/sculpt/mesh.h"

namespace {

using Game::Map::WorldProp;
using Render::GL::k_sculpted_prop_names;
using Render::GL::SculptedProp;
using Render::GL::StaticMeshLibrary;

struct Extent {
  float bottom{1.0F};
  float top{-1.0F};
};

// Of the finest version. The coarser ones are drawn only where nobody can tell.
auto extent_of(std::string_view name) -> Extent {
  Extent extent;
  auto const mesh = StaticMeshLibrary::instance().load(name);
  if (mesh == nullptr) {
    return extent;
  }
  auto const& finest = mesh->levels[0];
  for (std::uint32_t const corner :
       std::span(mesh->indices).subspan(finest.first_index, finest.index_count)) {
    float const y = mesh->vertices[corner].position[1];
    extent.bottom = std::min(extent.bottom, y);
    extent.top = std::max(extent.top, y);
  }
  return extent;
}

TEST(SculptedProps, EveryOneIsBakedWithVersionsForADistance) {
  for (std::string_view const name : k_sculpted_prop_names) {
    auto const mesh = StaticMeshLibrary::instance().find(name);
    ASSERT_NE(mesh, nullptr) << name << " is not baked; build bake_creature_assets";
    ASSERT_GT(mesh->levels.count(), 2U) << name;
    auto const levels = mesh->levels.all();
    EXPECT_LT(levels.front().index_count / 3U, 8800U)
        << name << " costs more than the props around it can afford";
    EXPECT_LT(levels.back().index_count * 3U, levels.front().index_count)
        << name << " stays expensive however far away it stands";
  }
}

TEST(SculptedProps, NoneFloatsAboveTheGround) {
  for (std::string_view const name : k_sculpted_prop_names) {
    Extent const extent = extent_of(name);
    EXPECT_LE(extent.bottom, 0.005F) << name << " hangs in the air";
    EXPECT_GT(extent.bottom, -0.12F) << name << " is buried";
  }
}

TEST(SculptedProps, EveryCornerIsOfAMaterialTheShaderKnows) {
  constexpr int k_last = static_cast<int>(Render::GL::Sculpt::Material::SoulFlame);
  for (std::string_view const name : k_sculpted_prop_names) {
    auto const mesh = StaticMeshLibrary::instance().load(name);
    ASSERT_NE(mesh, nullptr) << name;
    EXPECT_FALSE(mesh->vertices.empty()) << name;
    auto const lost = std::ranges::count_if(mesh->vertices, [](auto const& vertex) {
      return vertex.material.back() < 0 || vertex.material.back() > k_last;
    });
    EXPECT_EQ(lost, 0) << name;
  }
}

TEST(SculptedProps, TheDeadAndCarthageBurnSoulFire) {
  using Render::GL::Sculpt::Material;
  auto const burns = [](SculptedProp prop, Material fire) {
    auto const mesh = StaticMeshLibrary::instance().load(name_of(prop));
    return mesh != nullptr &&
           std::ranges::any_of(mesh->vertices, [fire](auto const& vertex) {
             return vertex.material.back() == static_cast<int>(fire);
           });
  };
  for (auto const prop : {SculptedProp::Graves,
                          SculptedProp::Mausoleum,
                          SculptedProp::StatueGuardian,
                          SculptedProp::StatueBaal,
                          SculptedProp::StatueTanit}) {
    EXPECT_TRUE(burns(prop, Material::SoulFlame)) << static_cast<int>(prop);
    EXPECT_FALSE(burns(prop, Material::Flame)) << static_cast<int>(prop);
  }
  EXPECT_TRUE(burns(SculptedProp::StatueMinerva, Material::Flame));
  EXPECT_FALSE(burns(SculptedProp::StatueMinerva, Material::SoulFlame));
}

// The commander's camera rises over a prop by the height the map code declares.
TEST(SculptedProps, NoneIsTallerThanTheHeightItDeclares) {
  struct Case {
    WorldProp::Type type;
    std::span<const SculptedProp> props;
    // How far wings, a spear or roots, which hide nobody, may stick out above that.
    float thin{0.0F};
  };
  constexpr std::array k_ruins{SculptedProp::RuinedTemple};
  constexpr std::array k_home{SculptedProp::AbandonedHome};
  constexpr std::array k_graves{SculptedProp::Graves};
  constexpr std::array k_mausoleum{SculptedProp::Mausoleum};
  constexpr std::array k_dead_tree{SculptedProp::FallenTree};
  for (Case const& one : {Case{WorldProp::Type::Statue, Render::GL::k_statues, 0.30F},
                          Case{WorldProp::Type::Ruins, k_ruins},
                          Case{WorldProp::Type::AbandonedHome, k_home},
                          Case{WorldProp::Type::Graves, k_graves},
                          Case{WorldProp::Type::Mausoleum, k_mausoleum},
                          Case{WorldProp::Type::DeadTree, k_dead_tree, 0.17F}}) {
    float tallest = 0.0F;
    for (SculptedProp const prop : one.props) {
      tallest = std::max(tallest, extent_of(name_of(prop)).top);
    }
    float const declared = Game::Map::world_prop_model_height(one.type);
    EXPECT_LE(tallest, declared + one.thin + 0.01F) << name_of(one.props.front());
    EXPECT_GE(tallest, declared - 0.05F) << name_of(one.props.front());
  }
}

} // namespace
