#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "app/commander/commander_control_controller.h"
#include "game/accessibility/commander_input_settings.h"
#include "game/accessibility/motion_settings.h"
#include "game/commander/commander_heading.h"
#include "game/core/commander_flight.h"
#include "game/core/commander_ride.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/building_line_of_sight.h"
#include "game/systems/building_roof.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "game/visuals/town_layout.h"
#include "tests/core/commander_camera_rig/rig_support.h"
#include "tests/support/houses.h"

namespace TestSupport::CommanderCamera {

namespace {

// How far the drawn walls of a house stand from its middle.
constexpr float k_house_wall = Game::Visuals::Town::RomanHomeLot::k_eaves *
                               Game::Units::building_spawn_scale("home").horizontal;

class CommanderCameraCollisionTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  static void
  load_flat_ground_with_props(const std::vector<Game::Map::WorldProp>& props) {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 64;
    map_def.grid.height = 64;
    map_def.grid.tile_size = 1.0F;
    map_def.coordSystem = Game::Map::CoordSystem::World;
    map_def.biome.procedural_trees_enabled = false;
    map_def.biome.procedural_boulders_enabled = false;
    map_def.biome.procedural_iron_ore_enabled = false;
    map_def.world_props = props;
    Game::Map::TerrainService::instance().initialize(map_def);
  }

  static auto
  prop_at(Game::Map::WorldProp::Type type, float x, float z) -> Game::Map::WorldProp {
    Game::Map::WorldProp prop;
    prop.type = type;
    prop.x = x;
    prop.z = z;
    prop.scale = 1.0F;
    return prop;
  }

  static auto looking_south(const QVector3D& position,
                            bool with_terrain) -> CommanderCameraInputs {
    CommanderCameraInputs inputs;
    inputs.dt = 1.0F / 60.0F;
    inputs.commander_scale = k_commander_scale;
    inputs.view_yaw_degrees = 180.0F;
    inputs.commander_position = position;
    inputs.fight_context = FightContext::None;
    inputs.buildings = &Game::Systems::BuildingCollisionRegistry::instance();
    inputs.terrain = with_terrain ? &Game::Map::TerrainService::instance() : nullptr;
    return inputs;
  }

  static auto settled_trace(const CommanderCameraInputs& inputs)
      -> Game::Commander::CommanderCameraTrace {
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    for (int frame = 0; frame < 120; ++frame) {
      static_cast<void>(rig.update(camera, inputs));
    }
    return rig.trace();
  }

  // A point `share` of the way from the shoulders of a man at the origin, who looks
  // south, to a lens that nothing stands in the way of.
  static auto on_the_free_boom(float share) -> QVector3D {
    auto const free = settled_trace(looking_south({}, false));
    return free.pivot + ((free.eye_resolved - free.pivot) * share);
  }

  static void load_one_prop(Game::Map::WorldProp::Type type, const QVector3D& at) {
    load_flat_ground_with_props({prop_at(type, at.x(), at.z())});
  }
};

} // namespace

TEST_F(CommanderCameraCollisionTest, TheLensCanFollowARoofButCannotCutAcrossItsRidge) {
  using namespace Game::Systems;
  load_flat_ground_with_props({});
  auto& buildings = BuildingCollisionRegistry::instance();
  auto const& terrain = Game::Map::TerrainService::instance();
  // This home has a gabled roof with its ridge along the local Z axis.
  buildings.register_building(1U, "home", 0.0F, 2.0F, 1, 0.0F);
  float const ground = terrain.resolve_surface_world_y(0.0F, 2.0F, 0.0F, 0.0F);
  CameraObstructionField const field{.buildings = &buildings, .terrain = &terrain};
  QVector3D const left(-3.0F, ground + 2.93F, 2.0F);
  QVector3D const right(3.0F, ground + 2.93F, 2.0F);
  float const hit = camera_boom_clear_fraction(field, left, right);
  EXPECT_GT(hit, 0.2F);
  EXPECT_LT(hit, 0.5F);
  QVector3D const above(0.0F, ground + 4.0F, 2.0F);
  EXPECT_FLOAT_EQ(
      camera_boom_clear_fraction(field, above, above + QVector3D(4.0F, 0.0F, 0.0F)),
      1.0F);
  EXPECT_GT(camera_body_clearance(field, above), 0.0F);
  EXPECT_EQ(camera_depenetrated_point(field, above), above);
  EXPECT_FALSE(
      has_clear_building_los(buildings, above, above + QVector3D(4.0F, 0.0F, 0.0F)));
  auto const trace = settled_trace(looking_south(above, true));
  EXPECT_NEAR(trace.boom_resolved, trace.boom_unconstrained, 0.05F);
  EXPECT_TRUE(trace.sight_line_clear);
}

TEST_F(CommanderCameraCollisionTest, TheEdgeHeClimbsOverIsNotBetweenHimAndTheLens) {
  using namespace Game::Systems;
  load_flat_ground_with_props({});
  auto const home = TestSupport::raise_gabled_house(1U, 0.0F);
  auto const& buildings = BuildingCollisionRegistry::instance();
  auto const& terrain = Game::Map::TerrainService::instance();
  CameraObstructionField const field{.buildings = &buildings, .terrain = &terrain};
  // His shoulders `above` the roof and `inside` its edge, the lens out over the street.
  auto const clear = [&](float inside, float above) {
    float const z = home.center_z - home.half_z + inside;
    float const roof =
        terrain.resolve_surface_world_y(home.center_x, home.center_z, 0.0F, 0.0F) +
        building_roof_height(*buildings.find_building(1U), home.center_x, z);
    QVector3D const shoulders(home.center_x, roof + above, z);
    return camera_boom_clear_fraction(
        field, shoulders, shoulders + QVector3D(0.0F, 0.8F, -3.0F));
  };
  EXPECT_FLOAT_EQ(clear(0.1F, 0.1F), 1.0F) << "his shoulders are just over the edge";
  EXPECT_FLOAT_EQ(clear(0.1F, -0.3F), 1.0F) << "his chest is still against it";
  EXPECT_LT(clear(1.5F, -1.0F), 0.1F) << "a room is no edge";
}

