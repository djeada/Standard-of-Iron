#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "game/core/component_combat.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/map_transformer.h"
#include "game/map/mission_definition.h"
#include "game/map/mission_loader.h"
#include "game/map/terrain_service.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/mission_setup_coordinator.h"
#include "game/mission/mission_waves.h"
#include "game/save/replay_checkpoint.h"
#include "game/session/map_session.h"
#include "game/session/session_context.h"
#include "game/session/session_snapshot.h"
#include "game/session/simulation_clock.h"
#include "game/systems/ai_system.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/nation_id.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/navigation_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/systems/undead_awakening_system.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "tests/support/ai_quiesce.h"

namespace {

using Engine::Core::EntityID;
using Engine::Core::ProductionComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Session::ScopedSession;
using Game::Session::SessionContext;

constexpr int k_player = 1;
constexpr int k_rival = 2;
constexpr int k_sepulcher = 99;
constexpr int k_map_size = 72;

auto make_flat_map() -> Game::Map::MapDefinition {
  Game::Map::MapDefinition map;
  map.name = QStringLiteral("SepulcherExpansionSandbox");
  map.coordSystem = Game::Map::CoordSystem::Grid;
  map.grid.width = k_map_size;
  map.grid.height = k_map_size;
  map.grid.tile_size = 1.0F;
  map.max_troops_per_player = 360;
  map.wildlife.enabled = false;
  return map;
}

auto grid_to_world(float gx, float gz) -> QVector3D {
  const float half = static_cast<float>(k_map_size) * 0.5F - 0.5F;
  return QVector3D(gx - half, 0.0F, gz - half);
}

class SepulcherExpansionTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
    Game::GameConfig::instance().set_max_troops_per_player(360);
  }

  void TearDown() override {
    for (auto it = m_sessions.rbegin(); it != m_sessions.rend(); ++it) {
      TestSupport::quiesce_ai((*it)->world());
    }
    // Each scope restores the one before it, so they unwind newest first.
    while (!m_scopes.empty()) {
      m_scopes.pop_back();
    }
    m_sessions.clear();
  }

  auto make_session(const Game::Map::MapDefinition& map,
                    std::uint64_t seed = 4242U) -> SessionContext& {
    auto session = std::make_unique<SessionContext>();
    auto scope = std::make_unique<ScopedSession>(*session);
    session->set_rng_seed(seed);

    auto& nations = session->nations();
    nations.clear();
    Game::Systems::initialize_default_content(nations);

    auto& owners = session->owners();
    owners.clear();
    owners.register_owner_with_id(k_player, Game::Systems::OwnerType::Player, "Rome");
    owners.set_owner_team(k_player, 1);
    nations.set_player_nation(k_player, Game::Systems::NationID::RomanRepublic);

    owners.register_owner_with_id(k_rival, Game::Systems::OwnerType::AI, "Carthage");
    owners.set_owner_team(k_rival, 2);
    nations.set_player_nation(k_rival, Game::Systems::NationID::Carthage);

    session->terrain().initialize(map);
    session->navigation().initialize(k_map_size, k_map_size);
    session->set_units(m_factory);

    Game::Systems::register_runtime_systems(session->world());
    Game::Session::configure_map_systems(session->world(), map, nullptr);
    session->terrain().seal();
    Game::Systems::NavGrid::prewarm();

    m_scopes.push_back(std::move(scope));
    m_sessions.push_back(std::move(session));
    return *m_sessions.back();
  }

  auto spawn_unit(SessionContext& session,
                  Game::Units::SpawnType type,
                  int owner_id,
                  Game::Systems::NationID nation_id,
                  QVector3D pos,
                  bool ai_controlled = true,
                  bool enables_production = true) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = pos;
    params.player_id = owner_id;
    params.spawn_type = type;
    params.ai_controlled = ai_controlled;
    params.nation_id = nation_id;
    params.is_initial_spawn = true;
    params.enables_production = enables_production;
    params.max_population = enables_production ? 150 : 0;
    auto created = m_factory->create(type, session.world(), params);
    return created ? created->id() : 0U;
  }

  static void run_seconds(SessionContext& session, double seconds, double dt = 0.1) {
    for (double elapsed = 0.0; elapsed < seconds; elapsed += dt) {
      session.clock().advance(dt);
      while (session.clock().consume_tick()) {
        session.world().update(static_cast<float>(session.clock().tick_seconds()));
      }
    }
  }

  static void run_until_owned(SessionContext& session, EntityID id, int owner_id) {
    for (int step = 0; step < 180; ++step) {
      const auto* unit = session.world().try_get<UnitComponent>(id);
      if (unit == nullptr || unit->owner_id == owner_id) {
        break;
      }
      run_seconds(session, 0.5);
    }
    run_seconds(session, 0.5);
  }

  static auto count_troops_of(Engine::Core::World& world, int owner_id) -> int {
    int count = 0;
    for (auto [id, unit] : world.view<const UnitComponent>()) {
      (void)id;
      if (unit.owner_id == owner_id && unit.health > 0 &&
          Game::Units::is_troop_spawn(unit.spawn_type)) {
        ++count;
      }
    }
    return count;
  }

  static auto count_shrine_props(const Game::Map::TerrainService& terrain) -> int {
    int count = 0;
    for (const auto& prop : terrain.world_props()) {
      if (prop.type == Game::Map::WorldProp::Type::MagicShrine) {
        ++count;
      }
    }
    return count;
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::vector<std::unique_ptr<SessionContext>> m_sessions;
  std::vector<std::unique_ptr<ScopedSession>> m_scopes;
};

