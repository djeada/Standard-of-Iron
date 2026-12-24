#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "game/command/command_handlers.h"
#include "game/commander/commander_runtime.h"
#include "game/core/commander_climb.h"
#include "game/core/commander_flight.h"
#include "game/core/component.h"
#include "game/core/wall_walk_geometry.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "tests/support/houses.h"

namespace {
using namespace Engine::Core;
using Frame = Game::Command::CommanderInputFrame;
using Game::Systems::BuildingCollisionRegistry;
using Game::Systems::NavGrid;
using Game::Systems::walls_of;
using TestSupport::raise_gabled_house;
namespace Ground = Game::Systems::LedGround;
constexpr float k_dt = 1.0F / 60.0F;

class CommanderTraversalTest : public ::testing::Test {
protected:
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope{session};
  World& world = session.world();
  BuildingCollisionRegistry& buildings = BuildingCollisionRegistry::instance();
  Game::Commander::CommanderRuntime runtime;
  Entity* hero = nullptr;
  TransformComponent* pose = nullptr;
  CommanderComponent* fighter = nullptr;
  StaminaComponent* stamina = nullptr;

  void SetUp() override {
    buildings.clear();
    NavGrid::initialize(96, 96);
    hero = world.create_entity();
    pose = hero->add_component<TransformComponent>();
    // The size he is drawn at in the game: it sets how far he reaches.
    pose->scale = {0.62F, 0.62F, 0.62F};
    auto* unit = hero->add_component<UnitComponent>();
    unit->health = unit->max_health = 200;
    unit->speed = 2.15F;
    unit->owner_id = 1;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    hero->add_component<MovementComponent>();
    fighter = hero->add_component<CommanderComponent>();
    fighter->fpv_controlled = true;
    stamina = hero->add_component<StaminaComponent>();
    runtime.set_trace_enabled(true);
  }

  void TearDown() override {
    buildings.clear();
    session.terrain().clear();
  }

  void frames(std::uint32_t buttons, int count = 1, float dt = k_dt) {
    for (int i = 0; i < count; ++i) {
      Frame frame;
      frame.commander = hero->get_id();
      frame.buttons = buttons;
      ASSERT_TRUE(runtime.advance(world, frame.commander, 1, frame, dt));
    }
  }

  auto feet() const -> float { return Game::Commander::feet_height(fighter, *pose); }

  auto climbing() const -> bool {
    return hero->has_component<CommanderClimbComponent>();
  }

  auto moment() const -> ClimbMoment {
    auto const* climb = hero->get_component<CommanderClimbComponent>();
    return climb != nullptr ? climb_moment(*climb, pose->scale.y) : ClimbMoment{};
  }

  // The first building stands in front of him, the other at his back.
  void alley(float width) {
    auto const ahead = raise_gabled_house(900, 0.0F);
    float const face = ahead.center_z - ahead.half_z;
    raise_gabled_house(901, face - width - ahead.half_z);
    pose->position.z = face - 0.6F;
    NavGrid::get_pathfinder()->update_navigation_grid();
  }

  void approach_home() {
    auto const house = raise_gabled_house(900, 0.0F);
    pose->position.z = house.center_z - house.half_z - 0.32F;
    NavGrid::get_pathfinder()->update_navigation_grid();
  }

  void obstacles(const std::vector<Game::Map::WorldProp>& props) {
    Game::Map::MapDefinition map;
    map.coordSystem = Game::Map::CoordSystem::World;
    map.grid.width = map.grid.height = 96;
    map.grid.tile_size = 1.0F;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.biome.procedural_trees_enabled = false;
    map.world_props = props;
    session.terrain().initialize(map);
    NavGrid::initialize(96, 96);
    NavGrid::get_pathfinder()->update_navigation_grid();
  }

  void forest() {
    obstacles(
        {{.type = Game::Map::WorldProp::Type::DeadTree},
         {.type = Game::Map::WorldProp::Type::PineTree, .x = 5.0F},
         {.type = Game::Map::WorldProp::Type::Boulder, .x = -5.0F, .scale = 1.8F}});
  }