TEST_F(CommanderCameraCollisionTest, TheSenateAisleHasRoomForTheLens) {
  using namespace Game::Systems;
  load_flat_ground_with_props({});
  auto& buildings = BuildingCollisionRegistry::instance();
  auto const& terrain = Game::Map::TerrainService::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = NationID::RomanRepublic;
  lot.visual_style = "curia_julia";
  buildings.register_building(1U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  CameraObstructionField const field{.buildings = &buildings, .terrain = &terrain};
  float const ground = terrain.resolve_surface_world_y(0.0F, 0.0F, 0.0F, 0.0F);
  QVector3D const pivot(0.0F, ground + 1.9F, 0.0F);
  auto const hall = camera_ceiling_over(field, pivot);
  namespace Senate = Game::Units::LandmarkWalk::Senate;
  auto const lintel = camera_ceiling_over(
      field, pivot + QVector3D(0, 0, Senate::k_front - Senate::k_thickness * 0.5F));
  ASSERT_TRUE(hall);
  ASSERT_TRUE(lintel);
  EXPECT_LT(*lintel, *hall);
  EXPECT_FALSE(
      camera_ceiling_over(field, pivot + QVector3D(0, 0, Senate::k_landing + 0.5F)));
  EXPECT_FLOAT_EQ(camera_boom_clear_fraction(field, pivot, pivot + QVector3D(0, 0, 4)),
                  1.0F);
  EXPECT_LT(camera_boom_clear_fraction(field, pivot, pivot + QVector3D(5, 0, 0)), 1.0F);
}

TEST_F(CommanderCameraCollisionTest, TheLensStaysUnderAnArcadeWithHim) {
  using namespace Game::Systems;
  load_flat_ground_with_props({});
  auto& buildings = BuildingCollisionRegistry::instance();
  auto const& terrain = Game::Map::TerrainService::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = NationID::Carthage;
  lot.visual_style = "portico";
  buildings.register_building(1U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  float const ground = terrain.resolve_surface_world_y(0.0F, 0.0F, 0.0F, 0.0F);
  CameraObstructionField const field{.buildings = &buildings, .terrain = &terrain};

  QVector3D const in_the_walk(0.0F, ground + 0.16F, 1.6F);
  auto const ceiling =
      camera_ceiling_over(field, in_the_walk + QVector3D(0.0F, 1.45F, 0.0F));
  ASSERT_TRUE(ceiling);
  EXPECT_GT(*ceiling, ground + 1.8F);
  EXPECT_FALSE(camera_ceiling_over(field, QVector3D(0.0F, ground + 1.45F, 4.5F)))
      << "the street in front of a portico has no ceiling";
  EXPECT_FALSE(camera_ceiling_over(field, QVector3D(0.0F, *ceiling + 1.5F, 1.6F)))
      << "a man on the roof is not under it";

  // Looking along the walk, the lens is behind him under the same ceiling.
  auto inputs = looking_south(in_the_walk, true);
  inputs.view_yaw_degrees = 90.0F;
  auto const trace = settled_trace(inputs);
  EXPECT_LT(trace.eye_resolved.y(), *ceiling)
      << "the lens rose through the roof he is standing under";
  EXPECT_GT(trace.boom_resolved, trace.boom_unconstrained * 0.85F)
      << "an open walk crushed the lens into his head";
}

TEST_F(CommanderCameraCollisionTest, TheLensDoesNotGoUnderAnArcadeWithoutHim) {
  using namespace Game::Systems;
  load_flat_ground_with_props({});
  auto& buildings = BuildingCollisionRegistry::instance();
  auto const& terrain = Game::Map::TerrainService::instance();
  float const ground = terrain.resolve_surface_world_y(0.0F, 0.0F, 0.0F, 0.0F);
  QVector3D const in_the_square(0.0F, ground, 4.6F);

  // With his back to the colonnade the free boom reaches in under its roof.
  auto inputs = looking_south(in_the_square, true);
  if (settled_trace(inputs).eye_resolved.z() > in_the_square.z()) {
    inputs.view_yaw_degrees = 0.0F;
  }
  auto const open = settled_trace(inputs);
  ASSERT_LT(open.eye_resolved.z(), 2.2F);

  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = NationID::Carthage;
  lot.visual_style = "portico";
  buildings.register_building(1U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  CameraObstructionField const field{.buildings = &buildings, .terrain = &terrain};
  ASSERT_TRUE(camera_ceiling_over(field, QVector3D(0.0F, ground + 1.6F, 1.6F)));

  auto const trace = settled_trace(inputs);
  EXPECT_FALSE(camera_ceiling_over(field, trace.eye_resolved))
      << "the lens went in between the columns and one of them hid him";
  EXPECT_GT(trace.eye_resolved.z(), open.eye_resolved.z() + 0.5F);
  EXPECT_TRUE(trace.sight_line_clear);
}

// Driven back against a wall, he would have the lens at the back of his head and see
// neither himself nor the man he fights.
TEST_F(CommanderCameraCollisionTest, WithAWallAtHisBackTheLensGoesRoundInADuel) {
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  buildings.register_building(1U, "barracks", 0.0F, 6.0F, 1, 0.0F);
  Game::Systems::CameraObstructionField const field{.buildings = &buildings};
  float wall = 0.0F;
  while (wall < 6.0F &&
         Game::Systems::camera_body_clearance(field, {0.0F, 0.9F, wall}) > 0.35F) {
    wall += 0.02F;
  }
  ASSERT_LT(wall, 5.9F) << "there is no wall behind him";

  for (float const weapon_side : {-1.0F, 1.0F}) {
    SCOPED_TRACE(weapon_side);
    auto inputs = looking_south({0.0F, 0.0F, wall}, false);
    inputs.weapon_side = weapon_side;
    inputs.fight_context = FightContext::Duel;
    inputs.lock_target_position = inputs.commander_position - QVector3D(0, 0, 1.25F);
    auto const trace = settled_trace(inputs);
    auto const to_lens = trace.eye_resolved - inputs.commander_position;
    EXPECT_GT(std::hypot(to_lens.x(), to_lens.z()), 1.25F) << "it sits on his neck";
    EXPECT_TRUE(trace.sight_line_clear);

    // It looks past him at the other man: they stand well apart in the picture.
    auto const bearing = [&](const QVector3D& man) {
      auto const line = man - trace.eye_resolved;
      return std::atan2(line.x(), line.z());
    };
    float const apart = std::abs(std::remainder(
        bearing(inputs.commander_position) - bearing(*inputs.lock_target_position),
        2.0F * std::numbers::pi_v<float>));
    EXPECT_GT(apart, 0.12F) << "one hides the other";
  }
}

TEST_F(CommanderCameraCollisionTest, ATallPropRetractsTheBoomAndAShortOneIsFlownOver) {
  QVector3D const lens = on_the_free_boom(1.0F);
  load_one_prop(Game::Map::WorldProp::Type::Ruins, lens);
  auto const behind_ruins =
      settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_LT(behind_ruins.boom_resolved, behind_ruins.boom_unconstrained - 0.5F)
      << "ruins stand nearly six metres tall and the boom went straight through "
         "them";
  EXPECT_TRUE(behind_ruins.sight_line_clear);

  load_one_prop(Game::Map::WorldProp::Type::Boulder, lens);
  auto const behind_boulder =
      settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_NEAR(behind_boulder.boom_resolved, behind_boulder.boom_unconstrained, 1.0e-3F)
      << "the eye rides nearly two metres up and a boulder tops out below one, so "
         "nothing about it may move the camera";
  EXPECT_FLOAT_EQ(behind_boulder.eye_lift, 0.0F);
}

TEST_F(CommanderCameraCollisionTest, AStatueAtHisBackIsSeenOverNotRetractedInto) {
  // The Salt Road's arch statue (scale 0.8) tops out about 2.2 m up, under the
  // eye but above the pivot: a boom that retracted from it put the lens in the
  // commander's head and he vanished while fighting beside it.
  auto statue = prop_at(Game::Map::WorldProp::Type::Statue, 0.0F, 1.1F);
  statue.scale = 0.8F;
  load_flat_ground_with_props({statue});
  // Standing on the ground, as in play: the pivot height decides what is low.
  float const ground = Game::Map::TerrainService::instance().resolve_surface_world_y(
      0.0F, 0.0F, 0.0F, 0.0F);
  auto const trace = settled_trace(looking_south(QVector3D(0.0F, ground, 0.0F), true));
  EXPECT_GE(trace.boom_resolved, trace.boom_unconstrained - 0.05F)
      << "the boom retracted into the commander instead of rising over the statue";
  EXPECT_GT(
      trace.eye_resolved.y(),
      Game::Map::world_prop_occluder_height(Game::Map::WorldProp::Type::Statue, 0.8F));
}

namespace {

// The way a lens moves against the man it follows. His own walk and the turning of
// the player's view are not in it.
struct Glide {
  float worst_step{0.0F};
  float shortest_share{1.0F};
  float highest_lift{0.0F};
  std::optional<QVector3D> before{};

  void follow(const Game::Commander::CommanderCameraTrace& trace) {
    float const yaw = trace.yaw * Game::Commander::k_degrees_to_radians;
    QVector3D const ahead(std::sin(yaw), 0.0F, std::cos(yaw));
    QVector3D const right(-ahead.z(), 0.0F, ahead.x());
    QVector3D const from_him = trace.eye_resolved - trace.visual_anchor;
    QVector3D const now(QVector3D::dotProduct(from_him, right),
                        from_him.y(),
                        QVector3D::dotProduct(from_him, ahead));
    worst_step = std::max(worst_step, (now - before.value_or(now)).length());
    shortest_share = std::min(shortest_share, trace.occlusion_fraction);
    highest_lift = std::max(highest_lift, trace.eye_lift);
    before = now;
  }
};

} // namespace

TEST_F(CommanderCameraCollisionTest, RunningPastWhatIsLowTheLensGlidesOverIt) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  auto statue = prop_at(Game::Map::WorldProp::Type::Statue, 0.0F, 0.9F);
  statue.scale = 0.8F;
  load_flat_ground_with_props({statue});
  float const ground = Game::Map::TerrainService::instance().resolve_surface_world_y(
      0.0F, 0.0F, 0.0F, 0.0F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(-6.0F, ground, 0.0F), true);
  inputs.view_yaw_degrees = 90.0F;
  inputs.move_speed = 4.5F;
  settle(rig, camera, inputs);
  Glide glide;
  while (inputs.commander_position.x() < 11.0F) {
    inputs.commander_position += QVector3D(inputs.move_speed * inputs.dt, 0.0F, 0.0F);
    rig.update(camera, inputs);
    glide.follow(rig.trace());
  }
  EXPECT_GT(glide.highest_lift, 0.3F) << "nothing was in the way of this lens";
  EXPECT_LT(glide.worst_step, 0.06F) << "the lens hopped over the statue";
  EXPECT_NEAR(glide.shortest_share, 1.0F, 1.0e-3F);
  EXPECT_LT(rig.trace().eye_lift, 0.01F) << "the lens never came down again";
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, JumpingBesideAStatueDoesNotThrowTheLens) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  // Too tall to be looked over, and close by, but not in the way.
  QVector3D const beside = on_the_free_boom(0.8F) + QVector3D(1.3F, 0.0F, 0.0F);
  load_one_prop(Game::Map::WorldProp::Type::Statue, beside);
  float const ground = Game::Map::TerrainService::instance().resolve_surface_world_y(
      0.0F, 0.0F, 0.0F, 0.0F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(0.0F, ground, 0.0F), true);
  settle(rig, camera, inputs);
  Glide glide;
  glide.follow(rig.trace());
  for (int frame = 1; frame <= 60; ++frame) {
    float const phase = static_cast<float>(frame) / 60.0F;
    inputs.airborne = frame < 60;
    inputs.commander_position.setY(ground + (4.8F * phase * (1.0F - phase)));
    rig.update(camera, inputs);
    glide.follow(rig.trace());
  }
  EXPECT_LT(glide.worst_step, 0.02F);
  EXPECT_FLOAT_EQ(glide.highest_lift, 0.0F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, PastACornerTheLensIsInBeforeItGetsBetweenThem) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  auto const home = TestSupport::raise_gabled_house(1U, 0.0F);
  // Along the front of the house, with its wall on the side the lens is on.
  float const lane = home.center_z - home.half_z - 0.45F;
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(-8.0F, 0.0F, lane), false);
  inputs.view_yaw_degrees = 90.0F;
  inputs.move_speed = 4.5F;
  inputs.run_held = true;
  settle(rig, camera, inputs);
  Glide glide;
  while (inputs.commander_position.x() < 3.0F) {
    inputs.commander_position += QVector3D(inputs.move_speed * inputs.dt, 0.0F, 0.0F);
    rig.update(camera, inputs);
    glide.follow(rig.trace());
    EXPECT_GE(rig.trace().eye_clearance, 0.0F);
  }
  EXPECT_LT(glide.shortest_share, 0.85F) << "the corner never got between them";
  EXPECT_LT(glide.worst_step, 0.12F) << "the lens jumped in at the corner";
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, TurningHisBackToAWallBringsTheLensInSmoothly) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  auto const home = TestSupport::raise_gabled_house(1U, 0.0F);
  float const lane = home.center_z - home.half_z - 1.2F;
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(0.0F, 0.0F, lane), false);
  inputs.view_yaw_degrees = 90.0F;
  settle(rig, camera, inputs);
  Glide glide;
  for (int frame = 0; frame < 90; ++frame) {
    inputs.view_yaw_degrees = std::min(180.0F, inputs.view_yaw_degrees + 2.0F);
    rig.update(camera, inputs);
    glide.follow(rig.trace());
    EXPECT_GE(rig.trace().eye_clearance, 0.0F);
  }
  EXPECT_LT(glide.shortest_share, 0.6F) << "the wall never got between them";
  EXPECT_LT(glide.worst_step, 0.20F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, RunningAtAHouseAndUpItLeavesTheLensWhereItIs) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  load_flat_ground_with_props({});
  auto const home = TestSupport::raise_gabled_house(1U, 0.0F);
  float const face = home.center_z - home.half_z;
  auto const on_the_roof = [](QVector3D at) {
    namespace Ground = Game::Systems::LedGround;
    at.setY(std::max(at.y(),
                     Ground::contact(at.x(), at.z(), 0.05F, at.y() + 0.2F).support));
    return at;
  };
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(0.0F, 0.0F, face - 5.0F), true);
  inputs.view_yaw_degrees = 0.0F;
  inputs.move_speed = 4.8F;
  settle(rig, camera, inputs);
  Glide glide;
  glide.follow(rig.trace());
  auto const goes = [&](const QVector3D& velocity, int frames) {
    for (int frame = 0; frame < frames; ++frame) {
      inputs.commander_position =
          on_the_roof(inputs.commander_position + velocity * inputs.dt);
      rig.update(camera, inputs);
      glide.follow(rig.trace());
    }
  };
  goes({0.0F, 0.0F, 4.8F}, 59);
  ASSERT_LT(inputs.commander_position.z(), face - 0.24F);
  inputs.wall_ahead = QVector3D(0.0F, 0.0F, 1.0F);
  goes({0.0F, 2.2F, 0.0F}, 72);
  inputs.wall_ahead.reset();
  goes({0.0F, 0.0F, 4.8F}, 60);
  EXPECT_GT(inputs.commander_position.z(), face + 4.0F);
  EXPECT_GT(glide.shortest_share, 0.97F) << "the lens rushed at his back";
  EXPECT_LT(glide.worst_step, 0.12F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, DroppingOffARoofTheLensComesInBeforeTheEdge) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  load_flat_ground_with_props({});
  auto const home = TestSupport::raise_gabled_house(1U, 0.0F);
  float const face = home.center_z - home.half_z;
  auto const beneath = [](const QVector3D& at) {
    return Game::Systems::LedGround::contact(at.x(), at.z(), 0.05F, at.y() + 0.2F)
        .support;
  };
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(0.0F, 6.0F, face + 0.3F), true);
  inputs.commander_position.setY(beneath(inputs.commander_position));
  inputs.move_speed = 1.5F;
  settle(rig, camera, inputs);
  Glide glide;
  glide.follow(rig.trace());
  // A hop over the eaves.
  float speed = 1.5F;
  inputs.airborne = true;
  while (inputs.airborne) {
    speed -= Game::Commander::flight_gravity(speed) * inputs.dt;
    inputs.commander_position += QVector3D(0.0F, speed, -inputs.move_speed) * inputs.dt;
    inputs.airborne =
        inputs.commander_position.y() > beneath(inputs.commander_position);
    rig.update(camera, inputs);
    glide.follow(rig.trace());
    EXPECT_GE(rig.trace().eye_clearance, 0.0F);
  }
  EXPECT_LT(inputs.commander_position.z(), face) << "he never left the roof";
  EXPECT_LT(glide.shortest_share, 0.9F) << "the edge never got between them";
  EXPECT_LT(glide.worst_step, 0.20F) << "the lens jumped in at the edge";
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