TEST_F(SepulcherExpansionTest, ShrinesRecruitUndeadAtZeroCostAndRespectGlobalCap) {
  auto map = make_flat_map();
  Game::Map::UndeadZone zone;
  zone.id = QStringLiteral("crypt_a");
  zone.anchor_type = Game::Map::WorldProp::Type::MagicShrine;
  zone.x = 20.0F;
  zone.z = 20.0F;
  zone.radius = 12.0F;
  zone.leash_radius = 18.0F;
  zone.owner_id = k_sepulcher;
  zone.team_id = k_sepulcher;
  zone.awaken_on = {QStringLiteral("unit_enters_radius")};
  map.undead_zones.push_back(zone);

  auto& session = make_session(map);
  auto& world = session.world();
  auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  ASSERT_NE(undead, nullptr);
  EXPECT_TRUE(undead->expansion_enabled());

  for (const auto& profile_type : {Game::Units::TroopType::SkeletonSwordsman,
                                   Game::Units::TroopType::SkeletonArcher,
                                   Game::Units::TroopType::GravePriest}) {
    const auto& prof = Game::Systems::TroopProfileService::instance().get_profile_ref(
        Game::Systems::NationID::IronSepulcher, profile_type);
    EXPECT_EQ(prof.production.cost, 0);
    EXPECT_FLOAT_EQ(prof.production.build_time, 180.0F);
  }

  run_seconds(session, 5.0);
  const EntityID shrine_id = undead->anchor_entity(QStringLiteral("crypt_a"));
  ASSERT_NE(shrine_id, 0U);
  const auto* prod = world.try_get<ProductionComponent>(shrine_id);
  ASSERT_NE(prod, nullptr);
  EXPECT_TRUE(prod->in_progress)
      << "the shrine must queue its first zero-cost undead regiment autonomously";
  EXPECT_FALSE(prod->reserve_short)
      << "zero-cost sepulcher shrines must never report reserve_short";
  EXPECT_NEAR(prod->build_time, 180.0F, 0.5F);

  run_seconds(session, 182.0);
  EXPECT_GE(count_troops_of(world, k_sepulcher), 1)
      << "after ~180s the shrine must spawn a recruited undead regiment";

  Game::GameConfig::instance().set_max_troops_per_player(18);
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world, shrine_id, Game::Units::TroopType::SkeletonSwordsman),
            Game::Systems::ProductionResult::GlobalTroopLimitReached);
  Game::GameConfig::instance().set_max_troops_per_player(360);
}

