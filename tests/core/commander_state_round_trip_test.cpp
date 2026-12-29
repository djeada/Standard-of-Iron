#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <gtest/gtest.h>

#include "commander/commander_handoff.h"
#include "core/commander_climb.h"
#include "core/commander_ride.h"
#include "core/component_commander.h"
#include "core/entity.h"
#include "core/vessel.h"
#include "core/world.h"
#include "map/terrain_service.h"
#include "save/entity_codec.h"
#include "save/serialization.h"
#include "units/spawn_type.h"

using namespace Engine::Core;

namespace {

class CommanderStateRoundTripTest : public ::testing::Test {
protected:
  void SetUp() override { world = std::make_unique<World>(); }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    world.reset();
  }

  auto make_commander() -> Entity* {
    auto* entity = world->create_entity();
    entity->add_component<TransformComponent>(3.0F, 0.0F, 4.0F);
    auto* unit = entity->add_component<UnitComponent>();
    unit->health = 80;
    unit->max_health = 100;
    unit->owner_id = 1;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    auto* commander = entity->add_component<CommanderComponent>();
    commander->fpv_controlled = true;
    auto* rpg = entity->add_component<RpgHealthComponent>();
    rpg->active = true;
    rpg->armor = 3.0F;
    rpg->incoming_damage_scale = 0.5F;
    return entity;
  }

  auto round_trip(Entity* source) -> Entity* {
    QJsonObject const json = Serialization::serialize_entity(source);
    auto* restored = world->create_entity();
    Serialization::deserialize_entity(restored, json);
    return restored;
  }

  std::unique_ptr<World> world;
};

TEST_F(CommanderStateRoundTripTest, SavingAnArmyAttackDoesNotPreserveItsLeap) {
  auto* hero = make_commander();
  auto* body = hero->get_component<CommanderComponent>();
  body->fpv_controlled = false;
  body->jump_active = true;
  body->jump_height_offset = 0.6F;
  auto const* loaded = round_trip(hero)->get_component<CommanderComponent>();
  EXPECT_FALSE(loaded->jump_active);
  EXPECT_FLOAT_EQ(loaded->jump_height_offset, 0.0F);
}

TEST_F(CommanderStateRoundTripTest, ReenteringTheSavedViewKeepsTheRoofUnderfoot) {
  auto* hero = make_commander();
  hero->get_component<CommanderComponent>()->jump_height_offset = 2.75F;
  auto* restored = round_trip(hero);
  Game::Commander::begin_control(*restored);
  auto const* body = restored->get_component<CommanderComponent>();
  EXPECT_FLOAT_EQ(body->jump_height_offset, 2.75F);
  EXPECT_FALSE(body->jump_active);
  EXPECT_FALSE(restored->has_component<CommanderClimbComponent>());
}

TEST_F(CommanderStateRoundTripTest, SaveAndReplayRestoreTheSameClimb) {
  auto* hero = make_commander();
  auto* body = hero->get_component<CommanderComponent>();
  body->jump_active = true;
  body->jump_height_offset = 1.75F;
  auto* climb = hero->add_component<CommanderClimbComponent>();
  climb->from = {3.0F, 0.0F, 4.0F};
  climb->arrival = {0.0F, 0.0F, 3.5F};
  climb->lip = {3.0F, 3.2F, 4.6F};
  climb->to = {3.0F, 3.0F, 5.5F};
  climb->elapsed = 0.45F;
  auto& pose = hero->get_component<TransformComponent>()->position;
  auto const feet = climb_moment(*climb, 1.0F).feet;
  pose = {feet.x(), 0.0F, feet.z()};
  body->jump_height_offset = feet.y();

  auto const replay = Serialization::serialize_world(
                          world.get(), Serialization::WorldCapture::ReplayCheckpoint)
                          .object();
  auto const snapshot = replay["entities"].toArray().first().toObject();
  auto* replayed = world->create_entity();
  Serialization::deserialize_entity(replayed, snapshot);
  ASSERT_TRUE(EntityCodec::read_checkpoint_components(*replayed, snapshot));
  auto* loaded = round_trip(hero);
  Game::Commander::begin_control(*loaded);
  for (auto* restored : {loaded, replayed}) {
    auto const* data = restored->get_component<CommanderComponent>();
    EXPECT_TRUE(data->jump_active);
    EXPECT_FLOAT_EQ(data->jump_height_offset, feet.y());
    auto const* held = restored->get_component<CommanderClimbComponent>();
    ASSERT_NE(held, nullptr);
    EXPECT_EQ(held->from, QVector3D(3.0F, 0.0F, 4.0F));
    EXPECT_EQ(held->arrival, QVector3D(0.0F, 0.0F, 3.5F));
    EXPECT_EQ(held->lip, QVector3D(3.0F, 3.2F, 4.6F));
    EXPECT_EQ(held->to, QVector3D(3.0F, 3.0F, 5.5F));
    EXPECT_FLOAT_EQ(held->elapsed, 0.45F);
  }
}

