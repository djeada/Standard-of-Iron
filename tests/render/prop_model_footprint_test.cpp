

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <span>
#include <string_view>
#include <vector>

#include "game/map/map_definition.h"
#include "render/cache/static_mesh_pack.h"
#include "render/geom/props/cursed_gold_vein_mesh.h"
#include "render/geom/props/magic_shrine_parts.h"
#include "render/geom/props/prop_parts.h"
#include "render/geom/props/sculpted_props.h"
#include "render/geom/props/supply_cart_parts.h"
#include "render/geom/props/tent_mesh.h"
#include "render/geom/props/weapon_rack_parts.h"

namespace {

using Game::Map::WorldProp;
using namespace Render::GL::BackendPipelines;
using Render::GL::SculptedProp;

struct GroundReach {
  float x = 0.0F;
  float z = 0.0F;

  void widen(float reach_x, float reach_z) {
    x = std::max(x, std::abs(reach_x));
    z = std::max(z, std::abs(reach_z));
  }
};

void take(GroundReach& reach, const PropBoxPart& part) {
  reach.widen(part.lo.x, part.lo.z);
  reach.widen(part.hi.x, part.hi.z);
}

void take(GroundReach& reach, const PropBeamPart& part) {
  float const spread = std::max(part.half_width, part.half_depth);
  reach.widen(std::abs(part.a.x) + spread, std::abs(part.a.z) + spread);
  reach.widen(std::abs(part.b.x) + spread, std::abs(part.b.z) + spread);
}

void take(GroundReach& reach, const PropLimbPart& part) {
  float const spread = std::max(part.r0, part.r1);
  reach.widen(std::abs(part.a.x) + spread, std::abs(part.a.z) + spread);
  reach.widen(std::abs(part.b.x) + spread, std::abs(part.b.z) + spread);
}

void take(GroundReach& reach, const PropTaperPart& part) {
  float const spread = std::max(part.r0, part.r1);
  reach.widen(std::abs(part.cx) + spread, std::abs(part.cz) + spread);
}

template <typename Parts>
void widest(GroundReach& reach, const Parts& parts) {
  for (auto const& part : parts) {
    take(reach, part);
  }
}

template <typename... Parts>
auto model_reach(const Parts&... parts) -> GroundReach {
  GroundReach reach;
  (widest(reach, parts), ...);
  return reach;
}

struct MeasuredProp {
  std::string_view name;
  WorldProp::Type type;
  GroundReach reach;
};

auto baked_reach(std::span<const SculptedProp> props) -> GroundReach {
  GroundReach reach;
  for (SculptedProp const prop : props) {
    auto const mesh = Render::GL::StaticMeshLibrary::instance().load(name_of(prop));
    if (mesh == nullptr) {
      ADD_FAILURE() << name_of(prop) << " is not baked; build bake_creature_assets";
      continue;
    }
    auto const& finest = mesh->levels[0];
    for (std::uint32_t const corner :
         std::span(mesh->indices).subspan(finest.first_index, finest.index_count)) {
      auto const& at = mesh->vertices[corner].position;
      reach.widen(at[0], at[2]);
    }
  }
  return reach;
}

auto baked_reach(SculptedProp prop) -> GroundReach {
  return baked_reach({&prop, 1});
}

auto cursed_gold_vein_reach() -> GroundReach {
  GroundReach reach;
  for (auto const& vertex : build_cursed_gold_vein_mesh().vertices) {
    reach.widen(vertex.first.x(), vertex.first.z());
  }
  return reach;
}

auto tent_reach() -> GroundReach {
  GroundReach reach;
  for (auto const& vertex : build_tent_mesh().vertices) {
    reach.widen(vertex.first.x(), vertex.first.z());
  }
  return reach;
}

auto measured_props() -> std::vector<MeasuredProp> {
  return {
      {"ruins", WorldProp::Type::Ruins, baked_reach(SculptedProp::RuinedTemple)},
      {"abandoned_home",
       WorldProp::Type::AbandonedHome,
       baked_reach(SculptedProp::AbandonedHome)},
      {"magic_shrine",
       WorldProp::Type::MagicShrine,
       model_reach(MagicShrineParts::k_magic_shrine_boxes,
                   MagicShrineParts::k_magic_shrine_tapers,
                   MagicShrineParts::k_magic_shrine_limbs,
                   MagicShrineParts::k_magic_shrine_beams)},
      {"cursed_gold_vein", WorldProp::Type::CursedGoldVein, cursed_gold_vein_reach()},
      {"supply_cart",
       WorldProp::Type::SupplyCart,
       model_reach(SupplyCartParts::k_supply_cart_boxes,
                   SupplyCartParts::k_supply_cart_beams,
                   SupplyCartParts::k_supply_cart_tapers)},
      {"weapon_rack",
       WorldProp::Type::WeaponRack,
       model_reach(WeaponRackParts::k_weapon_rack_boxes,
                   WeaponRackParts::k_weapon_rack_beams,
                   WeaponRackParts::k_weapon_rack_tapers)},
      {"statue", WorldProp::Type::Statue, baked_reach(Render::GL::k_statues)},
      {"tent", WorldProp::Type::Tent, tent_reach()},
      {"dead_tree", WorldProp::Type::DeadTree, baked_reach(SculptedProp::FallenTree)},
      {"graves", WorldProp::Type::Graves, baked_reach(SculptedProp::Graves)},
      {"mausoleum", WorldProp::Type::Mausoleum, baked_reach(SculptedProp::Mausoleum)},
  };
}

} // namespace

