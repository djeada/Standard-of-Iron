#include <QVector3D>

#include <cmath>
#include <gtest/gtest.h>

#include "animation/rig/mounted_seat.h"
#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/vessel.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/util/planar_math.h"
#include "render/creature/humanoid/rider_seat.h"
#include "render/entity/rider_seats.h"
#include "render/entity/saddle_horse_renderer.h"
#include "render/equipment/equipment_registry.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"

namespace {

using namespace Engine::Core;
using Render::Creature::RiderSeatComponent;

constexpr float k_man = 0.62F;

class RiderSeatsTest : public ::testing::Test {
protected:
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope{session};
  World& world = session.world();
  EntityID man = 0;

  void SetUp() override {
    Render::GL::register_built_in_equipment();
    man = world.create_entity()->get_id();
    auto* at = world.emplace<TransformComponent>(man, 5.0F, 0.0F, -3.0F);
    at->scale = {k_man, k_man, k_man};
    auto* unit = world.emplace<UnitComponent>(man);
    unit->health = unit->max_health = 2000;
    unit->owner_id = 1;
    world.emplace<CommanderComponent>(man)->fpv_controlled = true;
  }

  auto animal(float scale) -> EntityID {
    auto const id = world.create_entity()->get_id();
    world.emplace<TransformComponent>(id)->scale = {scale, scale, scale};
    return id;
  }

  void rides(EntityID id) {
    auto* ride = world.emplace<CommanderRideComponent>(man);
    ride->mount = id;
    ride->stage = CommanderRideComponent::Stage::Riding;
  }

  auto seat() -> const RiderSeatComponent* {
    Render::GL::seat_riders(world, Render::WorldView::of(session), 1.0F);
    return world.try_get<RiderSeatComponent>(man);
  }
};

} // namespace

TEST_F(RiderSeatsTest, TheSaddleIsAsHighAsTheSimulationHasHim) {
  auto const horse = animal(SaddleHorseComponent::k_scale);
  world.emplace<SaddleHorseComponent>(horse);
  EXPECT_EQ(seat(), nullptr) << "on foot nothing holds him";

  auto& facing = world.try_get<TransformComponent>(horse)->rotation.y;
  facing = 90.0F;
  world.try_get<TransformComponent>(man)->rotation.y = 130.0F;
  rides(horse);
  auto const* held = seat();
  ASSERT_NE(held, nullptr);
  EXPECT_TRUE(held->astride);
  EXPECT_NEAR(held->turn_degrees, 40.0F, 0.01F) << "he looks past its ears";

  auto const mount = *mount_under(world.registry(), man);
  auto const saddle = held->frame.column(3).toVector3D();
  EXPECT_NEAR(saddle.x(), 5.0F, 0.05F);
  EXPECT_NEAR(saddle.z(), -3.0F, 0.05F);
  float const hips = Animation::Rig::MountedSeat::standing_hips_y * k_man;
  EXPECT_NEAR(saddle.y() - hips, mount.lift(k_man), 0.05F)
      << "the simulation raises him to another height than the picture";
  for (int const axis : {0, 1, 2}) {
    EXPECT_NEAR(held->frame.column(axis).toVector3D().length(), 1.0F, 1.0e-4F)
        << "the size of the horse must not size the man";
  }
  auto const ahead = held->frame.column(2);
  EXPECT_NEAR(
      Game::Systems::signed_yaw_delta(
          90.0F, Game::Systems::yaw_degrees_from_direction(ahead.x(), ahead.z())),
      0.0F,
      1.0F);
}

TEST_F(RiderSeatsTest, SaddleHorseStepsDuringASidewaysSlideAndBacksInReverse) {
  auto const horse = animal(SaddleHorseComponent::k_scale);
  world.emplace<SaddleHorseComponent>(horse);
  rides(horse);
  auto* commander = world.try_get<CommanderComponent>(man);
  Render::GL::DrawContext ctx{.entity = world.get_entity(horse),
                              .world = &world,
                              .world_view = Render::WorldView::of(session)};
  ctx.model.scale(SaddleHorseComponent::k_scale);
  commander->fpv_motion_vx = 0.6F;
  auto const first = Render::GL::pose_saddle_horse(ctx);
  EXPECT_TRUE(first.motion.is_moving);
  EXPECT_FALSE(first.going.gait.reverse_gait);
  EXPECT_NEAR(first.going.gait.speed, 0.6F, 1.0e-5F);
  ctx.animation_time = 0.05F;
  auto const slide = Render::GL::pose_saddle_horse(ctx);
  EXPECT_GT(std::remainder(slide.motion.phase - first.motion.phase, 1.0F), 0.0F);
  EXPECT_FLOAT_EQ(Render::GL::pose_saddle_horse(ctx).motion.phase, slide.motion.phase);
  commander->fpv_motion_vx = 0.0F;
  commander->fpv_motion_vz = -0.6F;
  ctx.animation_time += 0.05F;
  auto const backing = Render::GL::pose_saddle_horse(ctx);
  EXPECT_TRUE(backing.going.gait.reverse_gait);
  EXPECT_LT(std::remainder(backing.motion.phase - slide.motion.phase, 1.0F), 0.0F);
}