TEST_F(CommanderStateRoundTripTest, SaveAndReplayKeepHimInTheSaddleOfTheSameHorse) {
  auto const horse = world->create_entity()->get_id();
  world->emplace<TransformComponent>(horse, 3.0F, 0.0F, 4.0F);
  auto* kept = world->emplace<SaddleHorseComponent>(horse);
  kept->nation = Game::Systems::NationID::Carthage;
  kept->health = 640;
  kept->pace = 2.5F;
  auto* hero = make_commander();
  auto* ride = world->emplace<CommanderRideComponent>(hero->get_id());
  ride->mount = horse;
  ride->stage = CommanderRideComponent::Stage::GettingOff;
  ride->ground = {2.5F, 0.0F, 4.25F};
  ride->elapsed = 0.35F;

  auto const replay = Serialization::serialize_world(
                          world.get(), Serialization::WorldCapture::ReplayCheckpoint)
                          .object();
  auto const saved = Serialization::serialize_world(world.get());
  for (auto const& document : {QJsonDocument(replay), saved}) {
    World restored;
    Serialization::deserialize_world(&restored, document);
    auto const* on = restored.try_get<CommanderRideComponent>(hero->get_id());
    ASSERT_NE(on, nullptr);
    EXPECT_EQ(on->mount, horse);
    EXPECT_EQ(on->stage, CommanderRideComponent::Stage::GettingOff);
    EXPECT_EQ(on->ground, QVector3D(2.5F, 0.0F, 4.25F));
    EXPECT_FLOAT_EQ(on->elapsed, 0.35F);
    auto const* loaded = restored.try_get<SaddleHorseComponent>(horse);
    ASSERT_NE(loaded, nullptr) << "a horse is no unit, and is saved all the same";
    EXPECT_EQ(loaded->nation, Game::Systems::NationID::Carthage);
    EXPECT_EQ(loaded->health, 640);
    EXPECT_FLOAT_EQ(loaded->pace, 2.5F);
  }
}

TEST_F(CommanderStateRoundTripTest, SaveAndReplayKeepHimAtTheHelmOfTheSameBoat) {
  auto const boat = world->create_entity()->get_id();
  world->emplace<TransformComponent>(boat, 3.0F, 0.4F, 4.0F);
  *world->emplace<VesselComponent>(boat) = {.nation = Game::Systems::NationID::Carthage,
                                            .owner_id = 2,
                                            .moored = false,
                                            .pace = 2.5F,
                                            .rowed = 31.5F,
                                            .effort = 0.75F};
  auto const ship = world->create_entity()->get_id();
  world->emplace<TransformComponent>(ship, 30.0F, 0.4F, 4.0F);
  world->emplace<VesselComponent>(ship)->kind = Game::Visuals::Vessels::Kind::Galley;
  auto* hero = make_commander();
  auto* ride = world->emplace<CommanderRideComponent>(hero->get_id());
  ride->mount = boat;
  ride->stage = CommanderRideComponent::Stage::Riding;

  auto const replay = Serialization::serialize_world(
                          world.get(), Serialization::WorldCapture::ReplayCheckpoint)
                          .object();
  auto const saved = Serialization::serialize_world(world.get());
  for (auto const& document : {QJsonDocument(replay), saved}) {
    World restored;
    Serialization::deserialize_world(&restored, document);
    auto const under_him = mount_under(restored.registry(), hero->get_id());
    ASSERT_TRUE(under_him);
    EXPECT_EQ(under_him->id, boat);
    EXPECT_EQ(under_him->kind, MountKind::Boat);
    auto const* loaded = restored.try_get<VesselComponent>(boat);
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->nation, Game::Systems::NationID::Carthage);
    EXPECT_EQ(loaded->owner_id, 2);
    EXPECT_FALSE(loaded->moored);
    EXPECT_FLOAT_EQ(loaded->pace, 2.5F);
    EXPECT_FLOAT_EQ(loaded->rowed, 31.5F);
    EXPECT_FLOAT_EQ(loaded->effort, 0.75F);
    auto const* galley = restored.try_get<VesselComponent>(ship);
    ASSERT_NE(galley, nullptr);
    EXPECT_EQ(galley->kind, Game::Visuals::Vessels::Kind::Galley);
    EXPECT_TRUE(galley->moored);
    EXPECT_FALSE(mount_at(restored.registry(), ship)) << "nobody takes out a ship";
  }
}

TEST_F(CommanderStateRoundTripTest, RejectsSavedHandholdsBeyondReach) {
  auto* hero = make_commander();
  auto* climb = hero->add_component<CommanderClimbComponent>();
  climb->from = {3.0F, 0.0F, 4.0F};
  climb->lip = {3.0F, 3.2F, 39.5F};
  climb->to = {3.0F, 3.0F, 40.0F};
  EXPECT_FALSE(round_trip(hero)->has_component<CommanderClimbComponent>());
}

TEST_F(CommanderStateRoundTripTest, AnIdleCommanderKeepsItsDurableRpgState) {
  auto* commander = make_commander();
  auto* restored = round_trip(commander);

  auto const* rpg = restored->get_component<RpgHealthComponent>();
  ASSERT_NE(rpg, nullptr);
  EXPECT_FLOAT_EQ(rpg->armor, 3.0F);
  EXPECT_FLOAT_EQ(rpg->incoming_damage_scale, 0.5F);

  auto const* unit = restored->get_component<UnitComponent>();
  ASSERT_NE(unit, nullptr);
  EXPECT_EQ(unit->health, 80);
}