  auto wall() -> Entity* {
    auto* segment = world.create_entity();
    segment->add_component<TransformComponent>();
    auto* unit = segment->add_component<UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::WallSegment;
    unit->health = 400;
    unit->owner_id = 2;
    segment->add_component<WallSegmentComponent>()->inner_z = 1;
    buildings.register_building(segment->get_id(), "wall_segment", 0.0F, 0.0F, 2);
    pose->position.z = -1.2F;
    return segment;
  }
};

TEST_F(CommanderTraversalTest, AClimbTakesNoBreathAndLeavesTheFeetOnTheRoof) {
  approach_home();
  float const before = stamina->stamina;
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  auto const hold = *hero->get_component<CommanderClimbComponent>();
  EXPECT_GT(hold.to.y(), k_commander_jump_height);
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 1U);
  for (int i = 0; i < 120; ++i) {
    float const last_y = feet();
    float const last_z = pose->position.z;
    frames(0);
    EXPECT_LT(std::abs(feet() - last_y), 0.12F);
    EXPECT_LT(std::abs(pose->position.z - last_z), 0.11F);
  }
  EXPECT_FALSE(climbing());
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_NEAR(feet(), hold.to.y(), 0.02F);
  EXPECT_NEAR(pose->position.z, hold.to.z(), 0.01F);
  EXPECT_FLOAT_EQ(stamina->stamina, before);
  frames(Frame::Forward, 18);
  EXPECT_GT(pose->position.z, hold.to.z() + 0.4F);
  EXPECT_GT(feet(), 1.0F);
  frames(Frame::Forward, 240);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
  EXPECT_FALSE(fighter->jump_active);
}

TEST_F(CommanderTraversalTest, ARunningLeapCarriesTheCommanderBetweenRoofs) {
  approach_home();
  auto const house = walls_of(*buildings.find_building(900));
  float const lip = house.center_z + house.half_z;
  raise_gabled_house(901, house.half_z * 2.0F + 2.0F);
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  frames(0, 130);
  for (int i = 0; i < 90 && pose->position.z < lip - 0.35F; ++i) {
    frames(Frame::Forward | Frame::Run);
  }
  ASSERT_GT(feet(), 1.0F);
  ASSERT_TRUE(runtime.locomotion().move_running());
  float const launch = feet();
  frames(Frame::Forward | Frame::Run | Frame::JumpPressed);
  ASSERT_TRUE(fighter->jump_active);
  float apex = launch;
  for (int i = 0; i < 110 && fighter->jump_active; ++i) {
    frames(Frame::Forward | Frame::Run);
    apex = std::max(apex, feet());
  }
  EXPECT_GT(apex, launch + k_commander_jump_height);
  EXPECT_GT(pose->position.z, lip + 2.0F);
  EXPECT_GT(feet(), 1.0F);
  EXPECT_FALSE(fighter->jump_active);
}

TEST_F(CommanderTraversalTest, DodgeReleasesTheFaceAndPreventsAnImmediateRecatch) {
  approach_home();
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  frames(Frame::Forward, 22);
  float const height = feet();
  EXPECT_GT(height, 0.25F);
  frames(Frame::DodgePressed);
  EXPECT_FALSE(climbing());
  EXPECT_FALSE(fighter->dodge_active);
  EXPECT_TRUE(fighter->jump_active);
  EXPECT_NEAR(feet(), height, 0.01F);
  frames(Frame::Forward, 70);
  EXPECT_FALSE(climbing());
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
}

TEST_F(CommanderTraversalTest, AnAirborneCommanderCanCatchAReachableLip) {
  approach_home();
  pose->position.z -= 1.0F;
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_FALSE(climbing());
  ASSERT_TRUE(fighter->jump_active);
  for (int i = 0; i < 35 && !climbing(); ++i) {
    frames(Frame::Forward);
  }
  ASSERT_TRUE(climbing());
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 1U);
  EXPECT_FLOAT_EQ(fighter->fpv_motion_vz, 0.0F);
  frames(0, 100);
  EXPECT_GT(feet(), 1.0F);
}

TEST_F(CommanderTraversalTest, GuardAndRtsControlCannotStartAClimbButATiredManCan) {
  approach_home();
  float const front = pose->position.z;
  frames(Frame::GuardHeld | Frame::Forward | Frame::JumpPressed);
  EXPECT_FALSE(climbing());
  EXPECT_FALSE(fighter->jump_active);
  fighter->fpv_controlled = false;
  frames(Frame::Forward | Frame::JumpPressed);
  EXPECT_FALSE(climbing());
  frames(0, 90);
  pose->position.z = front;
  fighter->fpv_controlled = true;
  stamina->stamina = 0.0F;
  frames(Frame::Forward | Frame::JumpPressed);
  EXPECT_TRUE(climbing());
}

TEST_F(CommanderTraversalTest, RemovingTheRoofMidClimbStartsAFall) {
  approach_home();
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  frames(0, 25);
  buildings.unregister_building(900);
  frames(0);
  EXPECT_FALSE(climbing());
  EXPECT_TRUE(fighter->jump_active);
  frames(0, 90);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
}