TEST_F(SepulcherExpansionTest,
       ExpeditionCapturesAndConvertsBarracksIntoRecruitingCorruptingShrine) {
  auto map = make_flat_map();
  Game::Map::UndeadZone zone;
  zone.id = QStringLiteral("barrow_origin");
  zone.anchor_type = Game::Map::WorldProp::Type::MagicShrine;
  zone.x = 18.0F;
  zone.z = 20.0F;
  zone.radius = 12.0F;
  zone.leash_radius = 16.0F;
  zone.owner_id = k_sepulcher;
  zone.team_id = k_sepulcher;
  zone.awaken_on = {QStringLiteral("unit_enters_radius")};
  map.undead_zones.push_back(zone);

  auto& session = make_session(map);
  auto& world = session.world();
  auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  ASSERT_NE(undead, nullptr);

  const QVector3D neutral_pos = grid_to_world(36.0F, 20.0F);
  const EntityID target_barracks = spawn_unit(session,
                                              Game::Units::SpawnType::Barracks,
                                              Game::Core::NEUTRAL_OWNER_ID,
                                              Game::Systems::NationID::RomanRepublic,
                                              neutral_pos,
                                              false,
                                              false);
  ASSERT_NE(target_barracks, 0U);

  run_seconds(session, 1.0);
  const int initial_shrine_props = count_shrine_props(session.terrain());
  EXPECT_EQ(initial_shrine_props, 1);
  EXPECT_FALSE(undead->is_corrupted_at(neutral_pos.x(), neutral_pos.z()));

  for (int i = 0; i < 3; ++i) {
    (void)spawn_unit(session,
                     Game::Units::SpawnType::SkeletonSwordsman,
                     k_sepulcher,
                     Game::Systems::NationID::IronSepulcher,
                     grid_to_world(21.0F, 19.0F + static_cast<float>(i)));
  }

  run_seconds(session, 5.0);
  const auto* target_unit_early = world.try_get<UnitComponent>(target_barracks);
  ASSERT_NE(target_unit_early, nullptr);
  EXPECT_NE(target_unit_early->owner_id, k_sepulcher)
      << "capture must progress through CaptureSystem over time, not instantly";

  run_seconds(session, 35.0);

  const auto* converted_unit = world.try_get<UnitComponent>(target_barracks);
  const auto* converted_render =
      world.try_get<Engine::Core::RenderableComponent>(target_barracks);
  const auto* converted_prod = world.try_get<ProductionComponent>(target_barracks);
  ASSERT_NE(converted_unit, nullptr);
  ASSERT_NE(converted_render, nullptr);
  EXPECT_EQ(converted_unit->owner_id, k_sepulcher);
  EXPECT_EQ(converted_unit->nation_id, Game::Systems::NationID::IronSepulcher);
  EXPECT_FALSE(converted_render->structure_foundation_visible);
  EXPECT_TRUE(world.has<Engine::Core::AIControlledComponent>(target_barracks));
  ASSERT_NE(converted_prod, nullptr);
  EXPECT_EQ(count_shrine_props(session.terrain()), 2)
      << "converting a barracks must raise a MagicShrine monument on its site";
  EXPECT_TRUE(undead->is_corrupted_at(neutral_pos.x(), neutral_pos.z()))
      << "converted shrine must desecrate surrounding territory";

  run_seconds(session, 5.0);
  EXPECT_TRUE(converted_prod->in_progress)
      << "newly converted shrine must immediately begin recruiting undead";
}

