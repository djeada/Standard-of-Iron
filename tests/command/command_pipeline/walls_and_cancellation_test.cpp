#include <cmath>
#include <tuple>
#include <vector>

#include "game/command/command_validator.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/economy/civilian_delivery_system.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/economy/production_system_training.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_queries.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/systems/structure_placement_service.h"
#include "game/systems/wall_plan_service.h"
#include "game/units/factory.h"
#include "tests/command/command_pipeline/match.h"

namespace TestSupport::Commands {

TEST(CommandPipelineTest, WallPlanRaisesSitesChargesWoodAndSeatsTheCrew) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);

  const auto plan = Game::Systems::WallPlanService::plan(
      match.session.world(),
      Game::Systems::WallPlanRequest{
          .owner_id = 1, .anchor = {4, 4}, .target = {12, 4}});
  ASSERT_GT(plan.valid_count, 0);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::PlaceWallPlan{.units = {builder_id},
                                                     .anchor_x = 4,
                                                     .anchor_z = 4,
                                                     .target_x = 12,
                                                     .target_z = 4});
  EXPECT_TRUE(match.session.world()
                  .collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
                  .empty());
  drain(match);

  EXPECT_EQ(
      static_cast<int>(
          match.session.world()
              .collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
              .size()),
      plan.valid_count);
  EXPECT_TRUE(builder->has_construction_site);
  EXPECT_EQ(builder->product_type, "wall_segment");
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 500 - plan.wood_cost());
}

auto wall_site_count(Match& match) -> int {
  return static_cast<int>(
      match.session.world()
          .collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
          .size());
}

auto order_wall(Match& match, std::vector<EntityID> crew, int grid_z) -> int {
  const auto plan = Game::Systems::WallPlanService::plan(
      match.session.world(),
      Game::Systems::WallPlanRequest{
          .owner_id = 1, .anchor = {4, grid_z}, .target = {12, grid_z}});
  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::PlaceWallPlan{.units = std::move(crew),
                                                     .anchor_x = 4,
                                                     .anchor_z = grid_z,
                                                     .target_x = 12,
                                                     .target_z = grid_z});
  drain(match);
  return plan.valid_count;
}

TEST(CommandPipelineTest, StopCallsOffAStructureAndRefundsIt) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);
  economy.add(1, Game::Systems::ResourceType::Stone, 500);
  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::StartConstruction{.units = {builder_id},
                                       .construction_type = "home",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F)});
  drain(match);
  ASSERT_TRUE(builder->has_construction_site);
  ASSERT_LT(economy.get(1, Game::Systems::ResourceType::Wood), 500);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::Stop{.units = {builder_id}});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_TRUE(builder->product_type.empty());
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 500);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Stone), 500);
}

TEST(CommandPipelineTest, APlayerMoveCallsOffTheBuildJob) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);
  economy.add(1, Game::Systems::ResourceType::Stone, 500);
  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::StartConstruction{.units = {builder_id},
                                       .construction_type = "home",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F)});
  drain(match);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::Move{.units = {builder_id},
                          .targets = {QVector3D(-6.0F, 0.0F, -6.0F)}});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 500);
}

TEST(CommandPipelineTest, StopTakesDownAnUnbuiltWallAndReturnsItsWood) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);
  const int pieces = order_wall(match, {builder_id}, 4);
  ASSERT_GT(pieces, 1);
  ASSERT_EQ(wall_site_count(match), pieces);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::Stop{.units = {builder_id}});
  drain(match);

  EXPECT_EQ(wall_site_count(match), 0);
  EXPECT_TRUE(builder->queued_construction_site_ids.empty());
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 500);
}

TEST(CommandPipelineTest, StoppingOneOfTwoWallersPassesItsPiecesOn) {
  Match match;
  auto [first, first_builder] = spawn_builder(match, 1);
  auto [second, second_builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);
  const int pieces = order_wall(match, {first, second}, 4);
  const int wood_after_order = economy.get(1, Game::Systems::ResourceType::Wood);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::Stop{.units = {first}});
  drain(match);

  EXPECT_EQ(wall_site_count(match), pieces);
  EXPECT_FALSE(first_builder->has_construction_site);
  EXPECT_EQ(static_cast<int>(second_builder->queued_construction_site_ids.size()),
            pieces - 1);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), wood_after_order);
}

