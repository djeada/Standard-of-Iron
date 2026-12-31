#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>

#include <gtest/gtest.h>

#include "core/component_economy.h"
#include "core/death_sequence.h"
#include "core/entity.h"
#include "core/world.h"
#include "map/terrain_service.h"
#include "save/entity_codec.h"
#include "save/serialization.h"
#include "systems/economy/production_service.h"
#include "systems/nation_id.h"
#include "systems/owner_queries.h"
#include "systems/owner_registry.h"
#include "tests/support/movement_test_access.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

using namespace Engine::Core;

class SerializationTest : public ::testing::Test {
protected:
  void SetUp() override { world = std::make_unique<World>(); }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    world.reset();
  }

  std::unique_ptr<World> world;
};

TEST_F(SerializationTest, EntitySerializationBasic) {
  auto* entity = world->create_entity();
  ASSERT_NE(entity, nullptr);

  auto entity_id = entity->get_id();

  QJsonObject json = Serialization::serialize_entity(entity);

  EXPECT_TRUE(json.contains("id"));
  EXPECT_EQ(json["id"].toVariant().toULongLong(), static_cast<qulonglong>(entity_id));
}

TEST(DragonBreathSaveTest, PreservesTheMarkedGroundAndBankAcrossReload) {
  StandaloneEntity dragon;
  auto* fire =
      dragon.entity().registry()->emplace<SpecialAttackComponent>(dragon->get_id());
  fire->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  fire->breath_target = QVector3D(1.25F, .75F, -5.F);
  fire->banking = true;
  QJsonObject saved;
  EntityCodec::write_ability(&dragon.entity(), saved);

  StandaloneEntity restored;
  EntityCodec::read_ability(&restored.entity(), saved);
  auto const* loaded =
      restored.entity().registry()->try_get<SpecialAttackComponent>(restored->get_id());
  ASSERT_NE(loaded, nullptr);
  ASSERT_TRUE(loaded->breath_target.has_value());
  EXPECT_EQ(*loaded->breath_target, *fire->breath_target);
  EXPECT_TRUE(loaded->banking);
}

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

TEST_F(SerializationTest, TransformComponentSerialization) {
  auto* entity = world->create_entity();
  auto* transform = entity->add_component<TransformComponent>();

  transform->position.x = 10.5F;
  transform->position.y = 20.3F;
  transform->position.z = 30.1F;
  transform->rotation.x = 0.5F;
  transform->rotation.y = 1.0F;
  transform->rotation.z = 1.5F;
  transform->scale.x = 2.0F;
  transform->scale.y = 2.5F;
  transform->scale.z = 3.0F;
  transform->has_desired_yaw = true;
  transform->desired_yaw = 45.0F;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("transform"));
  QJsonObject transform_obj = json["transform"].toObject();

  EXPECT_FLOAT_EQ(transform_obj["pos_x"].toDouble(), 10.5);
  EXPECT_FLOAT_EQ(transform_obj["pos_y"].toDouble(), 20.3);
  EXPECT_FLOAT_EQ(transform_obj["pos_z"].toDouble(), 30.1);
  EXPECT_FLOAT_EQ(transform_obj["rot_x"].toDouble(), 0.5);
  EXPECT_FLOAT_EQ(transform_obj["rot_y"].toDouble(), 1.0);
  EXPECT_FLOAT_EQ(transform_obj["rot_z"].toDouble(), 1.5);
  EXPECT_FLOAT_EQ(transform_obj["scale_x"].toDouble(), 2.0);
  EXPECT_FLOAT_EQ(transform_obj["scale_y"].toDouble(), 2.5);
  EXPECT_FLOAT_EQ(transform_obj["scale_z"].toDouble(), 3.0);
  EXPECT_TRUE(transform_obj["has_desired_yaw"].toBool());
  EXPECT_FLOAT_EQ(transform_obj["desired_yaw"].toDouble(), 45.0);
}

TEST_F(SerializationTest, TransformComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* transform = original_entity->add_component<TransformComponent>();
  transform->position.x = 15.0F;
  transform->position.y = 25.0F;
  transform->position.z = 35.0F;
  transform->rotation.x = 1.0F;
  transform->rotation.y = 2.0F;
  transform->rotation.z = 3.0F;
  transform->scale.x = 1.5F;
  transform->scale.y = 2.5F;
  transform->scale.z = 3.5F;
  transform->has_desired_yaw = true;
  transform->desired_yaw = 90.0F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<TransformComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->position.x, 15.0F);
  EXPECT_FLOAT_EQ(deserialized->position.y, 25.0F);
  EXPECT_FLOAT_EQ(deserialized->position.z, 35.0F);
  EXPECT_FLOAT_EQ(deserialized->rotation.x, 1.0F);
  EXPECT_FLOAT_EQ(deserialized->rotation.y, 2.0F);
  EXPECT_FLOAT_EQ(deserialized->rotation.z, 3.0F);
  EXPECT_FLOAT_EQ(deserialized->scale.x, 1.5F);
  EXPECT_FLOAT_EQ(deserialized->scale.y, 2.5F);
  EXPECT_FLOAT_EQ(deserialized->scale.z, 3.5F);
  EXPECT_TRUE(deserialized->has_desired_yaw);
  EXPECT_FLOAT_EQ(deserialized->desired_yaw, 90.0F);
}

TEST_F(SerializationTest, UnitComponentSerialization) {
  auto* entity = world->create_entity();
  auto* unit = entity->add_component<UnitComponent>();

  unit->health = 80;
  unit->max_health = 100;
  unit->speed = 5.5F;
  unit->vision_range = 15.0F;
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->owner_id = 1;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("unit"));
  QJsonObject unit_obj = json["unit"].toObject();

  EXPECT_EQ(unit_obj["health"].toInt(), 80);
  EXPECT_EQ(unit_obj["max_health"].toInt(), 100);
  EXPECT_FLOAT_EQ(unit_obj["speed"].toDouble(), 5.5);
  EXPECT_FLOAT_EQ(unit_obj["vision_range"].toDouble(), 15.0);
  EXPECT_EQ(unit_obj["unit_type"].toString(), QString("archer"));
  EXPECT_EQ(unit_obj["owner_id"].toInt(), 1);
  EXPECT_EQ(unit_obj["nation_id"].toString(), QString("roman_republic"));
}

TEST_F(SerializationTest, UnitComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* unit = original_entity->add_component<UnitComponent>();
  unit->health = 75;
  unit->max_health = 150;
  unit->speed = 7.5F;
  unit->vision_range = 20.0F;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->owner_id = 2;
  unit->nation_id = Game::Systems::NationID::Carthage;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<UnitComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->health, 75);
  EXPECT_EQ(deserialized->max_health, 150);
  EXPECT_FLOAT_EQ(deserialized->speed, 7.5F);
  EXPECT_FLOAT_EQ(deserialized->vision_range, 20.0F);
  EXPECT_EQ(deserialized->spawn_type, Game::Units::SpawnType::Spearman);
  EXPECT_EQ(deserialized->owner_id, 2);
  EXPECT_EQ(deserialized->nation_id, Game::Systems::NationID::Carthage);
}

TEST_F(SerializationTest, MovementComponentSerialization) {
  auto* entity = world->create_entity();
  auto* movement = entity->add_component<MovementComponent>();
  auto* intent = entity->add_component<PlayerOrderIntentComponent>();

  MovementTestAccess::walk_round(*entity, {{10.0F, 20.0F}, {30.0F, 40.0F}});
  MovementTestAccess::set_vx(*movement, 1.5F);
  MovementTestAccess::set_vz(*movement, 2.0F);
  ASSERT_NE(intent, nullptr);
  intent->kind = PlayerOrderIntentKind::ManualMove;
  intent->destination = {.x = 70.0F, .z = 80.0F, .shared = true};

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("movement"));
  QJsonObject movement_obj = json["movement"].toObject();

  EXPECT_FLOAT_EQ(movement_obj["vx"].toDouble(), 1.5);
  EXPECT_FLOAT_EQ(movement_obj["vz"].toDouble(), 2.0);
  EXPECT_FALSE(movement_obj.contains("sent_to")) << "nobody ordered it anywhere";
  EXPECT_EQ(movement_obj["road"].toObject()["corners"].toArray().size(), 3)
      << "where it was laid from, a corner and its end";

  ASSERT_TRUE(json.contains("player_order_intent"));
  QJsonObject intent_obj = json["player_order_intent"].toObject();
  EXPECT_EQ(intent_obj["kind"].toInt(),
            static_cast<int>(PlayerOrderIntentKind::ManualMove));
  QJsonObject const destination = intent_obj["destination"].toObject();
  EXPECT_FLOAT_EQ(destination["x"].toDouble(), 70.0);
  EXPECT_FLOAT_EQ(destination["z"].toDouble(), 80.0);
  EXPECT_TRUE(destination["shared"].toBool());
}