TEST_F(CommanderTraversalTest, VaultsAFallenTrunkButCannotClimbThroughALiveTree) {
  forest();
  pose->position.z = -0.75F;
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  auto const vault = *hero->get_component<CommanderClimbComponent>();
  EXPECT_GT(vault.lip.y(), Ground::k_step_height);
  EXPECT_GT(vault.to.z(), 0.0F);
  frames(0, 90);
  EXPECT_GT(pose->position.z, 0.0F);
  EXPECT_NEAR(
      feet(), Ground::surface_height(pose->position.x, pose->position.z), 0.05F);
  pose->position.x = 5.0F;
  pose->position.z = -0.80F;
  frames(Frame::Forward | Frame::JumpPressed);
  EXPECT_FALSE(climbing());
  frames(Frame::Forward, 30);
  EXPECT_FALSE(climbing());
  EXPECT_LT(pose->position.z, 0.0F);
}

TEST_F(CommanderTraversalTest, AHighBoulderProvidesASolidLandingAboveTheForestFloor) {
  forest();
  pose->position.x = -5.0F;
  pose->position.z = -1.55F;
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  frames(0, 140);
  EXPECT_GT(feet(), 0.65F);
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_FALSE(climbing());
}

TEST_F(CommanderTraversalTest, AHitBreaksTheGripAndAPressedAttackCannotLaunchADive) {
  approach_home();
  frames(Frame::Forward | Frame::JumpPressed);
  frames(Frame::PrimaryPressed | Frame::PrimaryHeld, 14);
  ASSERT_TRUE(climbing());
  EXPECT_FALSE(fighter->dive_attack_active);
  hero->add_component<StaggerComponent>()->remaining = 0.3F;
  frames(0);
  EXPECT_FALSE(climbing());
  EXPECT_TRUE(fighter->jump_active);
  frames(0, 80);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
}

TEST_F(CommanderTraversalTest, TwoFrameRatesFinishTheSameClimbOnTheSameSurface) {
  approach_home();
  auto const start = pose->position.z;
  frames(Frame::Forward | Frame::JumpPressed, 1, 1.0F / 30.0F);
  ASSERT_TRUE(climbing());
  frames(0, 60, 1.0F / 30.0F);
  float const landed = pose->position.z;
  float const high = feet();
  pose->position.z = start;
  fighter->jump_height_offset = 0.0F;
  runtime.reset();
  frames(Frame::Forward | Frame::JumpPressed, 1, 1.0F / 120.0F);
  ASSERT_TRUE(climbing());
  frames(0, 240, 1.0F / 120.0F);
  EXPECT_FALSE(climbing());
  EXPECT_NEAR(feet(), high, 0.001F);
  EXPECT_NEAR(pose->position.z, landed, 0.001F);
}

TEST_F(CommanderTraversalTest, LosingTheWallUnderAnIdleCommanderStartsAFall) {
  auto* segment = wall();
  frames(Frame::Forward | Frame::JumpPressed);
  frames(0, 160);
  ASSERT_TRUE(hero->has_component<WallWalkerComponent>());
  Game::Command::handlers::apply_commander_ability(
      world,
      {.commander = hero->get_id(),
       .ability = Game::Command::CommanderAbility::FlagRally,
       .target = QVector3D(7.0F, 0.0F, 0.0F)});
  ASSERT_TRUE(fighter->fpv_controlled);
  EXPECT_FALSE(fighter->flag_rally_in_progress);
  segment->get_component<UnitComponent>()->health = 0;
  buildings.unregister_building(segment->get_id());
  float const height = feet();
  frames(0);
  EXPECT_FALSE(hero->has_component<WallWalkerComponent>());
  EXPECT_TRUE(fighter->jump_active);
  EXPECT_NEAR(feet(), height, 0.02F);
  frames(0, 90);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
  EXPECT_FALSE(fighter->jump_active);
}

TEST_F(CommanderTraversalTest, CrossingAParapetTransfersToTheExistingWallDeck) {
  auto const id = wall()->get_id();
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  ASSERT_EQ(hero->get_component<CommanderClimbComponent>()->wall_id, id);
  frames(0, 160);
  auto const* walker = hero->get_component<WallWalkerComponent>();
  ASSERT_NE(walker, nullptr);
  EXPECT_TRUE(walker->player_driven);
  EXPECT_EQ(walker->wall_id, id);
  EXPECT_FLOAT_EQ(walker->elevation, Game::Systems::WallWalk::k_deck_height);
  EXPECT_FLOAT_EQ(fighter->jump_height_offset, 0.0F);
  frames(Frame::Forward | Frame::JumpPressed);
  frames(Frame::Forward, 120);
  EXPECT_FALSE(hero->has_component<WallWalkerComponent>());
  EXPECT_GT(pose->position.z, 2.0F);
  EXPECT_NEAR(feet(), 0.0F, 0.02F);
}

