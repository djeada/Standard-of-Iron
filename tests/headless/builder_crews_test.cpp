#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <numbers>
#include <vector>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/core/component.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/game_config.h"
#include "game/map/map_definition.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/combat_system/damage_processor.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/build_site.h"
#include "game/systems/economy/construction_cost_catalog.h"
#include "game/systems/economy/production_system_shared_site.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/structure_placement_service.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "game/units/squad.h"

namespace {

using Engine::Core::EntityID;
using Game::Session::SessionContext;

constexpr int k_player = 1;
constexpr int k_rival = 2;
constexpr int k_map_size = 96;

class BuilderCrewsTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NavGrid::initialize(k_map_size, k_map_size);
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);

    m_session = std::make_unique<SessionContext>();
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
    Game::Systems::NavGrid::initialize(k_map_size, k_map_size);
    auto& owners = m_session->owners();
    owners.register_owner_with_id(k_player, Game::Systems::OwnerType::Player, "blue");
    owners.set_owner_team(k_player, 1);
    Game::Systems::initialize_default_content(m_session->nations());
    Game::Systems::register_runtime_systems(m_session->world());

    Game::Map::MapDefinition map_definition;
    map_definition.grid.width = k_map_size;
    map_definition.grid.height = k_map_size;
    map_definition.grid.tile_size = 1.0F;
    m_session->terrain().initialize(map_definition);
  }

  void TearDown() override {
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    m_scope.reset();
    m_session.reset();
  }

  auto spawn(Game::Units::SpawnType type,
             int grid_x,
             int grid_z,
             int owner_id = k_player) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = Game::Systems::NavGrid::grid_to_world({grid_x, grid_z});
    params.player_id = owner_id;
    params.spawn_type = type;
    params.is_initial_spawn = true;
    auto unit = m_factory->create(type, m_session->world(), params);
    return unit ? unit->id() : 0;
  }

  auto spawn_builder(int grid_x, int grid_z, int owner_id = k_player) -> EntityID {
    return spawn(Game::Units::SpawnType::Builder, grid_x, grid_z, owner_id);
  }

  auto spawn_squad(int grid_x, int grid_z, int owner_id = k_player) -> EntityID {
    return spawn(Game::Units::SpawnType::Spearman, grid_x, grid_z, owner_id);
  }

  void load(EntityID crew, int amount) {
    m_session->world()
        .get_entity(crew)
        ->add_component<Engine::Core::ResourceCarryComponent>()
        ->amounts.add(Game::Systems::ResourceType::Wood, amount);
  }

  auto builder_of(EntityID id) -> Engine::Core::BuilderProductionComponent* {
    return m_session->world().try_get<Engine::Core::BuilderProductionComponent>(id);
  }

  auto count_of(Game::Units::SpawnType type) -> int {
    int count = 0;
    for (auto* entity :
         m_session->world().collect_entities_with<Engine::Core::UnitComponent>()) {
      if (entity->get_component<Engine::Core::UnitComponent>()->spawn_type == type) {
        ++count;
      }
    }
    return count;
  }

  auto position_of(EntityID id) -> QVector3D {
    const auto* t = m_session->world().try_get<Engine::Core::TransformComponent>(id);
    return t == nullptr ? QVector3D() : QVector3D(t->position.x, 0.0F, t->position.z);
  }

  auto closest_pair(const std::vector<EntityID>& crews) -> float {
    float closest = 1.0e9F;
    for (std::size_t i = 0; i < crews.size(); ++i) {
      for (std::size_t j = i + 1; j < crews.size(); ++j) {
        closest =
            std::min(closest, (position_of(crews[i]) - position_of(crews[j])).length());
      }
    }
    return closest;
  }

  auto tree_at(float x, float z) -> std::uint64_t {
    Game::Map::WorldProp tree;
    tree.type = Game::Map::WorldProp::Type::PineTree;
    return m_session->terrain().add_world_prop_at_world(tree, x, z);
  }

  void gather(EntityID crew) {
    ASSERT_TRUE(Game::Command::submit(
        m_session->world(),
        Game::Command::Source::LocalPlayer,
        k_player,
        Game::Command::SetAutoGather{
            .units = {crew}, .active = true, .priority_product_type = "cut_tree"}));
  }

  void fell(EntityID crew) {
    auto& world = m_session->world();
    Game::Systems::Combat::deal_damage(&world, world.get_entity(crew), 100000, 0);
  }

  auto wood() -> int {
    return m_session->economy().get(k_player, Game::Systems::ResourceType::Wood);
  }

  void run(double seconds) {
    const double tick = m_session->clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < seconds; elapsed += tick) {
      step();
    }
  }

  void step() {
    const double tick = m_session->clock().tick_seconds();
    m_session->clock().advance(tick);
    while (m_session->clock().consume_tick()) {
      m_session->world().update(static_cast<float>(tick));
    }
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
};