TEST_F(SepulcherExpansionTest,
       MultipleForcesSpreadTargetsAndMultiStepSandboxExpandsAcrossBarracks) {
  auto map = make_flat_map();
  for (int idx = 0; idx < 2; ++idx) {
    Game::Map::UndeadZone zone;
    zone.id = QStringLiteral("shrine_%1").arg(idx);
    zone.anchor_type = Game::Map::WorldProp::Type::MagicShrine;
    zone.x = 16.0F;
    zone.z = idx == 0 ? 18.0F : 52.0F;
    zone.radius = 10.0F;
    zone.leash_radius = 14.0F;
    zone.owner_id = k_sepulcher;
    zone.team_id = k_sepulcher;
    zone.awaken_on = {QStringLiteral("unit_enters_radius")};
    map.undead_zones.push_back(zone);
  }

  auto& session = make_session(map, 7777U);
  auto& world = session.world();
  auto* ai = world.get_system<Game::Systems::AISystem>();
  auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  ASSERT_NE(ai, nullptr);
  ASSERT_NE(undead, nullptr);

  const EntityID north_barracks = spawn_unit(session,
                                             Game::Units::SpawnType::Barracks,
                                             Game::Core::NEUTRAL_OWNER_ID,
                                             Game::Systems::NationID::RomanRepublic,
                                             grid_to_world(34.0F, 18.0F),
                                             false,
                                             false);
  const EntityID south_barracks = spawn_unit(session,
                                             Game::Units::SpawnType::Barracks,
                                             Game::Core::NEUTRAL_OWNER_ID,
                                             Game::Systems::NationID::Carthage,
                                             grid_to_world(34.0F, 52.0F),
                                             false,
                                             false);
  const EntityID east_enemy_barracks = spawn_unit(session,
                                                  Game::Units::SpawnType::Barracks,
                                                  k_rival,
                                                  Game::Systems::NationID::Carthage,
                                                  grid_to_world(54.0F, 35.0F),
                                                  true,
                                                  true);
  ASSERT_NE(north_barracks, 0U);
  ASSERT_NE(south_barracks, 0U);
  ASSERT_NE(east_enemy_barracks, 0U);

  for (int i = 0; i < 4; ++i) {
    (void)spawn_unit(session,
                     Game::Units::SpawnType::SkeletonSwordsman,
                     k_sepulcher,
                     Game::Systems::NationID::IronSepulcher,
                     grid_to_world(19.0F, 17.0F + static_cast<float>(i)));
    (void)spawn_unit(session,
                     Game::Units::SpawnType::SkeletonSwordsman,
                     k_sepulcher,
                     Game::Systems::NationID::IronSepulcher,
                     grid_to_world(19.0F, 51.0F + static_cast<float>(i)));
  }

  run_seconds(session, 6.0);
  const auto* plan = ai->plan_for(k_sepulcher);
  ASSERT_NE(plan, nullptr);
  std::set<EntityID> distinct_targets;
  for (const auto& exp : plan->sepulcher_expeditions) {
    distinct_targets.insert(exp.target_barracks_id);
  }
  EXPECT_GE(distinct_targets.size(), 2U)
      << "two separate forces must split across north and south barracks rather than "
         "sending everyone at the same target";

  run_seconds(session, 75.0);
  EXPECT_EQ(world.try_get<UnitComponent>(north_barracks)->owner_id, k_sepulcher);
  EXPECT_EQ(world.try_get<UnitComponent>(south_barracks)->owner_id, k_sepulcher);
  EXPECT_EQ(world.try_get<UnitComponent>(east_enemy_barracks)->owner_id, k_sepulcher)
      << "in a multi-step sandbox run, converted shrines and forces must continue "
         "claiming remaining enemy barracks across the map";
  EXPECT_EQ(undead->active_shrine_count(), 5U);
}