TEST_F(SerializationTest, AttackComponentSerialization) {
  auto* entity = world->create_entity();
  auto* attack = entity->add_component<AttackComponent>();

  attack->range = 10.0F;
  attack->damage = 25;
  attack->cooldown = 2.0F;
  attack->time_since_last = 0.5F;
  attack->melee_range = 2.0F;
  attack->melee_damage = 15;
  attack->melee_cooldown = 1.5F;
  attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attack->current_mode = AttackComponent::CombatMode::Ranged;
  attack->can_melee = true;
  attack->can_ranged = true;
  attack->max_height_difference = 5.0F;
  attack->in_melee_lock = false;
  attack->melee_lock_target_id = 0;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("attack"));
  QJsonObject attack_obj = json["attack"].toObject();

  EXPECT_FLOAT_EQ(attack_obj["range"].toDouble(), 10.0);
  EXPECT_EQ(attack_obj["damage"].toInt(), 25);
  EXPECT_FLOAT_EQ(attack_obj["cooldown"].toDouble(), 2.0);
  EXPECT_FLOAT_EQ(attack_obj["time_since_last"].toDouble(), 0.5);
  EXPECT_FLOAT_EQ(attack_obj["melee_range"].toDouble(), 2.0);
  EXPECT_EQ(attack_obj["melee_damage"].toInt(), 15);
  EXPECT_FLOAT_EQ(attack_obj["melee_cooldown"].toDouble(), 1.5);
  EXPECT_EQ(attack_obj["preferred_mode"].toString(), QString("ranged"));
  EXPECT_EQ(attack_obj["current_mode"].toString(), QString("ranged"));
  EXPECT_TRUE(attack_obj["can_melee"].toBool());
  EXPECT_TRUE(attack_obj["can_ranged"].toBool());
  EXPECT_FLOAT_EQ(attack_obj["max_height_difference"].toDouble(), 5.0);
  EXPECT_FALSE(attack_obj["in_melee_lock"].toBool());
}

TEST_F(SerializationTest, EntityDeserializationRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* transform = original_entity->add_component<TransformComponent>();
  transform->position.x = 100.0F;
  transform->position.y = 200.0F;
  transform->position.z = 300.0F;

  auto* unit = original_entity->add_component<UnitComponent>();
  unit->health = 75;
  unit->max_health = 100;
  unit->speed = 6.0F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized_transform = new_entity->get_component<TransformComponent>();
  ASSERT_NE(deserialized_transform, nullptr);
  EXPECT_FLOAT_EQ(deserialized_transform->position.x, 100.0F);
  EXPECT_FLOAT_EQ(deserialized_transform->position.y, 200.0F);
  EXPECT_FLOAT_EQ(deserialized_transform->position.z, 300.0F);

  auto* deserialized_unit = new_entity->get_component<UnitComponent>();
  ASSERT_NE(deserialized_unit, nullptr);
  EXPECT_EQ(deserialized_unit->health, 75);
  EXPECT_EQ(deserialized_unit->max_health, 100);
  EXPECT_FLOAT_EQ(deserialized_unit->speed, 6.0F);
}

TEST_F(SerializationTest, HowAWalkIsGettingOnSurvivesACheckpoint) {
  auto* source = world->create_entity();
  auto& moving = *source->add_component<MovementFactsComponent>();
  moving.steering.contact_push_x = 0.0125F;
  moving.steering.contact_push_z = -0.5F;
  auto& progress = moving.progress;
  progress.tracked_order = 17U;
  progress.stalled_seconds = 3.5F;
  progress.holding_seconds = 1.25F;
  progress.off_ground = {.seconds = 0.75F, .seen_x = 4.0F, .sealed_in = true};
  progress.stall.rung = MovementRecoveryRung::Sidestep;
  progress.stall.stuck_z = -6.0F;
  progress.stall.abandon_count = 2U;
  QJsonObject snapshot;
  EntityCodec::write_core(source, snapshot, true);

  auto* current = world->create_entity();
  EntityCodec::read_core(current, snapshot);
  auto const* facts = current->get_component<MovementFactsComponent>();
  ASSERT_NE(facts, nullptr);
  EXPECT_EQ(facts->steering.contact_push_x, 0.0125F);
  EXPECT_EQ(facts->steering.contact_push_z, -0.5F);
  auto const& loaded = facts->progress;
  EXPECT_EQ(loaded.tracked_order, 17U);
  EXPECT_FLOAT_EQ(loaded.stalled_seconds, 3.5F);
  EXPECT_FLOAT_EQ(loaded.holding_seconds, 1.25F);
  EXPECT_FLOAT_EQ(loaded.off_ground.seconds, 0.75F);
  EXPECT_FLOAT_EQ(loaded.off_ground.seen_x, 4.0F);
  EXPECT_TRUE(loaded.off_ground.sealed_in);
  EXPECT_EQ(loaded.stall.rung, MovementRecoveryRung::Sidestep);
  EXPECT_FLOAT_EQ(loaded.stall.stuck_z, -6.0F);
  EXPECT_EQ(loaded.stall.abandon_count, 2U);
}

TEST_F(SerializationTest, MotionSurvivesACheckpoint) {
  auto* source = world->create_entity();
  source->add_component<MotionPresentationComponent>()->set_state(
      MotionPresentationState::Recovering);
  QJsonObject snapshot;
  EntityCodec::write_checkpoint_components(*source, snapshot);

  auto* restored = world->create_entity();
  ASSERT_TRUE(EntityCodec::read_checkpoint_components(*restored, snapshot));
  auto const* state = restored->get_component<MotionPresentationComponent>();
  ASSERT_NE(state, nullptr);
  EXPECT_EQ(state->state, MotionPresentationState::Recovering);
  EXPECT_TRUE(state->state_changed);
}

TEST_F(SerializationTest, DeserializationWithMissingFields) {
  QJsonObject json;
  json["id"] = 1;

  QJsonObject unit_obj;
  unit_obj["health"] = 50;
  json["unit"] = unit_obj;

  auto* entity = world->create_entity();
  Serialization::deserialize_entity(entity, json);

  auto* unit = entity->get_component<UnitComponent>();
  ASSERT_NE(unit, nullptr);
  EXPECT_EQ(unit->health, 50);
  EXPECT_EQ(unit->max_health, Defaults::k_unit_default_health);
}

TEST_F(SerializationTest, DeserializationWithMalformedJSON) {
  QJsonObject json;
  json["id"] = 1;

  QJsonObject transform_obj;
  transform_obj["pos_x"] = "not_a_number";
  json["transform"] = transform_obj;

  auto* entity = world->create_entity();

  EXPECT_NO_THROW({ Serialization::deserialize_entity(entity, json); });

  auto* transform = entity->get_component<TransformComponent>();
  ASSERT_NE(transform, nullptr);
  EXPECT_FLOAT_EQ(transform->position.x, 0.0F);
}

TEST_F(SerializationTest, WorldSerializationRoundTrip) {
  auto* entity1 = world->create_entity();
  auto* transform1 = entity1->add_component<TransformComponent>();
  transform1->position.x = 10.0F;

  auto* entity2 = world->create_entity();
  auto* transform2 = entity2->add_component<TransformComponent>();
  transform2->position.x = 20.0F;

  QJsonDocument const doc = Serialization::serialize_world(world.get());

  ASSERT_TRUE(doc.isObject());
  QJsonObject const world_obj = doc.object();
  EXPECT_TRUE(world_obj.contains("entities"));
  EXPECT_TRUE(world_obj.contains("nextEntityId"));
  EXPECT_TRUE(world_obj.contains("schemaVersion"));

  auto new_world = std::make_unique<World>();
  Serialization::deserialize_world(new_world.get(), doc);

  EXPECT_EQ(new_world->entity_count(), 2UL);
}

TEST_F(SerializationTest, ReplacingEntityIdClearsOldComponentIndex) {
  auto* original = world->create_entity_with_id(42);
  ASSERT_NE(original, nullptr);
  original->add_component<UnitComponent>();

  ASSERT_EQ(world->collect_entities_with<UnitComponent>().size(), 1U);

  auto* replacement = world->create_entity_with_id(42);
  ASSERT_NE(replacement, nullptr);
  replacement->add_component<TransformComponent>();

  EXPECT_TRUE(world->collect_entities_with<UnitComponent>().empty());

  auto transforms = world->collect_entities_with<TransformComponent>();
  ASSERT_EQ(transforms.size(), 1U);
  EXPECT_EQ(transforms.front()->get_id(), 42U);
  EXPECT_NE(transforms.front()->get_component<TransformComponent>(), nullptr);
}

