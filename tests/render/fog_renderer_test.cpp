#include <algorithm>
#include <cstdint>
#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/map/visibility_service.h"
#include "render/ground/fog_renderer.h"
#include "render/scene/scene_renderer.h"

namespace {

using Game::Map::VisibilityState;
using Render::GL::FogRenderer;

auto filled_grid(int width,
                 int height,
                 VisibilityState state) -> std::vector<std::uint8_t> {
  return std::vector<std::uint8_t>(static_cast<std::size_t>(width * height),
                                   static_cast<std::uint8_t>(state));
}

} // namespace

TEST(FogRenderer, ExploredGroundGetsNoFogPatches) {
  FogRenderer fog;
  fog.update_mask(32, 32, 1.0F, filled_grid(32, 32, VisibilityState::Explored));

  EXPECT_EQ(fog.patch_count(), 0U);
}

TEST(FogRenderer, VisibleGroundGetsNoFogPatches) {
  FogRenderer fog;
  fog.update_mask(32, 32, 1.0F, filled_grid(32, 32, VisibilityState::Visible));

  EXPECT_EQ(fog.patch_count(), 0U);
}

TEST(FogRenderer, UnexploredGroundIsCoveredByChunkPatches) {
  FogRenderer fog;
  fog.update_mask(28, 28, 1.0F, filled_grid(28, 28, VisibilityState::Unseen));

  EXPECT_EQ(fog.patch_count(), 4U);
}

TEST(FogRenderer, PatchCountScalesWithChunksNotTiles) {
  FogRenderer small;
  small.update_mask(56, 56, 1.0F, filled_grid(56, 56, VisibilityState::Unseen));

  FogRenderer large;
  large.update_mask(112, 112, 1.0F, filled_grid(112, 112, VisibilityState::Unseen));

  EXPECT_EQ(small.patch_count(), 16U);
  EXPECT_EQ(large.patch_count(), 64U);
}

TEST(FogRenderer, FirstMaskStartsSettledSoNothingDissolvesOnLoad) {
  FogRenderer fog;
  fog.update_mask(14, 14, 1.0F, filled_grid(14, 14, VisibilityState::Explored));

  EXPECT_TRUE(fog.is_settled());
  EXPECT_EQ(fog.fog_amount_at(7, 7), 0.0F);
}

TEST(FogRenderer, NewlyExploredTilesDissolveRatherThanPop) {
  FogRenderer fog;
  fog.update_mask(14, 14, 1.0F, filled_grid(14, 14, VisibilityState::Unseen));
  ASSERT_EQ(fog.fog_amount_at(7, 7), 1.0F);

  auto revealed = filled_grid(14, 14, VisibilityState::Unseen);
  revealed[7 * 14 + 7] = static_cast<std::uint8_t>(VisibilityState::Visible);
  fog.update_mask(14, 14, 1.0F, revealed);

  EXPECT_FALSE(fog.is_settled());
  EXPECT_EQ(fog.fog_amount_at(7, 7), 1.0F);

  fog.advance_reveal(0.05F);
  const float mid = fog.fog_amount_at(7, 7);
  EXPECT_LT(mid, 1.0F);
  EXPECT_GT(mid, 0.0F);

  fog.advance_reveal(5.0F);
  EXPECT_EQ(fog.fog_amount_at(7, 7), 0.0F);
  EXPECT_TRUE(fog.is_settled());
}

TEST(FogRenderer, ExplorationIsAdditiveSoLosingSightDoesNotRefog) {
  FogRenderer fog;
  auto cells = filled_grid(14, 14, VisibilityState::Unseen);
  cells[7 * 14 + 7] = static_cast<std::uint8_t>(VisibilityState::Visible);
  fog.update_mask(14, 14, 1.0F, cells);
  fog.advance_reveal(5.0F);
  ASSERT_EQ(fog.fog_amount_at(7, 7), 0.0F);

  cells[7 * 14 + 7] = static_cast<std::uint8_t>(VisibilityState::Explored);
  fog.update_mask(14, 14, 1.0F, cells);
  fog.advance_reveal(5.0F);

  EXPECT_EQ(fog.fog_amount_at(7, 7), 0.0F);
}

