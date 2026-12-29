#include <QDir>
#include <QString>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "game/command/command_handlers.h"
#include "game/commander/commander_handoff.h"
#include "game/commander/commander_riding.h"
#include "game/commander/commander_runtime.h"
#include "game/core/commander_flight.h"
#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/vessel.h"
#include "game/core/world.h"
#include "game/map/bridge_geometry.h"
#include "game/map/harbour.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/vessel_system.h"
#include "game/units/factory.h"
#include "game/util/planar_math.h"
#include "game/util/turned_box.h"

namespace {
using namespace Engine::Core;
using Frame = Game::Command::CommanderInputFrame;
using Game::Visuals::Vessels::Kind;
constexpr float k_dt = 1.0F / 60.0F;

class BoatingTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::initialize_default_content(session.nations());
    auto units = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*units);
    session.set_units(units);
  }

  void build_world() {
    session.terrain().initialize(map);
    Game::Systems::NavGrid::initialize(map.grid.width, map.grid.height);
    Game::Map::MapTransformer::apply_to_world(map, world);
    Game::Systems::NavGrid::get_pathfinder()->update_navigation_grid();

    hero = world.create_entity();
    pose = hero->add_component<TransformComponent>();
    pose->scale = {0.62F, 0.62F, 0.62F};
    auto* unit = hero->add_component<UnitComponent>();
    unit->health = unit->max_health = 2000;
    unit->speed = 2.15F;
    unit->owner_id = 1;
    unit->spawn_type = Game::Units::SpawnType::CarthageSwordCommander;
    hero->add_component<MovementComponent>();
    hero->add_component<StaminaComponent>();
    fighter = hero->add_component<CommanderComponent>();
    fighter->fpv_controlled = true;
  }

  auto boats() const -> std::vector<EntityID> {
    std::vector<EntityID> found;
    for (auto const id : world.entities_with<VesselComponent>()) {
      if (world.try_get<VesselComponent>(id)->kind == Kind::Boat) {
        found.push_back(id);
      }
    }
    return found;
  }

  void frames(std::uint32_t buttons, int count = 1, float yaw = 0.0F) {
    for (int i = 0; i < count; ++i) {
      Frame frame;
      frame.commander = hero->get_id();
      frame.buttons = buttons;
      frame.view_yaw = yaw;
      ASSERT_TRUE(runtime.advance(world, frame.commander, 1, frame, k_dt));
      vessels.update(&world, k_dt);
    }
  }

  void press_ride() { runtime.ride(world, hero->get_id(), 1); }

  auto mount() const -> std::optional<Mount> {
    return mount_under(world.registry(), hero->get_id());
  }

  auto feet() const -> float { return Game::Commander::feet_height(fighter, *pose); }

  auto refused() const -> std::string_view {
    auto const& refusal = runtime.last_refusal();
    return refusal.sequence > 0 ? refusal.action : std::string_view{};
  }

  // On the quay beside it, or nothing where nobody could stand.
  auto stand_beside(EntityID boat) -> bool {
    auto const lies = mount_at(world.registry(), boat);
    pose->position = {lies->stands.x(), 0.0F, lies->stands.z()};
    auto const place = Game::Commander::Riding::landing_of(world, *hero, *lies);
    if (!place) {
      return false;
    }
    float const ground = session.terrain().resolve_surface_world_y(
        place->x(), place->z(), 0.0F, place->y());
    pose->position = {place->x(), ground, place->z()};
    fighter->jump_height_offset = std::max(0.0F, place->y() - ground);
    return true;
  }

  void get_aboard(EntityID boat) {
    ASSERT_TRUE(stand_beside(boat));
    press_ride();
    for (int i = 0; i < 90 && !mount(); ++i) {
      frames(0);
    }
    ASSERT_TRUE(mount().has_value());
    ASSERT_EQ(mount()->id, boat);
  }

  auto hull(EntityID id) const -> Game::Systems::TurnedBox {
    return hull_of(*world.try_get<VesselComponent>(id),
                   *world.try_get<TransformComponent>(id));
  }

  // What its planks touch, asked without the margin the steering keeps.
  auto touches(EntityID boat) -> std::string { return touched_by(boat, hull(boat)); }

  auto touched_by(EntityID boat, const Game::Systems::TurnedBox& hull) -> std::string {
    auto const waters = Game::Map::waters_of(*session.terrain().get_height_map());
    if (auto const fault = Game::Map::hull_in_open_water(waters, hull, 0.0F)) {
      return *fault == Game::Map::HullFault::Bridge ? "a bridge" : "the bank";
    }
    std::string found;
    session.building_collision().for_each_footprint_near(
        hull.center_x, hull.center_z, 3.0F, [&](auto const& building) {
          if (overlap(hull, body_box_of(building))) {
            found = "a wall";
          }
        });
    for (auto const other : world.entities_with<VesselComponent>()) {
      if (other != boat && overlap(hull, this->hull(other))) {
        found = "another hull";
      }
    }
    return found;
  }

  // Where somebody who looks about him would steer: the way that is open the furthest.
  auto open_water(EntityID boat) -> float {
    constexpr int k_ways = 24;
    constexpr int k_far = 14;
    auto const kind = world.try_get<VesselComponent>(boat)->kind;
    auto const from = mount()->stands;
    int longest = -1;
    float best = mount()->yaw;
    for (int i = 0; i < k_ways; ++i) {
      float const yaw = mount()->yaw + (360.0F * static_cast<float>(i) / k_ways);
      auto const way = Game::Systems::direction_from_yaw_degrees(yaw);
      int metres = 0;
      while (metres < k_far &&
             touched_by(boat,
                        Game::Visuals::Vessels::hull_box(
                            kind,
                            {.x = from.x() + (way.x * static_cast<float>(metres + 1)),
                             .z = from.z() + (way.z * static_cast<float>(metres + 1))},
                            yaw)) == "") {
        ++metres;
      }
      if (metres > longest) {
        longest = metres;
        best = yaw;
      }
    }
    return best;
  }

  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope{session};
  World& world = session.world();
  Game::Map::MapDefinition map;
  Game::Commander::CommanderRuntime runtime;
  Game::Systems::VesselSystem vessels;
  Entity* hero = nullptr;
  TransformComponent* pose = nullptr;
  CommanderComponent* fighter = nullptr;
};