TEST_F(SerializationTest, SaveAndLoadFromFile) {
  auto* entity = world->create_entity();
  auto* transform = entity->add_component<TransformComponent>();
  transform->position.x = 42.0F;
  transform->position.y = 43.0F;
  transform->position.z = 44.0F;

  QJsonDocument const doc = Serialization::serialize_world(world.get());

  QTemporaryFile temp_file;
  ASSERT_TRUE(temp_file.open());
  QString const filename = temp_file.fileName();
  temp_file.close();

  EXPECT_TRUE(Serialization::save_to_file(filename, doc));

  QJsonDocument const loaded_doc = Serialization::load_from_file(filename);
  EXPECT_FALSE(loaded_doc.isNull());

  auto new_world = std::make_unique<World>();
  Serialization::deserialize_world(new_world.get(), loaded_doc);

  EXPECT_EQ(new_world->entity_count(), 1UL);

  new_world->for_each_entity([](Engine::Core::Entity& loaded_entity) {
    auto* loaded_transform = loaded_entity.get_component<TransformComponent>();
    ASSERT_NE(loaded_transform, nullptr);
    EXPECT_FLOAT_EQ(loaded_transform->position.x, 42.0F);
    EXPECT_FLOAT_EQ(loaded_transform->position.y, 43.0F);
    EXPECT_FLOAT_EQ(loaded_transform->position.z, 44.0F);
  });
}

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

TEST_F(SerializationTest, PatrolComponentSerialization) {
  auto* entity = world->create_entity();
  auto* patrol = entity->add_component<PatrolComponent>();

  patrol->current_waypoint = 1;
  patrol->patrolling = true;
  patrol->waypoints.emplace_back(10.0F, 20.0F);
  patrol->waypoints.emplace_back(30.0F, 40.0F);
  patrol->waypoints.emplace_back(50.0F, 60.0F);

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("patrol"));
  QJsonObject patrol_obj = json["patrol"].toObject();

  EXPECT_EQ(patrol_obj["current_waypoint"].toInt(), 1);
  EXPECT_TRUE(patrol_obj["patrolling"].toBool());

  ASSERT_TRUE(patrol_obj.contains("waypoints"));
  QJsonArray waypoints = patrol_obj["waypoints"].toArray();
  EXPECT_EQ(waypoints.size(), 3);

  QJsonObject wp0 = waypoints[0].toObject();
  EXPECT_FLOAT_EQ(wp0["x"].toDouble(), 10.0);
  EXPECT_FLOAT_EQ(wp0["y"].toDouble(), 20.0);
}

TEST_F(SerializationTest, PatrolComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* patrol = original_entity->add_component<PatrolComponent>();
  patrol->current_waypoint = 2;
  patrol->patrolling = true;
  patrol->waypoints.emplace_back(15.0F, 25.0F);
  patrol->waypoints.emplace_back(35.0F, 45.0F);

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<PatrolComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->current_waypoint, 2UL);
  EXPECT_TRUE(deserialized->patrolling);
  EXPECT_EQ(deserialized->waypoints.size(), 2UL);
  EXPECT_FLOAT_EQ(deserialized->waypoints[0].first, 15.0F);
  EXPECT_FLOAT_EQ(deserialized->waypoints[0].second, 25.0F);
}

TEST_F(SerializationTest, MovementComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* movement = original_entity->add_component<MovementComponent>();
  auto* intent = original_entity->add_component<PlayerOrderIntentComponent>();
  MovementTestAccess::walk_round(*original_entity,
                                 {{100.0F, 200.0F}, {150.0F, 250.0F}});
  MovementTestAccess::set_vx(*movement, 1.5F);
  MovementTestAccess::set_vz(*movement, 2.5F);
  movement->send_to({.x = 160.0F, .z = 250.0F});
  ASSERT_NE(intent, nullptr);
  intent->kind = PlayerOrderIntentKind::ManualMove;
  intent->destination = {.x = 70.0F, .z = 80.0F, .shared = true};

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<MovementComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_TRUE(deserialized->get_has_target());
  EXPECT_FLOAT_EQ(deserialized->get_target_x(), 100.0F);
  EXPECT_FLOAT_EQ(deserialized->get_target_y(), 200.0F);
  EXPECT_FLOAT_EQ(deserialized->get_goal_x(), 150.0F);
  EXPECT_FLOAT_EQ(deserialized->get_goal_y(), 250.0F);
  EXPECT_FLOAT_EQ(deserialized->get_vx(), 1.5F);
  EXPECT_FLOAT_EQ(deserialized->get_vz(), 2.5F);
  EXPECT_EQ(deserialized->get_route(), movement->get_route());
  EXPECT_EQ(deserialized->get_sent_to(), movement->get_sent_to());

  auto* deserialized_intent = new_entity->get_component<PlayerOrderIntentComponent>();
  ASSERT_NE(deserialized_intent, nullptr);
  EXPECT_EQ(deserialized_intent->kind, PlayerOrderIntentKind::ManualMove);
  ASSERT_TRUE(deserialized_intent->destination.has_value());
  EXPECT_FLOAT_EQ(deserialized_intent->destination->x, 70.0F);
  EXPECT_FLOAT_EQ(deserialized_intent->destination->z, 80.0F);
  EXPECT_TRUE(deserialized_intent->destination->shared);
}

TEST_F(SerializationTest, AttackComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* attack = original_entity->add_component<AttackComponent>();
  attack->range = 15.0F;
  attack->damage = 30;
  attack->cooldown = 2.5F;
  attack->melee_range = 3.0F;
  attack->melee_damage = 20;
  attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->can_melee = true;
  attack->can_ranged = true;
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 42;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<AttackComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->range, 15.0F);
  EXPECT_EQ(deserialized->damage, 30);
  EXPECT_FLOAT_EQ(deserialized->cooldown, 2.5F);
  EXPECT_FLOAT_EQ(deserialized->melee_range, 3.0F);
  EXPECT_EQ(deserialized->melee_damage, 20);
  EXPECT_EQ(deserialized->preferred_mode, AttackComponent::CombatMode::Ranged);
  EXPECT_EQ(deserialized->current_mode, AttackComponent::CombatMode::Melee);
  EXPECT_TRUE(deserialized->can_melee);
  EXPECT_TRUE(deserialized->can_ranged);
  EXPECT_TRUE(deserialized->in_melee_lock);
  EXPECT_EQ(deserialized->melee_lock_target_id, 42U);
}

TEST_F(SerializationTest, CommanderComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* commander = original_entity->add_component<CommanderComponent>();
  commander->commander_id = "carthage_sword_commander";
  commander->display_name = "Hannibal Barca";
  commander->strategic_identity = "Carthage's premier battlefield commander.";
  commander->passive_aura = "Hannibalic Offensive";
  commander->bonus_type = "attack_boost";
  commander->bonus_summary = "Nearby allied troops gain attack damage.";
  commander->rally_ability = "Supreme Rally";
  commander->death_consequence = "Nearby allied morale takes a heavy shock.";
  commander->bodyguard_count = 0;
  commander->aura_radius = 12.0F;
  commander->aura_morale_bonus = 8.0F;
  commander->aura_bonus_value = 0.28F;
  commander->rally_range = 10.0F;
  commander->rally_cooldown = 50.0F;
  commander->rally_morale_restore = 36.0F;
  commander->rally_cooldown_remaining = 17.5F;
  commander->rally_feedback_time = 0.75F;
  commander->death_shock_radius = 17.0F;
  commander->death_morale_shock = 34.0F;
  commander->aura_active = false;
  commander->wounded = true;
  commander->rally_requires_manual_trigger = true;
  commander->aura_ability_requested = true;
  commander->aura_ability_active = true;
  commander->aura_ability_duration = 11.0F;
  commander->aura_ability_remaining = 4.5F;
  commander->aura_ability_cooldown = 42.0F;
  commander->aura_ability_cooldown_remaining = 7.0F;
  commander->aura_affinity_spawn_type = Game::Units::SpawnType::Swordsman;
  commander->flag_rally_cost = 2.5F;
  commander->flag_rally_pending_x = 14.0F;
  commander->flag_rally_pending_z = -6.0F;
  commander->flag_rally_animation_timer = 1.25F;
  commander->flag_rally_in_progress = true;
  commander->flag_rally_at_position = true;
  commander->flag_rally_flag_x = 18.0F;
  commander->flag_rally_flag_z = -9.0F;
  commander->flag_rally_flag_active = true;
  commander->flag_rally_issue_commands = true;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<CommanderComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->commander_id, commander->commander_id);
  EXPECT_EQ(deserialized->display_name, commander->display_name);
  EXPECT_EQ(deserialized->strategic_identity, commander->strategic_identity);
  EXPECT_EQ(deserialized->passive_aura, commander->passive_aura);
  EXPECT_EQ(deserialized->bonus_type, commander->bonus_type);
  EXPECT_EQ(deserialized->bonus_summary, commander->bonus_summary);
  EXPECT_EQ(deserialized->rally_ability, commander->rally_ability);
  EXPECT_EQ(deserialized->death_consequence, commander->death_consequence);
  EXPECT_EQ(deserialized->bodyguard_count, commander->bodyguard_count);
  EXPECT_FLOAT_EQ(deserialized->aura_radius, commander->aura_radius);
  EXPECT_FLOAT_EQ(deserialized->aura_morale_bonus, commander->aura_morale_bonus);
  EXPECT_FLOAT_EQ(deserialized->aura_bonus_value, commander->aura_bonus_value);
  EXPECT_FLOAT_EQ(deserialized->rally_range, commander->rally_range);
  EXPECT_FLOAT_EQ(deserialized->rally_cooldown, commander->rally_cooldown);
  EXPECT_FLOAT_EQ(deserialized->rally_morale_restore, commander->rally_morale_restore);
  EXPECT_FLOAT_EQ(deserialized->rally_cooldown_remaining,
                  commander->rally_cooldown_remaining);
  EXPECT_FLOAT_EQ(deserialized->rally_feedback_time, commander->rally_feedback_time);
  EXPECT_FLOAT_EQ(deserialized->death_shock_radius, commander->death_shock_radius);
  EXPECT_FLOAT_EQ(deserialized->death_morale_shock, commander->death_morale_shock);
  EXPECT_FALSE(deserialized->aura_active);
  EXPECT_TRUE(deserialized->wounded);
  EXPECT_TRUE(deserialized->rally_requires_manual_trigger);
  EXPECT_TRUE(deserialized->aura_ability_requested);
  EXPECT_TRUE(deserialized->aura_ability_active);
  EXPECT_FLOAT_EQ(deserialized->aura_ability_duration,
                  commander->aura_ability_duration);
  EXPECT_FLOAT_EQ(deserialized->aura_ability_remaining,
                  commander->aura_ability_remaining);
  EXPECT_FLOAT_EQ(deserialized->aura_ability_cooldown,
                  commander->aura_ability_cooldown);
  EXPECT_FLOAT_EQ(deserialized->aura_ability_cooldown_remaining,
                  commander->aura_ability_cooldown_remaining);
  EXPECT_EQ(deserialized->aura_affinity_spawn_type,
            commander->aura_affinity_spawn_type);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_cost, commander->flag_rally_cost);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_pending_x, commander->flag_rally_pending_x);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_pending_z, commander->flag_rally_pending_z);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_animation_timer,
                  commander->flag_rally_animation_timer);
  EXPECT_TRUE(deserialized->flag_rally_in_progress);
  EXPECT_TRUE(deserialized->flag_rally_at_position);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_flag_x, commander->flag_rally_flag_x);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_flag_z, commander->flag_rally_flag_z);
  EXPECT_TRUE(deserialized->flag_rally_flag_active);
  EXPECT_TRUE(deserialized->flag_rally_issue_commands);
}