constexpr float k_extent_epsilon = 1.0e-4F;

TEST(PropModelFootprintTest, EveryPropDeclaresAnExtentItsModelFitsInside) {
  for (auto const& prop : measured_props()) {
    auto const declared = Game::Map::world_prop_model_half_extents(prop.type);
    EXPECT_GE(declared.x + k_extent_epsilon, prop.reach.x)
        << prop.name << " draws out to " << prop.reach.x
        << " along x but declares a half extent of " << declared.x
        << "; the navigation grid would leave " << (prop.reach.x - declared.x)
        << " units of visible structure open ground";
    EXPECT_GE(declared.z + k_extent_epsilon, prop.reach.z)
        << prop.name << " draws out to " << prop.reach.z
        << " along z but declares a half extent of " << declared.z
        << "; the navigation grid would leave " << (prop.reach.z - declared.z)
        << " units of visible structure open ground";
  }
}

TEST(PropModelFootprintTest, NoPropBlocksFarMoreGroundThanItDraws) {
  for (auto const& prop : measured_props()) {
    auto const declared = Game::Map::world_prop_model_half_extents(prop.type);
    EXPECT_LE(declared.x, prop.reach.x * 1.5F + 0.1F)
        << prop.name << " blocks " << declared.x << " along x while drawing only "
        << prop.reach.x;
    EXPECT_LE(declared.z, prop.reach.z * 1.5F + 0.1F)
        << prop.name << " blocks " << declared.z << " along z while drawing only "
        << prop.reach.z;
  }
}

TEST(PropModelFootprintTest, GroundFractionFollowsTheModelExceptForCanopies) {
  for (auto const& prop : measured_props()) {
    ASSERT_FALSE(Game::Map::world_prop_blocks_only_its_stem(prop.type))
        << prop.name << " is not a canopy prop";
  }

  for (auto const type : {WorldProp::Type::PineTree,
                          WorldProp::Type::OliveTree,
                          WorldProp::Type::CypressTree,
                          WorldProp::Type::PalmTree}) {
    EXPECT_TRUE(Game::Map::world_prop_blocks_only_its_stem(type));
    EXPECT_LT(Game::Map::world_prop_ground_fraction(type),
              Game::Map::world_prop_model_half_extent(type))
        << "a tree that blocks its whole crown seals the woodland";
  }

  EXPECT_FALSE(Game::Map::world_prop_blocks_only_its_stem(WorldProp::Type::DeadTree))
      << "a fallen log lies on the ground; there is no crown to walk under";
}

