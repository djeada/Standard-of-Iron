#include <QDir>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"

// The two promises a company makes about the men drawn in it, measured from
// outside: nobody is left behind, and a company that has stopped stands still.
// The scenes are taken from a player's skirmish on Amber Delta, where a hired
// horse company rode from the mercenary camp past the camp statue into the
// corner of a palisade: one rider stayed at the statue and the other five
// trotted on the spot against the wall for as long as the game ran.

namespace {

using Engine::Core::EntityID;
using Game::Session::SessionContext;
using Game::Systems::NavGrid;
using Game::Units::SpawnType;

constexpr int k_owner = 1;

struct WallPiece {
  float x;
  float z;
  float yaw;
};

// The palisade the player had raised, as the save recorded it.
constexpr WallPiece k_palisade[] = {
    {-124.0F, -106.0F, 0.0F},
    {-122.0F, -106.0F, 0.0F},
    {-120.0F, -106.0F, 0.0F},
    {-118.0F, -106.0F, 0.0F},
    {-116.0F, -106.0F, 0.0F},
    {-114.0F, -106.0F, 90.0F},
    {-114.0F, -108.0F, 90.0F},
    {-114.0F, -110.0F, 90.0F},
    {-114.0F, -112.0F, -90.0F},
    {-112.0F, -112.0F, 180.0F},
};

constexpr QVector3D k_mercenary_camp(-103.5F, 0.0F, -122.0F);
constexpr QVector3D k_palisade_corner(-117.2F, 0.0F, -109.4F);

struct Conduct {
  // Longest unbroken spell any one soldier spent out of his company.
  float longest_astray_seconds{0.0F};
  float worst_stray{0.0F};
  // Soldier-seconds spent moving after the company had come to rest.
  float restless_soldier_seconds{0.0F};
  float worst_restless_speed{0.0F};
  float rest_seconds{0.0F};
  bool arrived{false};
};

class SoldierKeepUp : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
  }

  void TearDown() override {
    m_handles.clear();
    m_scope.reset();
    m_session.reset();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  auto open_map(const char* file) -> bool {
    Game::Map::MapDefinition map;
    QString error;
    if (!Game::Map::MapLoader::load_from_json_file(
            QDir(QStringLiteral("assets/maps")).filePath(QString::fromLatin1(file)),
            map,
            &error)) {
      ADD_FAILURE() << error.toStdString();
      return false;
    }
    map.structures.clear();
    map.spawns.clear();
    m_session = std::make_unique<SessionContext>();
    m_session->world().set_presentation_enabled(true);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    m_session->owners().register_owner_with_id(
        k_owner, Game::Systems::OwnerType::Player, "carthage");
    m_session->owners().set_owner_team(k_owner, 1);
    Game::Systems::initialize_default_content(m_session->nations());
    Game::Systems::register_runtime_systems(m_session->world());
    m_session->terrain().initialize(map);
    NavGrid::initialize(map.grid.width, map.grid.height);
    NavGrid::get_pathfinder()->update_navigation_grid();
    return true;
  }

  auto spawn(SpawnType type,
             Game::Systems::NationID nation,
             const QVector3D& at,
             float yaw = 0.0F) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = at;
    params.player_id = k_owner;
    params.spawn_type = type;
    params.rotation_y = yaw;
    params.nation_id = nation;
    auto unit = m_factory->create(type, m_session->world(), params);
    if (!unit) {
      return 0;
    }
    EntityID const id = unit->id();
    m_handles.push_back(std::move(unit));
    return id;
  }

  void raise_the_palisade() {
    for (auto const& piece : k_palisade) {
      ASSERT_NE(spawn(SpawnType::WallSegment,
                      Game::Systems::NationID::Carthage,
                      QVector3D(piece.x, 0.0F, piece.z),
                      piece.yaw),
                0U);
    }
    auto* pathfinder = NavGrid::get_pathfinder();
    pathfinder->mark_navigation_grid_dirty();
    pathfinder->update_navigation_grid();
  }

  void order_to(const std::vector<EntityID>& units, const QVector3D& target) {
    auto const plan = Game::Systems::CommandService::plan_ground_move(
        m_session->world(), units, target);
    Game::Command::Move order;
    order.units = units;
    order.targets = plan.target_positions();
    order.facing_angles = plan.facing_angles();
    order.kind = Game::Systems::MoveOrderKind::PlayerMove;
    order.preserve_formation_mode = plan.preserve_formation_mode;
    Game::Command::submit(m_session->world(),
                          Game::Command::Source::LocalPlayer,
                          k_owner,
                          std::move(order));
  }

  // How far a soldier may stand from his company's centre and still be in it.
  [[nodiscard]] auto company_reach(EntityID id) -> float {
    auto* entity = m_session->world().get_entity(id);
    auto const layout = Game::Systems::FormationCombat::resolve_layout(*entity);
    float reach = 0.0F;
    for (auto const& slot : layout.all_slots) {
      reach = std::max(reach, std::hypot(slot.local_x, slot.local_z));
    }
    return reach;
  }

  auto watch(const std::vector<EntityID>& units, double seconds) -> Conduct {
    constexpr float k_astray_margin = 3.0F;
    constexpr float k_settle_seconds = 6.0F;
    constexpr float k_still_speed = 0.08F;
    Conduct conduct;
    std::map<std::pair<EntityID, int>, float> astray;
    std::map<std::pair<EntityID, int>, std::pair<float, float>> last;
    struct Stand {
      float x{0.0F};
      float z{0.0F};
      float yaw{0.0F};
    };
    std::map<EntityID, Stand> stand;
    std::map<EntityID, float> resting;
    std::map<EntityID, float> reach;
    for (auto const id : units) {
      reach[id] = company_reach(id);
    }
    double const step = m_session->clock().tick_seconds();
    auto const dt = static_cast<float>(step);
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      m_session->clock().advance(step);
      while (m_session->clock().consume_tick()) {
        m_session->world().update(dt);
      }
      bool all_resting = true;
      for (auto const id : units) {
        auto& world = m_session->world();
        auto const* transform = world.try_get<Engine::Core::TransformComponent>(id);
        auto const* movement = world.try_get<Engine::Core::MovementComponent>(id);
        auto const* formation =
            world.try_get<Engine::Core::FormationPresentationComponent>(id);
        if (transform == nullptr || movement == nullptr || formation == nullptr) {
          continue;
        }
        // A halted rank still has to step aside for friends crossing it.
        // Measure the crossing from the other company's order and motion,
        // independently of the soldiers being checked.
        const auto passing = [&](EntityID other) {
          if (other == id) {
            return false;
          }
          const auto* order = world.try_get<Engine::Core::MovementComponent>(other);
          const auto* at = world.try_get<Engine::Core::TransformComponent>(other);
          return order != nullptr && at != nullptr && order->get_has_target() &&
                 std::hypot(order->get_vx(), order->get_vz()) > k_still_speed &&
                 std::hypot(transform->position.x - at->position.x,
                            transform->position.z - at->position.z) <
                     reach[id] + reach[other];
        };
        auto& stood = stand[id];
        bool const company_still =
            !movement->get_has_target() &&
            std::hypot(transform->position.x - stood.x,
                       transform->position.z - stood.z) < 1.0e-4F &&
            std::abs(transform->rotation.y - stood.yaw) < 1.0e-3F;
        stood = {transform->position.x, transform->position.z, transform->rotation.y};
        float& rested = resting[id];
        rested = company_still && std::ranges::none_of(units, passing) ? rested + dt : 0.0F;
        all_resting = all_resting && !movement->get_has_target();
        bool const at_rest = rested >= k_settle_seconds;
        for (auto const& soldier : formation->soldiers) {
          if (!soldier.alive || !soldier.world_motion_valid) {
            continue;
          }
          auto const key = std::make_pair(id, static_cast<int>(soldier.slot_index));
          float const from_centre = std::hypot(soldier.world_x - transform->position.x,
                                               soldier.world_z - transform->position.z);
          float const stray = from_centre - reach[id];
          conduct.worst_stray = std::max(conduct.worst_stray, stray);
          float& spell = astray[key];
          spell = stray > k_astray_margin ? spell + dt : 0.0F;
          conduct.longest_astray_seconds =
              std::max(conduct.longest_astray_seconds, spell);
          float speed = 0.0F;
          if (auto const found = last.find(key); found != last.end()) {
            speed = std::hypot(soldier.world_x - found->second.first,
                               soldier.world_z - found->second.second) /
                    dt;
          }
          last[key] = {soldier.world_x, soldier.world_z};
          float const declared =
              std::hypot(soldier.world_velocity_x, soldier.world_velocity_z);
          bool const restless =
              speed > k_still_speed || declared > k_still_speed || soldier.reforming;
          if (at_rest && restless) {
            if (static_cast<int>(elapsed * 60) % 12 == 0) {
              std::printf("[drift] %d slot %d t=%.1f rest=%.1f pos=(%.2f,%.2f) goal=(%.2f,%.2f) v=%.2f (%.2f) offset=(%.2f,%.2f) reforming=%d\n",
                          static_cast<int>(id), soldier.slot_index, elapsed, rested, soldier.world_x, soldier.world_z, soldier.goal_x, soldier.goal_z, speed, declared, soldier.crowd_offset_x,soldier.crowd_offset_z, int(soldier.reforming));
            }
            conduct.restless_soldier_seconds += dt;
            conduct.worst_restless_speed =
                std::max({conduct.worst_restless_speed, speed, declared});
          }
        }
        if (at_rest) {
          conduct.rest_seconds += dt;
        }
      }
      conduct.arrived = conduct.arrived || all_resting;
    }
    return conduct;
  }

  static void report(const char* scene, const Conduct& conduct) {
    std::printf("[keepup] %s: longest_astray=%.1fs worst_stray=%.1fm "
                "restless=%.1f soldier-s over %.0fs at rest (worst %.2f m/s) "
                "arrived=%d\n",
                scene,
                conduct.longest_astray_seconds,
                conduct.worst_stray,
                conduct.restless_soldier_seconds,
                conduct.rest_seconds,
                conduct.worst_restless_speed,
                conduct.arrived ? 1 : 0);
  }

  static void expect_good_conduct(const Conduct& conduct) {
    EXPECT_TRUE(conduct.arrived) << "the company never finished its move";
    EXPECT_LT(conduct.longest_astray_seconds, 3.0F)
        << "a soldier was left behind by his company";
    EXPECT_LT(conduct.restless_soldier_seconds, 1.0F)
        << "soldiers kept moving after their company had stopped";
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
  std::vector<std::unique_ptr<Game::Units::Unit>> m_handles;
};