TEST(FogRenderer, EmptyGridClearsEverything) {
  FogRenderer fog;
  fog.update_mask(14, 14, 1.0F, filled_grid(14, 14, VisibilityState::Unseen));
  ASSERT_GT(fog.patch_count(), 0U);

  fog.update_mask(0, 0, 1.0F, {});

  EXPECT_EQ(fog.patch_count(), 0U);
}

TEST(FogRenderer, UnexploredPatchesAreADarkNeutralShadowNotAHaze) {
  FogRenderer fog;
  fog.update_mask(28, 28, 1.0F, filled_grid(28, 28, VisibilityState::Unseen));
  ASSERT_GT(fog.patch_count(), 0U);

  const auto patch = fog.patch_at(0);
  const float red = patch.color.x();
  const float green = patch.color.y();
  const float blue = patch.color.z();
  const float widest = std::max({red, green, blue}) - std::min({red, green, blue});

  EXPECT_LE(widest, 0.06F)
      << "the haze over unexplored ground must be a neutral grey; a saturated tint "
         "paints the map's own terrain a flat colour instead of shading it";
  EXPECT_LE(blue - red, 0.06F)
      << "a blue-dominant haze is the dark-blue floor players reported instead of "
         "the real ground seen through fog";
  EXPECT_LE(std::max({red, green, blue}), 0.25F)
      << "the veil darkens the ground like a shadow; a bright grey at any alpha "
         "lowers contrast and blurs the terrain underneath into a featureless smudge";
  EXPECT_LE(patch.alpha, 0.30F)
      << "the veil is a shadow over readable terrain, not a cover that replaces it";
}

TEST(FogRenderer, SparseFadesAndSeamsMatchOneFullBlurIncludingTheCorners) {
  constexpr int side = 128;
  auto renderer = std::make_unique<Render::GL::Renderer>();
  FogRenderer fog;
  auto cells = filled_grid(side, side, VisibilityState::Unseen);
  fog.update_mask(side, side, 1.0F, cells);
  const auto initial = fog.prepare_mask(*renderer);
  ASSERT_NE(initial.texture, nullptr);
  auto version = initial.texture->version();
  for (const int index : {0, 31 * side + 31, 32 * side + 32, side * side - 1}) {
    cells[index] = static_cast<std::uint8_t>(VisibilityState::Visible);
  }
  fog.update_mask(side, side, 1.0F, cells);
  fog.advance_reveal(0.055F);
  cells[0] = static_cast<std::uint8_t>(VisibilityState::Unseen);
  fog.update_mask(side, side, 1.0F, cells);
  fog.advance_reveal(0.11F);
  EXPECT_NEAR(fog.fog_amount_at(0, 0), 0.875F, 0.0001F);
  EXPECT_NEAR(fog.fog_amount_at(31, 31), 0.375F, 0.0001F);
  const auto sparse = fog.prepare_mask(*renderer);
  ASSERT_NE(sparse.texture, nullptr);
  EXPECT_EQ(sparse.texture->version(), version + 1);
  EXPECT_GE(sparse.texture->last_patches().size(), 2U);
  fog.advance_reveal(1.0F);
  ASSERT_TRUE(fog.is_settled());
  const auto settled = fog.prepare_mask(*renderer);
  FogRenderer reference;
  reference.update_mask(side, side, 1.0F, cells);
  const auto full = reference.prepare_mask(*renderer);
  ASSERT_NE(full.texture, nullptr);
  ASSERT_NE(settled.texture, nullptr);
  EXPECT_EQ(std::memcmp(full.texture->data(), settled.texture->data(), side * side * 4),
            0);
}
