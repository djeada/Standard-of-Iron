#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "core/component_economy.h"
#include "save/entity_codec.h"
#include "save/serialization.h"
#include "systems/nation_id.h"
#include "tests/core/serialization/fixture.h"
#include "tests/support/movement_test_access.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace TestSupport::SerializationCases {

using namespace Engine::Core;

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

} // namespace TestSupport::SerializationCases
