#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <numeric>
#include <string_view>
#include <vector>

#include "game/command/command_handlers.h"
#include "game/commander/commander_handoff.h"
#include "game/commander/commander_riding.h"
#include "game/commander/commander_runtime.h"
#include "game/core/commander_flight.h"
#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/system_context.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/building_roof.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/terrain_alignment_system.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/saddle_horse_system.h"
#include "game/units/saddle_horses.h"
#include "game/util/planar_math.h"
#include "game/util/turned_box.h"
#include "game/visuals/town_layout.h"

namespace {
using namespace Engine::Core;
using Frame = Game::Command::CommanderInputFrame;
using Ride = CommanderRideComponent;
using Game::Systems::BuildingCollisionRegistry;
using Game::Systems::NavGrid;
using Game::Systems::TurnedBox;
constexpr float k_dt = 1.0F / 60.0F;

class CommanderRidingTest : public ::testing::Test {
protected:
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope{session};
  World& world = session.world();
  BuildingCollisionRegistry& buildings = BuildingCollisionRegistry::instance();
  Game::Commander::CommanderRuntime runtime;
  Game::Systems::SaddleHorseSystem herd;
  Entity* hero = nullptr;
  TransformComponent* pose = nullptr;
  CommanderComponent* fighter = nullptr;

  void SetUp() override {
    buildings.clear();
    NavGrid::initialize(96, 96);
    hero = troop(Game::Units::SpawnType::CarthageSwordCommander, 1, 0.62F, {});
    pose = hero->get_component<TransformComponent>();
    fighter = hero->add_component<CommanderComponent>();
    fighter->fpv_controlled = true;
    hero->add_component<StaminaComponent>();
  }

  void TearDown() override { buildings.clear(); }

  auto troop(Game::Units::SpawnType type,
             int owner,
             float scale,
             const QVector3D& at) -> Entity* {
    auto* entity = world.create_entity();
    auto* transform = entity->add_component<TransformComponent>();
    transform->position = {at.x(), at.y(), at.z()};
    transform->scale = {scale, scale, scale};
    auto* unit = entity->add_component<UnitComponent>();
    unit->health = unit->max_health = 2000;
    unit->speed = 2.15F;
    unit->owner_id = owner;
    unit->spawn_type = type;
    entity->add_component<MovementComponent>();
    return entity;
  }

  auto horse_at(float x, float z, float yaw = 0.0F) -> EntityID {
    auto const horse = world.create_entity()->get_id();
    auto* transform = world.emplace<TransformComponent>(horse);
    transform->position = {x, 0.0F, z};
    transform->rotation.y = yaw;
    transform->scale = {SaddleHorseComponent::k_scale,
                        SaddleHorseComponent::k_scale,
                        SaddleHorseComponent::k_scale};
    world.emplace<SaddleHorseComponent>(horse);
    return horse;
  }

  auto elephant_at(float x, float z, int owner = 1) -> EntityID {
    return troop(Game::Units::SpawnType::Elephant, owner, 2.0F, {x, 0.0F, z})->get_id();
  }

  void frames(std::uint32_t buttons, int count = 1, float yaw = 0.0F) {
    for (int i = 0; i < count; ++i) {
      Frame frame;
      frame.commander = hero->get_id();
      frame.buttons = buttons;
      frame.view_yaw = yaw;
      ASSERT_TRUE(runtime.advance(world, frame.commander, 1, frame, k_dt));
      herd.update(&world, k_dt);
    }
  }

  void press_ride() { runtime.ride(world, hero->get_id(), 1); }

  auto on() const -> const Ride* { return world.try_get<Ride>(hero->get_id()); }

  auto mount() const -> std::optional<Mount> {
    return mount_under(world.registry(), hero->get_id());
  }

  auto feet() const -> float { return Game::Commander::feet_height(fighter, *pose); }

  auto place() const -> QVector3D { return {pose->position.x, 0.0F, pose->position.z}; }

  auto pace() const -> float { return runtime.locomotion().planar_speed(); }