TEST_F(SerializationTest, MoraleComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* morale = original_entity->add_component<MoraleComponent>();
  morale->morale = 18.0F;
  morale->commander_aura_bonus = 7.5F;
  morale->shock_timer = 3.25F;
  morale->wavering = false;
  morale->routing = true;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<MoraleComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->morale, morale->morale);
  EXPECT_FLOAT_EQ(deserialized->commander_aura_bonus, morale->commander_aura_bonus);
  EXPECT_FLOAT_EQ(deserialized->shock_timer, morale->shock_timer);
  EXPECT_FALSE(deserialized->wavering);
  EXPECT_TRUE(deserialized->routing);
}

TEST_F(SerializationTest, UndeadComponentSerialization) {
  auto* entity = world->create_entity();
  auto* undead = entity->add_component<UndeadComponent>();

  undead->morale_immune = true;
  undead->fire_damage_multiplier = 1.75F;
  undead->priest_damage_multiplier = 1.55F;
  undead->cavalry_charge_damage_multiplier = 1.35F;
  undead->counts_for_economy = false;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("undead"));
  QJsonObject undead_obj = json["undead"].toObject();

  EXPECT_TRUE(undead_obj["morale_immune"].toBool());
  EXPECT_FLOAT_EQ(undead_obj["fire_damage_multiplier"].toDouble(), 1.75);
  EXPECT_FLOAT_EQ(undead_obj["priest_damage_multiplier"].toDouble(), 1.55);
  EXPECT_FLOAT_EQ(undead_obj["cavalry_charge_damage_multiplier"].toDouble(), 1.35);
  EXPECT_FALSE(undead_obj["counts_for_economy"].toBool());
}

TEST_F(SerializationTest, UndeadComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* undead = original_entity->add_component<UndeadComponent>();
  undead->morale_immune = false;
  undead->fire_damage_multiplier = 1.6F;
  undead->priest_damage_multiplier = 1.45F;
  undead->cavalry_charge_damage_multiplier = 1.3F;
  undead->counts_for_economy = true;
  undead->raising_target = 17;
  undead->next_raising_at = 21.5F;
  undead->bridge_rush.remaining = 8.25F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<UndeadComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FALSE(deserialized->morale_immune);
  EXPECT_FLOAT_EQ(deserialized->fire_damage_multiplier, 1.6F);
  EXPECT_FLOAT_EQ(deserialized->priest_damage_multiplier, 1.45F);
  EXPECT_FLOAT_EQ(deserialized->cavalry_charge_damage_multiplier, 1.3F);
  EXPECT_TRUE(deserialized->counts_for_economy);
  EXPECT_EQ(deserialized->raising_target, 17U);
  EXPECT_FLOAT_EQ(deserialized->next_raising_at, 21.5F);
  EXPECT_FLOAT_EQ(deserialized->bridge_rush.remaining, 8.25F);
  EXPECT_TRUE(deserialized->bridge_rush.winding_up());
}

TEST_F(SerializationTest, WaitingRunnerRetainsTheSignalAcrossSave) {
  auto* runner = world->create_entity();
  runner->add_component<UndeadComponent>()->bridge_rush.waiting = true;
  auto* copy = world->create_entity();
  Serialization::deserialize_entity(copy, Serialization::serialize_entity(runner));
  auto const* undead = copy->get_component<UndeadComponent>();
  ASSERT_NE(undead, nullptr);
  EXPECT_TRUE(undead->bridge_rush.waiting);
  EXPECT_FLOAT_EQ(undead->bridge_rush.remaining, 0.0F);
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

TEST_F(SerializationTest, RenderableComponentSerialization) {
  auto* entity = world->create_entity();
  auto* renderable = entity->add_component<RenderableComponent>();

  renderable->renderer_id = "archer_renderer";
  renderable->visible = true;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("renderable"));
  QJsonObject renderable_obj = json["renderable"].toObject();

  EXPECT_EQ(renderable_obj["renderer_id"].toString(), QString("archer_renderer"));
  EXPECT_TRUE(renderable_obj["visible"].toBool());

  EXPECT_FALSE(renderable_obj.contains("mesh"));
  EXPECT_FALSE(renderable_obj.contains("mesh_path"));
  EXPECT_FALSE(renderable_obj.contains("texture_path"));
  EXPECT_FALSE(renderable_obj.contains("color"));
}

TEST_F(SerializationTest, RenderableComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* renderable = original_entity->add_component<RenderableComponent>();
  renderable->renderer_id = "building_renderer";
  renderable->visible = false;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<RenderableComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->renderer_id, "building_renderer");
  EXPECT_FALSE(deserialized->visible);
}

TEST_F(SerializationTest, RenderableComponentIgnoresLegacyDrawData) {
  QJsonObject legacy_renderable;
  legacy_renderable["mesh_path"] = "models/building.obj";
  legacy_renderable["texture_path"] = "textures/building.png";
  legacy_renderable["renderer_id"] = "building_renderer";
  legacy_renderable["visible"] = true;
  legacy_renderable["mesh"] = 1;
  QJsonArray legacy_color;
  legacy_color.append(1.0);
  legacy_color.append(0.5);
  legacy_color.append(0.25);
  legacy_renderable["color"] = legacy_color;

  QJsonObject legacy_entity;
  legacy_entity["id"] = 1;
  legacy_entity["renderable"] = legacy_renderable;

  auto* entity = world->create_entity();
  Serialization::deserialize_entity(entity, legacy_entity);

  auto* deserialized = entity->get_component<RenderableComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->renderer_id, "building_renderer");
  EXPECT_TRUE(deserialized->visible);
}

TEST_F(SerializationTest, AttackTargetComponentSerialization) {
  auto* entity = world->create_entity();
  auto* attack_target = entity->add_component<AttackTargetComponent>();

  attack_target->target_id = 42;
  attack_target->should_chase = true;
  attack_target->is_player_command = true;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("attack_target"));
  QJsonObject attack_target_obj = json["attack_target"].toObject();

  EXPECT_EQ(attack_target_obj["target_id"].toVariant().toULongLong(), 42ULL);
  EXPECT_TRUE(attack_target_obj["should_chase"].toBool());
  EXPECT_TRUE(attack_target_obj["is_player_command"].toBool());
}

TEST_F(SerializationTest, AttackTargetComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* attack_target = original_entity->add_component<AttackTargetComponent>();
  attack_target->target_id = 123;
  attack_target->should_chase = false;
  attack_target->is_player_command = true;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<AttackTargetComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->target_id, 123U);
  EXPECT_FALSE(deserialized->should_chase);
  EXPECT_TRUE(deserialized->is_player_command);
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

TEST_F(SerializationTest, AIControlledComponentSerialization) {
  auto* entity = world->create_entity();
  entity->add_component<AIControlledComponent>();

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("aiControlled"));
  EXPECT_TRUE(json["aiControlled"].toBool());
}

