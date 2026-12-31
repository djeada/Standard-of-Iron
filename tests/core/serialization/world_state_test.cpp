#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "core/component_economy.h"
#include "core/death_sequence.h"
#include "save/entity_codec.h"
#include "save/serialization.h"
#include "systems/economy/production_service.h"
#include "systems/nation_id.h"
#include "systems/owner_queries.h"
#include "systems/owner_registry.h"
#include "tests/core/serialization/fixture.h"
#include "tests/support/movement_test_access.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace TestSupport::SerializationCases {

using namespace Engine::Core;

TEST_F(SerializationTest, WorldSerializationPreservesScatterSources) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 5;
  map_def.grid.height = 5;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::FireCamp,
                                 .x = 2.0F,
                                 .z = 1.0F,
                                 .intensity = 1.15F,
                                 .radius = 3.75F,
                                 .persistent = false});
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::DeadTree,
                                 .x = 1.0F,
                                 .z = 3.0F,
                                 .scale = 1.4F,
                                 .rotation = 0.6F});
  Game::Map::TerrainService::instance().initialize(map_def);

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto new_world = std::make_unique<World>();
  Serialization::deserialize_world(new_world.get(), doc);

  auto& terrain = Game::Map::TerrainService::instance();
  ASSERT_EQ(terrain.world_props().size(), 2U);
  EXPECT_EQ(terrain.world_props().front().type, Game::Map::WorldProp::Type::FireCamp);
  EXPECT_FLOAT_EQ(terrain.world_props().front().intensity, 1.15F);
  EXPECT_FALSE(terrain.world_props().front().persistent);
  EXPECT_EQ(terrain.world_props().back().type, Game::Map::WorldProp::Type::DeadTree);
  EXPECT_FLOAT_EQ(terrain.world_props().back().scale, 1.4F);
}

TEST_F(SerializationTest, WorldSerializationPreservesIronOreProp) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 5;
  map_def.grid.height = 5;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::IronOre,
                                 .x = 3.0F,
                                 .z = 2.0F,
                                 .scale = 1.2F,
                                 .rotation = 0.3F});
  Game::Map::TerrainService::instance().initialize(map_def);

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto new_world = std::make_unique<World>();
  Serialization::deserialize_world(new_world.get(), doc);

  auto& terrain = Game::Map::TerrainService::instance();
  ASSERT_EQ(terrain.world_props().size(), 1U);
  EXPECT_EQ(terrain.world_props().front().type, Game::Map::WorldProp::Type::IronOre);
  EXPECT_FLOAT_EQ(terrain.world_props().front().x, 3.0F);
  EXPECT_FLOAT_EQ(terrain.world_props().front().z, 2.0F);
  EXPECT_FLOAT_EQ(terrain.world_props().front().scale, 1.2F);
}

TEST_F(SerializationTest, WorldSerializationPreservesCursedGoldVeinProp) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 5;
  map_def.grid.height = 5;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::CursedGoldVein,
                                 .x = 1.0F,
                                 .z = 3.0F,
                                 .scale = 1.1F,
                                 .rotation = 0.25F});
  Game::Map::TerrainService::instance().initialize(map_def);

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto new_world = std::make_unique<World>();
  Serialization::deserialize_world(new_world.get(), doc);

  auto& terrain = Game::Map::TerrainService::instance();
  ASSERT_EQ(terrain.world_props().size(), 1U);
  EXPECT_EQ(terrain.world_props().front().type,
            Game::Map::WorldProp::Type::CursedGoldVein);
  EXPECT_FLOAT_EQ(terrain.world_props().front().x, 1.0F);
  EXPECT_FLOAT_EQ(terrain.world_props().front().z, 3.0F);
  EXPECT_FLOAT_EQ(terrain.world_props().front().scale, 1.1F);
}