// Exercise the whole trip on a single quay without loading either city.
TEST_F(BoatingTest, TheCommanderBoardsAndRowsAlongACanal) {
  map.coordSystem = Game::Map::CoordSystem::World;
  map.grid = {.width = 81, .height = 81, .tile_size = 1.0F};
  Game::Map::RiverSegment canal;
  canal.start = {-40.0F, -0.6F, 0.0F};
  canal.end = {40.0F, -0.6F, 0.0F};
  canal.width = 40.0F;
  canal.elevation_mode = Game::Map::WaterElevationMode::Authored;
  map.rivers = {canal};

  // This lot on the near bank serves a rowing boat.
  float const z = -Game::Map::cut_channel_quay_half_width(canal.width) - 2.25F;
  Game::Map::StructureEntry dock;
  dock.type = Game::Units::SpawnType::Marketplace;
  dock.style = QStringLiteral("dock");
  dock.geometry = Game::Map::PointStructureGeometry{{0.0F, 0.0F, z}};
  map.structures.push_back(dock);
  build_world();

  auto const moored = boats();
  ASSERT_EQ(moored.size(), 1U);
  auto const boat = moored.front();
  get_aboard(boat);
  ASSERT_TRUE(mount());
  auto const from = mount()->stands;
  frames(Frame::Forward | Frame::Run, 120, mount()->yaw);
  ASSERT_TRUE(mount());
  auto const& vessel = *world.try_get<VesselComponent>(boat);
  EXPECT_FALSE(vessel.moored);
  EXPECT_GT(vessel.pace, 0.0F);
  EXPECT_GT((mount()->stands - from).length(), 1.0F);
  EXPECT_EQ(touches(boat), "");
  frames(0, 330, mount()->yaw);
  EXPECT_FLOAT_EQ(vessel.pace, 0.0F);
  EXPECT_EQ(touches(boat), "");
}

// A led commander among the quays of a city as the game builds it.
class CommanderBoatingTest : public BoatingTest,
                             public ::testing::WithParamInterface<const char*> {
protected:
  void SetUp() override {
    BoatingTest::SetUp();
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
        QDir(QStringLiteral("assets/maps")).filePath(QString::fromLatin1(GetParam())),
        map,
        &error))
        << error.toStdString();
    build_world();
  }
};