TEST_F(BuilderCrewsTest, EveryCrewInTheOrderWorksTheSiteAndOneHouseRises) {
  const std::vector<EntityID> crews{
      spawn_builder(30, 40), spawn_builder(30, 48), spawn_builder(30, 56)};
  for (const auto id : crews) {
    ASSERT_NE(id, 0U);
  }
  auto& economy = m_session->economy();
  economy.add(k_player, Game::Systems::ResourceType::Wood, 500);
  economy.add(k_player, Game::Systems::ResourceType::Stone, 500);
  economy.add(k_player, Game::Systems::ResourceType::Gold, 500);

  const QVector3D site = Game::Systems::NavGrid::grid_to_world({48, 48});
  ASSERT_TRUE(Game::Command::submit(
      m_session->world(),
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = crews, .construction_type = "home", .site = site}));

  const float one_crew_seconds = Game::Systems::construction_build_time("home");
  const double tick = m_session->clock().tick_seconds();
  int most_at_work = 0;
  float farthest_from_site = 0.0F;
  double built_after = -1.0;
  int wood_after_order = -1;
  for (double elapsed = 0.0; elapsed < 180.0; elapsed += tick) {
    step();
    if (wood_after_order < 0) {
      wood_after_order = economy.get(k_player, Game::Systems::ResourceType::Wood);
    }
    int at_work = 0;
    for (const auto id : crews) {
      const auto* builder = builder_of(id);
      if (builder != nullptr && builder->at_construction_site && builder->in_progress) {
        ++at_work;
      }
    }
    most_at_work = std::max(most_at_work, at_work);
    for (const auto id : crews) {
      const auto* builder = builder_of(id);
      if (builder != nullptr && builder->at_construction_site && builder->in_progress) {
        const QVector3D at = position_of(id);
        farthest_from_site = std::max(farthest_from_site,
                                      std::hypot(at.x() - site.x(), at.z() - site.z()));
      }
    }
    if (built_after < 0.0 && count_of(Game::Units::SpawnType::Home) > 0) {
      built_after = elapsed;
    }
    if (built_after >= 0.0 && elapsed > built_after + 10.0) {
      break;
    }
  }

  EXPECT_EQ(most_at_work, static_cast<int>(crews.size()))
      << "every crew named in the order must reach the site and work it";
  EXPECT_LT(farthest_from_site, 0.5F)
      << "a crew worked the house from beside it instead of standing on it";
  EXPECT_EQ(count_of(Game::Units::SpawnType::Home), 1);
  ASSERT_GE(built_after, 0.0) << "the house was never finished";
  EXPECT_LT(built_after, one_crew_seconds + 30.0);
  EXPECT_EQ(economy.get(k_player, Game::Systems::ResourceType::Wood), wood_after_order)
      << "finishing must not refund what the order paid";
  for (const auto id : crews) {
    const auto* builder = builder_of(id);
    ASSERT_NE(builder, nullptr);
    EXPECT_FALSE(builder->has_construction_site) << "crew " << id << " never let go";
    EXPECT_FALSE(builder->in_progress);
  }
}

TEST_F(BuilderCrewsTest, ACrewWalksOntoItsSiteAndToItsPostsWithoutJumping) {
  const EntityID crew = spawn_builder(30, 48);
  ASSERT_NE(crew, 0U);
  auto& economy = m_session->economy();
  economy.add(k_player, Game::Systems::ResourceType::Wood, 500);
  economy.add(k_player, Game::Systems::ResourceType::Stone, 500);
  economy.add(k_player, Game::Systems::ResourceType::Gold, 500);

  const QVector3D site = Game::Systems::NavGrid::grid_to_world({48, 48});
  ASSERT_TRUE(Game::Command::submit(
      m_session->world(),
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = {crew}, .construction_type = "home", .site = site}));

  auto& world = m_session->world();
  const double tick = m_session->clock().tick_seconds();
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(crew);
  const float stride = unit->speed * static_cast<float>(tick) * 2.0F + 0.02F;
  QVector3D last_root = position_of(crew);
  std::vector<std::pair<float, float>> last_men;
  float worst_root_jump = 0.0F;
  float worst_man_jump = 0.0F;
  float progress_while_walking = 0.0F;
  float fastest_man = 0.0F;
  bool worked = false;
  for (double elapsed = 0.0; elapsed < 60.0; elapsed += tick) {
    step();
    const QVector3D root = position_of(crew);
    worst_root_jump = std::max(worst_root_jump, (root - last_root).length());
    last_root = root;

    const auto* builder = builder_of(crew);
    const auto* formation =
        world.try_get<Engine::Core::FormationPresentationComponent>(crew);
    bool any_walking = false;
    if (formation != nullptr) {
      if (last_men.size() != formation->soldiers.size()) {
        last_men.clear();
        for (const auto& man : formation->soldiers) {
          last_men.emplace_back(man.world_x, man.world_z);
        }
      }
      for (std::size_t i = 0; i < formation->soldiers.size(); ++i) {
        const auto& man = formation->soldiers[i];
        if (!man.alive || !man.world_motion_valid) {
          continue;
        }
        const float moved = std::hypot(man.world_x - last_men[i].first,
                                       man.world_z - last_men[i].second);
        last_men[i] = {man.world_x, man.world_z};
        worst_man_jump = std::max(worst_man_jump, moved);
        const float speed = moved / static_cast<float>(tick);
        if (builder != nullptr && builder->in_progress) {
          fastest_man = std::max(fastest_man, speed);
        }
        any_walking = any_walking || speed > 0.5F;
      }
    }
    if (builder != nullptr && builder->at_construction_site && builder->in_progress) {
      worked = true;
      if (any_walking && builder->build_time > 0.0F) {
        progress_while_walking =
            std::max(progress_while_walking,
                     1.0F - builder->time_remaining / builder->build_time);
      }
    }
    if (count_of(Game::Units::SpawnType::Home) > 0) {
      break;
    }
  }

  ASSERT_TRUE(worked) << "the crew never started on the house";
  EXPECT_LE(fastest_man, unit->speed * 1.05F)
      << "a builder ran " << fastest_man << " m/s to his post";
  EXPECT_LE(worst_root_jump, stride)
      << "the crew jumped " << worst_root_jump << " m in one tick onto its site";
  EXPECT_LE(worst_man_jump, stride)
      << "a builder jumped " << worst_man_jump << " m in one tick to his post";
  EXPECT_LT(progress_while_walking, 0.01F)
      << "the house rose while the crew was still walking to its posts";
}