namespace {

// A man of the commander's size on the wall of one of two houses that face each
// other across a lane `width` wide. He looks at the one to the north.
struct Lane {
  explicit Lane(float width) {
    auto const home = TestSupport::raise_gabled_house(1U, 0.0F);
    north = home.center_z - home.half_z;
    south = north - width;
    TestSupport::raise_gabled_house(2U, south - home.half_z);
  }

  // Where his feet are with the hands on one of the two walls.
  [[nodiscard]] auto on_wall(bool northern, float height) const -> QVector3D {
    return {0.0F, height, northern ? north - 0.30F : south + 0.30F};
  }

  float north{0.0F};
  float south{0.0F};
};

} // namespace

TEST_F(CommanderCameraCollisionTest, InALaneTheLensGoesRoundToLookAlongTheWall) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  Lane const lane(2.4F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(lane.on_wall(true, 0.0F), false);

  inputs.view_yaw_degrees = 0.0F;
  settle(rig, camera, inputs);
  ASSERT_LT(rig.trace().occlusion_fraction, 0.75F) << "nothing stood behind him";

  inputs.wall_ahead = QVector3D(0.0F, 0.0F, 1.0F);
  Glide glide;
  for (int frame = 0; frame < 120; ++frame) {
    inputs.commander_position.setY(
        std::min(1.2F, inputs.commander_position.y() + 0.02F));
    rig.update(camera, inputs);
    glide.follow(rig.trace());
    EXPECT_GE(rig.trace().eye_clearance, 0.0F);
  }
  EXPECT_LT(glide.worst_step, 0.20F);
  EXPECT_GT(rig.trace().occlusion_fraction, 0.80F);
  EXPECT_NEAR(std::abs(rig.trace().yaw), 90.0F, 3.0F);

  // Standing on the roof he has it behind him again.
  inputs.wall_ahead.reset();
  inputs.commander_position = QVector3D(0.0F, 2.6F, lane.north + 0.6F);
  settle(rig, camera, inputs);
  EXPECT_NEAR(rig.trace().yaw, 0.0F, 1.0F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, LookingRoundFromAWallNeverPutsTheLensInIt) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  Lane const lane(2.4F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(lane.on_wall(true, 1.2F), false);
  inputs.view_yaw_degrees = 0.0F;
  inputs.wall_ahead = QVector3D(0.0F, 0.0F, 1.0F);
  settle(rig, camera, inputs);
  float const along = rig.trace().yaw;
  ASSERT_NEAR(std::abs(along), 90.0F, 3.0F);
  // He turns his look right round, past the open end of the lane and on.
  float const turn = std::copysign(1.5F, along);
  Glide glide;
  for (int frame = 0; frame < 110; ++frame) {
    inputs.view_yaw_degrees += turn;
    rig.update(camera, inputs);
    glide.follow(rig.trace());
    EXPECT_GT(rig.trace().occlusion_fraction, 0.75F) << "frame " << frame;
    EXPECT_NEAR(rig.trace().yaw, along, 20.0F) << "frame " << frame;
  }
  EXPECT_LT(glide.worst_step, 0.12F);
  // Once it has come to rest it goes with him again.
  settle(rig, camera, inputs);
  float const held = rig.trace().yaw;
  inputs.view_yaw_degrees -= turn;
  rig.update(camera, inputs);
  EXPECT_NEAR(rig.trace().yaw, held - turn, 0.2F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, WithTheStreetBehindHimTheLensStaysAtHisBack) {
  Lane const street(9.0F);
  auto inputs = looking_south(street.on_wall(true, 1.0F), false);
  inputs.view_yaw_degrees = 0.0F;
  inputs.wall_ahead = QVector3D(0.0F, 0.0F, 1.0F);
  auto const trace = settled_trace(inputs);
  EXPECT_NEAR(trace.yaw, 0.0F, 0.01F);
  EXPECT_FLOAT_EQ(trace.occlusion_fraction, 1.0F);
}

TEST_F(CommanderCameraCollisionTest, LeapingAcrossAStreetHeStaysInThePicture) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  Lane const street(5.2F);
  auto const from = street.on_wall(true, 1.6F);
  auto const to = street.on_wall(false, 1.6F);
  auto inputs = looking_south(from, false);
  inputs.view_yaw_degrees = 0.0F;
  inputs.wall_ahead = QVector3D(0.0F, 0.0F, 1.0F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  settle(rig, camera, inputs);

  // He turns to leap, hangs there for a moment and goes.
  constexpr int k_turning = 24;
  constexpr int k_in_the_air = 54;
  inputs.move_forward_axis = -1;
  for (int frame = 0; frame <= k_turning + k_in_the_air; ++frame) {
    float const flown =
        std::max(0.0F, static_cast<float>(frame - k_turning) / k_in_the_air);
    inputs.airborne = flown > 0.0F;
    if (inputs.airborne) {
      inputs.wall_ahead.reset();
    }
    inputs.commander_position = from + ((to - from) * flown);
    rig.update(camera, inputs);
    QVector3D const to_him = inputs.commander_position + QVector3D(0.0F, 0.6F, 0.0F) -
                             rig.trace().eye_resolved;
    EXPECT_GT(QVector3D::dotProduct(camera.get_forward_vector(), to_him.normalized()),
              std::cos(32.0F * std::numbers::pi_v<float> / 180.0F))
        << "frame " << frame;
  }
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, FromWallToWallTheLensGlidesDownTheMiddle) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  Lane const lane(2.8F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(lane.on_wall(true, 0.6F), false);
  inputs.view_yaw_degrees = 0.0F;
  inputs.wall_ahead = QVector3D(0.0F, 0.0F, 1.0F);
  settle(rig, camera, inputs);

  constexpr int k_on_the_wall = 20;
  constexpr int k_in_the_air = 28;
  float const looks_along = rig.trace().yaw;
  bool northern = true;
  Glide glide;
  float nearest_north = lane.south;
  float nearest_south = lane.north;
  for (int leap = 0; leap < 6; ++leap) {
    auto const from = lane.on_wall(northern, 0.6F);
    auto const to = lane.on_wall(!northern, 0.6F);
    for (int frame = 0; frame < k_on_the_wall + k_in_the_air; ++frame) {
      float const flown =
          std::max(0.0F, static_cast<float>(frame - k_on_the_wall) / k_in_the_air);
      inputs.airborne = flown > 0.0F;
      inputs.wall_ahead =
          inputs.airborne
              ? std::nullopt
              : std::optional(QVector3D(0.0F, 0.0F, northern ? 1.0F : -1.0F));
      inputs.commander_position = from + ((to - from) * flown);
      rig.update(camera, inputs);
      glide.follow(rig.trace());
      EXPECT_NEAR(rig.trace().yaw, looks_along, 1.0F);
      if (leap >= 2) {
        nearest_north = std::max(nearest_north, rig.trace().eye_resolved.z());
        nearest_south = std::min(nearest_south, rig.trace().eye_resolved.z());
      }
    }
    northern = !northern;
  }
  float const he_goes = lane.on_wall(true, 0.0F).z() - lane.on_wall(false, 0.0F).z();
  EXPECT_LT(nearest_north - nearest_south, 0.75F * he_goes);
  EXPECT_LT(glide.worst_step, 0.12F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, AFallenLogIsNotAnObstructionToAChaseLens) {
  load_one_prop(Game::Map::WorldProp::Type::DeadTree, on_the_free_boom(1.0F));
  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_FLOAT_EQ(trace.occlusion_fraction, 1.0F);
  EXPECT_LT(trace.eye_lift, 0.25F) << "it takes no more than a look over the log";
  EXPECT_TRUE(trace.sight_line_clear);
}

TEST_F(CommanderCameraCollisionTest, ATreeTrunkBesideTheBoomDoesNotPullTheLensIn) {
  load_one_prop(Game::Map::WorldProp::Type::PineTree, on_the_free_boom(0.65F));
  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  EXPECT_NEAR(trace.boom_resolved, trace.boom_unconstrained, 0.05F)
      << "walking past a pine snapped the chase camera a metre forward in one "
         "frame; a slender trunk may cross the sight line";
}

TEST_F(CommanderCameraCollisionTest, TheLensSlidesRoundATrunkInItsWay) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  auto inputs = looking_south(QVector3D(-4.0F, 0.0F, 0.0F), true);
  inputs.view_yaw_degrees = 90.0F;
  inputs.move_speed = 4.5F;
  auto const free = settled_trace(inputs);
  QVector3D const trunk(0.0F, 0.0F, free.eye_resolved.z() + 0.25F);
  load_one_prop(Game::Map::WorldProp::Type::PineTree, trunk);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  settle(rig, camera, inputs);
  Glide glide;
  float nearest = 10.0F;
  while (inputs.commander_position.x() < 7.0F) {
    inputs.commander_position += QVector3D(inputs.move_speed * inputs.dt, 0.0F, 0.0F);
    rig.update(camera, inputs);
    glide.follow(rig.trace());
    QVector3D const apart = rig.trace().eye_resolved - trunk;
    nearest = std::min(nearest, std::hypot(apart.x(), apart.z()));
  }
  EXPECT_LT(nearest, 0.8F) << "the trunk was never in its way";
  EXPECT_GT(nearest, 0.4F) << "the lens went through the trunk";
  EXPECT_LT(glide.worst_step, 0.25F);
  EXPECT_FLOAT_EQ(glide.shortest_share, 1.0F) << "a tree is no reason to come in";
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, AHouseAtTheShoulderSwapsTheLensToTheOtherSide) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", k_house_wall + 0.42F, k_house_wall + 0.82F, 1, 0.0F);
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto const inputs = looking_south(QVector3D(0.0F, 0.0F, 0.0F), false);
  float worst_step = 0.0F;
  QVector3D previous{};
  for (int frame = 0; frame < 120; ++frame) {
    static_cast<void>(rig.update(camera, inputs));
    QVector3D const eye = rig.trace().eye_resolved;
    if (frame > 0) {
      worst_step = std::max(worst_step, (eye - previous).length());
    }
    previous = eye;
  }
  auto const& trace = rig.trace();
  EXPECT_LT(trace.eye_resolved.x(), 0.0F)
      << "a house beside the right shoulder crushed the chase camera into the "
         "commander's head instead of taking the open left shoulder";
  EXPECT_NEAR(trace.boom_resolved, trace.boom_unconstrained, 0.05F);
  EXPECT_LT(worst_step, 0.2F) << "the shoulder swap must glide, not cut";
}

TEST_F(CommanderCameraCollisionTest, TheLensGoesOutAgainAtLeisure) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "temple", 0.0F, 0.0F, 1, 0.0F);

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto const blocked = looking_south(QVector3D(0.0F, 0.0F, -4.0F), false);
  for (int frame = 0; frame < 120; ++frame) {
    static_cast<void>(rig.update(camera, blocked));
  }
  float const retracted = rig.trace().boom_resolved;
  ASSERT_LT(retracted, 2.0F) << "the temple never retracted the boom at all";

  Game::Systems::BuildingCollisionRegistry::instance().clear();
  auto const clear = looking_south(QVector3D(0.0F, 0.0F, -4.0F), false);
  float previous = retracted;
  float worst_step = 0.0F;
  for (int frame = 0; frame < 120; ++frame) {
    static_cast<void>(rig.update(camera, clear));
    float const boom = rig.trace().boom_resolved;
    worst_step = std::max(worst_step, boom - previous);
    previous = boom;
  }
  EXPECT_GT(previous, retracted + 1.0F) << "the boom never came back out";
  EXPECT_LT(worst_step, 0.12F)
      << "the boom extended " << worst_step
      << " m in one frame: an obstruction leaving the frame popped the camera";
}