TEST(CommandPipelineTest, ASecondWallQueuesBehindTheFirst) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 500);
  const int first = order_wall(match, {builder_id}, 4);
  const auto working_on = builder->construction_site_entity_id;
  const int second = order_wall(match, {builder_id}, 12);

  EXPECT_EQ(wall_site_count(match), first + second);
  EXPECT_EQ(builder->construction_site_entity_id, working_on);
  EXPECT_EQ(static_cast<int>(builder->queued_construction_site_ids.size()),
            first + second - 1);
}

TEST(WallChainTest, ACorneredRunTurnsOnceAndStartsOnTheChosenAxis) {
  using Game::Systems::WallCorner;
  using Game::Systems::WallNetworkService;
  const auto x_first =
      WallNetworkService::build_chain({0, 0}, {6, 4}, WallCorner::XFirst);
  const auto z_first =
      WallNetworkService::build_chain({0, 0}, {6, 4}, WallCorner::ZFirst);
  ASSERT_EQ(x_first.size(), 6U);
  ASSERT_EQ(z_first.size(), 6U);
  EXPECT_EQ(x_first[3].x, 6);
  EXPECT_EQ(x_first[3].z, 0);
  EXPECT_EQ(z_first[2].x, 0);
  EXPECT_EQ(z_first[2].z, 4);
  EXPECT_EQ(x_first.back().x, 6);
  EXPECT_EQ(x_first.back().z, 4);
  EXPECT_EQ(
      WallNetworkService::build_chain({0, 0}, {6, 4}, WallCorner::Straight).size(), 4U);
}

TEST(CommandPipelineTest, WallPlanFromSomeoneElsesBuilderIsIgnored) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 2);
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 500);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::PlaceWallPlan{.units = {builder_id},
                                                     .anchor_x = 4,
                                                     .anchor_z = 4,
                                                     .target_x = 12,
                                                     .target_z = 4});
  drain(match);

  EXPECT_TRUE(match.session.world()
                  .collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
                  .empty());
  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_EQ(match.session.economy().get(1, Game::Systems::ResourceType::Wood), 500);
}

TEST(CommandPipelineTest, TowersAndWallsChainButDoNotStack) {
  Match match;
  auto& collision = match.session.building_collision();
  collision.register_building(
      match.spawn(1, 20.0F, 20.0F), std::string("wall_segment"), 20.0F, 20.0F, 1, 0.0F);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(),
                                         "defense_tower",
                                         20.0F + Game::Systems::k_wall_link_spacing,
                                         20.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a tower on the next socket joins the wall";
  EXPECT_EQ(Game::Systems::assess_ground(
                match.session.world(), "defense_tower", 20.5F, 20.0F),
            Game::Systems::GroundVerdict::Occupied)
      << "a tower cannot be raised on the link itself";

  collision.register_building(match.spawn(1, 40.0F, 40.0F),
                              std::string("defense_tower"),
                              40.0F,
                              40.0F,
                              1,
                              0.0F);
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(),
                                         "wall_segment",
                                         40.0F + Game::Systems::k_wall_link_spacing,
                                         40.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a wall link on the next socket joins the tower";
  EXPECT_EQ(Game::Systems::assess_ground(
                match.session.world(), "defense_tower", 41.0F, 40.0F),
            Game::Systems::GroundVerdict::Occupied)
      << "two towers still cannot share ground";
}

TEST(CommandPipelineTest, WallLinksChainTwoMetresApartAlongAnyBearing) {
  Match match;
  auto& collision = match.session.building_collision();
  constexpr float k_yaw = 45.0F;
  collision.register_building(match.spawn(1, 20.0F, 20.0F),
                              std::string("wall_segment"),
                              20.0F,
                              20.0F,
                              1,
                              k_yaw);

  const float along = Game::Systems::k_wall_link_spacing * 0.70710678F;
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(),
                                         "wall_segment",
                                         20.0F + along,
                                         20.0F - along,
                                         0,
                                         k_yaw),
            Game::Systems::GroundVerdict::Clear)
      << "the next link of a diagonal wall stands one link spacing away";

  EXPECT_EQ(Game::Systems::assess_ground(
                match.session.world(), "wall_segment", 20.5F, 20.0F, 0, k_yaw),
            Game::Systems::GroundVerdict::Occupied)
      << "a link cannot be raised on top of another";

  EXPECT_EQ(Game::Systems::assess_ground(
                match.session.world(), "home", 20.0F + along, 20.0F - along),
            Game::Systems::GroundVerdict::Occupied)
      << "other structures still respect the wall's footprint";
}

} // namespace TestSupport::Commands
