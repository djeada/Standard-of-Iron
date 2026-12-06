#include <QString>

#include <gtest/gtest.h>

#include "app/economy/harvest_targeting.h"
#include "app/input/cursor_mode.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"

namespace {

using App::Economy::interaction_highlights_armed;

TEST(HarvestTargetingTest, SelectingAWorkerAloneDoesNotLightUpEveryResource) {
  EXPECT_FALSE(interaction_highlights_armed(CursorMode::Normal, false, QString()));
  EXPECT_FALSE(
      interaction_highlights_armed(CursorMode::Attack, false, QStringLiteral("")));
  EXPECT_FALSE(
      interaction_highlights_armed(CursorMode::Patrol, false, QStringLiteral("")));
}

TEST(HarvestTargetingTest, AskingForCollectArmsTheResourceHighlights) {
  EXPECT_TRUE(interaction_highlights_armed(CursorMode::Collect, false, QString()));
  EXPECT_TRUE(interaction_highlights_armed(CursorMode::Repair, false, QString()));
  EXPECT_TRUE(interaction_highlights_armed(CursorMode::Dismantle, false, QString()));
  EXPECT_TRUE(interaction_highlights_armed(CursorMode::Deliver, false, QString()));
}

TEST(HarvestTargetingTest, PlacingAHarvestTaskArmsTheHighlightsToo) {
  EXPECT_TRUE(interaction_highlights_armed(
      CursorMode::Build, true, QStringLiteral("collect_stone")));
  EXPECT_TRUE(interaction_highlights_armed(
      CursorMode::Build, true, QStringLiteral("cut_tree")));
  EXPECT_TRUE(
      interaction_highlights_armed(CursorMode::Build, true, QStringLiteral("collect")));
}

TEST(HarvestTargetingTest, PlacingAnOrdinaryBuildingLeavesResourcesAlone) {
  EXPECT_FALSE(interaction_highlights_armed(
      CursorMode::Build, true, QStringLiteral("barracks")));
  EXPECT_FALSE(
      interaction_highlights_armed(CursorMode::Build, true, QStringLiteral("home")));

  EXPECT_FALSE(interaction_highlights_armed(
      CursorMode::Normal, false, QStringLiteral("collect_stone")))
      << "a stale pending item must not arm the highlights once placement ends";
}

TEST(HarvestTargetingTest, GroundNeverScoutedOffersNothingToHarvest) {
  // Under the fog a tree is not drawn, so a worker must not be able to be
  // sent to cut it either: nobody knows it is there.
  Game::Session::SessionContext session;
  auto& world = session.world();
  Game::Map::WorldPropTarget const grove{.id = 7, .x = 10.0F, .z = 10.0F};

  EXPECT_TRUE(App::Economy::harvest_target_charted(world, grove))
      << "without a fog of war every resource is charted";

  session.visibility().initialize(64, 64, 1.0F);
  EXPECT_FALSE(App::Economy::harvest_target_charted(world, grove));

  std::vector<Game::Map::ScoutedArea> const scouted{{10.0F, 10.0F, 6.0F}};
  session.visibility().reveal_scouted_areas(scouted);
  EXPECT_TRUE(App::Economy::harvest_target_charted(world, grove))
      << "once its ground has been seen, the resource stays charted";
}

} // namespace