TEST_F(CommanderCameraCollisionTest, AWallOnlyEverShortensTheBoomAlongItsOwnAxis) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 0.0F, 0.0F, 1, 0.0F);

  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, -3.0F), false));
  ASSERT_TRUE(trace.valid);
  EXPECT_LT(trace.boom_resolved, trace.boom_unconstrained - 0.5F);

  QVector3D const wanted = trace.eye_unconstrained - trace.pivot;
  QVector3D const resolved = trace.eye_resolved - trace.pivot;
  float const off_axis = (wanted.x() * resolved.z()) - (wanted.z() * resolved.x());
  EXPECT_NEAR(off_axis, 0.0F, 1.0e-3F)
      << "the eye left the boom axis, so something pushed it sideways instead of "
         "pulling it in toward the commander";
}

TEST_F(CommanderCameraCollisionTest, TurningIntoAWallResolvesCollisionOnTheFirstFrame) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 0.0F, 0.0F, 1, 0.0F);

  for (float const dt : {1.0F / 30.0F, 1.0F / 60.0F, 1.0F / 144.0F}) {
    SCOPED_TRACE(dt);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    auto inputs = looking_south(QVector3D(0.0F, 0.0F, -3.0F), false);
    inputs.dt = dt;
    inputs.view_yaw_degrees = 0.0F;
    settle(rig, camera, inputs);
    ASSERT_GT(rig.trace().eye_clearance, 0.0F);

    inputs.view_yaw_degrees = 180.0F;
    for (int frame = 0; frame < 12; ++frame) {
      SCOPED_TRACE(frame);
      rig.update(camera, inputs);
      EXPECT_GE(rig.trace().eye_clearance, 0.0F);
      EXPECT_TRUE(rig.trace().sight_line_clear);
      QVector3D const wanted = rig.trace().eye_unconstrained - rig.trace().pivot;
      QVector3D const resolved = rig.trace().eye_resolved - rig.trace().pivot;
      EXPECT_NEAR(wanted.x() * resolved.z() - wanted.z() * resolved.x(), 0.0F, 1.0e-3F);
    }
  }
}

