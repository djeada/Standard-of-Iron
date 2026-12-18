

#include <gtest/gtest.h>

#include "render/frame/pipeline/lod_selector.h"

using Render::Pipeline::compute_full_detail_max_distance_sq;
using Render::Pipeline::LodInputs;
using Render::Pipeline::LodTier;
using Render::Pipeline::select_lod;

TEST(LodSelector, CulledWhenOffFrustum) {
  LodInputs in;
  in.in_frustum = false;
  EXPECT_EQ(select_lod(in), LodTier::Culled);
}

TEST(LodSelector, CulledWhenFogHidden) {
  LodInputs in;
  in.in_frustum = true;
  in.fog_visible = false;
  EXPECT_EQ(select_lod(in), LodTier::Culled);
}

TEST(LodSelector, SelectedAlwaysFullEvenIfFar) {
  LodInputs in;
  in.distance_sq = 1e6F;
  in.selected = true;
  EXPECT_EQ(select_lod(in), LodTier::Full);
}

TEST(LodSelector, HoveredAlwaysFull) {
  LodInputs in;
  in.distance_sq = 1e6F;
  in.hovered = true;
  EXPECT_EQ(select_lod(in), LodTier::Full);
}

TEST(LodSelector, NeverBatchOverridesFarDistance) {
  LodInputs in;
  in.distance_sq = 1e6F;
  in.never_batch = true;
  EXPECT_EQ(select_lod(in), LodTier::Full);
}

TEST(LodSelector, ForceBatchingGivesSimplified) {
  LodInputs in;
  in.force_batching = true;
  EXPECT_EQ(select_lod(in), LodTier::Simplified);
}

TEST(LodSelector, NearIsFull) {
  LodInputs in;
  in.distance_sq = 100.0F;
  EXPECT_EQ(select_lod(in), LodTier::Full);
}

TEST(LodSelector, MidRangeIsSimplified) {
  LodInputs in;
  in.distance_sq = 1200.0F;
  in.visible_unit_count = 50;
  EXPECT_EQ(select_lod(in), LodTier::Simplified);
}

TEST(LodSelector, HighPressureFarDropsToMinimal) {
  LodInputs in;
  in.distance_sq = 1200.0F;
  in.visible_unit_count = 500;
  EXPECT_EQ(select_lod(in), LodTier::Minimal);
}

TEST(LodSelector, VeryFarDropsToMinimalEvenAtLowPressure) {
  LodInputs in;
  in.full_detail_max_distance_sq = 900.0F;
  in.distance_sq = 900.0F * 5.0F;
  in.visible_unit_count = 10;
  EXPECT_EQ(select_lod(in), LodTier::Minimal);
}

TEST(LodSelector, ForceBatchingZerosThreshold) {
  const float sq = compute_full_detail_max_distance_sq(0.5F, true);
  EXPECT_FLOAT_EQ(sq, 0.0F);
}

TEST(LodSelector, BatchingRatioShrinksFullRange) {
  const float sq0 = compute_full_detail_max_distance_sq(0.0F, false);
  const float sq1 = compute_full_detail_max_distance_sq(1.0F, false);
  EXPECT_GT(sq0, sq1);
  EXPECT_FLOAT_EQ(sq0, 30.0F * 30.0F);

  EXPECT_NEAR(sq1, 81.0F, 1e-3F);
}

using Render::Pipeline::k_default_minimal_tier_individuals;
using Render::Pipeline::k_min_unit_projected_radius_px;
using Render::Pipeline::representative_individual_count;

TEST(LodSelector, ADefaultApparentScaleReproducesTheDistanceTest) {
  LodInputs in;
  in.full_detail_max_distance_sq = 900.0F;
  in.distance_sq = 901.0F;
  EXPECT_EQ(select_lod(in), LodTier::Simplified);

  in.apparent_size_scale = 1.0F;
  EXPECT_EQ(select_lod(in), LodTier::Simplified);
}

TEST(LodSelector, ABiggerApparentSizeKeepsFullDetailFurtherOut) {
  LodInputs in;
  in.full_detail_max_distance_sq = 900.0F;
  in.distance_sq = 1600.0F;
  EXPECT_EQ(select_lod(in), LodTier::Simplified);

  in.apparent_size_scale = 2.0F;
  EXPECT_EQ(select_lod(in), LodTier::Full);
}