// The same held key that brought him up takes him on. Walking keeps to the boards.
TEST_F(CommanderTraversalTest, AHeldJumpLeapsOffTheEdgeOfAWallWalk) {
  wall();
  frames(Frame::Forward | Frame::JumpPressed);
  frames(0, 160);
  ASSERT_TRUE(hero->has_component<WallWalkerComponent>());
  frames(Frame::Forward, 90);
  EXPECT_TRUE(hero->has_component<WallWalkerComponent>());
  frames(Frame::Forward | Frame::JumpHeld, 120);
  EXPECT_FALSE(hero->has_component<WallWalkerComponent>());
  EXPECT_NEAR(feet(), 0.0F, 0.02F);
}

TEST_F(CommanderTraversalTest, ALeapRisesPastALedgeAndStepsUpWhenItComesDownOnOne) {
  Game::Commander::CommanderHandles const body{
      *hero, *pose, *hero->get_component<UnitComponent>(), fighter, nullptr};
  Game::Commander::FeetTickInput const tick{
      .feet_before = 1.0F, .support = 1.4F, .travelled = 0.05F, .dt = k_dt};

  Game::Commander::begin_flight(*fighter);
  Game::Commander::CommanderLocomotion::settle_feet(body, tick);
  EXPECT_TRUE(fighter->jump_active) << "the ledge cut a rising leap short";
  EXPECT_GT(fighter->jump_height_offset, 1.0F);

  Game::Commander::begin_flight(*fighter, -1.0F);
  Game::Commander::CommanderLocomotion::settle_feet(body, tick);
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_GE(fighter->jump_height_offset, 1.0F);
  EXPECT_LT(fighter->jump_height_offset, 1.1F) << "his feet snapped onto the ledge";
}

TEST_F(CommanderTraversalTest, TakingTheWallStairFromItsSideIsASmoothStepUp) {
  auto* segment = wall();
  segment->get_component<UnitComponent>()->owner_id = 1;
  segment->get_component<WallSegmentComponent>()->has_stair = true;
  pose->position.z = Game::Systems::WallWalk::k_deck_outer_edge +
                     Game::Systems::WallWalk::k_stair_run - 0.35F;
  pose->position.x = 1.2F;
  auto const height = [&] {
    auto const* walker = hero->get_component<WallWalkerComponent>();
    return fighter->jump_height_offset + (walker != nullptr ? walker->elevation : 0.0F);
  };
  float last = height();
  bool boarded = false;
  for (int i = 0; i < 60; ++i) {
    frames(Frame::Right);
    // No more than the lip he walks over without noticing.
    EXPECT_LT(std::abs(height() - last), 0.12F) << "frame " << i;
    last = height();
    boarded = boarded || hero->has_component<WallWalkerComponent>();
  }
  EXPECT_TRUE(boarded);
}

TEST_F(CommanderTraversalTest, HoldingJumpOnAPlainDoesNotKeepHopping) {
  frames(Frame::Forward | Frame::JumpPressed | Frame::JumpHeld);
  ASSERT_TRUE(fighter->jump_active);
  float const remaining = stamina->stamina;
  frames(Frame::JumpHeld | Frame::Forward, 160);
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_FALSE(climbing());
  EXPECT_FLOAT_EQ(remaining, stamina->stamina);
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 1U);
  EXPECT_EQ(runtime.input_edges().jump_refused_sequence, 0U);
}

TEST_F(CommanderTraversalTest, AHeldJumpClearsAGapWithoutAnotherPress) {
  approach_home();
  float const half = walls_of(*buildings.find_building(900)).half_z;
  auto const far_house = raise_gabled_house(901, 2.0F * half + 1.35F);
  float const far_lip = far_house.center_z - far_house.half_z;
  auto const forward = Frame::JumpHeld | Frame::Forward;
  frames(forward | Frame::JumpPressed);
  for (int i = 0; i < 160 && climbing(); ++i) {
    frames(forward);
  }
  ASSERT_FALSE(fighter->jump_active);
  auto const remaining = stamina->stamina;
  for (int i = 0; i < 140 && !fighter->jump_active; ++i) {
    frames(forward);
  }
  ASSERT_TRUE(fighter->jump_active);
  ASSERT_GT(fighter->airborne_velocity, 0.0F);
  for (int i = 0; i < 90 && fighter->jump_active; ++i) {
    frames(forward);
  }
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_GT(pose->position.z, far_lip);
  EXPECT_GT(feet(), 1.0F);
  EXPECT_FLOAT_EQ(stamina->stamina,
                  remaining - CombatStateComponent::k_stamina_cost_jump);
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 1U);
}