TEST_F(BuilderCrewsTest, ACrewThatCannotWalkStraightToItsTreeWorksFromWhereItStands) {
  const EntityID crew = spawn_builder(44, 48);
  ASSERT_NE(crew, 0U);
  const QVector3D start = position_of(crew);
  const QVector3D tree_spot(start.x() + 4.0F, 0.0F, start.z());
  const auto tree = tree_at(tree_spot.x(), tree_spot.z());
  m_session->building_collision().register_footprint(
      {start.x() + 2.0F, start.z(), 1.0F, 4.0F, k_player, 9999U});
  if (auto* pathfinder = Game::Systems::NavGrid::get_pathfinder()) {
    pathfinder->update_navigation_grid();
  }
  ASSERT_TRUE(
      Game::Command::submit(m_session->world(),
                            Game::Command::Source::LocalPlayer,
                            k_player,
                            Game::Command::StartHarvest{.units = {crew},
                                                        .construction_type = "cut_tree",
                                                        .resource_target = tree,
                                                        .site = tree_spot}));

  const double tick = m_session->clock().tick_seconds();
  QVector3D last = position_of(crew);
  QVector3D heading;
  int reversals = 0;
  bool worked = false;
  for (double elapsed = 0.0; elapsed < 20.0; elapsed += tick) {
    step();
    const QVector3D at = position_of(crew);
    const QVector3D moved = at - last;
    last = at;
    if (moved.length() > 0.001F) {
      if (QVector3D::dotProduct(moved.normalized(), heading) < -0.5F) {
        ++reversals;
      }
      heading = moved.normalized();
    }
    const auto* builder = builder_of(crew);
    worked = worked || (builder->at_construction_site && builder->in_progress);
  }

  EXPECT_TRUE(worked) << "the crew never set to work on a tree within its reach";
  EXPECT_LE(reversals, 2)
      << "the crew jittered back and forth " << reversals
      << " times between its tree and the ground it cannot stand on";
  EXPECT_NE(builder_of(crew)->fault, Engine::Core::BuilderTaskFault::Unreachable);
}

TEST_F(BuilderCrewsTest, AHouseCannotBeOrderedOnTopOfRivalTroops) {

  const EntityID crew = spawn_builder(48, 48);
  const EntityID squad = spawn_squad(50, 48, k_rival);
  ASSERT_NE(crew, 0U);
  ASSERT_NE(squad, 0U);
  auto& economy = m_session->economy();
  economy.add(k_player, Game::Systems::ResourceType::Wood, 500);
  economy.add(k_player, Game::Systems::ResourceType::Stone, 500);

  const QVector3D site = Game::Systems::NavGrid::grid_to_world({48, 48});
  EXPECT_TRUE(Game::Systems::troops_stand_on(m_session->world(),
                                             "home",
                                             site.x(),
                                             site.z(),
                                             0.0F,
                                             {&crew, 1},
                                             false,
                                             k_player));
  EXPECT_EQ(
      Game::Systems::StructurePlacementService::ground_ruling(
          m_session->world(), "home", site.x(), site.z(), 0.0F, {&crew, 1}, k_player),
      Game::Systems::PlacementRuling::BlockedByTroops)
      << "a rival squad on the site must still refuse it";
  ASSERT_TRUE(Game::Command::submit(
      m_session->world(),
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = {crew}, .construction_type = "home", .site = site}));
  step();

  const auto* builder = builder_of(crew);
  ASSERT_NE(builder, nullptr);
  EXPECT_FALSE(builder->has_construction_site)
      << "the house was ordered on ground a rival squad is standing on";

  const QVector3D clear = Game::Systems::NavGrid::grid_to_world({70, 48});
  EXPECT_FALSE(Game::Systems::troops_stand_on(
      m_session->world(), "home", clear.x(), clear.z(), 0.0F, {&crew, 1}))
      << "open ground away from the squad must stay buildable";
}