TEST_F(CommanderStateRoundTripTest, TrainingAndUnspentPointsSurviveASave) {
  auto* hero = make_commander();
  auto& training = hero->get_component<CommanderComponent>()->progression;
  training.earn(186);
  ASSERT_TRUE(training.learn("blade"));
  ASSERT_TRUE(training.learn("riposte"));
  const auto* restored = round_trip(hero)->get_component<CommanderComponent>();
  ASSERT_NE(restored, nullptr);
  EXPECT_EQ(restored->progression.experience(), 186);
  EXPECT_EQ(restored->progression.points(), 1);
  EXPECT_TRUE(restored->progression.knows(Game::Commander::Skill::Riposte));
}

TEST_F(CommanderStateRoundTripTest, DirectControlIsNotRestoredFromASave) {
  auto* commander = make_commander();
  auto* restored = round_trip(commander);

  auto const* rpg = restored->get_component<RpgHealthComponent>();
  ASSERT_NE(rpg, nullptr);
  EXPECT_FALSE(rpg->active)
      << "direct control is entered by the player, never by loading a save";
}

TEST_F(CommanderStateRoundTripTest, TransientDodgeStateNormalizesOnLoad) {
  auto* commander = make_commander();
  auto* rpg = commander->get_component<RpgHealthComponent>();
  ASSERT_NE(rpg, nullptr);
  rpg->dodge_grace_remaining = 0.12F;
  rpg->dodge_dir_x = 1.0F;
  rpg->dodge_dir_z = -1.0F;
  rpg->record({.outcome = RpgContactOutcome::Dodge});
  rpg->record({.outcome = RpgContactOutcome::Block, .bearing_degrees = 90.0F});
  rpg->region_damage[static_cast<std::size_t>(BodyRegion::Legs)] = 120.0F;

  auto const* restored = round_trip(commander)->get_component<RpgHealthComponent>();
  ASSERT_NE(restored, nullptr);
  EXPECT_FLOAT_EQ(restored->dodge_grace_remaining, 0.0F)
      << "a save must not restore mid-roll invulnerability";
  EXPECT_EQ(restored->taken(RpgContactOutcome::Dodge), 0U);
  EXPECT_EQ(restored->taken(RpgContactOutcome::Block), 0U);
  EXPECT_EQ(restored->last_blow.sequence, 0U)
      << "a loaded commander must not replay the blow he was saved with";
  EXPECT_FLOAT_EQ(restored->region_damage[static_cast<std::size_t>(BodyRegion::Legs)],
                  120.0F)
      << "the wounds a commander carries are part of the commander";
}

TEST_F(CommanderStateRoundTripTest, TransientGuardStateNormalizesOnLoad) {
  auto* commander = make_commander();
  auto* guard = commander->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->perfect_guard_remaining = 0.16F;
  guard->guard_break_remaining = 0.9F;
  guard->rearm_requires_release = true;

  auto const* restored =
      round_trip(commander)->get_component<CommanderGuardComponent>();
  if (restored != nullptr) {
    EXPECT_FLOAT_EQ(restored->perfect_guard_remaining, 0.0F)
        << "a save must not restore an armed perfect-guard window";
  }
}

TEST_F(CommanderStateRoundTripTest, TransientActionStateNormalizesOnLoad) {
  auto* commander = make_commander();
  auto* action = commander->add_component<RpgCommanderActionComponent>();
  action->action_running = true;
  action->normalized_action_time = 0.5F;
  action->hit_target_count = 1U;

  auto* queue = commander->add_component<CombatIntentQueueComponent>();
  CombatActionIntent intent;
  intent.pressed_at = 0.25F;
  queue->push(intent);
  queue->record(CombatIntentOutcome::Buffered);

  auto* restored = round_trip(commander);
  auto const* restored_action = restored->get_component<RpgCommanderActionComponent>();
  if (restored_action != nullptr) {
    EXPECT_FALSE(restored_action->action_running)
        << "a save must not resume a half-finished swing";
    EXPECT_EQ(restored_action->hit_target_count, 0U);
  }
  auto const* restored_queue = restored->get_component<CombatIntentQueueComponent>();
  if (restored_queue != nullptr) {
    EXPECT_EQ(restored_queue->count, 0U) << "a buffered press does not survive a load";
  }
}

TEST_F(CommanderStateRoundTripTest, ADeadCommanderLoadsDead) {
  auto* commander = make_commander();
  auto* unit = commander->get_component<UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->health = 0;

  auto const* restored = round_trip(commander)->get_component<UnitComponent>();
  ASSERT_NE(restored, nullptr);
  EXPECT_EQ(restored->health, 0);

  auto const* rpg = round_trip(commander)->get_component<RpgHealthComponent>();
  ASSERT_NE(rpg, nullptr);
  EXPECT_FALSE(rpg->active);
}

} // namespace