  void get_on(EntityID animal, int patience = 200) {
    press_ride();
    for (int i = 0; i < patience && !mount(); ++i) {
      frames(0);
    }
    ASSERT_TRUE(mount().has_value());
    ASSERT_EQ(mount()->id, animal);
  }

  auto refused() const -> std::string_view {
    auto const& refusal = runtime.last_refusal();
    return refusal.sequence > 0 ? refusal.action : std::string_view{};
  }

  // So many houses side by side, wall to wall.
  auto houses_across(int count) -> std::vector<TurnedBox> {
    constexpr float k_lot = 3.0F;
    std::vector<TurnedBox> row;
    for (int i = 0; i < count; ++i) {
      auto const id = static_cast<EntityID>(900 + i);
      float const x = static_cast<float>(i - (count / 2)) * k_lot;
      buildings.register_building(id, "home", x, 0.0F, 1);
      row.push_back(Game::Systems::walls_of(*buildings.find_building(id)));
    }
    NavGrid::get_pathfinder()->update_navigation_grid();
    return row;
  }

  // In the saddle, some way off and straight before it.
  void ride_up_to(const TurnedBox& house) {
    float const z = house.center_z - house.half_z - 9.0F;
    auto const horse = horse_at(house.center_x, z);
    pose->position = {house.center_x - 0.9F, 0.0F, z};
    get_on(horse);
  }

  void enter_hall(const char* style, Game::Systems::NationID nation, float rotation) {
    BuildingComponent lot;
    lot.original_nation_id = nation;
    lot.visual_style = style;
    buildings.register_building(900, "marketplace", 0.0F, 0.0F, 1, rotation, &lot);
    NavGrid::get_pathfinder()->update_navigation_grid();
    auto const& hall = *buildings.find_building(900);
    auto const body = body_box_of(hall);
    float const heading = rotation - 180.0F;
    auto const start = body.world({.z = body.half_z + 2.0F});
    auto const flank = body.world({.x = -0.9F, .z = body.half_z + 2.0F});
    pose->position = {flank.x, 0.0F, flank.z};
    get_on(horse_at(start.x, start.z, heading));
    ASSERT_TRUE(mount());
    bool rested = false;
    for (int i = 0; i < 300; ++i) {
      frames(Frame::Forward, 1, heading);
      auto const horse = mount();
      ASSERT_TRUE(horse);
      ASSERT_FALSE(fighter->jump_active);
      auto const& at = horse->stands;
      auto const local = body.local({at.x(), at.z()});
      ASSERT_NEAR(local.x, 0.0F, 0.1F) << "steered away from a clear stair";
      if (local.z <= body.half_z) {
        auto const step = building_passage_at(hall, at.x(), at.z());
        EXPECT_GE(at.y(), step.floor - 0.001F) << "sank on the approach at " << local.z;
        EXPECT_NEAR(feet(), at.y() + horse->lift(pose->scale.y), 0.001F);
      }
      if (!rested && local.z < body.half_z - 1.45F) {
        frames(0, 60, heading);
        ASSERT_TRUE(mount());
        auto const stopped = mount()->stands;
        auto const tread = building_passage_at(hall, stopped.x(), stopped.z());
        EXPECT_NEAR(stopped.y(), tread.floor, 0.001F);
        rested = true;
      }
      if (local.z <= 0.0F) {
        frames(0, 60, heading);
        return;
      }
    }
    FAIL() << "could not ride into " << style;
  }

  auto noses_into(const std::vector<TurnedBox>& houses) const -> bool {
    auto const horse = *mount();
    auto const nose = horse.stands + (horse.ahead() * horse.half_length());
    return std::ranges::any_of(houses, [&](const TurnedBox& house) {
      return house.distance_to({nose.x(), nose.z()}) <= 0.0F;
    });
  }