TEST_F(BuilderCrewsTest, OwnTroopsOnTheSiteStepAsideForTheHouse) {

  const EntityID crew = spawn_builder(48, 48);
  const EntityID squad = spawn_squad(50, 48);
  ASSERT_NE(crew, 0U);
  ASSERT_NE(squad, 0U);
  auto& economy = m_session->economy();
  economy.add(k_player, Game::Systems::ResourceType::Wood, 500);
  economy.add(k_player, Game::Systems::ResourceType::Stone, 500);

  const QVector3D site = Game::Systems::NavGrid::grid_to_world({48, 48});
  ASSERT_TRUE(Game::Systems::troops_stand_on(
      m_session->world(), "home", site.x(), site.z(), 0.0F, {&crew, 1}))
      << "the squad is meant to start on the footprint";
  EXPECT_EQ(
      Game::Systems::StructurePlacementService::ground_ruling(
          m_session->world(), "home", site.x(), site.z(), 0.0F, {&crew, 1}, k_player),
      Game::Systems::PlacementRuling::Ok)
      << "the player was refused a site only his own men stand on";
  ASSERT_TRUE(Game::Command::submit(
      m_session->world(),
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = {crew}, .construction_type = "home", .site = site}));
  step();

  const auto* builder = builder_of(crew);
  ASSERT_NE(builder, nullptr);
  EXPECT_TRUE(builder->has_construction_site)
      << "the house was not ordered although only the player's own squad stood there";

  const double tick = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 15.0; elapsed += tick) {
    step();
  }
  EXPECT_TRUE(
      Game::Systems::troops_to_step_aside(
          m_session->world(), "home", site.x(), site.z(), 0.0F, {&crew, 1}, k_player)
          .empty())
      << "the squad was never moved off the house footprint";
}

TEST_F(BuilderCrewsTest, CrewsSentToOneTreeSpreadOverTheGroveApart) {
  const std::vector<EntityID> crews{
      spawn_builder(40, 46), spawn_builder(40, 48), spawn_builder(40, 50)};
  std::vector<std::uint64_t> grove;
  for (int i = 0; i < 6; ++i) {
    const QVector3D spot =
        Game::Systems::NavGrid::grid_to_world({52 + (i % 3) * 2, 46 + (i / 3) * 2});
    grove.push_back(tree_at(spot.x(), spot.z()));
  }
  const QVector3D first = Game::Systems::NavGrid::grid_to_world({52, 46});
  ASSERT_TRUE(Game::Command::submit(
      m_session->world(),
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartHarvest{.units = crews,
                                  .construction_type = "cut_tree",
                                  .resource_target = grove.front(),
                                  .site = first}));

  float closest = 1.0e9F;
  int most_working = 0;
  const double tick = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 40.0; elapsed += tick) {
    step();
    int working = 0;
    for (const auto id : crews) {
      const auto* builder = builder_of(id);
      working += builder != nullptr && builder->at_construction_site ? 1 : 0;
    }
    most_working = std::max(most_working, working);
    if (working == static_cast<int>(crews.size())) {
      closest = std::min(closest, closest_pair(crews));
    }
  }
  EXPECT_EQ(most_working, static_cast<int>(crews.size()))
      << "crews in one gather order stood idle while free trees stood beside the one "
         "clicked";
  EXPECT_GE(closest, 1.5F) << "two crews gathered standing on the same tree";
}

TEST_F(BuilderCrewsTest, AHalfCrewGathersFarSlowerThanAWholeOne) {
  auto pace_of = [this](int men_divisor, int grid_z) {
    const EntityID crew = spawn_builder(40, grid_z);
    auto* unit = m_session->world().try_get<Engine::Core::UnitComponent>(crew);
    unit->squad_strength =
        Game::Units::squad_establishment(unit->spawn_type) / men_divisor;
    const QVector3D spot = Game::Systems::NavGrid::grid_to_world({44, grid_z});
    const auto tree = tree_at(spot.x(), spot.z());
    Game::Command::submit(m_session->world(),
                          Game::Command::Source::LocalPlayer,
                          k_player,
                          Game::Command::StartHarvest{.units = {crew},
                                                      .construction_type = "cut_tree",
                                                      .resource_target = tree,
                                                      .site = spot});
    auto* builder = builder_of(crew);
    for (int i = 0;
         i < 1200 && !(builder->at_construction_site && builder->in_progress &&
                       builder->time_remaining < builder->build_time);
         ++i) {
      step();
    }
    const float before = builder->time_remaining;
    run(2.0);
    return (before - builder->time_remaining) / 2.0F;
  };
  const float whole = pace_of(1, 30);
  const float half = pace_of(2, 60);
  ASSERT_GT(whole, 0.0F) << "the whole crew never started gathering";
  EXPECT_NEAR(whole, 1.0F, 0.05F);
  EXPECT_LT(half, whole * 0.40F)
      << "half a crew gathered at " << half << " of a whole crew's " << whole
      << "; splitting a crew must not multiply what it gathers";
  EXPECT_GT(Game::Systems::construction_build_time("cut_tree"), 11.0F)
      << "gathering takes twice as long as it did";
}