TEST_F(
    SepulcherExpansionTest,
    OverlappingCorruptionPurifiesCleanlyWithoutRegeneratingDepletedTreesOrExtraLoot) {
  auto map = make_flat_map();
  Game::Map::UndeadZone zone;
  zone.id = QStringLiteral("authored_shrine");
  zone.anchor_type = Game::Map::WorldProp::Type::MagicShrine;
  zone.x = 24.0F;
  zone.z = 36.0F;
  zone.radius = 14.0F;
  zone.leash_radius = 18.0F;
  zone.owner_id = k_sepulcher;
  zone.team_id = k_sepulcher;
  zone.awaken_on = {QStringLiteral("unit_enters_radius")};
  zone.waves = {{.trigger = QStringLiteral("initial"), .units = {}}};
  map.undead_zones.push_back(zone);

  Game::Map::WorldProp tree;
  tree.type = Game::Map::WorldProp::Type::PineTree;
  tree.x = 28.0F;
  tree.z = 36.0F;
  map.world_props.push_back(tree);

  auto& session = make_session(map, 9001U);
  auto& world = session.world();
  auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  auto* loot = world.get_system<Game::Systems::CommanderLootSystem>();
  ASSERT_NE(undead, nullptr);
  ASSERT_NE(loot, nullptr);

  const QVector3D second_pos = grid_to_world(34.0F, 36.0F);
  const EntityID converted_barracks = spawn_unit(session,
                                                 Game::Units::SpawnType::Barracks,
                                                 Game::Core::NEUTRAL_OWNER_ID,
                                                 Game::Systems::NationID::RomanRepublic,
                                                 second_pos,
                                                 false,
                                                 false);
  ASSERT_NE(converted_barracks, 0U);

  for (int i = 0; i < 3; ++i) {
    (void)spawn_unit(session,
                     Game::Units::SpawnType::SkeletonSwordsman,
                     k_sepulcher,
                     Game::Systems::NationID::IronSepulcher,
                     grid_to_world(34.0F, 34.0F + static_cast<float>(i)));
  }

  run_until_owned(session, converted_barracks, k_sepulcher);
  ASSERT_EQ(world.try_get<UnitComponent>(converted_barracks)->owner_id, k_sepulcher);
  ASSERT_EQ(undead->active_shrine_count(), 2U);

  const QVector3D overlap_mid = grid_to_world(29.0F, 36.0F);
  const QVector3D east_only = grid_to_world(44.0F, 36.0F);
  EXPECT_TRUE(undead->is_corrupted_at(overlap_mid.x(), overlap_mid.z()));
  EXPECT_TRUE(undead->is_corrupted_at(east_only.x(), east_only.z()));

  auto found_tree =
      session.terrain().find_tree_near_world(overlap_mid.x(), overlap_mid.z(), 4.0F);
  ASSERT_TRUE(found_tree.has_value());
  EXPECT_TRUE(session.terrain().harvest_world_prop(found_tree->id));
  EXPECT_FALSE(session.terrain()
                   .find_tree_near_world(overlap_mid.x(), overlap_mid.z(), 4.0F)
                   .has_value());

  for (auto [id, u] : world.view<UnitComponent>()) {
    if (u.owner_id == k_sepulcher && Game::Units::is_troop_spawn(u.spawn_type)) {
      u.health = 0;
    }
  }
  for (int i = 0; i < 4; ++i) {
    (void)spawn_unit(session,
                     Game::Units::SpawnType::Swordsman,
                     k_player,
                     Game::Systems::NationID::RomanRepublic,
                     grid_to_world(34.0F, 35.0F + static_cast<float>(i)),
                     false);
  }
  const int gold_before =
      session.economy().get(k_player, Game::Systems::ResourceType::Gold);
  run_until_owned(session, converted_barracks, k_player);

  const int recovered =
      session.economy().get(k_player, Game::Systems::ResourceType::Gold) - gold_before;
  EXPECT_GE(recovered, 45) << "a purified stronghold gives up its hoard";
  EXPECT_LE(recovered, 75);

  const auto* reclaimed_unit = world.try_get<UnitComponent>(converted_barracks);
  const auto* reclaimed_render =
      world.try_get<Engine::Core::RenderableComponent>(converted_barracks);
  ASSERT_NE(reclaimed_unit, nullptr);
  ASSERT_NE(reclaimed_render, nullptr);
  EXPECT_EQ(reclaimed_unit->owner_id, k_player);
  EXPECT_EQ(reclaimed_unit->nation_id, Game::Systems::NationID::RomanRepublic);
  EXPECT_TRUE(reclaimed_render->structure_foundation_visible);
  EXPECT_EQ(count_shrine_props(session.terrain()), 1)
      << "reclaiming a converted barracks must remove its conversion MagicShrine prop";
  EXPECT_FALSE(undead->is_corrupted_at(east_only.x(), east_only.z()))
      << "exclusive territory of the reclaimed shrine must be purified";
  EXPECT_TRUE(undead->is_corrupted_at(overlap_mid.x(), overlap_mid.z()))
      << "ground still inside the remaining active shrine's radius stays corrupted";
  EXPECT_FALSE(undead->active_shrine_pulses().empty())
      << "reclaiming a shrine must emit a purification pulse";
  EXPECT_EQ(loot->drops().size() + loot->bag(k_player).size(), 0U)
      << "reclaiming a converted living barracks must NEVER mint shrine weapon loot";
  EXPECT_FALSE(session.terrain()
                   .find_tree_near_world(overlap_mid.x(), overlap_mid.z(), 4.0F)
                   .has_value())
      << "purification must never regenerate previously harvested trees";

  const EntityID authored_id = undead->anchor_entity(QStringLiteral("authored_shrine"));
  ASSERT_NE(authored_id, 0U);
  world.try_get<UnitComponent>(authored_id)->owner_id = k_player;
  run_seconds(session, 0.5);

  EXPECT_FALSE(undead->is_corrupted_at(overlap_mid.x(), overlap_mid.z()));
  EXPECT_EQ(world.try_get<ProductionComponent>(authored_id), nullptr)
      << "purified original shrine must stop Sepulcher recruitment";
  const std::size_t first_loot_total =
      loot->drops().size() + loot->bag(k_player).size();
  EXPECT_EQ(first_loot_total, 1U)
      << "breaking the eligible authored shrine awards one weapon";

  EXPECT_EQ(loot->award_shrine_loot(
                world,
                "authored_shrine",
                undead->shrine_world_position(QStringLiteral("authored_shrine")),
                k_player),
            nullptr)
      << "repeat shrine defeat/recapture must never mint a second weapon";
}

