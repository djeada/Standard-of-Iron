#include <QVector3D>

#include <gtest/gtest.h>
#include <vector>

#include "game/core/component_economy.h"
#include "game/core/world.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/economy/civilian_delivery_system.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/economy/recruitment_gate.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_queries.h"
#include "game/systems/player_resource_registry.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_config.h"
#include "game/units/troop_type.h"
#include "tests/support/movement_test_access.h"

namespace {

TEST(CivilianDeliverySystemTest, OnlyLivingWagonsPayTheirActualCargoOnArrival) {
  using namespace Engine::Core;
  World world;
  Game::Systems::CivilianDeliverySystem system;
  auto* camp = world.create_entity();
  const auto destination = camp->get_id();
  auto* building = camp->add_component<UnitComponent>();
  building->owner_id = 1;
  building->spawn_type = Game::Units::SpawnType::Barracks;
  camp->add_component<TransformComponent>();
  camp->add_component<ProductionComponent>()->max_units = 100;
  const auto send = [&](float x, int health, int owner) {
    auto* wagon = world.create_entity();
    auto* unit = wagon->add_component<UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::SupplyWagon;
    unit->owner_id = owner;
    unit->health = health;
    wagon->add_component<TransformComponent>(x, 0.0F, 0.0F);
    auto* order = wagon->add_component<CivilianDeliveryComponent>();
    order->target_barracks_id = destination;
    order->reserve_cargo = 7;
    return wagon->get_id();
  };
  send(0.0F, 0, 1);
  send(0.0F, 100, 2);
  const auto paid = send(30.0F, 100, 1);
  system.update(&world, 0.1F);
  EXPECT_EQ(world.try_get<ProductionComponent>(destination)->manpower_available, 0);
  world.try_get<TransformComponent>(paid)->position.x = 0.0F;
  system.update(&world, 0.1F);
  system.update(&world, 0.1F);
  EXPECT_EQ(world.try_get<ProductionComponent>(destination)->manpower_available, 7);
  EXPECT_EQ(world.get_entity(paid), nullptr);
}

TEST(CivilianDeliverySystemTest, HomeRecruitsCivilianUsingHomeManpowerPool) {
  Engine::Core::World world;

  auto* home = world.create_entity();
  auto* home_unit = home->add_component<Engine::Core::UnitComponent>();
  auto* home_prod = home->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(home_unit, nullptr);
  ASSERT_NE(home_prod, nullptr);

  home_unit->spawn_type = Game::Units::SpawnType::Home;
  home_unit->owner_id = 1;
  home_prod->product_type = Game::Units::TroopType::Civilian;
  home_prod->build_time = 5.0F;
  const int villager_cost = Game::Units::TroopConfig::instance().get_production_cost(
      Game::Units::TroopType::Civilian);
  home_prod->max_units = 3;
  home_prod->manpower_available = villager_cost;
  home_prod->villager_cost = villager_cost;
  Game::Systems::PlayerResourceRegistry::instance().set(
      1, Game::Systems::ResourceType::Food, 40);

  const std::vector<Engine::Core::EntityID> selected = {home->get_id()};
  auto result = Game::Systems::ProductionService::start_production(
      world,
      Game::Systems::ProductionService::find_selected_home(world, selected, 1),
      Game::Units::TroopType::Civilian);

  EXPECT_EQ(result, Game::Systems::ProductionResult::Success);
  EXPECT_TRUE(home_prod->in_progress);
  EXPECT_EQ(home_prod->manpower_available, 0);
}

TEST(CivilianDeliverySystemTest, HomeCannotRecruitMoreThanThreeCivilians) {
  Engine::Core::World world;

  auto* home = world.create_entity();
  auto* home_unit = home->add_component<Engine::Core::UnitComponent>();
  auto* home_prod = home->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(home_unit, nullptr);
  ASSERT_NE(home_prod, nullptr);

  home_unit->spawn_type = Game::Units::SpawnType::Home;
  home_unit->owner_id = 1;
  home_prod->product_type = Game::Units::TroopType::Civilian;
  home_prod->build_time = 5.0F;
  home_prod->max_units = 3;
  home_prod->produced_count = 2;
  home_prod->in_progress = true;
  home_prod->manpower_available = 8;
  home_prod->villager_cost = 8;
  Game::Systems::PlayerResourceRegistry::instance().set(
      1, Game::Systems::ResourceType::Food, 40);

  const std::vector<Engine::Core::EntityID> selected = {home->get_id()};
  auto result = Game::Systems::ProductionService::start_production(
      world,
      Game::Systems::ProductionService::find_selected_home(world, selected, 1),
      Game::Units::TroopType::Civilian);

  EXPECT_EQ(result, Game::Systems::ProductionResult::PerBarracksLimitReached);
  EXPECT_TRUE(home_prod->in_progress);
  EXPECT_TRUE(home_prod->production_queue.empty());
  EXPECT_EQ(home_prod->manpower_available, 8);
}

TEST(CivilianDeliverySystemTest, CivilianEnteringBarracksTransfersManpower) {
  Engine::Core::World world;

  auto* barracks = world.create_entity();
  auto* barracks_transform =
      barracks->add_component<Engine::Core::TransformComponent>();
  auto* barracks_unit = barracks->add_component<Engine::Core::UnitComponent>();
  auto* barracks_prod = barracks->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(barracks_transform, nullptr);
  ASSERT_NE(barracks_unit, nullptr);
  ASSERT_NE(barracks_prod, nullptr);

  barracks_transform->position = {20.0F, 0.0F, 20.0F};
  barracks_unit->spawn_type = Game::Units::SpawnType::Barracks;
  barracks_unit->owner_id = 1;
  barracks_prod->manpower_available = 0;

  auto* civilian = world.create_entity();
  auto* civilian_transform =
      civilian->add_component<Engine::Core::TransformComponent>();
  auto* civilian_unit = civilian->add_component<Engine::Core::UnitComponent>();
  auto* delivery = civilian->add_component<Engine::Core::CivilianDeliveryComponent>();
  ASSERT_NE(civilian_transform, nullptr);
  ASSERT_NE(civilian_unit, nullptr);
  ASSERT_NE(delivery, nullptr);

  civilian_transform->position = {20.5F, 0.0F, 20.2F};
  civilian_unit->spawn_type = Game::Units::SpawnType::Civilian;
  civilian_unit->owner_id = 1;
  delivery->target_barracks_id = barracks->get_id();

  const auto civilian_id = civilian->get_id();

  Game::Systems::CivilianDeliverySystem system;
  system.update(&world, 0.016F);

  EXPECT_EQ(world.get_entity(civilian_id), nullptr);
  EXPECT_EQ(barracks_prod->manpower_available,
            Game::Systems::k_civilian_delivery_reserve_grant);
}

TEST(CivilianDeliverySystemTest, DeliveryTargetOutsideBarracksStillTransfersManpower) {
  Game::Systems::BuildingCollisionRegistry::instance().clear();
  Game::Systems::NavGrid::initialize(64, 64);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);