// Where the hint says "Jump" one tap is enough, without a run-up or a key held down.
TEST_F(CommanderTraversalTest, ATapCarriesHimAcrossTheGapHeStandsBefore) {
  approach_home();
  float const half = walls_of(*buildings.find_building(900)).half_z;
  auto const far_house = raise_gabled_house(901, 2.0F * half + 1.35F);
  float const far_lip = far_house.center_z - far_house.half_z;
  frames(Frame::Forward | Frame::JumpPressed);
  for (int i = 0; i < 160 && climbing(); ++i) {
    frames(0);
  }
  for (int i = 0; i < 240 && !fighter->jump_offered; ++i) {
    frames(Frame::Forward);
  }
  frames(0, 30);
  ASSERT_TRUE(fighter->jump_offered);
  ASSERT_FALSE(fighter->jump_active);
  ASSERT_LT(pose->position.z, far_lip);
  frames(Frame::JumpPressed);
  EXPECT_TRUE(fighter->jump_active);
  frames(0, 110);
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_GT(pose->position.z, far_lip);
  EXPECT_GT(feet(), 1.0F);
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 2U);
}

TEST_F(CommanderTraversalTest, NoAutomaticLaunchWhenTheFarRoofIsOutOfRange) {
  approach_home();
  raise_gabled_house(901, 18.0F);
  frames(Frame::Forward | Frame::JumpPressed | Frame::JumpHeld);
  frames(Frame::JumpHeld, 120);
  auto const remaining = stamina->stamina;
  for (int i = 0; i < 150 && !fighter->jump_active; ++i) {
    frames(Frame::Forward | Frame::JumpHeld);
  }
  ASSERT_TRUE(fighter->jump_active);
  EXPECT_LT(fighter->airborne_velocity, 0.0F);
  EXPECT_FLOAT_EQ(remaining, stamina->stamina);
}

TEST_F(CommanderTraversalTest, LateTakeoffAfterWalkingOffARoofWorksOnce) {
  approach_home();
  frames(Frame::Forward | Frame::JumpPressed);
  frames(0, 130);
  for (int i = 0; i < 140 && !fighter->jump_active; ++i) {
    frames(Frame::Forward);
  }
  ASSERT_TRUE(fighter->jump_active);
  frames(Frame::Forward, 3);
  ASSERT_LT(fighter->airborne_velocity, 0.0F);
  auto const saved = runtime.capture_checkpoint();
  runtime.reset();
  ASSERT_TRUE(runtime.restore_checkpoint(saved));
  auto const remaining = stamina->stamina;
  frames(Frame::Forward | Frame::JumpPressed);
  EXPECT_GT(fighter->airborne_velocity, 0.0F);
  frames(Frame::Forward | Frame::JumpPressed);
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 2U);
  EXPECT_EQ(runtime.input_edges().jump_refused_sequence, 1U);
  EXPECT_FLOAT_EQ(stamina->stamina,
                  remaining - CombatStateComponent::k_stamina_cost_jump);
}

TEST_F(CommanderTraversalTest, SteeringAwaySpringsFromTheWallWithoutTeleporting) {
  approach_home();
  frames(Frame::Forward | Frame::JumpPressed);
  frames(Frame::Forward, 19);
  ASSERT_TRUE(climbing());
  ASSERT_TRUE(fighter->jump_offered);

  auto const z = pose->position.z;
  auto const height = feet();
  auto const remaining = stamina->stamina;
  frames(Frame::Backward | Frame::JumpPressed);
  ASSERT_FALSE(climbing());
  EXPECT_TRUE(fighter->jump_active);
  EXPECT_NEAR(feet(), height, 0.06F);
  EXPECT_FLOAT_EQ(stamina->stamina, remaining);
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 2U);
  frames(0, 10);
  EXPECT_GT(feet(), height);
  EXPECT_LT(pose->position.z, z - 0.45F);
  frames(0, 120);
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_NEAR(feet(), 0.0F, 0.01F);
}

TEST_F(CommanderTraversalTest, LetGoOverridesAHeldJumpUntilReleased) {
  approach_home();
  auto const reach = Frame::Forward | Frame::JumpHeld;
  frames(reach | Frame::JumpPressed);
  frames(reach, 18);
  ASSERT_TRUE(climbing());
  frames(reach | Frame::DodgePressed);
  ASSERT_FALSE(climbing());
  float const remaining = stamina->stamina;
  frames(reach, 90);
  EXPECT_FALSE(climbing());
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_FLOAT_EQ(remaining, stamina->stamina);
  frames(0);
  frames(reach | Frame::JumpPressed);
  EXPECT_TRUE(climbing());
}

TEST_F(CommanderTraversalTest, AJumpQueuedDuringThePullUpFiresOnceOnLanding) {
  approach_home();
  frames(Frame::Forward | Frame::JumpPressed);
  for (int i = 0; i < 120 && climbing(); ++i) {
    if (moment().move == Animation::TraversalMove::Mantle && moment().phase > 0.5F) {
      break;
    }
    frames(0);
  }
  ASSERT_TRUE(climbing());
  frames(Frame::JumpPressed);
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 1U);
  frames(0, 20);
  EXPECT_FALSE(climbing());
  EXPECT_TRUE(fighter->jump_active);
  EXPECT_GT(fighter->airborne_velocity, 0.0F);
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 2U);
  EXPECT_EQ(runtime.input_edges().jump_refused_sequence, 0U);
}