TEST_F(SepulcherExpansionTest, SaveLoadAndReplayCheckpointPreserveExpansionState) {
  auto map = make_flat_map();
  Game::Map::UndeadZone zone;
  zone.id = QStringLiteral("persist_barrow");
  zone.anchor_type = Game::Map::WorldProp::Type::MagicShrine;
  zone.x = 20.0F;
  zone.z = 20.0F;
  zone.radius = 12.0F;
  zone.leash_radius = 16.0F;
  zone.owner_id = k_sepulcher;
  zone.team_id = k_sepulcher;
  zone.awaken_on = {QStringLiteral("unit_enters_radius")};
  map.undead_zones.push_back(zone);

  auto& source = make_session(map, 5150U);
  const EntityID converted_id = spawn_unit(source,
                                           Game::Units::SpawnType::Barracks,
                                           Game::Core::NEUTRAL_OWNER_ID,
                                           Game::Systems::NationID::RomanRepublic,
                                           grid_to_world(34.0F, 20.0F),
                                           false,
                                           false);
  const EntityID second_target = spawn_unit(source,
                                            Game::Units::SpawnType::Barracks,
                                            Game::Core::NEUTRAL_OWNER_ID,
                                            Game::Systems::NationID::RomanRepublic,
                                            grid_to_world(52.0F, 20.0F),
                                            false,
                                            false);
  ASSERT_NE(converted_id, 0U);
  ASSERT_NE(second_target, 0U);

  for (int i = 0; i < 4; ++i) {
    (void)spawn_unit(source,
                     Game::Units::SpawnType::SkeletonSwordsman,
                     k_sepulcher,
                     Game::Systems::NationID::IronSepulcher,
                     grid_to_world(33.0F, 19.0F + static_cast<float>(i)));
  }

  run_seconds(source, 25.0);
  auto* src_undead = source.world().get_system<Game::Systems::UndeadAwakeningSystem>();
  ASSERT_NE(src_undead, nullptr);
  ASSERT_EQ(src_undead->active_shrine_count(), 2U);

  const QByteArray checkpoint = Game::Save::capture_replay_checkpoint(source);
  ASSERT_FALSE(checkpoint.isEmpty());

  auto& restored = make_session(map, 5150U);
  ASSERT_TRUE(Game::Save::restore_replay_checkpoint(restored, checkpoint));

  auto* dst_undead =
      restored.world().get_system<Game::Systems::UndeadAwakeningSystem>();
  ASSERT_NE(dst_undead, nullptr);
  EXPECT_EQ(dst_undead->active_shrine_count(), 2U);
  const QVector3D conv_pos = grid_to_world(34.0F, 20.0F);
  EXPECT_TRUE(dst_undead->is_corrupted_at(conv_pos.x(), conv_pos.z()));
  EXPECT_EQ(count_shrine_props(restored.terrain()), 2);
  const auto* dst_prod = restored.world().try_get<ProductionComponent>(converted_id);
  ASSERT_NE(dst_prod, nullptr);
  EXPECT_TRUE(dst_prod->in_progress);
}

