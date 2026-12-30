#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>

#include "render/backend/kept_colors.h"
#include "render/frame/role_color_palette.h"

namespace {

using Render::RoleColorPalette;
using Render::GL::KeptColors;

constexpr std::size_t k_plenty = std::size_t{1} << 16U;

auto palette(float shade, std::uint32_t count = 3U) -> KeptColors::Palette {
  auto result = std::make_shared<RoleColorPalette>();
  result->count = count;
  for (std::uint32_t i = 0; i < count; ++i) {
    result->colors.at(i) = {shade, 0.1F * static_cast<float>(i), 1.5F};
  }
  return result;
}

} // namespace

TEST(KeptColors, EverybodyFindsHisOwnFromFrameToFrame) {
  KeptColors kept;
  const auto romans = palette(0.8F);
  const auto greeks = palette(0.2F, 5U);
  kept.begin_frame(k_plenty);
  EXPECT_EQ(kept.find_or_add(romans), 0U);
  EXPECT_EQ(kept.find_or_add(greeks), 3U);
  EXPECT_EQ(kept.find_or_add(romans), 0U);
  ASSERT_EQ(kept.texels().size(), 8U);
  EXPECT_EQ(kept.texels()[3], KeptColors::packed({0.2F, 0.0F, 1.5F}));
  EXPECT_EQ(kept.texels()[7], KeptColors::packed({0.2F, 0.4F, 1.5F}));
  const std::uint32_t round = kept.round();

  kept.begin_frame(k_plenty);
  EXPECT_EQ(kept.find_or_add(greeks), 3U);
  EXPECT_EQ(kept.find_or_add(palette(0.5F)), 8U) << "a new one goes to the end";
  EXPECT_EQ(kept.texels().size(), 11U);
  EXPECT_EQ(kept.round(), round);
}

TEST(KeptColors, AColorIsAShareOfTheBrightest) {
  const auto packed = KeptColors::packed({0.0F, 1.0F, 9.0F});
  EXPECT_EQ(packed[0], 0U);
  EXPECT_NEAR(static_cast<float>(packed[1]) / 65535.0F * 4.0F, 1.0F, 1.0e-4F);
  EXPECT_EQ(packed[2], 65535U);
}

TEST(KeptColors, StartsOverOnceSomebodyFoundNoRoom) {
  KeptColors kept;
  const auto first = palette(0.1F);
  const auto second = palette(0.2F);
  const auto third = palette(0.3F);
  constexpr std::size_t k_room_for_two = 7U;
  kept.begin_frame(k_room_for_two);
  EXPECT_TRUE(kept.find_or_add(first));
  EXPECT_TRUE(kept.find_or_add(second));
  EXPECT_FALSE(kept.find_or_add(third));
  EXPECT_EQ(kept.find_or_add(first), 0U) << "who has a place keeps it";
  EXPECT_LE(kept.texels().size(), k_room_for_two);
  const std::uint32_t round = kept.round();

  kept.begin_frame(k_room_for_two);
  EXPECT_NE(kept.round(), round);
  EXPECT_TRUE(kept.texels().empty());
  EXPECT_EQ(kept.find_or_add(third), 0U);
  EXPECT_EQ(kept.find_or_add(first), 3U);
}

TEST(KeptColors, APaletteStaysAliveAsLongAsItsPlace) {
  KeptColors kept;
  auto passing = palette(0.4F);
  const std::weak_ptr<const RoleColorPalette> watched = passing;
  kept.begin_frame(3U);
  (void)kept.find_or_add(passing);
  passing.reset();
  EXPECT_FALSE(watched.expired())
      << "another one could turn up at its address and be taken for it";
  EXPECT_FALSE(kept.find_or_add(palette(0.5F)));
  kept.begin_frame(3U);
  EXPECT_TRUE(watched.expired());
}