TEST_F(CommanderTraversalTest, ARunningVaultKeepsItsSpeedPastAFallenTree) {
  forest();
  pose->position.z = -3.2F;
  frames(Frame::Run | Frame::Forward, 19);
  ASSERT_TRUE(runtime.locomotion().move_running());
  auto const before = runtime.locomotion().planar_speed();
  for (int i = 0; i < 20 && !climbing(); ++i) {
    frames(Frame::Forward | Frame::Run | Frame::JumpHeld);
  }
  ASSERT_TRUE(climbing());
  EXPECT_TRUE(hero->get_component<CommanderClimbComponent>()->is_vault());
  for (int i = 0; i < 90 && climbing(); ++i) {
    frames(Frame::Forward | Frame::Run | Frame::JumpHeld);
  }
  ASSERT_FALSE(climbing());
  EXPECT_GT(pose->position.z, 0.0F);
  frames(Frame::Forward | Frame::Run);
  EXPECT_GT(runtime.locomotion().planar_speed(), 0.90F * before);
}

TEST_F(CommanderTraversalTest, ALongFallDoesNotGrantAnotherTakeoff) {
  approach_home();
  frames(Frame::Forward | Frame::JumpPressed);
  frames(0, 130);
  for (int i = 0; i < 140 && !fighter->jump_active; ++i) {
    frames(Frame::Forward);
  }
  ASSERT_TRUE(fighter->jump_active);
  frames(Frame::Forward, 10);
  auto const remaining = stamina->stamina;
  frames(Frame::Forward | Frame::JumpPressed);
  EXPECT_EQ(runtime.input_edges().jump_refused_sequence, 1U);
  EXPECT_LT(fighter->airborne_velocity, 0.0F);
  EXPECT_FLOAT_EQ(stamina->stamina, remaining);
}

