#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "core/component_economy.h"
#include "save/entity_codec.h"
#include "save/serialization.h"
#include "systems/economy/production_service.h"
#include "systems/nation_id.h"
#include "systems/owner_queries.h"
#include "systems/owner_registry.h"
#include "tests/core/serialization/fixture.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace TestSupport::SerializationCases {

using namespace Engine::Core;

TEST_F(SerializationTest, HealerRecoverySurvivesSavingAndLoading) {
  auto* entity = world->create_entity();
  entity->add_component<HealerComponent>();
  auto* recovery = entity->add_component<HealingRecoveryComponent>();
  recovery->remaining = 6.25F;
  recovery->healer_pulses = 2;

  World restored;
  Serialization::deserialize_world(&restored,
                                   Serialization::serialize_world(world.get()));
  const auto* restored_recovery =
      restored.try_get<HealingRecoveryComponent>(entity->get_id());
  ASSERT_NE(restored_recovery, nullptr);
  EXPECT_FLOAT_EQ(restored_recovery->remaining, 6.25F);
  EXPECT_EQ(restored_recovery->healer_pulses, 2);
}

TEST_F(SerializationTest, AHealerCapMigrationPrefersFieldedUnitsAndActiveTraining) {
  using Game::Units::SpawnType;
  using Game::Units::TroopType;
  auto add_unit = [&](int owner, SpawnType type) {
    auto* entity = world->create_entity();
    auto* unit = entity->add_component<UnitComponent>(100, 100, 1.0F, 5.0F);
    unit->owner_id = owner;
    unit->spawn_type = type;
    return entity;
  };
  auto add_temple = [&](int owner, TroopType active) {
    auto* temple = add_unit(owner, SpawnType::Temple);
    auto* production = temple->add_component<ProductionComponent>();
    production->in_progress = true;
    production->time_remaining = 15.0F;
    production->product_type = active;
    production->production_queue = {TroopType::Healer};
    return temple->get_id();
  };
  const auto first = add_unit(1, SpawnType::Healer)->get_id();
  const auto second = add_unit(1, SpawnType::Healer)->get_id();
  const auto excess = add_unit(1, SpawnType::Healer)->get_id();
  auto* removed = add_unit(1, SpawnType::Healer);
  removed->add_component<PendingRemovalComponent>();
  const auto full_temple = add_temple(1, TroopType::Healer);
  add_unit(2, SpawnType::Healer);
  const auto active_temple = add_temple(2, TroopType::Healer);
  const auto queued_temple = add_temple(2, TroopType::Archer);

  World restored;
  Serialization::deserialize_world(&restored,
                                   Serialization::serialize_world(world.get()));
  EXPECT_NE(restored.get_entity(first), nullptr);
  EXPECT_NE(restored.get_entity(second), nullptr);
  EXPECT_EQ(restored.get_entity(excess), nullptr);
  EXPECT_EQ(restored.get_entity(removed->get_id()), nullptr);
  for (const int owner : {1, 2}) {
    EXPECT_EQ(
        Game::Systems::squads_fielded_or_training(restored, owner, TroopType::Healer),
        2);
  }
  const auto* full = restored.try_get<ProductionComponent>(full_temple);
  const auto* active = restored.try_get<ProductionComponent>(active_temple);
  const auto* queued = restored.try_get<ProductionComponent>(queued_temple);
  ASSERT_NE(full, nullptr);
  ASSERT_NE(active, nullptr);
  ASSERT_NE(queued, nullptr);
  EXPECT_FALSE(full->in_progress);
  EXPECT_TRUE(full->production_queue.empty());
  EXPECT_TRUE(active->in_progress);
  EXPECT_FLOAT_EQ(active->time_remaining, 15.0F);
  EXPECT_TRUE(active->production_queue.empty());
  EXPECT_EQ(queued->product_type, TroopType::Archer);
  EXPECT_TRUE(queued->production_queue.empty());

  World reloaded;
  Serialization::deserialize_world(&reloaded,
                                   Serialization::serialize_world(&restored));
  EXPECT_EQ(Game::Systems::squads_fielded_or_training(reloaded, 2, TroopType::Healer),
            2);
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                reloaded, active_temple, TroopType::Healer),
            Game::Systems::ProductionResult::TypeLimitReached);
}