TEST_F(SerializationTest, WorldSerializationPreservesMagicShrineProp) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 5;
  map_def.grid.height = 5;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::MagicShrine,
                                 .x = 2.0F,
                                 .z = 4.0F,
                                 .scale = 1.0F,
                                 .rotation = 0.5F});
  Game::Map::TerrainService::instance().initialize(map_def);

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto new_world = std::make_unique<World>();
  Serialization::deserialize_world(new_world.get(), doc);

  auto& terrain = Game::Map::TerrainService::instance();
  ASSERT_EQ(terrain.world_props().size(), 1U);
  EXPECT_EQ(terrain.world_props().front().type,
            Game::Map::WorldProp::Type::MagicShrine);
  EXPECT_FLOAT_EQ(terrain.world_props().front().x, 2.0F);
  EXPECT_FLOAT_EQ(terrain.world_props().front().z, 4.0F);
  EXPECT_FLOAT_EQ(terrain.world_props().front().scale, 1.0F);
  EXPECT_FLOAT_EQ(terrain.world_props().front().rotation, 0.5F);
}

TEST_F(SerializationTest, WorldSerializationPreservesAuthoredScatterSeedsAfterHarvest) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 5;
  map_def.grid.height = 5;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::PineTree,
                                 .x = 1.0F,
                                 .z = 1.0F,
                                 .scale = 1.2F,
                                 .rotation = 0.2F});
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::IronOre,
                                 .x = 3.0F,
                                 .z = 2.0F,
                                 .scale = 1.0F,
                                 .rotation = 0.4F});
  Game::Map::TerrainService::instance().initialize(map_def);

  auto& terrain = Game::Map::TerrainService::instance();
  ASSERT_EQ(terrain.world_props().size(), 2U);
  ASSERT_TRUE(terrain.harvest_world_prop(terrain.world_props().front().id));

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto new_world = std::make_unique<World>();
  Serialization::deserialize_world(new_world.get(), doc);

  ASSERT_EQ(terrain.world_props().size(), 1U);
  EXPECT_EQ(terrain.world_props().front().type, Game::Map::WorldProp::Type::IronOre);
  ASSERT_EQ(terrain.authored_world_props().size(), 2U);
  EXPECT_EQ(terrain.authored_world_props().front().type,
            Game::Map::WorldProp::Type::PineTree);
  EXPECT_EQ(terrain.authored_world_props().back().type,
            Game::Map::WorldProp::Type::IronOre);
}

TEST_F(SerializationTest, MultipleUnitsPositionsAndHealthPreserved) {

  struct UnitData {
    float x, y, z;
    int health;
    int max_health;
    int owner_id;
    Game::Units::SpawnType spawn_type;
  };

  std::vector<UnitData> original_units = {
      {10.0F, 0.0F, 20.0F, 80, 100, 1, Game::Units::SpawnType::Archer},
      {15.5F, 1.0F, 25.5F, 45, 100, 1, Game::Units::SpawnType::Spearman},
      {30.0F, 0.0F, 40.0F, 100, 100, 2, Game::Units::SpawnType::Swordsman},
      {35.5F, 2.0F, 45.5F, 60, 150, 2, Game::Units::SpawnType::HorseArcher},
      {50.0F, 0.5F, 60.0F, 25, 80, 1, Game::Units::SpawnType::Catapult},
  };

  std::vector<EntityID> entity_ids;
  for (const auto& unit_data : original_units) {
    auto* entity = world->create_entity();
    entity_ids.push_back(entity->get_id());

    auto* transform = entity->add_component<TransformComponent>();
    transform->position.x = unit_data.x;
    transform->position.y = unit_data.y;
    transform->position.z = unit_data.z;

    auto* unit = entity->add_component<UnitComponent>();
    unit->health = unit_data.health;
    unit->max_health = unit_data.max_health;
    unit->owner_id = unit_data.owner_id;
    unit->spawn_type = unit_data.spawn_type;
  }

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto restored_world = std::make_unique<World>();
  Serialization::deserialize_world(restored_world.get(), doc);

  EXPECT_EQ(restored_world->entity_count(), original_units.size());

  for (size_t i = 0; i < entity_ids.size(); ++i) {
    auto* entity = restored_world->get_entity(entity_ids[i]);
    ASSERT_NE(entity, nullptr) << "Entity " << i << " not found";

    auto* transform = entity->get_component<TransformComponent>();
    ASSERT_NE(transform, nullptr);
    EXPECT_FLOAT_EQ(transform->position.x, original_units[i].x)
        << "Unit " << i << " X position mismatch";
    EXPECT_FLOAT_EQ(transform->position.y, original_units[i].y)
        << "Unit " << i << " Y position mismatch";
    EXPECT_FLOAT_EQ(transform->position.z, original_units[i].z)
        << "Unit " << i << " Z position mismatch";

    auto* unit = entity->get_component<UnitComponent>();
    ASSERT_NE(unit, nullptr);
    EXPECT_EQ(unit->health, original_units[i].health)
        << "Unit " << i << " health mismatch";
    EXPECT_EQ(unit->max_health, original_units[i].max_health)
        << "Unit " << i << " max_health mismatch";
    EXPECT_EQ(unit->owner_id, original_units[i].owner_id)
        << "Unit " << i << " owner_id mismatch";
    EXPECT_EQ(unit->spawn_type, original_units[i].spawn_type)
        << "Unit " << i << " spawn_type mismatch";
  }
}

