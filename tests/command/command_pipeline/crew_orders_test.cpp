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

TEST(CommandPipelineTest, StartConstructionAssignsTheCrewAndChargesOnce) {
  Match match;
  auto [first, first_builder] = spawn_builder(match, 1);
  auto [second, second_builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 100);
  economy.add(1, Game::Systems::ResourceType::Stone, 100);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::StartConstruction{.units = {first, second},
                                       .construction_type = "defense_tower",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F),
                                       .rotation_y = 0.5F});
  drain(match);

  EXPECT_TRUE(first_builder->has_construction_site);
  EXPECT_TRUE(second_builder->has_construction_site);
  EXPECT_EQ(first_builder->product_type, "defense_tower");
  EXPECT_FLOAT_EQ(first_builder->construction_site_x, 8.0F);
  EXPECT_FLOAT_EQ(first_builder->construction_site_rotation_y, 0.5F);
  EXPECT_GT(first_builder->build_time, 0.0F);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 65);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Stone), 65);
}

TEST(CommandPipelineTest, WorkOrdersCallACrewOffItsPatrol) {
  Match match;
  auto& world = match.session.world();
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 500);
  match.session.economy().add(1, Game::Systems::ResourceType::Stone, 500);
  const auto patrolling_builder = [&] {
    const EntityID id = spawn_builder(match, 1).first;
    Game::Command::submit(
        world,
        Source::LocalPlayer,
        1,
        Game::Command::Patrol{.units = {id},
                              .first_waypoint = QVector3D(-6.0F, 0.0F, 0.0F),
                              .second_waypoint = QVector3D(6.0F, 0.0F, 0.0F)});
    drain(match);
    const auto* patrol = world.try_get<Engine::Core::PatrolComponent>(id);
    EXPECT_TRUE(patrol != nullptr && patrol->patrolling);
    return id;
  };
  const auto still_patrols = [&](EntityID id) {
    return world.try_get<Engine::Core::PatrolComponent>(id)->patrolling;
  };
  const EntityID mason = patrolling_builder();
  const EntityID waller = patrolling_builder();
  const EntityID gatherer = patrolling_builder();

  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::StartConstruction{.units = {mason},
                                       .construction_type = "defense_tower",
                                       .site = QVector3D(12.0F, 0.0F, 12.0F)});
  Game::Command::submit(world,
                        Source::LocalPlayer,
                        1,
                        Game::Command::PlaceWallPlan{.units = {waller},
                                                     .anchor_x = 4,
                                                     .anchor_z = 4,
                                                     .target_x = 12,
                                                     .target_z = 4});
  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::SetAutoGather{.units = {gatherer}, .active = true});
  drain(match);

  EXPECT_FALSE(still_patrols(mason));
  EXPECT_FALSE(still_patrols(waller));
  EXPECT_FALSE(still_patrols(gatherer));
}

TEST(CommandPipelineTest, StartConstructionRefusesWhatTheIssuerCannotAfford) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 5);

  Game::Command::submit(
      match.session.world(),
      Source::AI,
      1,
      Game::Command::StartConstruction{.units = {builder_id},
                                       .construction_type = "defense_tower",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F)});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_EQ(match.session.economy().get(1, Game::Systems::ResourceType::Wood), 5);
}

TEST(CommandPipelineTest, SiegeOrdersRequireEnoughDistinctLivingOwnedBuilders) {
  using Game::Systems::ResourceType;
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto [foreign_id, foreign] = spawn_builder(match, 2);
  auto& world = match.session.world();
  auto* unit = world.try_get<Engine::Core::UnitComponent>(builder_id);
  unit->squad_strength = 4;
  unit->health = 50;
  auto& economy = match.session.economy();
  economy.set(1, ResourceType::Wood, 150);
  economy.set(1, ResourceType::Iron, 60);
  const auto order =
      Game::Command::StartConstruction{.units = {builder_id, builder_id, foreign_id},
                                       .construction_type = "ballista",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F)};
  auto result = Game::Command::validate(
      world, {.source = Source::LocalPlayer, .owner_id = 1, .payload = order});
  EXPECT_EQ(result.rejection, Rejection::InsufficientSiegeCrew);

  Game::Command::submit(world, Source::LocalPlayer, 1, order);
  drain(match);
  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_FALSE(foreign->has_construction_site);
  EXPECT_EQ(economy.get(1, ResourceType::Wood), 150);
  EXPECT_EQ(economy.get(1, ResourceType::Iron), 60);
}

TEST(CommandPipelineTest, StartHarvestNeedsAResourceTheTerrainKnows) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::StartHarvest{.units = {builder_id},
                                  .construction_type = "cut_tree",
                                  .resource_target = 4242,
                                  .site = QVector3D(2.0F, 0.0F, 2.0F)});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_FALSE(builder->has_task_target);
  EXPECT_FALSE(match.session.terrain().is_world_prop_reserved(4242));
}