  Engine::Core::World world;

  auto* barracks = world.create_entity();
  auto* barracks_transform =
      barracks->add_component<Engine::Core::TransformComponent>();
  auto* barracks_unit = barracks->add_component<Engine::Core::UnitComponent>();
  auto* barracks_prod = barracks->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(barracks_transform, nullptr);
  ASSERT_NE(barracks_unit, nullptr);
  ASSERT_NE(barracks_prod, nullptr);

  barracks_transform->position = {20.0F, 0.0F, 20.0F};
  barracks_unit->spawn_type = Game::Units::SpawnType::Barracks;
  barracks_unit->owner_id = 1;
  barracks_prod->manpower_available = 0;

  auto& collision_registry = Game::Systems::BuildingCollisionRegistry::instance();
  collision_registry.register_building(barracks->get_id(),
                                       "barracks",
                                       barracks_transform->position.x,
                                       barracks_transform->position.z,
                                       barracks_unit->owner_id);
  pathfinder->update_navigation_grid();

  float const civilian_radius = 0.5F;
  QVector3D const delivery_target =
      Game::Systems::CommandService::structure_work_position(
          QVector3D(12.0F, 0.0F, 20.0F),
          QVector3D(
              barracks_transform->position.x, 0.0F, barracks_transform->position.z),
          "barracks",
          civilian_radius);

  EXPECT_FALSE(collision_registry.is_circle_overlapping_building(
      delivery_target.x(), delivery_target.z(), civilian_radius));

  auto* civilian = world.create_entity();
  auto* civilian_transform =
      civilian->add_component<Engine::Core::TransformComponent>();
  auto* civilian_unit = civilian->add_component<Engine::Core::UnitComponent>();
  auto* delivery = civilian->add_component<Engine::Core::CivilianDeliveryComponent>();
  ASSERT_NE(civilian_transform, nullptr);
  ASSERT_NE(civilian_unit, nullptr);
  ASSERT_NE(delivery, nullptr);