TEST_F(CommanderCameraCollisionTest, AFacadeCloserThanTheMinimumBoomKeepsTheLensClear) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 0.0F, 0.0F, 1, 0.0F);

  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(-0.075F, 0.0F, -k_house_wall - 0.30F), false);
  inputs.dt = 1.0F / 30.0F;
  inputs.view_yaw_degrees = 0.0F;
  settle(rig, camera, inputs);

  inputs.view_yaw_degrees = 180.0F;
  for (int frame = 0; frame < 30; ++frame) {
    SCOPED_TRACE(frame);
    rig.update(camera, inputs);
    EXPECT_GE(rig.trace().eye_clearance, 0.0F);
    EXPECT_TRUE(rig.trace().sight_line_clear);
    EXPECT_LT(rig.trace().boom_resolved, 1.5F);
  }
}

TEST_F(CommanderCameraCollisionTest, WithAWallAtHisBackHeStaysInThePicture) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "home", 0.0F, 0.0F, 1, 0.0F);

  for (float const gap : {0.70F, 0.85F, 1.05F, 1.40F}) {
    SCOPED_TRACE(gap);
    CommanderCameraRig rig;
    Render::GL::Camera camera;
    settle(rig,
           camera,
           looking_south(QVector3D(-0.075F, 0.0F, -k_house_wall - gap), false));
    ASSERT_LT(rig.trace().occlusion_fraction, 0.5F) << "the wall no longer squeezes";

    QVector3D const head =
        rig.trace().visual_anchor + QVector3D(0.0F, k_commander_height, 0.0F);
    QVector3D const to_head = (head - rig.trace().eye_resolved).normalized();
    float const off_centre = std::acos(
        std::clamp(QVector3D::dotProduct(rig.forward(), to_head), -1.0F, 1.0F));
    EXPECT_LT(off_centre * 57.2958F, rig.trace().fov * 0.5F)
        << "the lens looks straight over the commander's head";
  }
}