TEST(LodSelector, ASmallerApparentSizeDropsDetailSooner) {
  LodInputs in;
  in.full_detail_max_distance_sq = 900.0F;
  in.distance_sq = 800.0F;
  EXPECT_EQ(select_lod(in), LodTier::Full);

  in.apparent_size_scale = 0.5F;
  EXPECT_EQ(select_lod(in), LodTier::Simplified);
}

TEST(LodSelector, TheMinimalBandShrinksWithTheApparentSizeToo) {
  LodInputs in;
  in.full_detail_max_distance_sq = 900.0F;
  in.distance_sq = 1000.0F;
  EXPECT_EQ(select_lod(in), LodTier::Simplified);

  in.apparent_size_scale = 0.5F;
  EXPECT_EQ(select_lod(in), LodTier::Minimal);
}

TEST(LodSelector, AnUnknownProjectedSizeNeverCulls) {
  LodInputs in;
  in.projected_radius_px = -1.0F;
  in.min_projected_radius_px = k_min_unit_projected_radius_px;
  EXPECT_EQ(select_lod(in), LodTier::Full);
}

TEST(LodSelector, ASubPixelUnitIsRejected) {
  LodInputs in;
  in.projected_radius_px = 0.2F;
  in.min_projected_radius_px = k_min_unit_projected_radius_px;
  EXPECT_EQ(select_lod(in), LodTier::Culled);
}

TEST(LodSelector, ASelectedSubPixelUnitStillDraws) {
  LodInputs in;
  in.projected_radius_px = 0.2F;
  in.min_projected_radius_px = k_min_unit_projected_radius_px;
  in.selected = true;
  EXPECT_EQ(select_lod(in), LodTier::Full);
}

TEST(LodSelector, RepresentativesFallBackToTheOldConstantWhenSizeIsUnknown) {
  EXPECT_EQ(representative_individual_count(-1.0F), k_default_minimal_tier_individuals);
}

TEST(LodSelector, RepresentativesNeverExceedTheOldConstant) {
  for (float radius = 0.0F; radius < 400.0F; radius += 0.5F) {
    EXPECT_LE(representative_individual_count(radius),
              k_default_minimal_tier_individuals)
        << "radius " << radius;
    EXPECT_GE(representative_individual_count(radius), 1) << "radius " << radius;
  }
}

TEST(LodSelector, RepresentativesThinOutAsTheFormationShrinks) {
  EXPECT_EQ(representative_individual_count(200.0F),
            k_default_minimal_tier_individuals);
  EXPECT_EQ(representative_individual_count(60.0F), 6);
  EXPECT_EQ(representative_individual_count(30.0F), 4);
  EXPECT_EQ(representative_individual_count(16.0F), 2);
  EXPECT_EQ(representative_individual_count(4.0F), 1);
}

TEST(LodSelector, LowKeepsCloseRanksAndUsesNestedSamplesAtDistance) {
  using Render::Pipeline::low_individual_limit;
  EXPECT_EQ(low_individual_limit(-1.0F, 6400.0F), 0);
  EXPECT_EQ(low_individual_limit(10.0F, 24.0F * 24.0F), 0);
  EXPECT_EQ(low_individual_limit(32.0F, 1600.0F), 0);
  EXPECT_EQ(low_individual_limit(25.0F, 1600.0F), 9);
  EXPECT_EQ(low_individual_limit(14.0F, 3600.0F), 5);
  EXPECT_EQ(low_individual_limit(8.0F, 6400.0F), 3);
}

TEST(LodSelector, RepresentativeSlotsAreStableAcrossZoomLevelsAndCasualties) {
  using Render::Pipeline::representative_slot;
  EXPECT_EQ(representative_slot(0U, 1U, 7U), 3U);
  for (std::size_t living = 2; living < 33; ++living) {
    EXPECT_EQ(representative_slot(living - 1U, living, living), living - 1U);
    for (std::size_t count : {3U, 5U, 9U}) {
      if (count > living)
        continue;
      EXPECT_EQ(representative_slot(0U, count, living), 0U);
      EXPECT_EQ(representative_slot(count - 1U, count, living), living - 1U);
      for (std::size_t i = 1U; i < count; ++i) {
        const auto slot = representative_slot(i, count, living);
        EXPECT_GT(slot, representative_slot(i - 1U, count, living));
        if (2U * count - 1U <= living) {
          EXPECT_EQ(slot, representative_slot(2U * i, 2U * count - 1U, living));
        }
      }
    }
  }
}