  civilian_transform->position = {delivery_target.x(), 0.0F, delivery_target.z()};
  civilian_unit->spawn_type = Game::Units::SpawnType::Civilian;
  civilian_unit->owner_id = 1;
  delivery->target_barracks_id = barracks->get_id();

  const auto civilian_id = civilian->get_id();

  Game::Systems::CivilianDeliverySystem system;
  system.update(&world, 0.016F);

  EXPECT_EQ(world.get_entity(civilian_id), nullptr);
  EXPECT_EQ(barracks_prod->manpower_available,
            Game::Systems::k_civilian_delivery_reserve_grant);

  collision_registry.clear();
}

TEST(CivilianDeliverySystemTest,
     DiagonalDeliveryTargetOutsideBarracksStillTransfersManpower) {
  Game::Systems::BuildingCollisionRegistry::instance().clear();
  Game::Systems::NavGrid::initialize(64, 64);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);

  Engine::Core::World world;

  auto* barracks = world.create_entity();
  auto* barracks_transform =
      barracks->add_component<Engine::Core::TransformComponent>();
  auto* barracks_unit = barracks->add_component<Engine::Core::UnitComponent>();
  auto* barracks_prod = barracks->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(barracks_transform, nullptr);
  ASSERT_NE(barracks_unit, nullptr);
  ASSERT_NE(barracks_prod, nullptr);

  barracks_transform->position = {20.0F, 0.0F, 20.0F};
  barracks_unit->spawn_type = Game::Units::SpawnType::Barracks;
  barracks_unit->owner_id = 1;
  barracks_prod->manpower_available = 0;

  auto& collision_registry = Game::Systems::BuildingCollisionRegistry::instance();
  collision_registry.register_building(barracks->get_id(),
                                       "barracks",
                                       barracks_transform->position.x,
                                       barracks_transform->position.z,
                                       barracks_unit->owner_id);
  pathfinder->update_navigation_grid();

  float const civilian_radius = 0.5F;
  QVector3D const delivery_target =
      Game::Systems::CommandService::structure_work_position(
          QVector3D(12.0F, 0.0F, 12.0F),
          QVector3D(
              barracks_transform->position.x, 0.0F, barracks_transform->position.z),
          "barracks",
          civilian_radius);

  EXPECT_FALSE(collision_registry.is_circle_overlapping_building(
      delivery_target.x(), delivery_target.z(), civilian_radius));

  auto* civilian = world.create_entity();
  auto* civilian_transform =
      civilian->add_component<Engine::Core::TransformComponent>();
  auto* civilian_unit = civilian->add_component<Engine::Core::UnitComponent>();
  auto* delivery = civilian->add_component<Engine::Core::CivilianDeliveryComponent>();
  ASSERT_NE(civilian_transform, nullptr);
  ASSERT_NE(civilian_unit, nullptr);
  ASSERT_NE(delivery, nullptr);

  civilian_transform->position = {delivery_target.x(), 0.0F, delivery_target.z()};
  civilian_unit->spawn_type = Game::Units::SpawnType::Civilian;
  civilian_unit->owner_id = 1;
  delivery->target_barracks_id = barracks->get_id();

  const auto civilian_id = civilian->get_id();

  Game::Systems::CivilianDeliverySystem system;
  system.update(&world, 0.016F);

  EXPECT_EQ(world.get_entity(civilian_id), nullptr);
  EXPECT_EQ(barracks_prod->manpower_available,
            Game::Systems::k_civilian_delivery_reserve_grant);

  collision_registry.clear();
}