TEST_F(BuilderCrewsTest, ACrewDeployedWithTheArmyLeavesItToRaiseAHouse) {
  const EntityID crew = spawn_builder(30, 48);
  const std::vector<EntityID> army{crew, spawn_squad(30, 52), spawn_squad(30, 44)};
  for (const auto id : army) {
    ASSERT_NE(id, 0U);
  }
  auto& world = m_session->world();
  Game::Command::DeployFormation deploy;
  deploy.units = army;
  deploy.anchor = Game::Systems::NavGrid::grid_to_world({34, 48});
  deploy.spacing = Game::GameConfig::instance().gameplay().formation_spacing_default;
  ASSERT_TRUE(Game::Command::submit(
      world, Game::Command::Source::LocalPlayer, k_player, deploy));
  run(15.0);
  auto& registry = Game::Formation::ArmyFormationRegistry::for_world(world);
  ASSERT_NE(registry.group_of(crew), Game::Formation::k_invalid_group)
      << "the crew must start in the army's formation like the tutorial's";

  auto& economy = m_session->economy();
  economy.add(k_player, Game::Systems::ResourceType::Wood, 500);
  economy.add(k_player, Game::Systems::ResourceType::Stone, 500);
  const int wood_before = economy.get(k_player, Game::Systems::ResourceType::Wood);
  const QVector3D site = Game::Systems::NavGrid::grid_to_world({34, 66});
  ASSERT_TRUE(Game::Command::submit(
      world,
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = {crew}, .construction_type = "home", .site = site}));

  const double tick = m_session->clock().tick_seconds();
  bool worked = false;
  for (double elapsed = 0.0; elapsed < 90.0; elapsed += tick) {
    step();
    const auto* builder = builder_of(crew);
    worked = worked || (builder->at_construction_site && builder->in_progress);
    if (count_of(Game::Units::SpawnType::Home) > 0) {
      break;
    }
  }
  const auto* builder = builder_of(crew);
  EXPECT_TRUE(worked) << "the crew never reached its site; fault "
                      << static_cast<int>(builder->fault);
  EXPECT_EQ(count_of(Game::Units::SpawnType::Home), 1)
      << "a paid-for house was never raised";
  EXPECT_LT(economy.get(k_player, Game::Systems::ResourceType::Wood), wood_before);
  EXPECT_EQ(registry.group_of(crew), Game::Formation::k_invalid_group)
      << "the army kept a builder sent to work as one of its slots";
}

TEST_F(BuilderCrewsTest, AnAbandonedHouseRefundsWhatTheOrderPaid) {
  const EntityID crew = spawn_builder(30, 48);
  ASSERT_NE(crew, 0U);
  auto& world = m_session->world();
  auto& economy = m_session->economy();
  economy.add(k_player, Game::Systems::ResourceType::Wood, 500);
  economy.add(k_player, Game::Systems::ResourceType::Stone, 500);
  const int wood_before = economy.get(k_player, Game::Systems::ResourceType::Wood);
  const int stone_before = economy.get(k_player, Game::Systems::ResourceType::Stone);
  const QVector3D site = Game::Systems::NavGrid::grid_to_world({40, 48});
  ASSERT_TRUE(Game::Command::submit(
      world,
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = {crew}, .construction_type = "home", .site = site}));
  step();
  ASSERT_LT(economy.get(k_player, Game::Systems::ResourceType::Wood), wood_before)
      << "the order never paid for the house";

  const double tick = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0 && !builder_of(crew)->at_construction_site;
       elapsed += tick) {
    step();
  }
  ASSERT_TRUE(builder_of(crew)->at_construction_site);
  auto* transform = world.try_get<Engine::Core::TransformComponent>(crew);
  const QVector3D away = Game::Systems::NavGrid::grid_to_world({20, 48});
  transform->position.x = away.x();
  transform->position.z = away.z();
  step();

  const auto* builder = builder_of(crew);
  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_EQ(builder->fault, Engine::Core::BuilderTaskFault::Interrupted)
      << "the player must be told the house was abandoned";
  EXPECT_EQ(economy.get(k_player, Game::Systems::ResourceType::Wood), wood_before)
      << "an abandoned house kept the wood it was paid";
  EXPECT_EQ(economy.get(k_player, Game::Systems::ResourceType::Stone), stone_before);

  ASSERT_TRUE(Game::Command::submit(
      world,
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = {crew}, .construction_type = "home", .site = site}));
  step();
  ASSERT_LT(economy.get(k_player, Game::Systems::ResourceType::Wood), wood_before);
  const QVector3D tree_spot = Game::Systems::NavGrid::grid_to_world({20, 30});
  ASSERT_TRUE(Game::Command::submit(
      world,
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartHarvest{.units = {crew},
                                  .construction_type = "cut_tree",
                                  .resource_target =
                                      tree_at(tree_spot.x(), tree_spot.z()),
                                  .site = tree_spot}));
  step();
  EXPECT_EQ(economy.get(k_player, Game::Systems::ResourceType::Wood), wood_before)
      << "sending the crew to other work before the house rose kept its wood";
}