TEST_F(SerializationTest, AIControlledComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  original_entity->add_component<AIControlledComponent>();

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<AIControlledComponent>();
  ASSERT_NE(deserialized, nullptr);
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

TEST_F(SerializationTest, CompleteEntityWithAllComponents) {
  auto* entity = world->create_entity();

  auto* transform = entity->add_component<TransformComponent>();
  transform->position.x = 50.0F;
  transform->position.y = 10.0F;
  transform->position.z = 30.0F;

  auto* renderable = entity->add_component<RenderableComponent>();
  renderable->visible = true;

  auto* unit = entity->add_component<UnitComponent>();
  unit->health = 100;
  unit->max_health = 100;

  auto* movement = entity->add_component<MovementComponent>();
  entity->add_component<PlayerOrderIntentComponent>();
  MovementTestAccess::walk_to(*entity, 100.0F, 0.0F);

  auto* attack = entity->add_component<AttackComponent>();
  attack->damage = 25;

  auto* attack_target = entity->add_component<AttackTargetComponent>();
  attack_target->target_id = 99;

  entity->add_component<BuildingComponent>();

  auto* production = entity->add_component<ProductionComponent>();
  production->in_progress = true;

  entity->add_component<AIControlledComponent>();

  auto* capture = entity->add_component<CaptureComponent>();
  capture->is_being_captured = true;

  auto* hold_mode = entity->add_component<HoldModeComponent>();
  hold_mode->active = true;

  auto* guard_mode = entity->add_component<GuardModeComponent>();
  guard_mode->active = false;
  guard_mode->guard_position_x = 25.0F;
  guard_mode->guard_position_z = 35.0F;

  auto* healer = entity->add_component<HealerComponent>();
  healer->healing_amount = 10;

  auto* catapult = entity->add_component<CatapultLoadingComponent>();
  catapult->state = CatapultLoadingComponent::LoadingState::Idle;

  QJsonObject const json = Serialization::serialize_entity(entity);

  EXPECT_TRUE(json.contains("transform"));
  EXPECT_TRUE(json.contains("renderable"));
  EXPECT_TRUE(json.contains("unit"));
  EXPECT_TRUE(json.contains("movement"));
  EXPECT_TRUE(json.contains("attack"));
  EXPECT_TRUE(json.contains("attack_target"));
  EXPECT_TRUE(json.contains("building"));
  EXPECT_TRUE(json.contains("production"));
  EXPECT_TRUE(json.contains("aiControlled"));
  EXPECT_TRUE(json.contains("capture"));
  EXPECT_TRUE(json.contains("hold_mode"));
  EXPECT_TRUE(json.contains("guard_mode"));
  EXPECT_TRUE(json.contains("healer"));
  EXPECT_TRUE(json.contains("catapult_loading"));

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  EXPECT_NE(new_entity->get_component<TransformComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<RenderableComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<UnitComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<MovementComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<AttackComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<AttackTargetComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<BuildingComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<ProductionComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<AIControlledComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<CaptureComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<HoldModeComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<GuardModeComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<HealerComponent>(), nullptr);
  EXPECT_NE(new_entity->get_component<CatapultLoadingComponent>(), nullptr);
}

TEST_F(SerializationTest, EmptyWorldSerialization) {
  QJsonDocument const doc = Serialization::serialize_world(world.get());

  ASSERT_TRUE(doc.isObject());
  QJsonObject world_obj = doc.object();

  EXPECT_TRUE(world_obj.contains("entities"));
  QJsonArray const entities = world_obj["entities"].toArray();
  EXPECT_EQ(entities.size(), 0);
}

TEST_F(SerializationTest, HoldModeComponentSerialization) {
  auto* entity = world->create_entity();
  auto* hold_mode = entity->add_component<HoldModeComponent>();

  hold_mode->active = false;
  hold_mode->exit_cooldown = 1.5F;
  hold_mode->stand_up_duration = 3.0F;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("hold_mode"));
  QJsonObject hold_mode_obj = json["hold_mode"].toObject();

  EXPECT_FALSE(hold_mode_obj["active"].toBool());
  EXPECT_FLOAT_EQ(hold_mode_obj["exit_cooldown"].toDouble(), 1.5);
  EXPECT_FLOAT_EQ(hold_mode_obj["stand_up_duration"].toDouble(), 3.0);
}

TEST_F(SerializationTest, HoldModeComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* hold_mode = original_entity->add_component<HoldModeComponent>();
  hold_mode->active = true;
  hold_mode->exit_cooldown = 2.5F;
  hold_mode->stand_up_duration = 4.0F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<HoldModeComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_TRUE(deserialized->active);
  EXPECT_FLOAT_EQ(deserialized->exit_cooldown, 2.5F);
  EXPECT_FLOAT_EQ(deserialized->stand_up_duration, 4.0F);
}

TEST_F(SerializationTest, HoldModeComponentKneelEntrySerializationRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* hold_mode = original_entity->add_component<HoldModeComponent>();
  hold_mode->active = true;
  hold_mode->exit_cooldown = 0.0F;
  hold_mode->stand_up_duration = 2.0F;
  hold_mode->kneel_entry_progress = 0.75F;
  hold_mode->kneel_duration = 1.5F;

  QJsonObject json = Serialization::serialize_entity(original_entity);

  ASSERT_TRUE(json.contains("hold_mode"));
  QJsonObject hold_mode_obj = json["hold_mode"].toObject();
  EXPECT_FLOAT_EQ(hold_mode_obj["kneel_entry_progress"].toDouble(), 0.75);
  EXPECT_FLOAT_EQ(hold_mode_obj["kneel_duration"].toDouble(), 1.5);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<HoldModeComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->kneel_entry_progress, 0.75F);
  EXPECT_FLOAT_EQ(deserialized->kneel_duration, 1.5F);
}

TEST_F(SerializationTest, HoldModeComponentKneelFieldsDefaultOnLegacyData) {
  auto* entity = world->create_entity();

  QJsonObject legacy_json;
  QJsonObject hold_mode_obj;
  hold_mode_obj["active"] = true;
  hold_mode_obj["exit_cooldown"] = 0.0;
  hold_mode_obj["stand_up_duration"] = 2.0;
  legacy_json["hold_mode"] = hold_mode_obj;

  Serialization::deserialize_entity(entity, legacy_json);

  auto* hold_mode = entity->get_component<HoldModeComponent>();
  ASSERT_NE(hold_mode, nullptr);
  EXPECT_FLOAT_EQ(hold_mode->kneel_entry_progress, 0.0F);
  EXPECT_FLOAT_EQ(hold_mode->kneel_duration,
                  Engine::Core::Defaults::k_hold_kneel_duration);
}

TEST_F(SerializationTest, GuardModeComponentSerialization) {
  auto* entity = world->create_entity();
  auto* guard_mode = entity->add_component<GuardModeComponent>();

  guard_mode->active = true;
  guard_mode->guarded_entity_id = 42;
  guard_mode->guard_position_x = 100.0F;
  guard_mode->guard_position_z = 200.0F;
  guard_mode->guard_radius = 15.0F;
  guard_mode->returning_to_guard_position = true;
  guard_mode->has_guard_target = true;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("guard_mode"));
  QJsonObject guard_mode_obj = json["guard_mode"].toObject();

  EXPECT_TRUE(guard_mode_obj["active"].toBool());
  EXPECT_EQ(guard_mode_obj["guarded_entity_id"].toVariant().toULongLong(), 42ULL);
  EXPECT_FLOAT_EQ(guard_mode_obj["guard_position_x"].toDouble(), 100.0);
  EXPECT_FLOAT_EQ(guard_mode_obj["guard_position_z"].toDouble(), 200.0);
  EXPECT_FLOAT_EQ(guard_mode_obj["guard_radius"].toDouble(), 15.0);
  EXPECT_TRUE(guard_mode_obj["returning_to_guard_position"].toBool());
  EXPECT_TRUE(guard_mode_obj["has_guard_target"].toBool());
}

TEST_F(SerializationTest, GuardModeComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* guard_mode = original_entity->add_component<GuardModeComponent>();
  guard_mode->active = true;
  guard_mode->guarded_entity_id = 99;
  guard_mode->guard_position_x = 50.0F;
  guard_mode->guard_position_z = 75.0F;
  guard_mode->guard_radius = 12.0F;
  guard_mode->returning_to_guard_position = false;
  guard_mode->has_guard_target = true;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<GuardModeComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_TRUE(deserialized->active);
  EXPECT_EQ(deserialized->guarded_entity_id, 99U);
  EXPECT_FLOAT_EQ(deserialized->guard_position_x, 50.0F);
  EXPECT_FLOAT_EQ(deserialized->guard_position_z, 75.0F);
  EXPECT_FLOAT_EQ(deserialized->guard_radius, 12.0F);
  EXPECT_FALSE(deserialized->returning_to_guard_position);
  EXPECT_TRUE(deserialized->has_guard_target);
}

