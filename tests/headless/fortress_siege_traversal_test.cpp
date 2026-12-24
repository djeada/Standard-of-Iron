

#include <QDir>
#include <QString>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <iterator>
#include <limits>
#include <memory>
#include <vector>

#include "game/command/command.h"
#include "game/command/command_dispatcher.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/session/map_session.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/ground_around.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::EntityID;
using Engine::Core::TransformComponent;
using Game::Session::SessionContext;
using Game::Systems::CommandService;
using Game::Systems::NavGrid;

constexpr int k_attacker = 1;
constexpr int k_garrison = 2;

class FortressSiegeTraversalTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
    ASSERT_NO_FATAL_FAILURE(load_fortress());
    disarm_garrison();
  }

  void TearDown() override {
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    m_scope.reset();
    m_session.reset();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  void load_fortress() {
    Game::Map::MapDefinition map;
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
        QDir(QStringLiteral("assets/maps"))
            .filePath(QStringLiteral("map_victumulae.json")),
        map,
        &error))
        << error.toStdString();
    m_session = std::make_unique<SessionContext>();
    m_session->world().set_presentation_enabled(false);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    auto& owners = m_session->owners();
    owners.register_owner_with_id(
        k_attacker, Game::Systems::OwnerType::Player, "carthage");
    owners.register_owner_with_id(k_garrison, Game::Systems::OwnerType::AI, "rome");
    owners.set_owner_team(k_attacker, 1);
    owners.set_owner_team(k_garrison, 2);
    Game::Systems::initialize_default_content(m_session->nations());
    Game::Systems::register_runtime_systems(m_session->world());
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
    m_session->terrain().initialize(map);
    NavGrid::initialize(map.grid.width, map.grid.height);
    Game::Map::MapTransformer::apply_to_world(map, m_session->world());

    Game::Session::configure_map_systems(m_session->world(), map, nullptr);
    NavGrid::get_pathfinder()->update_navigation_grid();
  }

  auto spawn(Game::Units::SpawnType type,
             const QVector3D& at,
             int owner = k_attacker) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = at;
    params.player_id = owner;
    params.spawn_type = type;
    params.nation_id = owner == k_garrison ? Game::Systems::NationID::RomanRepublic
                                           : Game::Systems::NationID::Carthage;
    auto unit = m_factory->create(type, m_session->world(), params);
    return unit ? unit->id() : 0;
  }

  auto position_of(EntityID id) -> QVector3D {
    auto const* t = m_session->world().try_get<TransformComponent>(id);
    return t == nullptr ? QVector3D()
                        : QVector3D(t->position.x, t->position.y, t->position.z);
  }

  void run(double seconds) {
    double const step = m_session->clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      m_session->clock().advance(step);
      while (m_session->clock().consume_tick()) {
        m_session->world().update(static_cast<float>(step));
      }
    }
  }

  auto docks_within(EntityID tower, int seconds) -> bool {
    for (int second = 0; second < seconds; ++second) {
      run(1.0);
      auto const* state =
          m_session->world().try_get<Engine::Core::SiegeTowerComponent>(tower);
      if (state == nullptr) {
        return false;
      }
      if (state->state == Engine::Core::SiegeTowerComponent::State::Docked) {
        return true;
      }
    }
    return false;
  }

  auto first_garrison_wall_near(float x, float z) -> EntityID {
    EntityID best = 0;
    float best_d = 1.0e9F;
    for (auto [id, unit, transform] :
         m_session->world()
             .view<const Engine::Core::UnitComponent, const TransformComponent>()) {
      if (unit.owner_id != k_garrison ||
          unit.spawn_type != Game::Units::SpawnType::WallSegment) {
        continue;
      }
      float const d = std::hypot(transform.position.x - x, transform.position.z - z);
      if (d < best_d) {
        best_d = d;
        best = id;
      }
    }
    return best;
  }

  auto south_gate() -> EntityID {
    EntityID gate = 0;
    for (auto [id, unit] :
         m_session->world().view<const Engine::Core::UnitComponent>()) {
      if (unit.owner_id == k_garrison &&
          unit.spawn_type == Game::Units::SpawnType::WallGate &&
          (gate == 0 || position_of(id).z() > position_of(gate).z())) {
        gate = id;
      }
    }
    return gate;
  }

  void disarm_garrison() {
    std::vector<EntityID> doomed;
    for (auto [id, unit] :
         m_session->world().view<const Engine::Core::UnitComponent>()) {
      if (unit.owner_id == k_garrison &&
          !Game::Units::is_building_spawn(unit.spawn_type)) {
        doomed.push_back(id);
      }
    }
    for (auto const id : doomed) {
      m_session->world().destroy_entity(id);
    }
    for (auto [id, production] :
         m_session->world().view<Engine::Core::ProductionComponent>()) {
      (void)id;
      production.manpower_available = 0;
      production.max_units = 0;
    }
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
};

} // namespace