TEST(CivilianDeliverySystemTest, FullBarracksRejectsCivilianWithoutConsumingIt) {
  Engine::Core::World world;

  auto* barracks = world.create_entity();
  auto* barracks_transform =
      barracks->add_component<Engine::Core::TransformComponent>();
  auto* barracks_unit = barracks->add_component<Engine::Core::UnitComponent>();
  auto* barracks_prod = barracks->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(barracks_transform, nullptr);
  ASSERT_NE(barracks_unit, nullptr);
  ASSERT_NE(barracks_prod, nullptr);

  barracks_transform->position = {20.0F, 0.0F, 20.0F};
  barracks_unit->spawn_type = Game::Units::SpawnType::Barracks;
  barracks_unit->owner_id = 1;
  barracks_prod->max_units = 100;
  barracks_prod->manpower_available = 100;

  auto* civilian = world.create_entity();
  auto const civilian_id = civilian->get_id();
  auto* civilian_transform =
      civilian->add_component<Engine::Core::TransformComponent>();
  auto* civilian_unit = civilian->add_component<Engine::Core::UnitComponent>();
  auto* delivery = civilian->add_component<Engine::Core::CivilianDeliveryComponent>();
  ASSERT_NE(civilian_transform, nullptr);
  ASSERT_NE(civilian_unit, nullptr);
  ASSERT_NE(delivery, nullptr);

  civilian_transform->position = {20.5F, 0.0F, 20.2F};
  civilian_unit->spawn_type = Game::Units::SpawnType::Civilian;
  civilian_unit->owner_id = 1;
  delivery->target_barracks_id = barracks->get_id();

  Game::Systems::CivilianDeliverySystem system;
  system.update(&world, 0.016F);

  auto* remaining_civilian = world.get_entity(civilian_id);
  ASSERT_NE(remaining_civilian, nullptr);
  EXPECT_EQ(
      remaining_civilian->get_component<Engine::Core::CivilianDeliveryComponent>(),
      nullptr);
  EXPECT_EQ(barracks_prod->manpower_available, 100);
}

TEST(TempleRecruitmentTest, HealersAreRecruitedAtTheTempleNotTheBarracks) {
  Engine::Core::World world;

  auto* barracks = world.create_entity();
  auto* barracks_unit = barracks->add_component<Engine::Core::UnitComponent>();
  auto* barracks_prod = barracks->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(barracks_unit, nullptr);
  ASSERT_NE(barracks_prod, nullptr);
  barracks_unit->spawn_type = Game::Units::SpawnType::Barracks;
  barracks_unit->owner_id = 1;
  barracks_prod->max_units = 100;
  barracks_prod->manpower_available = 100;

  auto* temple = world.create_entity();
  auto* temple_unit = temple->add_component<Engine::Core::UnitComponent>();
  auto* temple_prod = temple->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(temple_unit, nullptr);
  ASSERT_NE(temple_prod, nullptr);
  temple_unit->spawn_type = Game::Units::SpawnType::Temple;
  temple_unit->owner_id = 1;
  temple_prod->max_units = 100;
  temple_prod->manpower_available = 100;

  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.set(1, Game::Systems::ResourceType::Wood, 500);
  resources.set(1, Game::Systems::ResourceType::Stone, 500);
  resources.set(1, Game::Systems::ResourceType::Iron, 500);
  resources.set(1, Game::Systems::ResourceType::Food, 500);

  EXPECT_EQ(Game::Systems::recruiting_building_for(Game::Units::TroopType::Healer),
            Game::Units::SpawnType::Temple);

  EXPECT_EQ(Game::Systems::ProductionService::start_production(
                world, barracks->get_id(), Game::Units::TroopType::Healer),
            Game::Systems::ProductionResult::WrongBuilding);
  EXPECT_FALSE(barracks_prod->in_progress);

  EXPECT_EQ(Game::Systems::ProductionService::start_production(
                world, temple->get_id(), Game::Units::TroopType::Healer),
            Game::Systems::ProductionResult::Success);
  EXPECT_TRUE(temple_prod->in_progress);
  EXPECT_EQ(temple_prod->product_type, Game::Units::TroopType::Healer);
}

TEST(TempleRecruitmentTest, TheTempleDrillsNoSoldiers) {
  Engine::Core::World world;

  auto* temple = world.create_entity();
  auto* temple_unit = temple->add_component<Engine::Core::UnitComponent>();
  auto* temple_prod = temple->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(temple_unit, nullptr);
  ASSERT_NE(temple_prod, nullptr);
  temple_unit->spawn_type = Game::Units::SpawnType::Temple;
  temple_unit->owner_id = 1;
  temple_prod->max_units = 100;
  temple_prod->manpower_available = 100;

  EXPECT_EQ(Game::Systems::ProductionService::start_production(
                world, temple->get_id(), Game::Units::TroopType::Archer),
            Game::Systems::ProductionResult::WrongBuilding);
  EXPECT_FALSE(temple_prod->in_progress);
}

