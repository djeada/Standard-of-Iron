#include <array>
#include <gtest/gtest.h>
#include <set>
#include <tuple>
#include <variant>

#include "game/accessibility/team_identity.h"
#include "render/frame/submitter.h"
#include "render/geom/ground_marker_pattern.h"
#include "render/overlay/formation_arrow.h"

namespace {

using Game::Accessibility::TeamPattern;
using Render::Geom::ground_marker_angular_coverage;
using Render::Geom::ground_marker_pattern;

constexpr std::array<TeamPattern, 6> k_all_patterns{
    TeamPattern::Solid,
    TeamPattern::Dashed,
    TeamPattern::DoubleRing,
    TeamPattern::Notched,
    TeamPattern::Dotted,
    TeamPattern::Chevron,
};

auto spec_key(TeamPattern pattern) {
  const auto& spec = ground_marker_pattern(pattern);
  return std::make_tuple(spec.dash_count,
                         spec.dash_duty,
                         spec.second_ring_start,
                         spec.second_ring_end,
                         spec.tick_count,
                         spec.tick_length);
}

} // namespace

TEST(GroundMarkerPattern, EveryTeamPatternHasASpec) {
  EXPECT_EQ(Render::Geom::k_ground_marker_patterns.size(),
            static_cast<std::size_t>(Game::Accessibility::k_team_pattern_count));

  for (const auto pattern : k_all_patterns) {
    const auto& spec = ground_marker_pattern(pattern);
    EXPECT_GT(spec.dash_count, 0.0F);
    EXPECT_GT(spec.dash_duty, 0.0F);
    EXPECT_LE(spec.dash_duty, 1.0F);
  }
}

TEST(GroundMarkerPattern, NoTwoPatternsShareAShape) {
  std::set<decltype(spec_key(TeamPattern::Solid))> keys;
  for (const auto pattern : k_all_patterns) {
    EXPECT_TRUE(keys.insert(spec_key(pattern)).second)
        << "two team patterns draw the same shape; colour would be the only signal";
  }
  EXPECT_EQ(keys.size(), k_all_patterns.size());
}

TEST(GroundMarkerPattern, BrokenPatternsCoverLessArcThanSolid) {
  const float solid =
      ground_marker_angular_coverage(ground_marker_pattern(TeamPattern::Solid));

  for (const auto pattern :
       {TeamPattern::Dashed, TeamPattern::Notched, TeamPattern::Dotted}) {
    EXPECT_LT(ground_marker_angular_coverage(ground_marker_pattern(pattern)), solid)
        << "a broken ring must read as broken";
  }
}

TEST(GroundMarkerPattern, DecoratedPatternsAddASecondFeature) {
  const auto& double_ring = ground_marker_pattern(TeamPattern::DoubleRing);
  EXPECT_GT(double_ring.second_ring_end, double_ring.second_ring_start);
  EXPECT_LT(double_ring.second_ring_end, Render::Geom::k_marker_band_inner);
  EXPECT_GE(double_ring.second_ring_start, Render::Geom::k_marker_geometry_inner);

  const auto& chevron = ground_marker_pattern(TeamPattern::Chevron);
  EXPECT_GT(chevron.tick_count, 0.0F);
  EXPECT_GT(chevron.tick_length, 0.0F);
}

TEST(GroundMarkerPattern, GeometrySpanCoversEveryPatternFeature) {
  for (const auto pattern : k_all_patterns) {
    const auto& spec = ground_marker_pattern(pattern);
    if (spec.second_ring_end > spec.second_ring_start) {
      EXPECT_GE(spec.second_ring_start, Render::Geom::k_marker_geometry_inner)
          << "the inner band would fall outside the marker mesh";
    }
    if (spec.tick_count > 0.0F) {
      EXPECT_LE(Render::Geom::k_marker_band_outer + spec.tick_length,
                Render::Geom::k_marker_geometry_outer)
          << "ticks would fall outside the marker mesh";
    }
  }
}

TEST(FormationPreview, OneGroundMarkPerSlotAndOneFittedFacingArrow) {
  using namespace Render::GL;
  DrawQueue queue;
  QueueSubmitter renderer(&queue);
  FormationPlacementInfo plan;
  plan.valid = true;
  plan.position = QVector3D(1, 2, 3);
  plan.angle_degrees = 90.0F;
  plan.aim_distance = 8.0F;
  FormationSlotMarker slot;
  slot.center = QVector3D(4, 2, 6);
  slot.facing = 45.0F;
  slot.half_width = 3.0F;
  slot.half_depth = 1.5F;
  plan.slot_markers.push_back(slot);
  slot.adjusted = true;
  plan.slot_markers.push_back(slot);
  slot.blocked = true;
  plan.slot_markers.push_back(slot);
  render_formation_preview(renderer, plan);
  ASSERT_EQ(queue.size(), 4U);
  auto mark = [&](std::size_t i) {
    return std::get<GroundMarkerCmd>(queue.items()[i]);
  };
  EXPECT_EQ(mark(0).shape, GroundMarkerShape::Slot);
  EXPECT_EQ(mark(0).center, slot.center);
  EXPECT_EQ(mark(0).outer_radius, slot.half_width);
  EXPECT_EQ(mark(0).half_depth, slot.half_depth);
  EXPECT_EQ(mark(0).facing_degrees, slot.facing);
  EXPECT_EQ(mark(1).shape, GroundMarkerShape::Adjusted);
  EXPECT_EQ(mark(2).shape, GroundMarkerShape::Blocked);
  EXPECT_EQ(mark(3).shape, GroundMarkerShape::Facing);
  EXPECT_EQ(mark(3).facing_degrees, 90.0F);
  EXPECT_NEAR(mark(3).center.x(), 5.0F, 1.0e-5F);
  EXPECT_NEAR(mark(3).center.z(), 3.0F, 1.0e-5F);
  EXPECT_EQ(mark(3).half_depth, 4.0F);
  queue.sort_for_batching();
  EXPECT_EQ(queue.prepared_batches().size(), 1U);
}

TEST(FormationPreview, InvalidPlanHasACrossInsteadOfAnArrowEvenWithoutSlots) {
  using namespace Render::GL;
  DrawQueue queue;
  QueueSubmitter renderer(&queue);
  FormationPlacementInfo plan;
  plan.position = QVector3D(-4, 0, 7);
  render_formation_preview(renderer, plan);
  ASSERT_EQ(queue.size(), 1U);
  const auto& marker = std::get<GroundMarkerCmd>(queue.items().front());
  EXPECT_EQ(marker.shape, GroundMarkerShape::Blocked);
  EXPECT_EQ(marker.center, plan.position);
}