TEST_F(SerializationTest, HealerComponentSerialization) {
  auto* entity = world->create_entity();
  auto* healer = entity->add_component<HealerComponent>();

  healer->healing_range = 12.0F;
  healer->healing_amount = 10;
  healer->healing_cooldown = 3.0F;
  healer->time_since_last_heal = 1.0F;
  healer->target_affinity = HealerComponent::TargetAffinity::UndeadAllies;
  healer->suppress_attack_while_healing = false;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("healer"));
  QJsonObject healer_obj = json["healer"].toObject();

  EXPECT_FLOAT_EQ(healer_obj["healing_range"].toDouble(), 12.0);
  EXPECT_EQ(healer_obj["healing_amount"].toInt(), 10);
  EXPECT_FLOAT_EQ(healer_obj["healing_cooldown"].toDouble(), 3.0);
  EXPECT_FLOAT_EQ(healer_obj["time_since_last_heal"].toDouble(), 1.0);
  EXPECT_EQ(healer_obj["target_affinity"].toString(), QString("undead_allies"));
  EXPECT_FALSE(healer_obj["suppress_attack_while_healing"].toBool());
}

TEST_F(SerializationTest, HealerComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* healer = original_entity->add_component<HealerComponent>();
  healer->healing_range = 15.0F;
  healer->healing_amount = 8;
  healer->healing_cooldown = 4.0F;
  healer->time_since_last_heal = 2.0F;
  healer->target_affinity = HealerComponent::TargetAffinity::UndeadAllies;
  healer->suppress_attack_while_healing = false;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<HealerComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->healing_range, 15.0F);
  EXPECT_EQ(deserialized->healing_amount, 8);
  EXPECT_FLOAT_EQ(deserialized->healing_cooldown, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->time_since_last_heal, 2.0F);
  EXPECT_EQ(deserialized->target_affinity,
            HealerComponent::TargetAffinity::UndeadAllies);
  EXPECT_FALSE(deserialized->suppress_attack_while_healing);
}

TEST_F(SerializationTest, CursedStatusComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* cursed = original_entity->add_component<CursedStatusComponent>();
  cursed->morale_penalty_per_hit = 12.0F;
  cursed->duration = 9.0F;
  cursed->remaining_duration = 4.5F;
  cursed->stacks = 3;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<CursedStatusComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->morale_penalty_per_hit, 12.0F);
  EXPECT_FLOAT_EQ(deserialized->duration, 9.0F);
  EXPECT_FLOAT_EQ(deserialized->remaining_duration, 4.5F);
  EXPECT_EQ(deserialized->stacks, 3);
}

TEST_F(SerializationTest, BurningStatusComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* burning = original_entity->add_component<BurningStatusComponent>();
  burning->duration = 3.0F;
  burning->remaining_duration = 1.25F;
  burning->ignition_elapsed = 0.6F;
  burning->tick_interval = 0.4F;
  burning->tick_accumulator = 0.15F;
  burning->damage_per_tick = 4;
  burning->attacker_id = 42;
  burning->fire_bonus_multiplier = 1.8F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<BurningStatusComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->duration, 3.0F);
  EXPECT_FLOAT_EQ(deserialized->remaining_duration, 1.25F);
  EXPECT_FLOAT_EQ(deserialized->ignition_elapsed, 0.6F);
  EXPECT_FLOAT_EQ(deserialized->tick_interval, 0.4F);
  EXPECT_FLOAT_EQ(deserialized->tick_accumulator, 0.15F);
  EXPECT_EQ(deserialized->damage_per_tick, 4);
  EXPECT_EQ(deserialized->attacker_id, 42U);
  EXPECT_FLOAT_EQ(deserialized->fire_bonus_multiplier, 1.8F);
}

TEST_F(SerializationTest, StructureFireComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* fire = original_entity->add_component<StructureFireComponent>();
  fire->ignition_progress = 140.0F;
  fire->ignition_threshold = 160.0F;
  fire->duration = 7.0F;
  fire->remaining_duration = 4.25F;
  fire->ignition_elapsed = 2.75F;
  fire->tick_interval = 0.75F;
  fire->tick_accumulator = 0.4F;
  fire->damage_per_tick = 8;
  fire->attacker_id = 77;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<StructureFireComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->ignition_progress, 140.0F);
  EXPECT_FLOAT_EQ(deserialized->ignition_threshold, 160.0F);
  EXPECT_FLOAT_EQ(deserialized->duration, 7.0F);
  EXPECT_FLOAT_EQ(deserialized->remaining_duration, 4.25F);
  EXPECT_FLOAT_EQ(deserialized->ignition_elapsed, 2.75F);
  EXPECT_FLOAT_EQ(deserialized->tick_interval, 0.75F);
  EXPECT_FLOAT_EQ(deserialized->tick_accumulator, 0.4F);
  EXPECT_EQ(deserialized->damage_per_tick, 8);
  EXPECT_EQ(deserialized->attacker_id, 77U);
  EXPECT_TRUE(deserialized->is_burning());
}

TEST_F(SerializationTest, SpecialAttackComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* special_attack = original_entity->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->friendly_fire = true;
  special_attack->splash_radius = 2.5F;
  special_attack->splash_damage_multiplier = 0.75F;
  special_attack->bonus_damage_multiplier_vs_fire_vulnerable = 1.8F;
  special_attack->cursed_duration = 6.0F;
  special_attack->cursed_morale_penalty_per_hit = 8.0F;
  special_attack->cursed_stacks_per_hit = 2;
  special_attack->fire_patch_duration = 4.0F;
  special_attack->fire_patch_radius = 1.9F;
  special_attack->burn_duration = 1.5F;
  special_attack->burn_tick_interval = 0.5F;
  special_attack->burn_damage_per_tick = 2;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<SpecialAttackComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->projectile_kind, Game::Systems::ProjectileKind::Fireball);
  EXPECT_TRUE(deserialized->use_projectile_system);
  EXPECT_TRUE(deserialized->friendly_fire);
  EXPECT_FLOAT_EQ(deserialized->splash_radius, 2.5F);
  EXPECT_FLOAT_EQ(deserialized->splash_damage_multiplier, 0.75F);
  EXPECT_FLOAT_EQ(deserialized->bonus_damage_multiplier_vs_fire_vulnerable, 1.8F);
  EXPECT_FLOAT_EQ(deserialized->cursed_duration, 6.0F);
  EXPECT_FLOAT_EQ(deserialized->cursed_morale_penalty_per_hit, 8.0F);
  EXPECT_EQ(deserialized->cursed_stacks_per_hit, 2);
  EXPECT_FLOAT_EQ(deserialized->fire_patch_duration, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->fire_patch_radius, 1.9F);
  EXPECT_FLOAT_EQ(deserialized->burn_duration, 1.5F);
  EXPECT_FLOAT_EQ(deserialized->burn_tick_interval, 0.5F);
  EXPECT_EQ(deserialized->burn_damage_per_tick, 2);
}

TEST_F(SerializationTest, FirePatchComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* fire_patch = original_entity->add_component<FirePatchComponent>();
  fire_patch->radius = 2.2F;
  fire_patch->duration = 4.0F;
  fire_patch->remaining_duration = 2.7F;
  fire_patch->burn_duration = 1.5F;
  fire_patch->burn_tick_interval = 0.3F;
  fire_patch->burn_damage_per_tick = 3;
  fire_patch->attacker_owner_id = 2;
  fire_patch->attacker_id = 17;
  fire_patch->friendly_fire = true;
  fire_patch->fire_bonus_multiplier = 1.6F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<FirePatchComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->radius, 2.2F);
  EXPECT_FLOAT_EQ(deserialized->duration, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->remaining_duration, 2.7F);
  EXPECT_FLOAT_EQ(deserialized->burn_duration, 1.5F);
  EXPECT_FLOAT_EQ(deserialized->burn_tick_interval, 0.3F);
  EXPECT_EQ(deserialized->burn_damage_per_tick, 3);
  EXPECT_EQ(deserialized->attacker_owner_id, 2);
  EXPECT_EQ(deserialized->attacker_id, 17U);
  EXPECT_TRUE(deserialized->friendly_fire);
  EXPECT_FLOAT_EQ(deserialized->fire_bonus_multiplier, 1.6F);
}