TEST(TempleRecruitmentTest, ASelectedTempleIsFoundAndReportsItsQueue) {
  Engine::Core::World world;

  auto* temple = world.create_entity();
  auto* temple_unit = temple->add_component<Engine::Core::UnitComponent>();
  auto* temple_prod = temple->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(temple_unit, nullptr);
  ASSERT_NE(temple_prod, nullptr);
  temple_unit->spawn_type = Game::Units::SpawnType::Temple;
  temple_unit->owner_id = 1;
  temple_prod->max_units = 100;
  temple_prod->manpower_available = 100;

  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.set(1, Game::Systems::ResourceType::Wood, 500);
  resources.set(1, Game::Systems::ResourceType::Stone, 500);
  resources.set(1, Game::Systems::ResourceType::Iron, 500);
  resources.set(1, Game::Systems::ResourceType::Food, 500);

  const std::vector<Engine::Core::EntityID> selected = {temple->get_id()};
  EXPECT_EQ(Game::Systems::ProductionService::find_selected_temple(world, selected, 1),
            temple->get_id());
  EXPECT_EQ(
      Game::Systems::ProductionService::find_selected_barracks(world, selected, 1),
      Engine::Core::NULL_ENTITY);

  ASSERT_EQ(Game::Systems::ProductionService::start_production(
                world, temple->get_id(), Game::Units::TroopType::Healer),
            Game::Systems::ProductionResult::Success);

  Game::Systems::ProductionState state;
  ASSERT_TRUE(Game::Systems::ProductionService::get_selected_temple_state(
      world, selected, 1, state));
  EXPECT_TRUE(state.has_temple);
  EXPECT_TRUE(state.in_progress);
  EXPECT_EQ(state.product_type, Game::Units::TroopType::Healer);
}

TEST(TempleRecruitmentTest, CivilianEnteringTheTempleTransfersManpower) {
  Engine::Core::World world;

  auto* temple = world.create_entity();
  auto* temple_transform = temple->add_component<Engine::Core::TransformComponent>();
  auto* temple_unit = temple->add_component<Engine::Core::UnitComponent>();
  auto* temple_prod = temple->add_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(temple_transform, nullptr);
  ASSERT_NE(temple_unit, nullptr);
  ASSERT_NE(temple_prod, nullptr);

  temple_transform->position = {20.0F, 0.0F, 20.0F};
  temple_unit->spawn_type = Game::Units::SpawnType::Temple;
  temple_unit->owner_id = 1;
  temple_prod->max_units = 100;
  temple_prod->manpower_available = 0;

  auto* civilian = world.create_entity();
  auto* civilian_transform =
      civilian->add_component<Engine::Core::TransformComponent>();
  auto* civilian_unit = civilian->add_component<Engine::Core::UnitComponent>();
  auto* delivery = civilian->add_component<Engine::Core::CivilianDeliveryComponent>();
  ASSERT_NE(civilian_transform, nullptr);
  ASSERT_NE(civilian_unit, nullptr);
  ASSERT_NE(delivery, nullptr);

  civilian_transform->position = {20.5F, 0.0F, 20.2F};
  civilian_unit->spawn_type = Game::Units::SpawnType::Civilian;
  civilian_unit->owner_id = 1;
  delivery->target_barracks_id = temple->get_id();

  const auto civilian_id = civilian->get_id();

  Game::Systems::CivilianDeliverySystem system;
  system.update(&world, 0.016F);

  EXPECT_EQ(world.get_entity(civilian_id), nullptr);
  EXPECT_EQ(temple_prod->manpower_available,
            Game::Systems::k_civilian_delivery_reserve_grant);
}

TEST(CivilianDeliverySystemTest, ACivilianTakenIntoTheBarracksGivesItsPopulationBack) {
  Engine::Core::World world;

  const auto villager = [&world](int owner) {
    auto* entity = world.create_entity();
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::Civilian;
    unit->owner_id = owner;
    unit->health = 10;
    unit->max_health = 10;
    return entity->get_id();
  };

  constexpr int k_owner = 1;
  const auto first = villager(k_owner);
  (void)villager(k_owner);

  const int with_both = Game::Systems::troop_count_for(world, k_owner);
  ASSERT_GT(with_both, 0);

  world.destroy_entity(first);

  EXPECT_LT(Game::Systems::troop_count_for(world, k_owner), with_both)
      << "a civilian absorbed into a barracks leaves the field, and the population "
         "it was costing has to come back with it";
}

} // namespace

namespace {

struct GateFixture {
  Engine::Core::World world;
  Engine::Core::Entity* barracks{nullptr};
  Engine::Core::TransformComponent* barracks_transform{nullptr};
  Engine::Core::ProductionComponent* barracks_prod{nullptr};