TEST_F(SerializationTest, OwnerRegistryTeamsAndColorsPreserved) {

  auto& registry = Game::Systems::OwnerRegistry::instance();
  registry.clear();

  int const player1 =
      registry.register_owner(Game::Systems::OwnerType::Player, "Blue Kingdom");
  int const player2 =
      registry.register_owner(Game::Systems::OwnerType::AI, "Red Empire");
  int const player3 =
      registry.register_owner(Game::Systems::OwnerType::Player, "Green Alliance");

  registry.set_owner_team(player1, 1);
  registry.set_owner_team(player2, 2);
  registry.set_owner_team(player3, 1);

  registry.set_owner_color(player1, 0.1F, 0.2F, 0.9F);
  registry.set_owner_color(player2, 0.9F, 0.1F, 0.1F);
  registry.set_owner_color(player3, 0.1F, 0.9F, 0.2F);

  registry.set_local_player_id(player1);

  for (int i = 0; i < 3; ++i) {
    auto* entity = world->create_entity();
    auto* unit = entity->add_component<UnitComponent>();
    unit->owner_id = player1;
  }
  for (int i = 0; i < 2; ++i) {
    auto* entity = world->create_entity();
    auto* unit = entity->add_component<UnitComponent>();
    unit->owner_id = player2;
  }

  QJsonDocument const doc = Serialization::serialize_world(world.get());

  registry.clear();
  auto restored_world = std::make_unique<World>();
  Serialization::deserialize_world(restored_world.get(), doc);

  EXPECT_EQ(registry.get_local_player_id(), player1);

  EXPECT_EQ(registry.get_owner_team(player1), 1);
  EXPECT_EQ(registry.get_owner_team(player2), 2);
  EXPECT_EQ(registry.get_owner_team(player3), 1);

  EXPECT_TRUE(registry.are_allies(player1, player3));
  EXPECT_TRUE(registry.are_enemies(player1, player2));
  EXPECT_TRUE(registry.are_enemies(player2, player3));

  auto color1 = registry.get_owner_color(player1);
  EXPECT_FLOAT_EQ(color1[0], 0.1F);
  EXPECT_FLOAT_EQ(color1[1], 0.2F);
  EXPECT_FLOAT_EQ(color1[2], 0.9F);

  auto color2 = registry.get_owner_color(player2);
  EXPECT_FLOAT_EQ(color2[0], 0.9F);
  EXPECT_FLOAT_EQ(color2[1], 0.1F);
  EXPECT_FLOAT_EQ(color2[2], 0.1F);

  auto color3 = registry.get_owner_color(player3);
  EXPECT_FLOAT_EQ(color3[0], 0.1F);
  EXPECT_FLOAT_EQ(color3[1], 0.9F);
  EXPECT_FLOAT_EQ(color3[2], 0.2F);

  EXPECT_EQ(registry.get_owner_name(player1), "Blue Kingdom");
  EXPECT_EQ(registry.get_owner_name(player2), "Red Empire");
  EXPECT_EQ(registry.get_owner_name(player3), "Green Alliance");

  EXPECT_TRUE(registry.is_player(player1));
  EXPECT_TRUE(registry.is_ai(player2));
  EXPECT_TRUE(registry.is_player(player3));

  registry.clear();
}