TEST_F(SerializationTest, MixedTempleQueuePreservesSeparatePhilosopherSlots) {
  using Game::Units::SpawnType;
  using Game::Units::TroopType;
  auto add_unit = [&](SpawnType type) {
    auto* entity = world->create_entity();
    auto* unit = entity->add_component<UnitComponent>(100, 100, 1.0F, 5.0F);
    unit->owner_id = 1;
    unit->spawn_type = type;
    return entity;
  };
  add_unit(SpawnType::Philosopher);
  auto* removed = add_unit(SpawnType::Philosopher);
  removed->add_component<PendingRemovalComponent>();
  auto* temple = add_unit(SpawnType::Temple);
  auto* prod = temple->add_component<ProductionComponent>();
  prod->in_progress = true;
  prod->product_type = TroopType::Philosopher;
  prod->time_remaining = 12.0F;
  prod->production_queue = {
      TroopType::Healer, TroopType::Philosopher, TroopType::Healer};

  World restored;
  Serialization::deserialize_world(&restored,
                                   Serialization::serialize_world(world.get()));
  EXPECT_EQ(restored.get_entity(removed->get_id()), nullptr);
  const auto* training = restored.try_get<ProductionComponent>(temple->get_id());
  ASSERT_NE(training, nullptr);
  EXPECT_TRUE(training->in_progress);
  EXPECT_EQ(training->product_type, TroopType::Philosopher);
  EXPECT_FLOAT_EQ(training->time_remaining, 12.0F);
  EXPECT_EQ(training->production_queue,
            (std::vector{TroopType::Healer, TroopType::Healer}));
  EXPECT_EQ(
      Game::Systems::squads_fielded_or_training(restored, 1, TroopType::Philosopher),
      2);
}

TEST_F(SerializationTest, ProductionComponentSerialization) {
  auto* entity = world->create_entity();
  auto* production = entity->add_component<ProductionComponent>();

  production->in_progress = true;
  production->build_time = 10.0F;
  production->time_remaining = 5.0F;
  production->produced_count = 3;
  production->max_units = 10;
  production->product_type = Game::Units::TroopType::Archer;
  production->rally_x = 100.0F;
  production->rally_z = 200.0F;
  production->rally_set = true;
  production->villager_cost = 2;
  production->manpower_available = 37;
  production->production_queue.push_back(Game::Units::TroopType::Spearman);
  production->production_queue.push_back(Game::Units::TroopType::Archer);

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("production"));
  QJsonObject prod_obj = json["production"].toObject();

  EXPECT_TRUE(prod_obj["in_progress"].toBool());
  EXPECT_FLOAT_EQ(prod_obj["build_time"].toDouble(), 10.0);
  EXPECT_FLOAT_EQ(prod_obj["time_remaining"].toDouble(), 5.0);
  EXPECT_EQ(prod_obj["produced_count"].toInt(), 3);
  EXPECT_EQ(prod_obj["max_units"].toInt(), 10);
  EXPECT_EQ(prod_obj["product_type"].toString(), QString("archer"));
  EXPECT_FLOAT_EQ(prod_obj["rally_x"].toDouble(), 100.0);
  EXPECT_FLOAT_EQ(prod_obj["rally_z"].toDouble(), 200.0);
  EXPECT_TRUE(prod_obj["rally_set"].toBool());
  EXPECT_EQ(prod_obj["villager_cost"].toInt(), 2);
  EXPECT_EQ(prod_obj["manpower_available"].toInt(), 37);

  ASSERT_TRUE(prod_obj.contains("queue"));
  QJsonArray queue = prod_obj["queue"].toArray();
  EXPECT_EQ(queue.size(), 2);
  EXPECT_EQ(queue[0].toString(), QString("spearman"));
  EXPECT_EQ(queue[1].toString(), QString("archer"));
}

TEST_F(SerializationTest, ProductionComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* production = original_entity->add_component<ProductionComponent>();
  production->in_progress = true;
  production->build_time = 15.0F;
  production->time_remaining = 7.5F;
  production->produced_count = 5;
  production->max_units = 20;
  production->product_type = Game::Units::TroopType::Spearman;
  production->rally_x = 150.0F;
  production->rally_z = 250.0F;
  production->rally_set = true;
  production->villager_cost = 3;
  production->manpower_available = 65;
  production->production_queue.push_back(Game::Units::TroopType::Archer);

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<ProductionComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_TRUE(deserialized->in_progress);
  EXPECT_FLOAT_EQ(deserialized->build_time, 15.0F);
  EXPECT_FLOAT_EQ(deserialized->time_remaining, 7.5F);
  EXPECT_EQ(deserialized->produced_count, 5);
  EXPECT_EQ(deserialized->max_units, 20);
  EXPECT_EQ(deserialized->product_type, Game::Units::TroopType::Spearman);
  EXPECT_FLOAT_EQ(deserialized->rally_x, 150.0F);
  EXPECT_FLOAT_EQ(deserialized->rally_z, 250.0F);
  EXPECT_TRUE(deserialized->rally_set);
  EXPECT_EQ(deserialized->villager_cost, 3);
  EXPECT_EQ(deserialized->manpower_available, 65);
  EXPECT_EQ(deserialized->production_queue.size(), 1UL);
  EXPECT_EQ(deserialized->production_queue[0], Game::Units::TroopType::Archer);
}