TEST_F(BuilderCrewsTest, WorkingMenFaceTheirSiteEvenWhenTheCrewHasFacedAbout) {
  auto& world = m_session->world();
  auto& economy = m_session->economy();
  economy.add(k_player, Game::Systems::ResourceType::Wood, 2000);
  economy.add(k_player, Game::Systems::ResourceType::Stone, 2000);
  const double tick = m_session->clock().tick_seconds();
  bool saw_about_faced_crew_at_work = false;
  for (const bool faced_about : {false, true}) {
    SCOPED_TRACE(faced_about ? "faced about" : "facing forward");
    const int lane = faced_about ? 30 : 66;
    const EntityID crew = spawn_builder(30, lane);
    ASSERT_NE(crew, 0U);
    step();
    if (faced_about) {
      ASSERT_TRUE(
          Game::Systems::FormationCombat::face_about_in_place(*world.get_entity(crew)));
    }
    const QVector3D site = Game::Systems::NavGrid::grid_to_world({42, lane});
    ASSERT_TRUE(Game::Command::submit(
        world,
        Game::Command::Source::LocalPlayer,
        k_player,
        Game::Command::StartConstruction{
            .units = {crew}, .construction_type = "home", .site = site}));
    double worked_for = 0.0;
    for (double elapsed = 0.0; elapsed < 40.0 && worked_for < 4.0; elapsed += tick) {
      step();
      const auto* builder = builder_of(crew);
      if (builder->at_construction_site && builder->in_progress) {
        worked_for += tick;
      }
    }
    ASSERT_GE(worked_for, 4.0) << "the crew never settled to work";
    const auto* traversal =
        world.try_get<Engine::Core::UnitTraversalLayoutStateComponent>(crew);
    saw_about_faced_crew_at_work = saw_about_faced_crew_at_work ||
                                   (traversal != nullptr && traversal->about_faced);

    const auto* formation =
        world.try_get<Engine::Core::FormationPresentationComponent>(crew);
    ASSERT_NE(formation, nullptr);
    int checked = 0;
    for (const auto& man : formation->soldiers) {
      if (!man.alive || !man.world_motion_valid) {
        continue;
      }
      const float to_site = std::atan2(site.x() - man.world_x, site.z() - man.world_z) *
                            180.0F / std::numbers::pi_v<float>;
      float off = std::fmod(std::fabs(man.world_yaw - to_site), 360.0F);
      off = off > 180.0F ? 360.0F - off : off;
      EXPECT_LT(off, 60.0F) << "man " << man.slot_index << " at (" << man.world_x
                            << ", " << man.world_z << ") faces " << off
                            << " degrees away from the house he is building";
      ++checked;
    }
    EXPECT_GT(checked, 0);
  }
  EXPECT_TRUE(saw_about_faced_crew_at_work)
      << "the case under test never had a faced-about crew at work";
}

TEST_F(BuilderCrewsTest, AnAbandonedSiteIsOnlyAnnouncedToTheLocalHumanPlayer) {
  auto& owners = m_session->owners();
  owners.register_owner_with_id(k_rival, Game::Systems::OwnerType::AI, "red");
  owners.set_owner_team(k_rival, 2);
  owners.set_local_player_id(k_player);

  auto& world = m_session->world();
  auto& economy = m_session->economy();
  const EntityID own_crew = spawn_builder(30, 40, k_player);
  const EntityID rival_crew = spawn_builder(30, 56, k_rival);
  ASSERT_NE(own_crew, 0U);
  ASSERT_NE(rival_crew, 0U);

  const auto strand = [this](EntityID crew) {
    auto* builder = builder_of(crew);
    builder->product_type = "home";
    builder->has_construction_site = true;
    builder->construction_site_x = 10.0F;
    builder->construction_site_z = 10.0F;
  };

  std::vector<int> notified_owners;
  const Engine::Core::ScopedEventSubscription<Engine::Core::MissionAnnouncementEvent>
      subscription([&notified_owners](const Engine::Core::MissionAnnouncementEvent& e) {
        notified_owners.push_back(e.owner_id);
      });

  strand(own_crew);
  Game::Systems::ProductionTasks::abandon_paid_site(
      world, own_crew, k_player, Engine::Core::BuilderTaskFault::Unreachable);
  EXPECT_EQ(notified_owners, (std::vector<int>{k_player}))
      << "the human player must be told their builders could not reach the site";

  notified_owners.clear();
  const int rival_wood = economy.get(k_rival, Game::Systems::ResourceType::Wood);
  strand(rival_crew);
  Game::Systems::ProductionTasks::abandon_paid_site(
      world, rival_crew, k_rival, Engine::Core::BuilderTaskFault::Unreachable);
  EXPECT_TRUE(notified_owners.empty())
      << "an AI player's abandoned building is no business of the human player";
  EXPECT_GT(economy.get(k_rival, Game::Systems::ResourceType::Wood), rival_wood)
      << "silencing the notice must not skip the refund";
}