TEST_F(SerializationTest, BuildingOwnershipAndCaptureStatePreserved) {

  struct BuildingData {
    float x, z;
    int owner_id;
    int capturing_player_id;
    float capture_progress;
    bool is_being_captured;
  };

  std::vector<BuildingData> buildings = {
      {100.0F, 100.0F, 1, -1, 0.0F, false},
      {200.0F, 200.0F, 2, 1, 7.5F, true},
      {300.0F, 300.0F, 1, 2, 15.0F, true},
      {400.0F, 400.0F, -1, -1, 0.0F, false},
  };

  std::vector<EntityID> building_ids;
  for (const auto& bldg : buildings) {
    auto* entity = world->create_entity();
    building_ids.push_back(entity->get_id());

    auto* transform = entity->add_component<TransformComponent>();
    transform->position.x = bldg.x;
    transform->position.z = bldg.z;

    entity->add_component<BuildingComponent>();

    auto* unit = entity->add_component<UnitComponent>();
    unit->owner_id = bldg.owner_id;

    auto* capture = entity->add_component<CaptureComponent>();
    capture->capturing_player_id = bldg.capturing_player_id;
    capture->capture_progress = bldg.capture_progress;
    capture->is_being_captured = bldg.is_being_captured;
  }

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto restored_world = std::make_unique<World>();
  Serialization::deserialize_world(restored_world.get(), doc);

  for (size_t i = 0; i < building_ids.size(); ++i) {
    auto* entity = restored_world->get_entity(building_ids[i]);
    ASSERT_NE(entity, nullptr) << "Building " << i << " not found";

    auto* transform = entity->get_component<TransformComponent>();
    ASSERT_NE(transform, nullptr);
    EXPECT_FLOAT_EQ(transform->position.x, buildings[i].x)
        << "Building " << i << " X position mismatch";
    EXPECT_FLOAT_EQ(transform->position.z, buildings[i].z)
        << "Building " << i << " Z position mismatch";

    EXPECT_NE(entity->get_component<BuildingComponent>(), nullptr);

    auto* unit = entity->get_component<UnitComponent>();
    ASSERT_NE(unit, nullptr);
    EXPECT_EQ(unit->owner_id, buildings[i].owner_id)
        << "Building " << i << " owner mismatch";

    auto* capture = entity->get_component<CaptureComponent>();
    ASSERT_NE(capture, nullptr);
    EXPECT_EQ(capture->capturing_player_id, buildings[i].capturing_player_id)
        << "Building " << i << " capturing_player_id mismatch";
    EXPECT_FLOAT_EQ(capture->capture_progress, buildings[i].capture_progress)
        << "Building " << i << " capture_progress mismatch";
    EXPECT_EQ(capture->is_being_captured, buildings[i].is_being_captured)
        << "Building " << i << " is_being_captured mismatch";
  }
}

TEST_F(SerializationTest, NationIdentityPreserved) {

  auto* roman_unit = world->create_entity();
  auto* carthage_unit = world->create_entity();
  auto roman_id = roman_unit->get_id();
  auto carthage_id = carthage_unit->get_id();

  auto* roman_unit_comp = roman_unit->add_component<UnitComponent>();
  roman_unit_comp->nation_id = Game::Systems::NationID::RomanRepublic;
  roman_unit_comp->spawn_type = Game::Units::SpawnType::Spearman;

  auto* carthage_unit_comp = carthage_unit->add_component<UnitComponent>();
  carthage_unit_comp->nation_id = Game::Systems::NationID::Carthage;
  carthage_unit_comp->spawn_type = Game::Units::SpawnType::Archer;

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto restored_world = std::make_unique<World>();
  Serialization::deserialize_world(restored_world.get(), doc);

  auto* restored_roman = restored_world->get_entity(roman_id);
  auto* restored_carthage = restored_world->get_entity(carthage_id);

  auto* restored_roman_comp = restored_roman->get_component<UnitComponent>();
  EXPECT_EQ(restored_roman_comp->nation_id, Game::Systems::NationID::RomanRepublic);
  EXPECT_EQ(restored_roman_comp->spawn_type, Game::Units::SpawnType::Spearman);

  auto* restored_carthage_comp = restored_carthage->get_component<UnitComponent>();
  EXPECT_EQ(restored_carthage_comp->nation_id, Game::Systems::NationID::Carthage);
  EXPECT_EQ(restored_carthage_comp->spawn_type, Game::Units::SpawnType::Archer);
}