TEST_F(CommanderCameraCollisionTest, WithHisHeelsToAWallTheLensLooksAheadWithHim) {
  Game::Accessibility::CommanderInput::set_head_bob_enabled(false);
  auto const home = TestSupport::raise_gabled_house(1U, 0.0F);
  float const face = home.center_z - home.half_z;
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(0.0F, 0.0F, face - 1.6F), false);
  settle(rig, camera, inputs);
  float previous = rig.forward().y();
  while (inputs.commander_position.z() < face - 0.24F) {
    inputs.commander_position += QVector3D(0.0F, 0.0F, 1.4F * inputs.dt);
    rig.update(camera, inputs);
    EXPECT_NEAR(rig.forward().y(), previous, 0.06F) << "the lens nodded";
    previous = rig.forward().y();
  }
  settle(rig, camera, inputs);
  EXPECT_GT(rig.forward().y(), -0.22F) << "the lens looks at the ground before him";
  EXPECT_GE(rig.trace().eye_clearance, 0.0F);
  Game::Accessibility::CommanderInput::reset_to_defaults();
}

TEST_F(CommanderCameraCollisionTest, AGatePassageIsOpenAndOnlyItsTowersBlock) {
  load_flat_ground_with_props({});
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "wall_gate", 0.0F, 0.0F, 1, 0.0F);

  auto const through = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), true));
  ASSERT_TRUE(through.valid);
  EXPECT_GT(through.boom_clear_fraction, 0.95F)
      << "a commander walking through his own gate was treated as standing inside "
         "it, and the lens collapsed into the gate tower";

  // The towers stand where they are drawn, outside the opening. A lens
  // trailing him along the wall line reaches the one at his back.
  float shortest = std::numeric_limits<float>::infinity();
  float unconstrained = 0.0F;
  for (float const side : {-1.0F, 1.0F}) {
    auto along = looking_south(QVector3D(side * 1.8F, 0.0F, 0.0F), true);
    along.view_yaw_degrees = 90.0F;
    auto const toward_tower = settled_trace(along);
    ASSERT_TRUE(toward_tower.valid);
    shortest = std::min(shortest, toward_tower.boom_resolved);
    unconstrained = toward_tower.boom_unconstrained;
  }
  EXPECT_LT(shortest, unconstrained - 0.3F) << "the gate towers still stop the boom";
}