TEST_P(CommanderBoatingTest, EveryMooringOfThePlanHasItsVesselAndTouchesNothing) {
  auto const harbour = Game::Map::plan_harbour(map);
  std::size_t lying = 0;
  for (auto const id : world.entities_with<VesselComponent>()) {
    EXPECT_EQ(touches(id), "") << "vessel " << id;
    ++lying;
  }
  EXPECT_EQ(lying, harbour.moorings.size());
  EXPECT_GT(lying, 5U);
}

TEST_P(CommanderBoatingTest, FromTheQuayHeStepsAboardAndAshoreAgain) {
  int boarded = 0;
  for (auto const boat : boats()) {
    SCOPED_TRACE(boat);
    if (!stand_beside(boat)) {
      continue;
    }
    ++boarded;
    get_aboard(boat);
    ASSERT_TRUE(mount());
    EXPECT_NEAR(feet(), mount()->stands.y() + mount()->lift(pose->scale.y), 0.01F);
    EXPECT_FALSE(fighter->jump_active);
    EXPECT_FALSE(world.try_get<VesselComponent>(boat)->moored);
    press_ride();
    EXPECT_EQ(refused(), "");
    frames(0, 60);
    EXPECT_FALSE(world.has<CommanderRideComponent>(hero->get_id()));
    EXPECT_FALSE(fighter->jump_active);
    EXPECT_GT(feet(), world.try_get<TransformComponent>(boat)->position.y)
        << "he stands ashore and not in the water";
  }
  EXPECT_GE(boarded * 10, static_cast<int>(boats().size()) * 9)
      << "a boat nobody can get into is of no use";
}

TEST_P(CommanderBoatingTest, HoweverHeSteersNothingGetsUnderItsPlanks) {
  std::mt19937 chance(7);
  std::uniform_real_distribution<float> any_way(0.0F, 360.0F);
  for (auto const boat : boats()) {
    SCOPED_TRACE(boat);
    if (!stand_beside(boat)) {
      continue;
    }
    get_aboard(boat);
    for (int leg = 0; leg < 12; ++leg) {
      float const yaw = any_way(chance);
      for (int i = 0; i < 150; ++i) {
        auto const before = mount()->stands;
        frames(Frame::Forward | Frame::Run, 1, yaw);
        ASSERT_TRUE(mount());
        ASSERT_EQ(touches(boat), "") << "leg " << leg << ", tick " << i;
        ASSERT_LT((mount()->stands - before).length(), 0.13F);
      }
    }
    Game::Commander::Riding::set_down(world, *hero);
    EXPECT_FALSE(world.has<CommanderRideComponent>(hero->get_id()));
  }
}

TEST_P(CommanderBoatingTest, EveryBoatGetsAwayFromItsBerthAndGlidesToAStop) {
  for (auto const boat : boats()) {
    SCOPED_TRACE(boat);
    if (!stand_beside(boat)) {
      continue;
    }
    auto const berth = *world.try_get<TransformComponent>(boat);
    get_aboard(boat);
    auto const from = mount()->stands;
    auto const& vessel = *world.try_get<VesselComponent>(boat);
    float farthest = 0.0F;
    float fastest = 0.0F;
    for (int looks = 0; looks < 8; ++looks) {
      float const yaw = open_water(boat);
      for (int i = 0; i < 90; ++i) {
        frames(Frame::Forward | Frame::Run, 1, yaw);
        fastest = std::max(fastest, vessel.pace);
        farthest = std::max(farthest, (mount()->stands - from).length());
      }
    }
    EXPECT_GT(farthest, 8.0F) << "it cannot leave its berth";
    EXPECT_GT(fastest, 4.5F) << "it never finds the room to row hard";
    EXPECT_GT(vessel.rowed, farthest);

    frames(0, 330, mount()->yaw);
    EXPECT_FLOAT_EQ(vessel.pace, 0.0F);
    EXPECT_FLOAT_EQ(vessel.effort, 0.0F);
    Game::Commander::Riding::set_down(world, *hero);
    *world.try_get<TransformComponent>(boat) = berth;
  }
}

INSTANTIATE_TEST_SUITE_P(Cities,
                         CommanderBoatingTest,
                         ::testing::Values("map_rome.json", "map_carthage.json"),
                         [](const auto& info) {
                           return std::string(info.param).substr(4, 4);
                         });

} // namespace