TEST_F(SerializationTest, ASaveLeavesTheFallenOut) {
  const auto standing = world->create_entity()->get_id();
  world->emplace<UnitComponent>(standing);
  auto* fallen = world->create_entity();
  fallen->add_component<UnitComponent>();
  begin_death_sequence(*fallen, 0U);

  World loaded;
  Serialization::deserialize_world(&loaded,
                                   Serialization::serialize_world(world.get()));
  EXPECT_NE(loaded.get_entity(standing), nullptr);
  EXPECT_EQ(loaded.get_entity(fallen->get_id()), nullptr)
      << "without its death nothing would ever clear it away";
}

namespace {

auto build_populated_world(Engine::Core::World& world) -> std::vector<EntityID> {
  std::vector<EntityID> ids;

  auto* archer = world.create_entity();
  ids.push_back(archer->get_id());
  auto* archer_transform = archer->add_component<TransformComponent>();
  archer_transform->position = {12.5F, 0.25F, 34.75F};
  archer_transform->rotation.y = 47.0F;
  auto* archer_unit = archer->add_component<UnitComponent>();
  archer_unit->health = 63;
  archer_unit->max_health = 100;
  archer_unit->owner_id = 1;
  archer_unit->spawn_type = Game::Units::SpawnType::Archer;
  archer_unit->nation_id = Game::Systems::NationID::RomanRepublic;
  auto* archer_attack = archer->add_component<AttackComponent>();
  archer_attack->damage = 21;
  archer_attack->range = 14.5F;
  archer_attack->current_mode = AttackComponent::CombatMode::Ranged;

  auto* mover = world.create_entity();
  ids.push_back(mover->get_id());
  mover->add_component<TransformComponent>()->position = {40.0F, 0.0F, 8.0F};
  auto* mover_unit = mover->add_component<UnitComponent>();
  mover_unit->health = 88;
  mover_unit->max_health = 120;
  mover_unit->owner_id = 2;
  mover_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* movement = mover->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*mover, 45.0F, 12.0F);
  MovementTestAccess::set_vx(*movement, 1.5F);
  MovementTestAccess::set_vz(*movement, -0.75F);

  auto* building = world.create_entity();
  ids.push_back(building->get_id());
  building->add_component<TransformComponent>()->position = {70.0F, 0.0F, 70.0F};
  auto* building_unit = building->add_component<UnitComponent>();
  building_unit->health = 400;
  building_unit->max_health = 400;
  building_unit->owner_id = 2;
  building_unit->spawn_type = Game::Units::SpawnType::Barracks;
  auto* building_component = building->add_component<BuildingComponent>();
  building_component->original_nation_id = Game::Systems::NationID::Carthage;

  return ids;
}

} // namespace

TEST_F(SerializationTest, AWorldSurvivesFiveRoundTripsUnchanged) {
  build_populated_world(*world);

  const QJsonDocument first = Serialization::serialize_world(world.get());
  ASSERT_FALSE(first.isNull());

  QJsonDocument previous = first;
  for (int round = 1; round <= 5; ++round) {
    auto restored = std::make_unique<World>();
    Serialization::deserialize_world(restored.get(), previous);

    const QJsonDocument again = Serialization::serialize_world(restored.get());
    EXPECT_EQ(again.toJson(QJsonDocument::Compact),
              first.toJson(QJsonDocument::Compact))
        << "round " << round << " of the save/load cycle changed the world";
    previous = again;
  }
}