  GateFixture() {
    barracks = world.create_entity();
    barracks_transform = barracks->add_component<Engine::Core::TransformComponent>();
    auto* unit = barracks->add_component<Engine::Core::UnitComponent>();
    barracks_prod = barracks->add_component<Engine::Core::ProductionComponent>();
    barracks_transform->position = {20.0F, 0.0F, 20.0F};
    barracks_transform->rotation.y = 90.0F;
    unit->spawn_type = Game::Units::SpawnType::Barracks;
    unit->owner_id = 1;
    barracks_prod->manpower_available = 0;
  }

  auto walking_civilian(const QVector3D& at) -> Engine::Core::EntityID {
    auto* civilian = world.create_entity();
    auto* transform = civilian->add_component<Engine::Core::TransformComponent>();
    auto* unit = civilian->add_component<Engine::Core::UnitComponent>();
    auto* delivery = civilian->add_component<Engine::Core::CivilianDeliveryComponent>();
    auto* movement = civilian->add_component<Engine::Core::MovementComponent>();
    transform->position = {at.x(), 0.0F, at.z()};
    unit->spawn_type = Game::Units::SpawnType::Civilian;
    unit->owner_id = 1;
    delivery->target_barracks_id = barracks->get_id();
    MovementTestAccess::walk_to(*civilian, at.x() + 6.0F, at.z());
    return civilian->get_id();
  }
};

} // namespace

TEST(CivilianDeliverySystemTest,
     AWalkingCivilianBrushingTheSideOfTheBarracksIsNotTakenIn) {
  GateFixture f;
  const auto gate = Game::Systems::barracks_gate(*f.barracks_transform);
  const QVector3D side = QVector3D(20.0F, 0.0F, 20.0F) - gate.outward * 2.2F +
                         QVector3D(gate.outward.z(), 0.0F, -gate.outward.x()) * 2.4F;
  const auto id = f.walking_civilian(side);

  Game::Systems::CivilianDeliverySystem system;
  system.update(&f.world, 0.016F);

  EXPECT_NE(f.world.get_entity(id), nullptr) << "civilians go in through the gate only";
  EXPECT_EQ(f.barracks_prod->manpower_available, 0);
}

TEST(CivilianDeliverySystemTest, ACivilianAtTheGateStepsIn) {
  GateFixture f;
  const auto gate = Game::Systems::barracks_gate(*f.barracks_transform);
  const auto id = f.walking_civilian(gate.position + gate.outward * 0.3F);

  Game::Systems::CivilianDeliverySystem system;
  system.update(&f.world, 0.016F);

  EXPECT_EQ(f.world.get_entity(id), nullptr);
  EXPECT_EQ(f.barracks_prod->manpower_available,
            Game::Systems::k_civilian_delivery_reserve_grant);
}

TEST(RecruitmentGateTest, TheGateFacesOutOfTheBarracksFront) {
  Engine::Core::TransformComponent transform;
  transform.position = {10.0F, 0.0F, -4.0F};
  transform.rotation.y = 0.0F;
  const auto gate = Game::Systems::barracks_gate(transform);
  const auto body =
      Game::Systems::BuildingCollisionRegistry::get_building_body("barracks");
  EXPECT_NEAR(gate.outward.z(), 1.0F, 1e-4F);
  EXPECT_GT(gate.position.z(), -4.0F + body.offset_z + body.depth * 0.5F)
      << "the gate must lie outside the barracks body";

  transform.rotation.y = 90.0F;
  const auto turned = Game::Systems::barracks_gate(transform);
  EXPECT_NEAR(turned.outward.x(), 1.0F, 1e-4F) << "the gate turns with the building";
}

TEST(RecruitmentGateTest, AssemblySlotsDoNotStack) {
  Engine::Core::TransformComponent transform;
  const auto gate = Game::Systems::barracks_gate(transform);
  const QVector3D assembly = gate.position + gate.outward * 2.6F;
  for (int a = 0; a < 6; ++a) {
    for (int b = a + 1; b < 6; ++b) {
      const QVector3D pa = Game::Systems::barracks_assembly_slot(assembly, gate, a);
      const QVector3D pb = Game::Systems::barracks_assembly_slot(assembly, gate, b);
      EXPECT_GT((pa - pb).length(), 1.0F) << a << " and " << b << " share a spot";
    }
  }
}