TEST_F(RiderSeatsTest, AnIdleHorseAndItsRiderStandOnTheSameRaisedFloor) {
  Game::Map::MapDefinition map;
  map.grid.width = map.grid.height = 32;
  map.grid.tile_size = 1.0F;
  map.biome.ground_irregularity_enabled = false;
  map.biome.height_noise_amplitude = 0.0F;
  session.terrain().initialize(map);
  auto const horse = animal(SaddleHorseComponent::k_scale);
  world.emplace<SaddleHorseComponent>(horse);
  rides(horse);
  auto const mount = *mount_under(world.registry(), man);
  auto* pose = world.emplace<CreaturePresentationComponent>(man);
  float const ground = session.terrain().resolve_surface_world_y(5.0F, -3.0F);
  constexpr float floor = 1.13F;
  pose->jump_height_offset = floor + mount.lift(k_man);
  auto const* held = seat();
  ASSERT_NE(held, nullptr);
  float const high = held->frame.column(3).y();
  float const hips = Animation::Rig::MountedSeat::standing_hips_y * k_man;
  EXPECT_NEAR(high - hips, ground + pose->jump_height_offset, 0.05F);

  world.remove<CommanderRideComponent>(man);
  Render::GL::DrawContext ctx{.entity = world.get_entity(horse),
                              .world = &world,
                              .world_view = Render::WorldView::of(session)};
  auto const& at = world.try_get<TransformComponent>(horse)->position;
  ctx.model.translate(at.x, at.y, at.z);
  ctx.model.scale(mount.scale);
  auto const loose = Render::GL::pose_saddle_horse(ctx);
  EXPECT_FALSE(loose.going.gait.is_airborne);
  EXPECT_NEAR(loose.world.column(3).y(), ground + floor, 0.05F);
}

TEST_F(RiderSeatsTest, TheBoardsOfAHowdahAreWhereTheSimulationStandsHim) {
  auto const elephant = animal(2.0F);
  auto* unit = world.emplace<UnitComponent>(elephant);
  unit->health = unit->max_health = 6500;
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Elephant;
  rides(elephant);
  auto const* held = seat();
  ASSERT_NE(held, nullptr);
  EXPECT_FALSE(held->astride) << "he stands in it";
  auto const mount = *mount_under(world.registry(), man);
  auto const boards = held->frame.column(3).toVector3D();
  EXPECT_NEAR(boards.y(), mount.lift(k_man), 0.08F);
  EXPECT_NEAR(boards.x(), 5.0F, 0.08F);
  EXPECT_NEAR(boards.z(), -3.0F, 0.08F);

  Game::Map::MapDefinition map;
  map.grid.width = map.grid.height = 32;
  map.grid.tile_size = 1.0F;
  map.biome.ground_irregularity_enabled = false;
  map.biome.height_noise_amplitude = 0.0F;
  session.terrain().initialize(map);
  auto* pose = world.emplace<CreaturePresentationComponent>(man);
  for (float height : {0.4F, 1.15F, 0.0F}) {
    pose->jump_height_offset = height + mount.lift(k_man);
    auto const* raised = seat();
    ASSERT_NE(raised, nullptr);
    EXPECT_NEAR(raised->frame.column(3).y(), boards.y() + height, 0.01F);
    EXPECT_NEAR(world.try_get<TransformComponent>(elephant)->building_elevation,
                height,
                1.0e-4F);
  }
}

TEST_F(RiderSeatsTest, AtTheHelmOfABoatHeRocksWithItsBoards) {
  constexpr float k_water = 0.4F;
  constexpr float k_swell = 0.09F;
  auto const boat = animal(Game::Visuals::Vessels::k_scale);
  world.emplace<VesselComponent>(boat)->effort = 1.0F;
  rides(boat);
  auto mount = *mount_under(world.registry(), man);
  auto const lies = mount.stands_under({5.0F, 0.0F, -3.0F});
  world.try_get<TransformComponent>(boat)->position = {lies.x(), k_water, lies.z()};
  world.try_get<CommanderComponent>(man)->jump_height_offset =
      k_water + mount.lift(k_man);
  auto const* held = seat();
  ASSERT_NE(held, nullptr);
  EXPECT_FALSE(held->astride) << "he stands in it";
  auto const boards = held->frame.column(3).toVector3D();
  EXPECT_NEAR(boards.y(), k_water + mount.lift(k_man), k_swell);
  EXPECT_NEAR(boards.x(), 5.0F, k_swell);
  EXPECT_NEAR(boards.z(), -3.0F, k_swell);
}

TEST_F(RiderSeatsTest, OffTheHorseNothingHoldsHim) {
  auto const horse = animal(SaddleHorseComponent::k_scale);
  world.emplace<SaddleHorseComponent>(horse);
  rides(horse);
  ASSERT_NE(seat(), nullptr);
  world.try_get<CommanderRideComponent>(man)->stage =
      CommanderRideComponent::Stage::GettingOff;
  EXPECT_EQ(seat(), nullptr);
}

TEST_F(RiderSeatsTest, TheHorsesOfBothNationsAreReadyBeforeTheLevelStarts) {
  auto const bodies = Render::GL::saddle_horse_prewarm_targets();
  ASSERT_EQ(bodies.size(), 2U);
  EXPECT_NE(bodies[0].archetype, bodies[1].archetype) << "each has its own tack";
}