TEST_F(SerializationTest, ReloadingIntoTheSameWorldDoesNotAccumulate) {
  const std::vector<EntityID> ids = build_populated_world(*world);
  const QJsonDocument save = Serialization::serialize_world(world.get());
  const std::size_t expected = world->entity_count();
  ASSERT_EQ(expected, ids.size());

  auto live = std::make_unique<World>();
  for (int load = 1; load <= 5; ++load) {
    live->clear();
    Serialization::deserialize_world(live.get(), save);

    EXPECT_EQ(live->entity_count(), expected)
        << "load " << load << " left entities behind from the previous one";

    for (const EntityID id : ids) {
      auto* entity = live->get_entity(id);
      ASSERT_NE(entity, nullptr) << "load " << load << " lost entity " << id;
      EXPECT_NE(entity->get_component<TransformComponent>(), nullptr)
          << "load " << load << " lost the transform on " << id;
      EXPECT_NE(entity->get_component<UnitComponent>(), nullptr)
          << "load " << load << " lost the unit on " << id;
    }

    EXPECT_EQ(Serialization::serialize_world(live.get()).toJson(QJsonDocument::Compact),
              save.toJson(QJsonDocument::Compact))
        << "load " << load << " produced a different world than the save it read";
  }
}

TEST_F(SerializationTest, LoadingADifferentSaveReplacesTheWorldEntirely) {
  build_populated_world(*world);
  const QJsonDocument first_save = Serialization::serialize_world(world.get());
  const std::size_t first_count = world->entity_count();

  auto other = std::make_unique<World>();
  auto* lone = other->create_entity();
  const EntityID lone_id = lone->get_id();
  lone->add_component<TransformComponent>()->position = {1.0F, 0.0F, 1.0F};
  auto* lone_unit = lone->add_component<UnitComponent>();
  lone_unit->health = 10;
  lone_unit->max_health = 10;
  lone_unit->owner_id = 1;
  lone_unit->spawn_type = Game::Units::SpawnType::Archer;
  const QJsonDocument second_save = Serialization::serialize_world(other.get());

  auto live = std::make_unique<World>();
  live->clear();
  Serialization::deserialize_world(live.get(), first_save);
  ASSERT_EQ(live->entity_count(), first_count);

  live->clear();
  Serialization::deserialize_world(live.get(), second_save);
  EXPECT_EQ(live->entity_count(), 1U)
      << "the previous save's units survived loading a different one";
  EXPECT_NE(live->get_entity(lone_id), nullptr);
}

TEST_F(SerializationTest, AlternatingBetweenTwoSavesKeepsEachMapsProps) {
  const auto snapshot_of = [](Game::Map::WorldProp::Type prop_type,
                              float scale) -> QJsonDocument {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 6;
    map_def.grid.height = 6;
    map_def.grid.tile_size = 1.0F;
    map_def.world_props.push_back(
        {.type = prop_type, .x = 2.0F, .z = 2.0F, .scale = scale});
    Game::Map::TerrainService::instance().initialize(map_def);

    auto source = std::make_unique<World>();
    auto* entity = source->create_entity();
    entity->add_component<TransformComponent>()->position = {2.0F, 0.0F, 2.0F};
    auto* unit = entity->add_component<UnitComponent>();
    unit->health = 50;
    unit->max_health = 50;
    unit->owner_id = 1;
    unit->spawn_type = Game::Units::SpawnType::Archer;
    return Serialization::serialize_world(source.get());
  };

  const QJsonDocument save_a = snapshot_of(Game::Map::WorldProp::Type::DeadTree, 1.4F);
  const QJsonDocument save_b = snapshot_of(Game::Map::WorldProp::Type::FireCamp, 0.8F);

  auto live = std::make_unique<World>();
  for (int round = 1; round <= 3; ++round) {
    live->clear();
    Serialization::deserialize_world(live.get(), save_a);
    const auto& after_a = Game::Map::TerrainService::instance().world_props();
    ASSERT_EQ(after_a.size(), 1U) << "round " << round << ": props accumulated on A";
    EXPECT_EQ(after_a.front().type, Game::Map::WorldProp::Type::DeadTree)
        << "round " << round << ": A came back with the other map's prop";
    EXPECT_FLOAT_EQ(after_a.front().scale, 1.4F);

    live->clear();
    Serialization::deserialize_world(live.get(), save_b);
    const auto& after_b = Game::Map::TerrainService::instance().world_props();
    ASSERT_EQ(after_b.size(), 1U) << "round " << round << ": props accumulated on B";
    EXPECT_EQ(after_b.front().type, Game::Map::WorldProp::Type::FireCamp)
        << "round " << round << ": B kept a prop from A";
    EXPECT_FLOAT_EQ(after_b.front().scale, 0.8F);
  }
}

} // namespace TestSupport::SerializationCases