TEST_F(BuilderCrewsTest, ASpectatorIsNotToldAboutTheFollowedAiPlayersAbandonedSites) {
  auto& owners = m_session->owners();
  owners.register_owner_with_id(k_rival, Game::Systems::OwnerType::AI, "red");
  owners.set_owner_team(k_rival, 2);
  owners.set_local_player_id(k_rival);

  const EntityID crew = spawn_builder(30, 40, k_rival);
  ASSERT_NE(crew, 0U);
  auto* builder = builder_of(crew);
  builder->product_type = "home";
  builder->has_construction_site = true;

  int notices = 0;
  const Engine::Core::ScopedEventSubscription<Engine::Core::MissionAnnouncementEvent>
      subscription(
          [&notices](const Engine::Core::MissionAnnouncementEvent&) { ++notices; });
  Game::Systems::ProductionTasks::abandon_paid_site(
      m_session->world(), crew, k_rival, Engine::Core::BuilderTaskFault::Unreachable);
  Game::Systems::ProductionTasks::abandon_paid_site(
      m_session->world(), crew, k_rival, Engine::Core::BuilderTaskFault::Interrupted);
  EXPECT_EQ(notices, 0) << "a spectator following an AI sees no builder notices";
}

TEST_F(BuilderCrewsTest, GatheringByItselfTakesACrewAsLongAsAnOrder) {
  const float catalogue = Game::Systems::construction_build_time("cut_tree");
  const EntityID fresh = spawn_builder(40, 30);
  const EntityID experienced = spawn_builder(40, 60);
  builder_of(experienced)->build_time =
      catalogue * 6.0F; // its last job was a large one
  for (const int grid_z : {30, 60}) {
    const QVector3D spot = Game::Systems::NavGrid::grid_to_world({44, grid_z});
    tree_at(spot.x(), spot.z());
  }
  gather(fresh);
  gather(experienced);
  run(2.0);

  ASSERT_NE(builder_of(fresh)->task_target_id, 0U);
  ASSERT_NE(builder_of(experienced)->task_target_id, 0U);
  EXPECT_FLOAT_EQ(builder_of(fresh)->build_time, catalogue);
  EXPECT_FLOAT_EQ(builder_of(experienced)->build_time, catalogue)
      << "a tree took as long as the crew's last building";
}

TEST_F(BuilderCrewsTest, AFallenCrewLeavesItsTreeToTheOthers) {
  const EntityID first = spawn_builder(40, 46);
  const QVector3D spot = Game::Systems::NavGrid::grid_to_world({42, 46});
  const auto nearest_tree = tree_at(spot.x(), spot.z());
  gather(first);
  run(2.0);
  ASSERT_EQ(builder_of(first)->task_target_id, nearest_tree);

  fell(first);
  run(1.0);
  const EntityID second = spawn_builder(40, 46);
  gather(second);
  run(2.0);
  EXPECT_EQ(builder_of(second)->task_target_id, nearest_tree)
      << "nobody may work the tree of a crew that is dead";
}

TEST_F(BuilderCrewsTest, AFallenCrewsWallIsFinishedByItsPartnersOrPaidBack) {
  auto& world = m_session->world();
  auto& economy = m_session->economy();
  economy.add(k_player, Game::Systems::ResourceType::Wood, 2000);
  economy.add(k_player, Game::Systems::ResourceType::Stone, 2000);
  const auto sites = [&world] {
    return world.collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
        .size();
  };
  const auto walls = [&world] {
    return world.collect_entities_with<Engine::Core::WallSegmentComponent>().size();
  };
  const auto order_wall = [&](const std::vector<EntityID>& crews, int grid_z) {
    ASSERT_TRUE(
        Game::Command::submit(world,
                              Game::Command::Source::LocalPlayer,
                              k_player,
                              Game::Command::PlaceWallPlan{.units = crews,
                                                           .anchor_x = 46,
                                                           .anchor_z = grid_z,
                                                           .target_x = 62,
                                                           .target_z = grid_z}));
    run(0.5);
  };

  const EntityID alone = spawn_builder(40, 60);
  const int wood_before = wood();
  order_wall({alone}, 60);
  const auto ordered = sites();
  ASSERT_GT(ordered, 1U);
  const int paid = wood_before - wood();
  ASSERT_GT(paid, 0);
  fell(alone);
  run(1.0);
  EXPECT_EQ(sites(), 0U) << "building sites were left behind that nobody will finish";
  EXPECT_EQ(wood(), wood_before) << "the unbuilt wall kept its wood";

  const EntityID first = spawn_builder(40, 30);
  const EntityID second = spawn_builder(40, 34);
  order_wall({first, second}, 30);
  const auto pieces = sites();
  ASSERT_GT(pieces, 1U);
  fell(first);
  for (int i = 0; i < 40 && sites() > 0; ++i) {
    run(10.0);
  }
  EXPECT_EQ(sites(), 0U) << "the wall keeps the gaps of the crew that fell";
  EXPECT_EQ(walls(), pieces);
}