TEST_F(SoldierKeepUp, HiredHorseRideFromTheCampIntoThePalisadeCorner) {
  ASSERT_TRUE(open_map("map_amber_delta.json"));
  raise_the_palisade();
  auto const riders = spawn(
      SpawnType::MountedSwordsman, Game::Systems::NationID::Gauls, k_mercenary_camp);
  ASSERT_NE(riders, 0U);
  watch({riders}, 1.0);
  order_to({riders}, k_palisade_corner);
  auto const conduct = watch({riders}, 60.0);
  report("horse into the palisade corner", conduct);
  expect_good_conduct(conduct);
}

TEST_F(SoldierKeepUp, FootCompaniesMarchFromTheCampIntoThePalisadeCorner) {
  ASSERT_TRUE(open_map("map_amber_delta.json"));
  raise_the_palisade();
  for (auto const type :
       {SpawnType::Swordsman, SpawnType::Spearman, SpawnType::Archer}) {
    SCOPED_TRACE(Game::Units::spawn_typeToString(type));
    auto const company =
        spawn(type, Game::Systems::NationID::Carthage, k_mercenary_camp);
    ASSERT_NE(company, 0U);
    watch({company}, 1.0);
    order_to({company}, k_palisade_corner);
    auto const conduct = watch({company}, 60.0);
    report(Game::Units::spawn_typeToString(type).c_str(), conduct);
    expect_good_conduct(conduct);
    // Clear the corner for the next company.
    order_to({company}, QVector3D(-140.0F, 0.0F, -150.0F));
    watch({company}, 30.0);
  }
}