const QVector3D k_camp_yard(26.0F, 0.0F, 46.0F);
const QVector3D k_before_west_curtain(-7.5F, 0.0F, 4.8F);

TEST_F(FortressSiegeTraversalTest, SiegeTowerClimbsTheRampAndDocksOnTheCurtain) {
  auto const tower = spawn(Game::Units::SpawnType::SiegeTower, k_camp_yard);
  ASSERT_NE(tower, 0U);
  run(0.5);
  CommandService::move_units(m_session->world(), {tower}, {k_before_west_curtain});
  EXPECT_TRUE(docks_within(tower, 180))
      << "the tower stopped at (" << position_of(tower).x() << ", "
      << position_of(tower).z() << ")";
}

TEST_F(FortressSiegeTraversalTest, SiegeTowerGetsPastItsOwnCompanies) {
  auto const tower = spawn(Game::Units::SpawnType::SiegeTower, k_camp_yard);
  ASSERT_NE(tower, 0U);

  for (QVector3D const at : {QVector3D(-7.5F, 0.0F, 7.5F),
                             QVector3D(-4.5F, 0.0F, 6.5F),
                             QVector3D(-1.5F, 0.0F, 8.0F)}) {
    ASSERT_NE(spawn(Game::Units::SpawnType::Swordsman, at), 0U);
  }
  run(0.5);
  CommandService::move_units(m_session->world(), {tower}, {k_before_west_curtain});
  EXPECT_TRUE(docks_within(tower, 180))
      << "the tower never docked; it stopped at (" << position_of(tower).x() << ", "
      << position_of(tower).z() << ")";
}

TEST_F(FortressSiegeTraversalTest, AttackOrderOnAWallSendsTheTowerToDockAgainstIt) {
  auto const tower = spawn(Game::Units::SpawnType::SiegeTower, k_camp_yard);
  ASSERT_NE(tower, 0U);
  auto const wall = first_garrison_wall_near(-7.5F, 2.5F);
  ASSERT_NE(wall, 0U);
  run(0.5);

  Game::Command::dispatch(
      m_session->world(),
      Game::Command::Command{
          .owner_id = k_attacker,
          .payload = Game::Command::AttackTarget{.units = {tower}, .target = wall}});
  EXPECT_TRUE(docks_within(tower, 180))
      << "the tower stopped at (" << position_of(tower).x() << ", "
      << position_of(tower).z() << ")";
}

TEST_F(FortressSiegeTraversalTest, RamClimbsTheRampToTheSouthGate) {
  auto const ram = spawn(Game::Units::SpawnType::Ram, {32.0F, 0.0F, 62.0F});
  ASSERT_NE(ram, 0U);
  run(0.5);
  QVector3D const before_gate(0.5F, 0.0F, 5.5F);
  CommandService::move_units(m_session->world(), {ram}, {before_gate});
  for (int second = 0; second < 150; ++second) {
    run(1.0);
    auto const* pose = m_session->world().try_get<TransformComponent>(ram);
    ASSERT_NE(pose, nullptr);
    if (std::hypot(pose->position.x - before_gate.x(),
                   pose->position.z - before_gate.z()) < 3.0F) {
      return;
    }
  }
  FAIL() << "the ram stopped at (" << position_of(ram).x() << ", "
         << position_of(ram).z() << ") before reaching the south gate";
}

TEST_F(FortressSiegeTraversalTest, PlayerMoveOrderTakesTheTowerToTheCurtain) {
  auto const tower = spawn(Game::Units::SpawnType::SiegeTower, k_camp_yard);
  ASSERT_NE(tower, 0U);
  run(0.5);
  auto const plan = CommandService::plan_ground_move(
      m_session->world(), {tower}, k_before_west_curtain);
  std::vector<QVector3D> targets;
  for (auto const& slot : plan.member_slots) {
    targets.push_back(slot.position);
  }
  ASSERT_EQ(targets.size(), 1U);
  Game::Command::dispatch(
      m_session->world(),
      Game::Command::Command{
          .owner_id = k_attacker,
          .payload = Game::Command::Move{.units = {tower}, .targets = targets}});
  EXPECT_TRUE(docks_within(tower, 180))
      << "planned to (" << targets.front().x() << ", " << targets.front().z()
      << "); the tower stopped at (" << position_of(tower).x() << ", "
      << position_of(tower).z() << ")";
}