TEST_F(CommanderCameraCollisionTest, AShutGateStopsTheBoomAtItsDoors) {
  load_flat_ground_with_props({});
  Engine::Core::World world;
  auto* gate = world.create_entity();
  gate->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  gate->add_component<Engine::Core::UnitComponent>(700, 700, 0.0F, 0.0F);
  gate->add_component<Engine::Core::GateComponent>()->open_amount = 0.0F;
  Game::Systems::GateService::refresh_blockers(world);
  ASSERT_FALSE(Game::Systems::GateService::blockers().empty());
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      gate->get_id(), "wall_gate", 0.0F, 0.0F, 1, 0.0F);

  auto inputs = looking_south(QVector3D(0.0F, 0.0F, -1.6F), true);
  inputs.shut_gates = Game::Systems::GateService::blockers();
  auto const trace = settled_trace(inputs);
  Game::Systems::GateService::clear_blockers();
  ASSERT_TRUE(trace.valid);
  EXPECT_LT(trace.boom_resolved, trace.boom_unconstrained - 0.5F)
      << "with the passage left open to the camera, a commander standing at his "
         "shut gate was framed from the far side of the doors";
}

TEST_F(CommanderCameraCollisionTest, AShutGateBlocksItsWholeDoorwayNotOnlyItsLane) {
  load_flat_ground_with_props({});
  Engine::Core::World world;
  auto* gate = world.create_entity();
  gate->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  gate->add_component<Engine::Core::UnitComponent>(700, 700, 0.0F, 0.0F);
  gate->add_component<Engine::Core::GateComponent>()->open_amount = 0.0F;
  Game::Systems::GateService::refresh_blockers(world);
  ASSERT_FALSE(Game::Systems::GateService::blockers().empty());
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      gate->get_id(), "wall_gate", 0.0F, 0.0F, 1, 0.0F);

  auto inputs = looking_south(QVector3D(1.9F, 0.0F, -1.6F), true);
  inputs.shut_gates = Game::Systems::GateService::blockers();
  auto const trace = settled_trace(inputs);
  Game::Systems::GateService::clear_blockers();
  ASSERT_TRUE(trace.valid);
  EXPECT_LT(trace.boom_resolved, trace.boom_unconstrained - 0.5F)
      << "the shut doors only blocked the one-cell nav lane in the middle of the "
         "doorway, so a commander standing beside it was framed from behind the "
         "gate leaves";
}