TEST_F(SoldierKeepUp, AnArmyCrossesTheCampAndBackWithoutLosingAMan) {
  ASSERT_TRUE(open_map("map_amber_delta.json"));
  raise_the_palisade();
  std::vector<EntityID> army;
  int file = 0;
  for (auto const type : {SpawnType::MountedSwordsman,
                          SpawnType::Swordsman,
                          SpawnType::Spearman,
                          SpawnType::Archer,
                          SpawnType::HorseSpearman}) {
    auto const id =
        spawn(type,
              Game::Systems::NationID::Carthage,
              QVector3D(-100.0F + 7.0F * static_cast<float>(file), 0.0F, -135.0F));
    ASSERT_NE(id, 0U);
    army.push_back(id);
    ++file;
  }
  watch(army, 1.0);
  Conduct worst;
  const QVector3D legs[] = {QVector3D(-126.0F, 0.0F, -112.0F),
                            QVector3D(-98.0F, 0.0F, -108.0F),
                            QVector3D(-112.0F, 0.0F, -140.0F)};
  for (auto const& leg : legs) {
    order_to(army, leg);
    auto const conduct = watch(army, 45.0);
    report("army leg", conduct);
    worst.longest_astray_seconds =
        std::max(worst.longest_astray_seconds, conduct.longest_astray_seconds);
    worst.restless_soldier_seconds += conduct.restless_soldier_seconds;
    worst.arrived = conduct.arrived;
    EXPECT_TRUE(conduct.arrived) << "the army never finished a leg";
    EXPECT_GT(conduct.rest_seconds, 0.0F) << "no settled ranks were observed";
  }
  EXPECT_LT(worst.longest_astray_seconds, 3.0F)
      << "a soldier was left behind by his company";
  EXPECT_LT(worst.restless_soldier_seconds, 3.0F)
      << "soldiers kept moving after their company had stopped";
}

} // namespace