TEST_F(FortressSiegeTraversalTest, RamOrderedOntoTheSouthGateBreaksIt) {
  auto const ram = spawn(Game::Units::SpawnType::Ram, {32.0F, 0.0F, 62.0F});
  ASSERT_NE(ram, 0U);
  auto const gate = south_gate();
  ASSERT_NE(gate, 0U);
  run(0.5);

  Game::Command::dispatch(m_session->world(),
                          Game::Command::Command{.owner_id = k_attacker,
                                                 .payload = Game::Command::AttackTarget{
                                                     .units = {ram}, .target = gate}});
  bool broken = false;
  for (int second = 0; second < 180 && !broken; ++second) {
    run(1.0);
    auto const* unit = m_session->world().try_get<Engine::Core::UnitComponent>(gate);
    broken = unit == nullptr || unit->health <= 0;
  }
  EXPECT_TRUE(broken) << "the ram stopped at (" << position_of(ram).x() << ", "
                      << position_of(ram).z() << ")";
}

// South of the curtain wall and its gate lies the open country, north of it the town.
constexpr float k_south_wall = 2.5F;
const QVector3D k_just_inside(-12.0F, 0.0F, -1.5F);

class CompanyAtTheWallTest : public FortressSiegeTraversalTest {
protected:
  auto company_outside(int owner) -> std::vector<EntityID> {
    std::vector<Game::Units::SpawnType> const kinds{Game::Units::SpawnType::Swordsman,
                                                    Game::Units::SpawnType::Spearman,
                                                    Game::Units::SpawnType::Archer};
    std::vector<EntityID> company;
    for (int i = 0; i < 15; ++i) {
      QVector3D const at(-8.0F + 4.0F * static_cast<float>(i % 5),
                         0.0F,
                         18.0F + 4.0F * static_cast<float>(i / 5));
      company.push_back(
          spawn(kinds[i % 3], NavGrid::snap_to_walkable_ground(at), owner));
    }
    run(0.5);
    return company;
  }

  void
  send(const std::vector<EntityID>& company,
       const QVector3D& spot,
       int owner,
       Game::Systems::MoveOrderKind kind = Game::Systems::MoveOrderKind::PlayerMove) {
    Game::Command::Move order;
    order.units = company;
    order.targets = {spot};
    order.kind = kind;
    Game::Command::dispatch(m_session->world(), {.owner_id = owner, .payload = order});
  }

  void form_up(const std::vector<EntityID>& company, float frontage) {
    Game::Command::DeployFormation order;
    order.units = company;
    order.anchor = k_just_inside;
    order.facing = 180.0F;
    order.frontage = frontage;
    Game::Command::dispatch(m_session->world(),
                            {.owner_id = k_garrison, .payload = order});
  }

  auto left_outside(const std::vector<EntityID>& company) -> std::ptrdiff_t {
    return std::ranges::count_if(
        company, [&](EntityID id) { return position_of(id).z() > k_south_wall; });
  }

  // How far the closest two of them stand apart.
  auto closest_pair(const std::vector<EntityID>& company) -> float {
    float closest = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < company.size(); ++i) {
      for (std::size_t j = i + 1; j < company.size(); ++j) {
        closest = std::min(
            closest, (position_of(company[i]) - position_of(company[j])).length());
      }
    }
    return closest;
  }
};

TEST_F(CompanyAtTheWallTest, AWalkLeavesNobodyOutside) {
  auto const company = company_outside(k_garrison);
  send(company, k_just_inside, k_garrison);
  run(60.0);
  EXPECT_EQ(left_outside(company), 0);
  EXPECT_GT(closest_pair(company), 2.0F);
}