TEST_F(CommanderCameraCollisionTest, HoldingTheWaystationKeepsTheCommanderInView) {
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  buildings.register_building(1U, "barracks", 0.0F, 0.0F, 0, 0.0F);
  ASSERT_FALSE(buildings.get_all_buildings().empty());
  const auto& post = buildings.get_all_buildings().front();
  // At the door the commander can stand slightly closer to the facade than
  // the radius of the camera. The unobstructed view extends out into the yard.
  const float doorstep = post.body_center_z + post.body_depth * 0.5F + 0.24F;
  auto inputs = looking_south(QVector3D(post.body_center_x, 0.0F, doorstep), false);
  const auto outside = settled_trace(inputs);
  ASSERT_TRUE(outside.valid);
  EXPECT_FLOAT_EQ(outside.boom_clear_fraction, 1.0F);
  EXPECT_TRUE(outside.sight_line_clear);
  EXPECT_GT(outside.boom_resolved, outside.boom_unconstrained - 0.1F);
  inputs.view_yaw_degrees = 0.0F;
  const auto inside = settled_trace(inputs);
  EXPECT_LT(inside.boom_clear_fraction, 0.1F)
      << "facing back into the yard must not put the camera behind the wall";
}

TEST_F(CommanderCameraCollisionTest, ABuriedPivotNeverPushesTheLensAwayFromTheBody) {
  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      1U, "temple", 0.0F, 0.0F, 1, 0.0F);

  auto const trace = settled_trace(looking_south(QVector3D(0.0F, 0.0F, 0.0F), false));
  ASSERT_TRUE(trace.valid);
  EXPECT_NEAR(trace.boom_clear_fraction, 0.0F, 1.0e-4F)
      << "the commander was placed inside the temple body, so no part of the "
         "boom is clear and this test is not measuring what it means to";

  float const planar = std::hypot(trace.eye_resolved.x() - trace.pivot.x(),
                                  trace.eye_resolved.z() - trace.pivot.z());
  EXPECT_LT(planar, 0.75F)
      << "depenetration carried the lens out to the nearest temple wall, which "
         "is where it used to lose the commander entirely";
}

// Drawn in, the lens may look down to keep him in the picture. Which way the player
// looks is his own affair.
TEST_F(CommanderCameraCollisionTest, DrawnInTheLensKeepsThePlayersHeading) {
  load_one_prop(Game::Map::WorldProp::Type::Ruins, on_the_free_boom(1.0F));
  CommanderCameraRig rig;
  Render::GL::Camera camera;
  auto inputs = looking_south(QVector3D(0.0F, 0.0F, 0.0F), true);
  for (int frame = 0; frame < 120; ++frame) {
    rig.update(camera, inputs);
    auto const& trace = rig.trace();
    QVector3D const intended = trace.target_unconstrained - trace.eye_unconstrained;
    EXPECT_NEAR(std::atan2(rig.forward().x(), rig.forward().z()),
                std::atan2(intended.x(), intended.z()),
                1.0e-5F);
    EXPECT_LE(rig.forward().y(), intended.normalized().y() + 1.0e-5F);
  }
  EXPECT_LT(rig.trace().occlusion_fraction, 0.95F);
}

} // namespace TestSupport::CommanderCamera