TEST(PropModelFootprintTest, ASoldierPassesBetweenTreesACompanyGoesRound) {
  // Two olives two and a half metres apart, as an orchard plants them. One
  // man fits between the trunks; the ground a whole company is routed over
  // stays shut, as it was.
  constexpr float k_scale = 0.9F;
  constexpr float k_soldier = 0.3F;
  constexpr float k_row_gap = 2.5F;
  auto const trunk =
      Game::Map::world_prop_ground_half_extents(WorldProp::Type::OliveTree, k_scale);
  auto const berth = Game::Map::world_prop_navigation_half_extents(
      WorldProp::Type::OliveTree, k_scale);
  EXPECT_LT(trunk.x, berth.x);
  EXPECT_GT(k_row_gap, 2.0F * (trunk.x + k_soldier))
      << "an orchard row is a wall to the soldiers of a company that walks through it";

  for (auto const type : {WorldProp::Type::PineTree,
                          WorldProp::Type::OliveTree,
                          WorldProp::Type::CypressTree,
                          WorldProp::Type::PalmTree}) {
    auto const stem = Game::Map::world_prop_ground_half_extents(type, 1.0F);
    // A trunk is round: the same reach along an axis and across the diagonal,
    // whichever way the tree was turned.
    float const along = Game::Map::world_prop_overlap_depth(
        type, 1.0F, 0.0F, 0.0F, 0.7F, stem.x + 0.1F, 0.0F, 0.0F);
    float const across = Game::Map::world_prop_overlap_depth(type,
                                                             1.0F,
                                                             0.0F,
                                                             0.0F,
                                                             0.7F,
                                                             (stem.x + 0.1F) * 0.7071F,
                                                             (stem.x + 0.1F) * 0.7071F,
                                                             0.0F);
    EXPECT_NEAR(along, across, 1.0e-3F);
    EXPECT_LT(along, 0.0F);
    EXPECT_TRUE(
        Game::Map::world_prop_blocks_navigation_at(type, 1.0F, 0.0F, 0.0F, 0.0F));
  }
}

TEST(PropModelFootprintTest, ARectangularPropDoesNotBlockItsShortFlank) {

  auto const ruins =
      Game::Map::world_prop_ground_half_extents(WorldProp::Type::Ruins, 1.0F);
  EXPECT_GT(ruins.x, ruins.z * 1.2F) << "the ruins body has stopped being a rectangle";

  constexpr float k_off_the_flank = 2.4F;
  EXPECT_LE(
      Game::Map::world_prop_overlap_depth(
          WorldProp::Type::Ruins, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, k_off_the_flank, 0.0F),
      0.0F)
      << "open ground beside a ruin is still being reserved";
  EXPECT_GT(Game::Map::world_prop_overlap_depth(
                WorldProp::Type::Ruins, 1.0F, 0.0F, 0.0F, 0.0F, 2.6F, 1.9F, 0.0F),
            0.0F)
      << "the plinth corner is still unclaimed, so scatter may stand on it";
}

TEST(PropModelFootprintTest, TheGuardCoversEveryPropThatBlocksGround) {
  auto const props = measured_props();
  EXPECT_EQ(props.size(), 11U) << "a prop was added to or removed from render/geom "
                                  "without updating this guard";
  for (auto const& prop : props) {
    EXPECT_GT(prop.reach.x, 0.0F) << prop.name << " measured as having no width at all";
    EXPECT_GT(prop.reach.z, 0.0F) << prop.name << " measured as having no depth at all";
  }
}

TEST(PropModelFootprintTest, AWalkedBodyIsStoppedOnlyInsideTheModelsOwnBox) {
  for (auto const& prop : measured_props()) {
    auto const full = Game::Map::world_prop_model_half_extents(prop.type);
    for (auto const& box : Game::Map::world_prop_walker_boxes(prop.type)) {
      EXPECT_GE(box.min_x, -full.x - k_extent_epsilon) << prop.name;
      EXPECT_LE(box.max_x, full.x + k_extent_epsilon) << prop.name;
      EXPECT_GE(box.min_z, -full.z - k_extent_epsilon) << prop.name;
      EXPECT_LE(box.max_z, full.z + k_extent_epsilon) << prop.name;
    }
  }
}

TEST(PropModelFootprintTest, AWalkedBodyPassesBetweenARuinsColumns) {
  float const scale = Game::Map::world_prop_render_scale(WorldProp::Type::Ruins);
  float const x = 0.0F;
  float const z = 0.0F;
  EXPECT_GT(Game::Map::world_prop_overlap_depth(
                WorldProp::Type::Ruins, 1.0F, 0.0F, 0.0F, 0.0F, x, z, 0.2F),
            0.0F);
  EXPECT_LE(Game::Map::world_prop_walker_overlap_depth(
                WorldProp::Type::Ruins, 1.0F, 0.0F, 0.0F, 0.0F, x, z, 0.2F),
            0.0F)
      << "the middle of the ruin is open floor, " << scale << " metres to a unit";
}