  void gallop_on_without_touching(const std::vector<TurnedBox>& houses) {
    for (int i = 0; i < 240; ++i) {
      frames(Frame::Forward | Frame::Run);
      ASSERT_FALSE(noses_into(houses)) << "frame " << i;
    }
  }
};

TEST_F(CommanderRidingTest, HeWalksUpToAHorseAndSwingsIntoItsSaddle) {
  auto const horse = horse_at(0.0F, 0.0F);
  pose->position = {-1.2F, 0.0F, 0.5F};
  press_ride();
  ASSERT_NE(on(), nullptr);
  EXPECT_EQ(on()->stage, Ride::Stage::WalkingUp);
  for (int i = 0; i < 200; ++i) {
    float const last_height = feet();
    auto const last_place = place();
    frames(0);
    EXPECT_LT(std::abs(feet() - last_height), 0.10F) << "frame " << i;
    EXPECT_LT((place() - last_place).length(), 0.08F) << "frame " << i;
  }
  ASSERT_TRUE(mount().has_value());
  EXPECT_EQ(mount()->id, horse);
  EXPECT_NEAR(feet(), mount()->lift(pose->scale.y), 0.01F);
  EXPECT_LT((place() - mount()->under_saddle()).length(), 0.02F);
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_FLOAT_EQ(world.try_get<TransformComponent>(horse)->position.x, 0.0F);
}

TEST_F(CommanderRidingTest, ABeamOverTheSeatPreventsMounting) {
  horse_at(0.0F, 0.0F);
  pose->position = {-0.9F, 0.0F, 0.0F};
  Game::Systems::BuildingFootprint lot(3.0F, 0.0F, 1.0F, 1.0F, 1, 900U);
  lot.roof.hangings[0] = {{-3.0F, 0.0F, 0.4F, 0.4F}, 1.35F, 1.8F};
  buildings.register_footprint(lot);
  press_ride();
  EXPECT_EQ(on(), nullptr);
  EXPECT_EQ(refused(), "commander.ride");
  EXPECT_FALSE(fighter->jump_active);
}

TEST_F(CommanderRidingTest, APostBetweenTheSaddleAndTheLandingRulesOutThatFlank) {
  auto const horse = horse_at(0.0F, 0.0F);
  pose->position = {-0.9F, 0.0F, 0.0F};
  get_on(horse);
  ASSERT_TRUE(mount());
  buildings.register_footprint({-0.31F, 0.0F, 0.04F, 0.08F, 1, 900U});
  auto const spot = Game::Commander::Riding::place_beside(world, *hero, *mount());
  ASSERT_TRUE(spot);
  EXPECT_GT(spot->x(), 0.0F);
  buildings.register_footprint({0.31F, 0.0F, 0.04F, 0.08F, 1, 901U});
  press_ride();
  EXPECT_TRUE(mount());
  EXPECT_FALSE(fighter->jump_active);
  Game::Commander::end_control(&world, hero->get_id());
  EXPECT_EQ(on(), nullptr);
  EXPECT_GT(std::abs(pose->position.z), 0.85F);
}

TEST_F(CommanderRidingTest, TurningTheNoseCannotSweepAcrossAPost) {
  using Game::Commander::LongBody;
  auto const animal = mount_at(world.registry(), horse_at(0.0F, 0.0F));
  ASSERT_TRUE(animal);
  auto const initial = LongBody::facing(*animal, 0.0F);
  auto const turned = LongBody::facing(*animal, 90.0F);
  // Outside the straight chord between headings but inside the nose's arc.
  float const diagonal = initial.nose.length() * 1.35F * 0.70710678F;
  buildings.register_footprint({diagonal, diagonal, 0.04F, 0.04F, 1, 900U});
  Game::Systems::BodyProfile const profile{
      .radius = Game::Systems::LedGround::k_body_radius, .feet = 0.0F};
  EXPECT_TRUE(initial.clears_from(initial, {}, {}, profile));
  EXPECT_TRUE(turned.clears_from(turned, {}, {}, profile));
  EXPECT_FALSE(turned.clears_from(initial, {}, {}, profile));
  EXPECT_TRUE(turned.clears_from(initial, {3.0F, 0.0F, 0.0F}, {3.0F, 0.0F, 0.0F},
                                profile));
}

TEST_F(CommanderRidingTest, WithNothingToRideInReachTheKeyIsRefused) {
  horse_at(6.0F, 0.0F);
  press_ride();
  EXPECT_EQ(on(), nullptr);
  EXPECT_EQ(refused(), "commander.ride");
}

TEST_F(CommanderRidingTest, OnTheWayToTheHorseHeMayThinkBetterOfIt) {
  horse_at(0.0F, 0.0F);
  pose->position = {-1.2F, 0.0F, 0.0F};
  press_ride();
  frames(0, 2);
  ASSERT_NE(on(), nullptr);
  press_ride();
  EXPECT_EQ(on(), nullptr) << "the key calls it off";

  press_ride();
  ASSERT_NE(on(), nullptr);
  frames(Frame::PrimaryPressed);
  EXPECT_EQ(on(), nullptr) << "and so does a blow";
}

TEST_F(CommanderRidingTest, ItCarriesHimAtItsOwnPaceAndStopsWhenHeLetsGo) {
  auto const horse = horse_at(0.0F, -40.0F);
  pose->position = {-0.9F, 0.0F, -40.0F};
  get_on(horse);
  auto const& build = mount_build(MountKind::Horse);
  frames(Frame::Forward, 90);
  EXPECT_NEAR(pace(), build.pace, 0.1F);
  frames(Frame::Forward | Frame::Run, 90);
  EXPECT_NEAR(pace(), build.full_pace, 0.1F);
  EXPECT_LT((mount()->under_saddle() - place()).length(), 0.01F)
      << "the horse goes where he goes";
  float const let_go_at = place().z();
  frames(0, 90);
  EXPECT_NEAR(pace(), 0.0F, 0.01F);
  EXPECT_LT(place().z() - let_go_at, 5.0F);
  EXPECT_TRUE(mount().has_value());
}

TEST_F(CommanderRidingTest, ItTurnsNoFasterThanAHorseCan) {
  auto const horse = horse_at(0.0F, -20.0F);
  pose->position = {-0.9F, 0.0F, -20.0F};
  get_on(horse);
  frames(Frame::Forward | Frame::Run, 90);
  auto const& build = mount_build(MountKind::Horse);
  float turned = 0.0F;
  for (int i = 0; i < 60; ++i) {
    float const last = mount()->yaw;
    frames(Frame::Right | Frame::Run);
    float const step = std::abs(Game::Systems::signed_yaw_delta(last, mount()->yaw));
    EXPECT_LE(step, (build.turn_standing * k_dt) + 0.01F);
    turned += step;
  }
  EXPECT_NEAR(turned, 90.0F, 4.0F) << "within a second it goes the way he asks";
}

TEST_F(CommanderRidingTest, SpaceTakesTheHorseOverThingsAndNobodyRollsOutOfASaddle) {
  auto const horse = horse_at(0.0F, -30.0F);
  pose->position = {-0.9F, 0.0F, -30.0F};
  get_on(horse);
  frames(Frame::Forward | Frame::Run, 60);
  float const seat = feet();
  frames(Frame::Forward | Frame::Run | Frame::JumpPressed);
  EXPECT_TRUE(fighter->jump_active);
  float highest = 0.0F;
  int in_the_air = 0;
  for (; in_the_air < 120 && fighter->jump_active; ++in_the_air) {
    bool const again = in_the_air == 5;
    frames(Frame::Forward | Frame::Run | (again ? Frame::JumpPressed : 0U));
    highest = std::max(highest, world.try_get<TransformComponent>(horse)->position.y);
  }
  EXPECT_GT(highest, 0.6F) << "its feet leave the ground with him";
  EXPECT_LT(in_the_air, 90);
  EXPECT_NEAR(feet(), seat, 0.02F);
  EXPECT_TRUE(mount().has_value());
  EXPECT_EQ(refused(), "") << "pressed again in the air it does nothing";

  frames(Frame::Forward | Frame::DodgePressed);
  EXPECT_FALSE(fighter->dodge_active);
  EXPECT_EQ(refused(), "commander.dodge");
}

TEST_F(CommanderRidingTest, TheHorseCarriesHimThroughBothSenateDoors) {
  enter_hall("curia_julia", Game::Systems::NationID::RomanRepublic, 327.0F);
  ASSERT_TRUE(mount());
  EXPECT_NEAR(mount()->stands.y(), 0.74F, 0.01F);
  frames(Frame::Forward, 210, 147.0F);
  auto const body = body_box_of(*buildings.find_building(900));
  EXPECT_LT(body.local({pose->position.x, pose->position.z}).z, -body.half_z);
  EXPECT_NEAR(mount()->stands.y(), 0.0F, 0.01F);
}

TEST_F(CommanderRidingTest, DismountAndRemountOnThePalaceFloor) {
  Game::Map::MapDefinition map;
  map.grid.width = map.grid.height = 96;
  map.grid.tile_size = 1.0F;
  map.biome.ground_irregularity_enabled = false;
  map.biome.height_noise_amplitude = 0.0F;
  map.biome.procedural_boulders_enabled = false;
  map.biome.procedural_iron_ore_enabled = false;
  map.biome.procedural_trees_enabled = false;
  session.terrain().initialize(map);
  NavGrid::initialize(96, 96);
  Game::Systems::TerrainAlignmentSystem alignment;
  SystemContext context(world, k_dt);
  enter_hall("byrsa_palace", Game::Systems::NationID::Carthage, 0.0F);
  alignment.run(context);
  ASSERT_TRUE(mount());
  auto const horse = mount()->id;
  EXPECT_NEAR(mount()->stands.y(), 1.13F, 0.01F);
  press_ride();
  frames(0, 120);
  alignment.run(context);
  ASSERT_EQ(on(), nullptr);
  EXPECT_NEAR(feet(), 1.13F, 0.01F);
  EXPECT_NEAR(world.try_get<TransformComponent>(horse)->position.y, 1.13F, 0.01F);
  EXPECT_FLOAT_EQ(world.try_get<SaddleHorseComponent>(horse)->air_clearance, 0.0F);
  get_on(horse);
  ASSERT_TRUE(mount());
  EXPECT_NEAR(feet(), 1.13F + mount()->lift(pose->scale.y), 0.01F);
  Game::Commander::end_control(&world, hero->get_id());
  EXPECT_NEAR(feet(), 1.13F, 0.01F);
}

TEST_F(CommanderRidingTest, StandingStillHeStepsDownBesideIt) {
  auto const horse = horse_at(0.0F, 0.0F);
  pose->position = {-0.9F, 0.0F, 0.0F};
  get_on(horse);
  press_ride();
  ASSERT_NE(on(), nullptr);
  EXPECT_EQ(on()->stage, Ride::Stage::GettingOff);
  for (int i = 0; i < 90; ++i) {
    float const last = feet();
    frames(0);
    EXPECT_LT(std::abs(feet() - last), 0.10F);
  }
  EXPECT_EQ(on(), nullptr);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
  EXPECT_LT(place().x(), -0.35F) << "on its left, as men do";
  EXPECT_FLOAT_EQ(world.try_get<SaddleHorseComponent>(horse)->pace, 0.0F);
}

TEST_F(CommanderRidingTest, AtAGallopHeLeapsOffAndTheHorseRunsOut) {
  auto const horse = horse_at(0.0F, -40.0F);
  pose->position = {-0.9F, 0.0F, -40.0F};
  get_on(horse);
  frames(Frame::Forward | Frame::Run, 110);
  float const left_at = world.try_get<TransformComponent>(horse)->position.z;
  press_ride();
  EXPECT_EQ(on(), nullptr);
  EXPECT_TRUE(fighter->jump_active);
  frames(0, 240);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
  auto const& ran_to = world.try_get<TransformComponent>(horse)->position;
  EXPECT_GT(ran_to.z, left_at + 5.0F) << "it does not stop dead under an empty saddle";
  EXPECT_FLOAT_EQ(world.try_get<SaddleHorseComponent>(horse)->pace, 0.0F);
  EXPECT_NEAR(ran_to.y, 0.0F, 0.01F);
  EXPECT_GT(std::abs(place().x() - ran_to.x), 0.5F);
}

TEST_F(CommanderRidingTest, AHorseFindsItsOwnWayRoundAHouse) {
  auto const house = houses_across(1).front();
  ride_up_to(house);
  gallop_on_without_touching({house});
  EXPECT_GT(place().z(), house.center_z + house.half_z);
}

TEST_F(CommanderRidingTest, AWallStopsItAndItFindsItsWayBackOut) {
  auto const row = houses_across(9);
  auto const& middle = row[row.size() / 2U];
  float const face = middle.center_z - middle.half_z;
  ride_up_to(middle);
  gallop_on_without_touching(row);
  EXPECT_LT(place().z(), face);
  frames(Frame::Backward, 180);
  EXPECT_FALSE(noses_into(row));
  EXPECT_LT(place().z(), face - 3.0F);
}

TEST_F(CommanderRidingTest, WhoeverStopsLeadingHimFindsHimOnTheGround) {
  auto const horse = horse_at(0.0F, 0.0F);
  pose->position = {-0.9F, 0.0F, 0.0F};
  get_on(horse);
  EXPECT_FALSE(Game::Commander::stands_on_the_ground(world, hero->get_id()));
  Game::Commander::end_control(&world, hero->get_id());
  EXPECT_EQ(on(), nullptr);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
  EXPECT_EQ(rider_of(world.registry(), horse), 0U);
  EXPECT_TRUE(Game::Commander::stands_on_the_ground(world, hero->get_id()));
}

TEST_F(CommanderRidingTest, AHorseThatGoesDownThrowsHim) {
  auto const horse = horse_at(0.0F, -10.0F);
  pose->position = {-0.9F, 0.0F, -10.0F};
  get_on(horse);
  frames(Frame::Forward | Frame::Run, 60);
  world.try_get<SaddleHorseComponent>(horse)->health = 0;
  frames(Frame::Forward);
  EXPECT_EQ(on(), nullptr);
  EXPECT_TRUE(fighter->jump_active);
  frames(0, 150);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
  EXPECT_FALSE(mount_at(world.registry(), horse).has_value());
}

TEST_F(CommanderRidingTest, HeClimbsIntoTheHowdahOfAnElephantOfHisOwn) {
  auto const elephant = elephant_at(0.0F, 0.0F);
  pose->position = {-1.3F, 0.0F, 0.0F};
  get_on(elephant, 400);
  EXPECT_NEAR(feet(), mount()->lift(pose->scale.y), 0.02F);
  EXPECT_GT(feet(), 3.0F);

  auto* orders = world.try_get<MovementComponent>(elephant);
  float const from = place().z();
  frames(Frame::Forward, 180);
  auto const& build = mount_build(MountKind::Elephant);
  EXPECT_NEAR(pace(), build.pace, 0.1F);
  EXPECT_GT(place().z(), from + 3.0F);
  EXPECT_FALSE(orders->get_has_target()) << "it heeds nobody but him";

  frames(Frame::JumpPressed);
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_EQ(refused(), "commander.jump");

  frames(0, 90);
  press_ride();
  EXPECT_EQ(on(), nullptr);
  frames(0, 150);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
  EXPECT_EQ(world.try_get<UnitComponent>(elephant)->owner_id, 1);
}

TEST_F(CommanderRidingTest, StationaryTroopsUseTheCurrentFloorAboveCachedTerrain) {
  Game::Map::MapDefinition map;
  map.grid.width = map.grid.height = 32;
  map.grid.tile_size = 1.0F;
  map.biome.ground_irregularity_enabled = false;
  map.biome.height_noise_amplitude = 0.0F;
  session.terrain().initialize(map);
  auto* soldier = troop(Game::Units::SpawnType::Swordsman, 1, 0.62F, {});
  auto& at = *soldier->get_component<TransformComponent>();
  Game::Systems::TerrainAlignmentSystem alignment;
  SystemContext context(world, k_dt);
  alignment.run(context);
  float const ground = at.position.y;
  Game::Systems::BuildingFootprint floor(0.0F, 0.0F, 2.0F, 2.0F, 1, 900U);
  floor.roof.eave = 0.2F;
  buildings.register_footprint(floor);
  for (int tick = 0; tick < 3; ++tick) {
    alignment.run(context);
    EXPECT_NEAR(at.position.y, ground + 0.2F, 1.0e-5F);
    EXPECT_NEAR(at.building_elevation, 0.2F, 1.0e-5F);
    EXPECT_FLOAT_EQ(pose->building_elevation, 0.0F);
  }
  buildings.unregister_building(900U);
  alignment.run(context);
  EXPECT_FLOAT_EQ(at.position.y, ground);
  EXPECT_FLOAT_EQ(at.building_elevation, 0.0F);
}

TEST_F(CommanderRidingTest, TerrainAlignmentPreservesARiddenElephantsFloor) {
  Game::Map::MapDefinition map;
  map.grid.width = map.grid.height = 32;
  map.grid.tile_size = 1.0F;
  map.biome.ground_irregularity_enabled = false;
  map.biome.height_noise_amplitude = 0.0F;
  session.terrain().initialize(map);
  auto const id = elephant_at(0.0F, 0.0F);
  Game::Systems::TerrainAlignmentSystem alignment;
  SystemContext context(world, k_dt);
  alignment.run(context);
  auto& y = world.try_get<TransformComponent>(id)->position.y;
  float const ground = y;
  auto* ride = world.emplace<Ride>(hero->get_id());
  ride->mount = id;
  ride->stage = Ride::Stage::Riding;
  y = ground + 1.25F;
  alignment.run(context);
  EXPECT_FLOAT_EQ(y, ground + 1.25F);
  world.remove<Ride>(hero->get_id());
  alignment.run(context);
  EXPECT_FLOAT_EQ(y, ground);
}

TEST_F(CommanderRidingTest, NobodyLetsHimUpOnAnElephantOfTheEnemy) {
  elephant_at(0.0F, 0.0F, 2);
  pose->position = {-1.3F, 0.0F, 0.0F};
  press_ride();
  EXPECT_EQ(on(), nullptr);
}

TEST_F(CommanderRidingTest, AtAGallopItGoesOverAManInItsWay) {
  auto const horse = horse_at(0.0F, -20.0F);
  pose->position = {-0.9F, 0.0F, -20.0F};
  auto* archer = troop(Game::Units::SpawnType::Archer, 2, 0.5F, {0.0F, 0.0F, -6.0F});
  get_on(horse);
  int const before = archer->get_component<UnitComponent>()->health;
  frames(Frame::Forward | Frame::Run, 240);
  EXPECT_LT(archer->get_component<UnitComponent>()->health, before);
  EXPECT_TRUE(mount().has_value());
  EXPECT_GT(place().z(), -4.0F) << "he did not stop it";
}

TEST_F(CommanderRidingTest, AStablePutsThreeHorsesInItsYardWithTheirNosesToTheStreet) {
  TransformComponent yard;
  yard.position = {7.0F, 0.0F, -3.0F};
  yard.rotation.y = 90.0F;
  yard.scale = {1.95F, 2.0F, 1.95F};
  Game::Units::put_out_horses(world, yard, Game::Systems::NationID::Carthage);
  auto const horses = world.registry().entities_with<SaddleHorseComponent>();
  ASSERT_EQ(horses.size(), Game::Visuals::Town::StableLot::k_stands.size());
  auto const lot = Game::Systems::box_facing(
      {yard.position.x, yard.position.z}, yard.rotation.y, 2.74F, 2.74F);
  for (auto const id : horses) {
    auto const horse = *mount_at(world.registry(), id);
    EXPECT_EQ(world.try_get<SaddleHorseComponent>(id)->nation,
              Game::Systems::NationID::Carthage);
    for (float const end : {-1.0F, 1.0F}) {
      auto const tip = horse.stands + (horse.ahead() * (end * horse.half_length()));
      EXPECT_LE(lot.distance_to({tip.x(), tip.z()}), 0.0F);
    }
    EXPECT_LT(std::abs(Game::Systems::signed_yaw_delta(yard.rotation.y, horse.yaw)),
              20.0F);
  }
}

} // namespace