TEST_F(SerializationTest, HomeComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* home = original_entity->add_component<HomeComponent>();
  home->population_contribution = 70;
  home->nearest_barracks_id = 15U;
  home->update_cooldown = 1.5F;
  home->family_generation_cooldown = 3.5F;
  home->family_generation_interval = 9.0F;
  home->family_manpower_value = 12;
  home->reports_to_barracks = false;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<HomeComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->population_contribution, 70);
  EXPECT_EQ(deserialized->nearest_barracks_id, 15U);
  EXPECT_FLOAT_EQ(deserialized->update_cooldown, 1.5F);
  EXPECT_FLOAT_EQ(deserialized->family_generation_cooldown, 3.5F);
  EXPECT_FLOAT_EQ(deserialized->family_generation_interval, 9.0F);
  EXPECT_EQ(deserialized->family_manpower_value, 12);
  EXPECT_FALSE(deserialized->reports_to_barracks)
      << "a home the player switched off stays off after a load";

  QJsonObject older_save = json;
  QJsonObject older_home = older_save["home"].toObject();
  older_home.remove("reports_to_barracks");
  older_save["home"] = older_home;
  auto* older_entity = world->create_entity();
  Serialization::deserialize_entity(older_entity, older_save);
  ASSERT_NE(older_entity->get_component<HomeComponent>(), nullptr);
  EXPECT_TRUE(older_entity->get_component<HomeComponent>()->reports_to_barracks)
      << "a save written before homes reported loads with them reporting";
}

TEST_F(SerializationTest, BuildingComponentSerialization) {
  auto* entity = world->create_entity();
  entity->add_component<BuildingComponent>();

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("building"));
  EXPECT_TRUE(json["building"].isObject());
  EXPECT_TRUE(json["building"].toObject().contains("original_nation_id"));
}

TEST_F(SerializationTest, BuildingComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* building = original_entity->add_component<BuildingComponent>();
  building->original_nation_id = Game::Systems::NationID::Carthage;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<BuildingComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->original_nation_id, Game::Systems::NationID::Carthage);
}

TEST_F(SerializationTest, CaptureComponentSerialization) {
  auto* entity = world->create_entity();
  auto* capture = entity->add_component<CaptureComponent>();

  capture->capturing_player_id = 2;
  capture->capture_progress = 7.5F;
  capture->required_time = 15.0F;
  capture->is_being_captured = true;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("capture"));
  QJsonObject capture_obj = json["capture"].toObject();

  EXPECT_EQ(capture_obj["capturing_player_id"].toInt(), 2);
  EXPECT_FLOAT_EQ(capture_obj["capture_progress"].toDouble(), 7.5);
  EXPECT_FLOAT_EQ(capture_obj["required_time"].toDouble(), 15.0);
  EXPECT_TRUE(capture_obj["is_being_captured"].toBool());
}

TEST_F(SerializationTest, CaptureComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* capture = original_entity->add_component<CaptureComponent>();
  capture->capturing_player_id = 3;
  capture->capture_progress = 10.0F;
  capture->required_time = 20.0F;
  capture->is_being_captured = false;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<CaptureComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->capturing_player_id, 3);
  EXPECT_FLOAT_EQ(deserialized->capture_progress, 10.0F);
  EXPECT_FLOAT_EQ(deserialized->required_time, 20.0F);
  EXPECT_FALSE(deserialized->is_being_captured);
}

TEST_F(SerializationTest, WallConstructionSiteRoundTrips) {
  auto* entity = world->create_entity();
  entity->add_component<TransformComponent>(4.0F, 0.0F, 6.0F);
  auto* renderable = entity->add_component<RenderableComponent>();
  renderable->renderer_id = "troops/roman/wall_segment_end";

  entity->add_component<WallSegmentComponent>();

  auto* site = entity->add_component<WallConstructionSiteComponent>();
  site->owner_id = 3;
  site->nation_id = Game::Systems::NationID::Carthage;
  site->build_time = 8.0F;
  site->progress = 0.5F;

  QJsonObject const json = Serialization::serialize_entity(entity);
  auto* restored = world->create_entity();
  Serialization::deserialize_entity(restored, json);

  const auto* restored_site = restored->get_component<WallConstructionSiteComponent>();
  EXPECT_TRUE(restored->has_component<WallSegmentComponent>());
  ASSERT_NE(restored_site, nullptr);
  EXPECT_EQ(restored_site->owner_id, 3);
  EXPECT_EQ(restored_site->nation_id, Game::Systems::NationID::Carthage);
  EXPECT_FLOAT_EQ(restored_site->build_time, 8.0F);
  EXPECT_FLOAT_EQ(restored_site->progress, 0.5F);
}

TEST_F(SerializationTest, SerializeWorldSkipsConstructionPreviewEntities) {
  auto* preview = world->create_entity();
  preview->add_component<TransformComponent>(2.0F, 0.0F, 2.0F);
  preview->add_component<RenderableComponent>();
  preview->add_component<ConstructionPreviewComponent>();

  auto* wall = world->create_entity();
  wall->add_component<TransformComponent>(4.0F, 0.0F, 4.0F);
  wall->add_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::WallSegment;
  wall->add_component<WallSegmentComponent>();

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  const auto entities = doc.object()["entities"].toArray();

  EXPECT_EQ(entities.size(), 1);
}

} // namespace TestSupport::SerializationCases