TEST_F(CompanyAtTheWallTest, AnAttackMoveLeavesNobodyOutsideAndFormsALine) {
  auto const company = company_outside(k_garrison);
  send(company, k_just_inside, k_garrison, Game::Systems::MoveOrderKind::AttackMove);
  run(60.0);
  EXPECT_EQ(left_outside(company), 0);
  EXPECT_GT(closest_pair(company), 2.0F);
  auto const& world = m_session->world();
  float const front = world.try_get<TransformComponent>(company.front())->rotation.y;
  for (auto const id : company) {
    EXPECT_NEAR(std::remainder(
                    world.try_get<TransformComponent>(id)->rotation.y - front, 360.0F),
                0.0F,
                10.0F);
  }
}

TEST_F(CompanyAtTheWallTest, AFormationLeavesNobodyOutside) {
  auto const company = company_outside(k_garrison);
  form_up(company, 0.0F);
  run(60.0);
  EXPECT_EQ(left_outside(company), 0);
  EXPECT_GT(closest_pair(company), 2.0F);
}

TEST_F(CompanyAtTheWallTest, AnArmyWiderThanItsWayIsLongStillGetsThere) {
  auto const company = company_outside(k_garrison);
  form_up(company, 70.0F);
  run(60.0);
  EXPECT_EQ(left_outside(company), 0);
  EXPECT_GT(closest_pair(company), 2.0F);
}

TEST_F(CompanyAtTheWallTest, APlaceTakenDuringTheMarchIsLeftToWhoeverStandsThere) {
  auto const company = company_outside(k_garrison);
  QVector3D const spot(0.0F, 0.0F, -14.0F);
  send(company, spot, k_garrison);
  run(3.0);
  std::vector<EntityID> everybody = company;
  for (float const x : {-4.0F, 4.0F}) {
    everybody.push_back(spawn(Game::Units::SpawnType::Swordsman,
                              spot + QVector3D(x, 0.0F, 0.0F),
                              k_garrison));
  }
  run(60.0);
  EXPECT_EQ(left_outside(company), 0);
  EXPECT_GT(closest_pair(everybody), 2.0F);
}

TEST_F(CompanyAtTheWallTest, EverybodyComesInOnceTheGateIsBroken) {
  auto const company = company_outside(k_attacker);
  send(company, k_just_inside, k_attacker);
  run(10.0);
  ASSERT_EQ(left_outside(company), std::ssize(company)) << "the gate is still shut";
  for (auto const id : company) {
    EXPECT_TRUE(m_session->world()
                    .try_get<Engine::Core::MovementComponent>(id)
                    ->get_order_fell_short());
  }

  auto const gate = south_gate();
  ASSERT_NE(gate, 0U);
  m_session->world().try_get<Engine::Core::UnitComponent>(gate)->health = 0;
  run(60.0);
  EXPECT_EQ(left_outside(company), 0);
}

TEST_F(CompanyAtTheWallTest, AShutGateIsADoorOnlyToItsOwnSide) {
  run(0.5);
  auto& grid = *NavGrid::get_pathfinder();
  auto const outside = grid.world_to_grid(0.5F, 20.0F);
  auto const inside = grid.world_to_grid(0.5F, -10.0F);
  auto const end_for = [&](int doors_of) {
    return grid
        .find_path(outside,
                   inside,
                   Game::Systems::Pathfinding::Passability::Light,
                   0.0F,
                   doors_of)
        .back();
  };
  EXPECT_EQ(end_for(k_garrison), inside);
  EXPECT_NE(end_for(k_attacker), inside);
  EXPECT_NE(end_for(0), inside) << "a chase does not open a gate";
}

TEST_F(CompanyAtTheWallTest, TheGroundAroundASpotInsideTheWallIsInsideTheWall) {
  Game::Systems::GroundAround ground(*NavGrid::get_pathfinder(),
                                     k_just_inside,
                                     Game::Systems::Pathfinding::Passability::Light);
  EXPECT_TRUE(ground.holds(k_just_inside + QVector3D(6.0F, 0.0F, -2.0F)));
  EXPECT_FALSE(ground.holds(k_just_inside + QVector3D(0.0F, 0.0F, 8.0F)))
      << "over the wall is near only as the crow flies";

  std::size_t inside = 0;
  auto place = ground.nth(0);
  while (place && !ground.is_beyond_a_gateway(*place)) {
    ASSERT_LT(place->z(), k_south_wall);
    place = ground.nth(++inside);
  }
  EXPECT_TRUE(place) << "the far side of the gate is ground too, if the last";
  EXPECT_GT(inside, 1000U);
}