TEST_F(BuilderCrewsTest, AFallenCrewsHouseIsPaidBack) {
  m_session->economy().add(k_player, Game::Systems::ResourceType::Wood, 2000);
  m_session->economy().add(k_player, Game::Systems::ResourceType::Stone, 2000);
  const int wood_before = wood();
  const EntityID crew = spawn_builder(30, 48);
  ASSERT_TRUE(Game::Command::submit(
      m_session->world(),
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = {crew},
          .construction_type = "home",
          .site = Game::Systems::NavGrid::grid_to_world({40, 48})}));
  run(1.0);
  ASSERT_LT(wood(), wood_before);
  fell(crew);
  run(1.0);
  EXPECT_EQ(wood(), wood_before) << "a house nobody will build kept its wood";
}

TEST_F(BuilderCrewsTest, ACrewThatJoinsAnotherLeavesItsTreeAndBringsItsLoad) {
  auto& world = m_session->world();
  const EntityID kept = spawn_builder(40, 46);
  const EntityID joining = spawn_builder(42, 46);
  for (const auto crew : {kept, joining}) {
    auto* unit = world.try_get<Engine::Core::UnitComponent>(crew);
    unit->squad_strength = Game::Units::squad_establishment(unit->spawn_type) / 2;
  }
  const QVector3D spot = Game::Systems::NavGrid::grid_to_world({50, 46});
  const auto tree = tree_at(spot.x(), spot.z());
  gather(joining);
  run(1.0);
  ASSERT_EQ(builder_of(joining)->task_target_id, tree);
  load(joining, 7);
  const int wood_before = wood();

  ASSERT_TRUE(Game::Command::submit(world,
                                    Game::Command::Source::LocalPlayer,
                                    k_player,
                                    Game::Command::MergeSquads{{kept, joining}}));
  run(0.1);
  ASSERT_EQ(world.get_entity(joining), nullptr) << "the two half crews did not join";
  EXPECT_FALSE(m_session->terrain().is_world_prop_reserved(tree));
  EXPECT_EQ(wood(), wood_before + 7) << "the load went up in smoke";
}

TEST_F(BuilderCrewsTest, ALoadWaitsUntilItsCrewHasBuilt) {
  m_session->economy().add(k_player, Game::Systems::ResourceType::Wood, 2000);
  m_session->economy().add(k_player, Game::Systems::ResourceType::Stone, 2000);
  ASSERT_NE(spawn(Game::Units::SpawnType::Barracks, 14, 14), 0U);
  const EntityID crew = spawn_builder(48, 48);
  load(crew, 7);
  run(1.0);
  ASSERT_TRUE(Game::Command::submit(
      m_session->world(),
      Game::Command::Source::LocalPlayer,
      k_player,
      Game::Command::StartConstruction{
          .units = {crew},
          .construction_type = "home",
          .site = Game::Systems::NavGrid::grid_to_world({80, 80})}));
  run(1.0);
  const int paid_wood = wood();
  run(120.0);
  EXPECT_EQ(count_of(Game::Units::SpawnType::Home), 1)
      << "the crew left its building site to bring home what it carried";
  EXPECT_EQ(wood(), paid_wood + 7) << "the load never came home";
}

TEST_F(BuilderCrewsTest, ALoadedCrewGoesWhereItIsSentBeforeItGoesHome) {
  ASSERT_NE(spawn(Game::Units::SpawnType::Barracks, 14, 14), 0U);
  const EntityID crew = spawn_builder(24, 24);
  load(crew, 7);
  const QVector3D target = Game::Systems::NavGrid::grid_to_world({86, 86});
  ASSERT_TRUE(
      Game::Command::submit(m_session->world(),
                            Game::Command::Source::LocalPlayer,
                            k_player,
                            Game::Command::Move{.units = {crew}, .targets = {target}}));
  float closest = (position_of(crew) - target).length();
  for (int second = 0; second < 60; ++second) {
    run(1.0);
    closest = std::min(closest, (position_of(crew) - target).length());
  }
  EXPECT_LT(closest, 3.0F) << "the crew turned back on its way to deliver its load";
}

} // namespace
