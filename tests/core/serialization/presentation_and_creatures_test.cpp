#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "core/component_economy.h"
#include "save/entity_codec.h"
#include "save/serialization.h"
#include "systems/nation_id.h"
#include "tests/core/serialization/fixture.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace TestSupport::SerializationCases {

using namespace Engine::Core;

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

} // namespace TestSupport::SerializationCases