TEST_F(SerializationTest, AMarchThroughAPortalSurvivesASave) {
  auto* gate = world->create_entity();
  auto* portal = gate->add_component<DarkPortalComponent>();
  portal->half_width = 4.6F;
  portal->age = 2.5F;
  portal->closes_at = 11.0F;
  auto* company = world->create_entity();
  auto* arrival = company->add_component<PortalArrivalComponent>();
  arrival->sill_x = 3.0F;
  arrival->sill_z = -7.5F;
  arrival->facing = 135.0F;
  arrival->wait = 1.25F;
  arrival->half_depth = 2.4F;
  arrival->past = -2.4F;
  arrival->files_outside = 9;

  auto* gate_again = world->create_entity();
  auto* company_again = world->create_entity();
  Serialization::deserialize_entity(gate_again, Serialization::serialize_entity(gate));
  Serialization::deserialize_entity(company_again,
                                    Serialization::serialize_entity(company));

  auto const* opened = gate_again->get_component<DarkPortalComponent>();
  ASSERT_NE(opened, nullptr);
  EXPECT_FLOAT_EQ(opened->half_width, 4.6F);
  EXPECT_FLOAT_EQ(opened->age, 2.5F);
  EXPECT_FLOAT_EQ(opened->closes_at, 11.0F);
  auto const* marching = company_again->get_component<PortalArrivalComponent>();
  ASSERT_NE(marching, nullptr);
  EXPECT_FLOAT_EQ(marching->sill_x, 3.0F);
  EXPECT_FLOAT_EQ(marching->sill_z, -7.5F);
  EXPECT_FLOAT_EQ(marching->facing, 135.0F);
  EXPECT_FLOAT_EQ(marching->wait, 1.25F);
  EXPECT_FLOAT_EQ(marching->half_depth, 2.4F);
  EXPECT_FLOAT_EQ(marching->past, -2.4F);
  EXPECT_EQ(marching->files_outside, 9);
}

TEST_F(SerializationTest, CatapultLoadingComponentSerialization) {
  auto* entity = world->create_entity();
  auto* catapult = entity->add_component<CatapultLoadingComponent>();

  catapult->state = CatapultLoadingComponent::LoadingState::Loading;
  catapult->loading_time = 1.0F;
  catapult->loading_duration = 3.0F;
  catapult->firing_time = 0.0F;
  catapult->firing_duration = 1.0F;
  catapult->target_id = 42;
  catapult->target_locked_x = 100.0F;
  catapult->target_locked_y = 50.0F;
  catapult->target_locked_z = 200.0F;
  catapult->target_position_locked = true;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("catapult_loading"));
  QJsonObject catapult_obj = json["catapult_loading"].toObject();

  EXPECT_EQ(catapult_obj["state"].toInt(),
            static_cast<int>(CatapultLoadingComponent::LoadingState::Loading));
  EXPECT_FLOAT_EQ(catapult_obj["loading_time"].toDouble(), 1.0);
  EXPECT_FLOAT_EQ(catapult_obj["loading_duration"].toDouble(), 3.0);
  EXPECT_FLOAT_EQ(catapult_obj["firing_time"].toDouble(), 0.0);
  EXPECT_FLOAT_EQ(catapult_obj["firing_duration"].toDouble(), 1.0);
  EXPECT_EQ(catapult_obj["target_id"].toVariant().toULongLong(), 42ULL);
  EXPECT_FLOAT_EQ(catapult_obj["target_locked_x"].toDouble(), 100.0);
  EXPECT_FLOAT_EQ(catapult_obj["target_locked_y"].toDouble(), 50.0);
  EXPECT_FLOAT_EQ(catapult_obj["target_locked_z"].toDouble(), 200.0);
  EXPECT_TRUE(catapult_obj["target_position_locked"].toBool());
}

TEST_F(SerializationTest, CatapultLoadingComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* catapult = original_entity->add_component<CatapultLoadingComponent>();
  catapult->state = CatapultLoadingComponent::LoadingState::ReadyToFire;
  catapult->loading_time = 2.0F;
  catapult->loading_duration = 4.0F;
  catapult->firing_time = 0.25F;
  catapult->firing_duration = 0.75F;
  catapult->target_id = 99;
  catapult->target_locked_x = 150.0F;
  catapult->target_locked_y = 75.0F;
  catapult->target_locked_z = 250.0F;
  catapult->target_position_locked = false;
  catapult->loaded_projectile_kind = Game::Systems::ProjectileKind::FlamingStone;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<CatapultLoadingComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->state, CatapultLoadingComponent::LoadingState::ReadyToFire);
  EXPECT_FLOAT_EQ(deserialized->loading_time, 2.0F);
  EXPECT_FLOAT_EQ(deserialized->loading_duration, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->firing_time, 0.25F);
  EXPECT_FLOAT_EQ(deserialized->firing_duration, 0.75F);
  EXPECT_EQ(deserialized->target_id, 99U);
  EXPECT_FLOAT_EQ(deserialized->target_locked_x, 150.0F);
  EXPECT_FLOAT_EQ(deserialized->target_locked_y, 75.0F);
  EXPECT_FLOAT_EQ(deserialized->target_locked_z, 250.0F);
  EXPECT_FALSE(deserialized->target_position_locked);
  EXPECT_EQ(deserialized->loaded_projectile_kind,
            Game::Systems::ProjectileKind::FlamingStone);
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

TEST_F(SerializationTest, UnitMovementStatePreserved) {

  auto* entity = world->create_entity();
  auto entity_id = entity->get_id();

  auto* transform = entity->add_component<TransformComponent>();
  transform->position.x = 10.0F;
  transform->position.y = 0.0F;
  transform->position.z = 20.0F;

  auto* unit = entity->add_component<UnitComponent>();
  unit->owner_id = 1;
  unit->health = 85;

  auto* movement = entity->add_component<MovementComponent>();
  auto* intent = entity->add_component<PlayerOrderIntentComponent>();
  MovementTestAccess::walk_round(*entity,
                                 {{20.0F, 30.0F}, {35.0F, 45.0F}, {50.0F, 60.0F}});
  static_cast<void>(movement->come_along({.x = 22.0F, .z = 32.0F}, 60.0F));
  MovementTestAccess::set_vx(*movement, 2.5F);
  MovementTestAccess::set_vz(*movement, 3.0F);
  ASSERT_NE(intent, nullptr);
  intent->kind = PlayerOrderIntentKind::ManualMove;
  intent->destination = {.x = 70.0F, .z = 80.0F, .shared = true};

  auto const road = movement->get_route();

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto restored_world = std::make_unique<World>();
  Serialization::deserialize_world(restored_world.get(), doc);

  auto* restored_entity = restored_world->get_entity(entity_id);
  ASSERT_NE(restored_entity, nullptr);

  auto* restored_movement = restored_entity->get_component<MovementComponent>();
  ASSERT_NE(restored_movement, nullptr);

  EXPECT_TRUE(restored_movement->get_has_target());
  EXPECT_EQ(restored_movement->get_route(), road)
      << "it goes on from where it had got to, round the same corners";
  EXPECT_FLOAT_EQ(restored_movement->get_target_x(), 35.0F);
  EXPECT_FLOAT_EQ(restored_movement->get_target_y(), 45.0F);
  EXPECT_FLOAT_EQ(restored_movement->get_vx(), 2.5F);
  EXPECT_FLOAT_EQ(restored_movement->get_vz(), 3.0F);

  auto* restored_intent = restored_entity->get_component<PlayerOrderIntentComponent>();
  ASSERT_NE(restored_intent, nullptr);
  EXPECT_EQ(restored_intent->kind, PlayerOrderIntentKind::ManualMove);
  ASSERT_TRUE(restored_intent->destination.has_value());
  EXPECT_FLOAT_EQ(restored_intent->destination->x, 70.0F);
  EXPECT_FLOAT_EQ(restored_intent->destination->z, 80.0F);
  EXPECT_TRUE(restored_intent->destination->shared);
}

