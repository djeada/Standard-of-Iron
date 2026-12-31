#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>

#include "core/component_economy.h"
#include "core/death_sequence.h"
#include "save/entity_codec.h"
#include "save/serialization.h"
#include "systems/nation_id.h"
#include "tests/core/serialization/fixture.h"
#include "tests/support/movement_test_access.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace TestSupport::SerializationCases {

using namespace Engine::Core;

TEST_F(SerializationTest, EntitySerializationBasic) {
  auto* entity = world->create_entity();
  ASSERT_NE(entity, nullptr);

  auto entity_id = entity->get_id();

  QJsonObject json = Serialization::serialize_entity(entity);

  EXPECT_TRUE(json.contains("id"));
  EXPECT_EQ(json["id"].toVariant().toULongLong(), static_cast<qulonglong>(entity_id));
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

  entity->add_component<MovementComponent>();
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

} // namespace TestSupport::SerializationCases