auto spawn_structure(Match& match,
                     int owner_id,
                     Game::Units::SpawnType type,
                     int health) -> EntityID {
  const EntityID id = match.spawn(owner_id, 20.0F, 20.0F);
  auto* entity = match.session.world().get_entity(id);
  entity->add_component<Engine::Core::BuildingComponent>();
  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  unit->spawn_type = type;
  unit->health = health;
  return id;
}

TEST(CommandPipelineTest, RepairPutsTheCrewOnTheStructure) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  const EntityID tower =
      spawn_structure(match, 1, Game::Units::SpawnType::DefenseTower, 40);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::RepairStructure{.units = {builder_id}, .structure = tower});
  drain(match);

  EXPECT_TRUE(builder->has_construction_site);
  EXPECT_EQ(builder->structure_task_entity_id, tower);
  EXPECT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_repair));
}

TEST(CommandPipelineTest, RepairPutsTheCrewOnADamagedSiegeEngine) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  const EntityID ram = match.spawn(1, 20.0F, 20.0F);
  auto* unit = match.session.world()
                   .get_entity(ram)
                   ->get_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Ram;
  unit->health = 40;

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::RepairStructure{.units = {builder_id}, .structure = ram});
  drain(match);

  EXPECT_TRUE(builder->has_construction_site);
  EXPECT_EQ(builder->structure_task_entity_id, ram);
}

TEST(CommandPipelineTest, RepairIsRefusedOnAWoundedSoldier) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  const EntityID soldier = match.spawn(1, 20.0F, 20.0F);
  auto* unit = match.session.world()
                   .get_entity(soldier)
                   ->get_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->health = 40;

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::RepairStructure{.units = {builder_id}, .structure = soldier});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site) << "builders do not mend men";
}

TEST(CommandPipelineTest, RepairIsRefusedOnSomeoneElsesStructure) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  const EntityID tower =
      spawn_structure(match, 2, Game::Units::SpawnType::DefenseTower, 40);

  const Command command{.source = Source::LocalPlayer,
                        .owner_id = 1,
                        .payload = Game::Command::RepairStructure{.units = {builder_id},
                                                                  .structure = tower}};
  EXPECT_EQ(Game::Command::validate(match.session.world(), command).rejection,
            Rejection::NotOwnedBuilding);
}

TEST(CommandPipelineTest, DeliveryFillsASmallBarracksUpToItsManpowerCeiling) {
  Match match;
  auto& world = match.session.world();
  const EntityID barracks =
      spawn_structure(match, 1, Game::Units::SpawnType::Barracks, 100);
  auto* production =
      world.get_entity(barracks)->add_component<Engine::Core::ProductionComponent>();
  production->max_units = 6;
  production->manpower_ceiling = 44;
  production->manpower_available = 6;

  const EntityID civilian = match.spawn(1, 0.0F, 0.0F);
  world.get_entity(civilian)->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Civilian;

  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::DeliverCivilians{.units = {civilian}, .barracks = barracks});
  drain(match);

  EXPECT_NE(world.get_entity(civilian)
                ->get_component<Engine::Core::CivilianDeliveryComponent>(),
            nullptr)
      << "a hall authored for six could never take the men its dearest recruit costs";
}

TEST(CommandPipelineTest, DeliverySendsOnlyAsManyCiviliansAsTheBarracksCanTake) {
  Match match;
  auto& world = match.session.world();
  const EntityID barracks =
      spawn_structure(match, 1, Game::Units::SpawnType::Barracks, 100);
  auto* production =
      world.get_entity(barracks)->add_component<Engine::Core::ProductionComponent>();
  production->max_units = 100;
  production->manpower_available =
      100 - Game::Systems::k_civilian_delivery_reserve_grant;

  std::vector<EntityID> civilians;
  for (int i = 0; i < 3; ++i) {
    const EntityID id = match.spawn(1, float(i), 0.0F);
    world.get_entity(id)->get_component<Engine::Core::UnitComponent>()->spawn_type =
        Game::Units::SpawnType::Civilian;
    civilians.push_back(id);
  }

  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::DeliverCivilians{.units = civilians, .barracks = barracks});
  drain(match);

  int carrying = 0;
  for (const EntityID id : civilians) {
    if (const auto* delivery =
            world.get_entity(id)
                ->get_component<Engine::Core::CivilianDeliveryComponent>();
        delivery != nullptr && delivery->target_barracks_id == barracks) {
      ++carrying;
    }
  }
  EXPECT_EQ(carrying, 1);
}

} // namespace TestSupport::Commands