TEST_F(SerializationTest, CombatStatePreserved) {

  auto* attacker = world->create_entity();
  auto* defender = world->create_entity();
  auto attacker_id = attacker->get_id();
  auto defender_id = defender->get_id();

  auto* attacker_transform = attacker->add_component<TransformComponent>();
  attacker_transform->position.x = 10.0F;
  attacker_transform->position.z = 10.0F;

  auto* attacker_unit = attacker->add_component<UnitComponent>();
  attacker_unit->owner_id = 1;
  attacker_unit->health = 90;

  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->damage = 25;
  attacker_attack->range = 15.0F;
  attacker_attack->current_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->in_melee_lock = true;
  attacker_attack->melee_lock_target_id = defender_id;

  auto* attacker_target = attacker->add_component<AttackTargetComponent>();
  attacker_target->target_id = defender_id;
  attacker_target->should_chase = true;

  auto* defender_transform = defender->add_component<TransformComponent>();
  defender_transform->position.x = 12.0F;
  defender_transform->position.z = 12.0F;

  auto* defender_unit = defender->add_component<UnitComponent>();
  defender_unit->owner_id = 2;
  defender_unit->health = 60;

  auto* defender_attack = defender->add_component<AttackComponent>();
  defender_attack->damage = 20;
  defender_attack->in_melee_lock = true;
  defender_attack->melee_lock_target_id = attacker_id;

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto restored_world = std::make_unique<World>();
  Serialization::deserialize_world(restored_world.get(), doc);

  auto* restored_attacker = restored_world->get_entity(attacker_id);
  auto* restored_defender = restored_world->get_entity(defender_id);
  ASSERT_NE(restored_attacker, nullptr);
  ASSERT_NE(restored_defender, nullptr);

  auto* restored_attacker_attack = restored_attacker->get_component<AttackComponent>();
  ASSERT_NE(restored_attacker_attack, nullptr);
  EXPECT_TRUE(restored_attacker_attack->in_melee_lock);
  EXPECT_EQ(restored_attacker_attack->melee_lock_target_id, defender_id);
  EXPECT_EQ(restored_attacker_attack->current_mode, AttackComponent::CombatMode::Melee);

  auto* restored_attacker_target =
      restored_attacker->get_component<AttackTargetComponent>();
  ASSERT_NE(restored_attacker_target, nullptr);
  EXPECT_EQ(restored_attacker_target->target_id, defender_id);
  EXPECT_TRUE(restored_attacker_target->should_chase);

  auto* restored_defender_attack = restored_defender->get_component<AttackComponent>();
  ASSERT_NE(restored_defender_attack, nullptr);
  EXPECT_TRUE(restored_defender_attack->in_melee_lock);
  EXPECT_EQ(restored_defender_attack->melee_lock_target_id, attacker_id);

  auto* restored_attacker_unit = restored_attacker->get_component<UnitComponent>();
  auto* restored_defender_unit = restored_defender->get_component<UnitComponent>();
  EXPECT_EQ(restored_attacker_unit->health, 90);
  EXPECT_EQ(restored_defender_unit->health, 60);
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

TEST_F(SerializationTest, ElephantComponentSerialization) {
  auto* entity = world->create_entity();
  auto* elephant = entity->add_component<ElephantComponent>();

  elephant->charge_state = ElephantComponent::ChargeState::Charging;
  elephant->charge_speed_multiplier = 2.0F;
  elephant->charge_duration = 3.5F;
  elephant->charge_cooldown = 5.0F;
  elephant->trample_radius = 3.0F;
  elephant->trample_damage = 50;
  elephant->trample_damage_accumulator = 1.5F;
  auto* panic = entity->add_component<ElephantPanicComponent>();
  panic->duration = 2.0F;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("elephant"));
  QJsonObject elephant_obj = json["elephant"].toObject();

  EXPECT_EQ(elephant_obj["charge_state"].toInt(),
            static_cast<int>(ElephantComponent::ChargeState::Charging));
  EXPECT_FLOAT_EQ(elephant_obj["charge_speed_multiplier"].toDouble(), 2.0);
  EXPECT_FLOAT_EQ(elephant_obj["charge_duration"].toDouble(), 3.5);
  EXPECT_FLOAT_EQ(elephant_obj["charge_cooldown"].toDouble(), 5.0);
  EXPECT_FLOAT_EQ(elephant_obj["trample_radius"].toDouble(), 3.0);
  EXPECT_EQ(elephant_obj["trample_damage"].toInt(), 50);
  EXPECT_FLOAT_EQ(elephant_obj["trample_damage_accumulator"].toDouble(), 1.5);
  ASSERT_TRUE(json.contains("elephant_panic"));
  QJsonObject panic_obj = json["elephant_panic"].toObject();
  EXPECT_FLOAT_EQ(panic_obj["duration"].toDouble(), 2.0);
}

TEST_F(SerializationTest, ElephantComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* elephant = original_entity->add_component<ElephantComponent>();
  elephant->charge_state = ElephantComponent::ChargeState::Trampling;
  elephant->charge_speed_multiplier = 1.9F;
  elephant->charge_duration = 4.0F;
  elephant->charge_cooldown = 6.0F;
  elephant->trample_radius = 2.8F;
  elephant->trample_damage = 45;
  elephant->trample_damage_accumulator = 2.0F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<ElephantComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->charge_state, ElephantComponent::ChargeState::Trampling);
  EXPECT_FLOAT_EQ(deserialized->charge_speed_multiplier, 1.9F);
  EXPECT_FLOAT_EQ(deserialized->charge_duration, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->charge_cooldown, 6.0F);
  EXPECT_FLOAT_EQ(deserialized->trample_radius, 2.8F);
  EXPECT_EQ(deserialized->trample_damage, 45);
  EXPECT_FLOAT_EQ(deserialized->trample_damage_accumulator, 2.0F);
  EXPECT_EQ(new_entity->get_component<ElephantPanicComponent>(), nullptr);
}

TEST_F(SerializationTest, ElephantStompImpactComponentSerialization) {
  auto* entity = world->create_entity();
  auto* stomp_impact = entity->add_component<ElephantStompImpactComponent>();

  stomp_impact->impacts.push_back({10.0F, 20.0F, 1.5F});
  stomp_impact->impacts.push_back({30.0F, 40.0F, 2.5F});
  stomp_impact->impacts.push_back({50.0F, 60.0F, 3.5F});

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("elephant_stomp_impacts"));
  QJsonArray impacts_array = json["elephant_stomp_impacts"].toArray();

  EXPECT_EQ(impacts_array.size(), 3);

  QJsonObject impact0 = impacts_array[0].toObject();
  EXPECT_FLOAT_EQ(impact0["x"].toDouble(), 10.0);
  EXPECT_FLOAT_EQ(impact0["z"].toDouble(), 20.0);
  EXPECT_FLOAT_EQ(impact0["time"].toDouble(), 1.5);

  QJsonObject impact1 = impacts_array[1].toObject();
  EXPECT_FLOAT_EQ(impact1["x"].toDouble(), 30.0);
  EXPECT_FLOAT_EQ(impact1["z"].toDouble(), 40.0);
  EXPECT_FLOAT_EQ(impact1["time"].toDouble(), 2.5);
}

TEST_F(SerializationTest, ElephantStompImpactComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* stomp_impact = original_entity->add_component<ElephantStompImpactComponent>();

  stomp_impact->impacts.push_back({15.0F, 25.0F, 1.0F});
  stomp_impact->impacts.push_back({35.0F, 45.0F, 2.0F});

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<ElephantStompImpactComponent>();
  ASSERT_NE(deserialized, nullptr);
  ASSERT_EQ(deserialized->impacts.size(), 2UL);
  EXPECT_FLOAT_EQ(deserialized->impacts[0].x, 15.0F);
  EXPECT_FLOAT_EQ(deserialized->impacts[0].z, 25.0F);
  EXPECT_FLOAT_EQ(deserialized->impacts[0].time, 1.0F);
  EXPECT_FLOAT_EQ(deserialized->impacts[1].x, 35.0F);
  EXPECT_FLOAT_EQ(deserialized->impacts[1].z, 45.0F);
  EXPECT_FLOAT_EQ(deserialized->impacts[1].time, 2.0F);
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

TEST_F(SerializationTest, WildlifeComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* wildlife = original_entity->add_component<WildlifeComponent>();
  wildlife->species = Game::Wildlife::Species::Wolf;
  wildlife->behavior = Game::Wildlife::Behavior::Stalk;
  wildlife->group_id = 3U;
  wildlife->home_x = -12.5F;
  wildlife->home_z = 7.25F;
  wildlife->roam_radius = 19.5F;
  wildlife->anchor_assigned = true;
  wildlife->target_x = -8.0F;
  wildlife->target_z = 4.5F;
  wildlife->think_cooldown = 0.35F;
  wildlife->state_timer = 1.25F;
  wildlife->alarm_timer = 2.5F;
  wildlife->hostile_timer = 4.25F;
  wildlife->bite_timer = 0.31F;
  wildlife->bite_target_id = 77U;
  wildlife->bite_impact_pending = true;
  wildlife->focus_id = 42U;
  wildlife->rng_state = 987654321U;

  QJsonObject const json = Serialization::serialize_entity(original_entity);
  ASSERT_TRUE(json.contains("wildlife"));

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* restored = new_entity->get_component<WildlifeComponent>();
  ASSERT_NE(restored, nullptr);
  EXPECT_EQ(restored->species, Game::Wildlife::Species::Wolf);
  EXPECT_EQ(restored->behavior, Game::Wildlife::Behavior::Stalk);
  EXPECT_EQ(restored->group_id, 3U);
  EXPECT_FLOAT_EQ(restored->home_x, -12.5F);
  EXPECT_FLOAT_EQ(restored->home_z, 7.25F);
  EXPECT_FLOAT_EQ(restored->roam_radius, 19.5F);
  EXPECT_TRUE(restored->anchor_assigned);
  EXPECT_FLOAT_EQ(restored->target_x, -8.0F);
  EXPECT_FLOAT_EQ(restored->target_z, 4.5F);
  EXPECT_FLOAT_EQ(restored->think_cooldown, 0.35F);
  EXPECT_FLOAT_EQ(restored->state_timer, 1.25F);
  EXPECT_FLOAT_EQ(restored->alarm_timer, 2.5F);
  EXPECT_FLOAT_EQ(restored->hostile_timer, 4.25F);
  EXPECT_FLOAT_EQ(restored->bite_timer, 0.31F);
  EXPECT_EQ(restored->bite_target_id, 77U);
  EXPECT_TRUE(restored->bite_impact_pending);
  EXPECT_EQ(restored->focus_id, 42U);
  EXPECT_EQ(restored->rng_state, 987654321U);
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