TEST_F(SepulcherExpansionTest,
       HistoricalMissionsKeepDormantBarrowsWithoutInjectingExpansion) {
  auto map = make_flat_map();
  Game::Map::UndeadZone zone;
  zone.id = QStringLiteral("corner_barrow");
  zone.anchor_type = Game::Map::WorldProp::Type::MagicShrine;
  zone.x = 12.0F;
  zone.z = 12.0F;
  zone.radius = 10.0F;
  zone.leash_radius = 14.0F;
  zone.owner_id = k_sepulcher;
  zone.team_id = k_sepulcher;
  zone.awaken_on = {QStringLiteral("unit_enters_radius")};
  map.undead_zones.push_back(zone);

  auto& session = make_session(map, 1234U);
  CampaignManager campaign;
  QString err;
  int selected_player_id = k_player;
  ASSERT_TRUE(campaign.start_mission_file(
      QStringLiteral("assets/missions/battle_of_ticino.json"),
      selected_player_id,
      &err,
      QStringLiteral("normal")))
      << err.toStdString();

  Game::Systems::LevelSnapshot level;
  level.map_path = QStringLiteral("assets/maps/map_battle_ticino.json");
  level.grid_width = k_map_size;
  level.grid_height = k_map_size;
  level.tile_size = 1.0F;
  std::vector<Game::Mission::PendingMissionWave> waves;
  Game::Mission::MissionSetupCoordinator coordinator;
  (void)coordinator.apply_mission_setup({.world = session.world(),
                                         .campaign = campaign,
                                         .level = level,
                                         .selected_player_id = selected_player_id,
                                         .local_owner_id = k_player,
                                         .pending_waves = waves,
                                         .difficulty = nullptr});

  auto* undead = session.world().get_system<Game::Systems::UndeadAwakeningSystem>();
  ASSERT_NE(undead, nullptr);
  EXPECT_FALSE(undead->expansion_enabled())
      << "historical Punic War missions with include_ambient_undead=false must not "
         "enable autonomous Sepulcher recruitment/expansion";
  run_seconds(session, 1.0);
  const EntityID anchor = undead->anchor_entity(QStringLiteral("corner_barrow"));
  ASSERT_NE(anchor, 0U);
  EXPECT_EQ(session.world().try_get<ProductionComponent>(anchor), nullptr);
}

} // namespace