TEST_F(CommanderTraversalTest, ATallTerraceIsClimbedFromAStandingStart) {
  BuildingComponent lot;
  lot.visual_style = "tenement";
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  NavGrid::initialize(96, 320);
  buildings.register_building(901, "home", 5.10F, 136.84F, 1, 0.0F, &lot);
  NavGrid::get_pathfinder()->update_navigation_grid();
  auto const* house = buildings.find_building(901);
  ASSERT_NE(house, nullptr);
  // Well over his head: the hands take him up, not the jump.
  ASSERT_GT(house->roof.eave, 4.0F);
  ASSERT_LT(house->roof.eave, CommanderClimbComponent::k_max_climb);
  auto const walls = walls_of(*house);
  pose->position = {walls.center_x, 0.0F, walls.center_z - walls.half_z - 0.6F};
  frames(Frame::Forward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  frames(0, 260);
  EXPECT_NEAR(feet(), house->roof.eave, 0.01F);
  EXPECT_FALSE(fighter->jump_active);
}

TEST_F(CommanderTraversalTest, ACoveredCartProvidesFootingAfterAClimb) {
  obstacles({{.type = Game::Map::WorldProp::Type::SupplyCart}});
  pose->position.z = 1.15F;
  frames(Frame::Backward | Frame::JumpPressed);
  ASSERT_TRUE(climbing());
  frames(0, 100);
  EXPECT_FALSE(fighter->jump_active);
  EXPECT_GT(fighter->jump_height_offset, 1.60F);
  frames(Frame::Backward | Frame::JumpPressed);
  EXPECT_TRUE(fighter->jump_active);
  EXPECT_GT(fighter->airborne_velocity, 0.0F);
}

TEST_F(CommanderTraversalTest, OneHeldJumpClimbsThreeSuccessiveCarthageTerraces) {
  // Keep the placements of great_l0_32 through great_l0_34 from map_carthage.
  // Their world coordinates select the two-, three- and four-storey variants.
  NavGrid::initialize(96, 320);
  BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  lot.visual_style = "tenement";
  buildings.register_building(900, "home", 0.82F, 136.45F, 1, 174.8F, &lot);
  buildings.register_building(901, "home", 5.10F, 136.84F, 1, 174.8F, &lot);
  buildings.register_building(902, "home", 10.04F, 136.96F, 1, 180.6F, &lot);
  NavGrid::get_pathfinder()->update_navigation_grid();
  pose->position = {-1.64F, 0.0F, 136.31F};
  Frame frame;
  frame.commander = hero->get_id();
  frame.view_yaw = 86.8F;
  frame.buttons = Frame::Forward | Frame::JumpHeld | Frame::JumpPressed;
  for (auto id : {900U, 901U, 902U}) {
    auto const* house = buildings.find_building(id);
    ASSERT_NE(house, nullptr);
    for (int i = 0; i < 240 && pose->position.x < house->center_x; ++i) {
      ASSERT_TRUE(runtime.advance(world, frame.commander, 1, frame, k_dt));
      frame.set(Frame::JumpPressed, false);
    }
    ASSERT_GE(pose->position.x, house->center_x) << id;
    EXPECT_GE(feet(), house->roof.eave - 0.02F);
  }
  EXPECT_GT(feet(), 4.0F);
}

// He is seen where the simulation has him, in the move it has him in.
TEST_F(CommanderTraversalTest, NoMoveUpAWallEverShowsHisLegsWalking) {
  approach_home();
  pose->position.z -= 2.5F;
  auto const run = Frame::Forward | Frame::Run;
  frames(run, 20);
  frames(run | Frame::JumpPressed | Frame::JumpHeld);
  bool climbed = false;
  for (int i = 0; i < 160; ++i) {
    frames(run | Frame::JumpHeld);
    if (!climbing()) {
      continue;
    }
    climbed = true;
    auto const* shown = publish_creature_presentation(hero, &world);
    ASSERT_NE(shown, nullptr);
    EXPECT_EQ(shown->traversal, moment().move) << "frame " << i;
    EXPECT_NE(shown->traversal, Animation::TraversalMove::None);
    EXPECT_FLOAT_EQ(shown->traversal_phase, moment().phase);
    EXPECT_FALSE(shown->is_constructing);
  }
  EXPECT_TRUE(climbed);
}

TEST_F(CommanderTraversalTest, TapsOfTheJumpKeyZigzagUpBetweenTwoWalls) {
  for (std::uint32_t const held : {std::uint32_t{0},
                                   std::uint32_t{Frame::Forward},
                                   std::uint32_t{Frame::Backward}}) {
    SCOPED_TRACE(held);
    buildings.clear();
    runtime.reset();
    fighter->jump_active = false;
    fighter->jump_height_offset = 0.0F;
    pose->position = {0.0F, 0.0F, 0.0F};
    hero->remove_component<CommanderClimbComponent>();
    alley(2.6F);
    float const roof = buildings.find_building(900)->roof.eave;
    float const before = stamina->stamina;
    frames(Frame::Forward | Frame::JumpPressed);
    ASSERT_TRUE(climbing());
    int leaps = 0;
    unsigned side = 0;
    for (int i = 0; i < 400 && (feet() < roof - 0.05F || climbing()); ++i) {
      bool const tap = i % 14 == 13;
      frames(held | (tap ? std::uint32_t{Frame::JumpPressed} : 0U));
      if (climbing()) {
        unsigned const facing =
            hero->get_component<CommanderClimbComponent>()->into.z() > 0.0F ? 1U : 2U;
        leaps += side != 0U && side != facing ? 1 : 0;
        side = facing;
      }
    }
    EXPECT_GE(leaps, 1);
    EXPECT_GE(feet(), roof - 0.05F) << "he never got to the top";
    EXPECT_GE(stamina->stamina, before - CombatStateComponent::k_stamina_cost_jump);
  }
}

// Whatever he steers at and however high he is, the key does something at once
// or as soon as his hands are free.
TEST_F(CommanderTraversalTest, AJumpAnswersAtEveryHeightOfTheWall) {
  for (int const wait : {8, 16, 24, 34, 44, 54, 62}) {
    for (std::uint32_t const held : {std::uint32_t{0},
                                     std::uint32_t{Frame::Forward},
                                     std::uint32_t{Frame::Backward},
                                     std::uint32_t{Frame::Left}}) {
      SCOPED_TRACE(testing::Message()
                   << "after " << wait << " frames, holding " << held);
      buildings.clear();
      runtime.reset();
      hero->remove_component<CommanderClimbComponent>();
      fighter->jump_active = false;
      fighter->jump_height_offset = 0.0F;
      pose->position = {0.0F, 0.0F, 0.0F};
      approach_home();
      frames(Frame::Forward | Frame::JumpPressed);
      ASSERT_TRUE(climbing());
      frames(Frame::Forward, wait);
      auto const answered = runtime.input_edges().jump_consumed_sequence;
      frames(held | Frame::JumpPressed);
      int waited = 0;
      while (runtime.input_edges().jump_consumed_sequence == answered && waited < 60) {
        frames(held);
        ++waited;
      }
      EXPECT_LT(waited, 50) << "the press was lost";
    }
  }
}

// Someone who keeps tapping still ends on the roof: with the edge in his hands he
// lets go of it only to go where he steers.
TEST_F(CommanderTraversalTest, WithTheEdgeInHisHandsHePullsHimselfUp) {
  for (std::uint32_t const held : {std::uint32_t{0},
                                   std::uint32_t{Frame::Forward},
                                   std::uint32_t{Frame::Backward}}) {
    SCOPED_TRACE(held);
    buildings.clear();
    runtime.reset();
    hero->remove_component<CommanderClimbComponent>();
    fighter->jump_active = false;
    fighter->jump_height_offset = 0.0F;
    pose->position = {0.0F, 0.0F, 0.0F};
    alley(2.6F);
    frames(Frame::Forward | Frame::JumpPressed);
    for (int i = 0; i < 120 && moment().move != Animation::TraversalMove::Mantle; ++i) {
      frames(Frame::Forward);
    }
    ASSERT_EQ(moment().move, Animation::TraversalMove::Mantle);
    frames(held | Frame::JumpPressed);
    EXPECT_EQ(moment().move,
              held == Frame::Backward ? Animation::TraversalMove::Leap
                                      : Animation::TraversalMove::Mantle);
  }
}

TEST_F(CommanderTraversalTest, SteeringIntoAWallAJumpKicksHimOnUpIt) {
  approach_home();
  frames(Frame::Forward | Frame::JumpPressed);
  frames(Frame::Forward, 24);
  ASSERT_TRUE(climbing());
  float const height = feet();
  float const z = pose->position.z;
  int plain = 0;
  auto const start = *hero->get_component<CommanderClimbComponent>();
  for (auto climb = start; climb_moment(climb, pose->scale.y).seconds_left > 0.0F;
       climb.elapsed += k_dt) {
    ++plain;
  }
  frames(Frame::Forward | Frame::JumpPressed);
  EXPECT_TRUE(climbing());
  EXPECT_EQ(runtime.input_edges().jump_consumed_sequence, 2U);
  frames(Frame::Forward, 8);
  EXPECT_GT(feet(), height + 0.25F);
  EXPECT_NEAR(pose->position.z, z, 0.30F);
  int kicked = 9;
  while (climbing() && kicked < 200) {
    frames(Frame::Forward);
    ++kicked;
  }
  EXPECT_LE(kicked, plain) << "the kick cost him time";
}

TEST_F(CommanderTraversalTest, AHeldJumpCatchesAWallHoweverFastHeFalls) {
  approach_home();
  float const roof = buildings.find_building(900)->roof.eave;
  float const front = pose->position.z;
  for (float const speed : {2.0F, -1.0F, -4.0F, -7.0F, -10.0F}) {
    for (float const height : {0.6F, 1.2F, 1.9F}) {
      SCOPED_TRACE(testing::Message() << speed << " m/s, " << height << " m up");
      runtime.reset();
      hero->remove_component<CommanderClimbComponent>();
      pose->position.z = front - 0.05F;
      Game::Commander::begin_flight(*fighter, speed);
      fighter->jump_height_offset = fighter->air_clearance = height;
      frames(Frame::Forward | Frame::JumpHeld);
      EXPECT_TRUE(climbing());
      EXPECT_NEAR(feet(), height, 0.20F);
      for (int i = 0; i < 150 && climbing(); ++i) {
        frames(Frame::Forward);
      }
      EXPECT_FALSE(climbing());
      EXPECT_GE(feet(), roof - 0.02F);
    }
  }
}

TEST_F(CommanderTraversalTest, AHardLandingAtARunRollsAndASoftOneDoesNot) {
  Game::Commander::CommanderHandles const body{
      *hero, *pose, *hero->get_component<UnitComponent>(), fighter, nullptr};
  auto const run = Frame::Forward | Frame::Run;
  for (bool const hard : {false, true}) {
    runtime.reset();
    fighter->jump_active = false;
    fighter->jump_height_offset = 0.0F;
    pose->position = {0.0F, 0.0F, -30.0F};
    frames(run, 40);
    Game::Commander::begin_flight(*fighter, 0.0F);
    fighter->jump_height_offset = fighter->air_clearance = hard ? 2.4F : 0.5F;
    float const pace = runtime.locomotion().planar_speed();
    bool rolled = false;
    float slowest = pace;
    for (int i = 0; i < 90; ++i) {
      frames(run);
      rolled |= fighter->tumbling;
      if (!fighter->jump_active) {
        slowest = std::min(slowest, runtime.locomotion().planar_speed());
      }
      EXPECT_FALSE(fighter->dodge_active);
    }
    EXPECT_EQ(rolled, hard);
    EXPECT_GT(slowest, 0.30F * pace) << (hard ? "hard" : "soft");
    EXPECT_FALSE(fighter->tumbling);
  }
  static_cast<void>(body);
}
} // namespace
