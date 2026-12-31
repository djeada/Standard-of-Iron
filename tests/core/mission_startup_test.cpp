#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QTemporaryDir>

#include <array>
#include <chrono>
#include <cmath>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "app/session/skirmish_loader.h"
#include "app/world/unit_queries.h"
#include "core/world.h"
#include "game/commander/wagon_hail.h"
#include "game/core/component.h"
#include "game/core/component_commander.h"
#include "game/core/component_economy.h"
#include "game/core/component_gameplay.h"
#include "game/core/duellist.h"
#include "game/map/map_context.h"
#include "game/map/map_loader.h"
#include "game/map/mission_victory_rules.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/mission_commander_setup.h"
#include "game/mission/mission_definition_view.h"
#include "game/mission/mission_setup_coordinator.h"
#include "game/mission/mission_wave_runtime.h"
#include "game/mission/mission_waves.h"
#include "game/mods/mod_registry.h"
#include "game/save/serialization.h"
#include "game/session/session_context.h"
#include "game/systems/ai_system.h"
#include "game/systems/combat_system/hit_feedback_processor.h"
#include "game/systems/default_content.h"
#include "game/systems/dismantle_system.h"
#include "game/systems/gate_system.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/victory_service.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"

namespace {

constexpr char k_mission_file[] = "assets/missions/hold_the_sallow_ford.json";
constexpr char k_convoy_mission[] = "assets/missions/the_salt_road.json";
constexpr char k_bridge_mission[] = "assets/missions/hold_the_sepulcher_bridge.json";
constexpr char k_duels_mission[] = "assets/missions/colosseum_duels.json";
constexpr int k_local_owner = 1;
constexpr float k_tick = 1.0F / 60.0F;

class MissionStartupTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::GlobalStatsRegistry::instance().clear();
    Game::Map::MapContextStore::clear();
    Game::Map::MapContextStore::reset_statistics();
  }

  auto bind_mission(Game::Systems::VictoryService& victory)
      -> Game::Mission::MissionWaveBinding {
    const Game::Mission::MissionWaveBinding binding{.world = &m_world,
                                                    .level = &m_level,
                                                    .campaign = &m_campaign,
                                                    .victory_service = &victory,
                                                    .local_owner_id = k_local_owner};
    m_waves.bind_after_setup(binding, std::move(m_pending_waves), {});
    const auto& mission = *m_campaign.current_mission_definition();
    victory.configure(Game::Mission::build_victory_rules(mission), k_local_owner);
    return binding;
  }

  auto victory_service() -> Game::Systems::VictoryService {
    auto& session = Game::Session::session_for(m_world);
    return Game::Systems::VictoryService({.stats = session.stats(),
                                          .owners = session.owners(),
                                          .nations = session.nations(),
                                          .economy = session.economy()});
  }

  auto wagon_ids() -> std::vector<Engine::Core::EntityID> {
    std::vector<Engine::Core::EntityID> ids;
    for (auto [id, unit] : m_world.view<const Engine::Core::UnitComponent>()) {
      if (unit.spawn_type == Game::Units::SpawnType::SupplyWagon) {
        ids.push_back(id);
      }
    }
    return ids;
  }

  void advance_convoy(const Game::Mission::MissionWaveBinding& binding, int ticks) {
    for (int i = 0; i < ticks; ++i) {
      (void)m_waves.advance(binding, 0.1F, false);
    }
  }

  auto cargo_id(const QString& cargo) const -> Engine::Core::EntityID {
    const auto saved =
        m_waves.serialize().value("convoy").toObject().value("wagons").toArray();
    const auto status = m_waves.convoy_status().value("wagons").toList();
    for (qsizetype i = 0; i < status.size(); ++i) {
      if (status[i].toMap().value("cargo").toString() == cargo) {
        return static_cast<Engine::Core::EntityID>(
            saved.at(i).toObject().value("id").toVariant().toULongLong());
      }
    }
    return Engine::Core::NULL_ENTITY;
  }

  auto local_commander() -> Engine::Core::Entity* {
    for (auto [id, commander, unit] :
         m_world.view<const Engine::Core::CommanderComponent,
                      const Engine::Core::UnitComponent>()) {
      (void)commander;
      if (unit.owner_id == k_local_owner) {
        return m_world.get_entity(id);
      }
    }
    return nullptr;
  }

  void clear_ambush() {
    using namespace Engine::Core;
    for (auto [id, unit, assault] :
         m_world.view<UnitComponent, const AssaultWaveComponent>()) {
      (void)id;
      (void)assault;
      unit.health = 0;
    }
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Map::VisibilityService::instance().reset();
    Game::Systems::GlobalStatsRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Map::MapContextStore::clear();
    Game::Map::MapContextStore::reset_statistics();
  }

  [[nodiscard]] auto
  prepare_mission(const char* mission_file = k_mission_file) -> bool {
    m_world.set_presentation_enabled(false);
    Game::Systems::register_runtime_systems(m_world);

    int selected_player_id = k_local_owner;
    if (!m_campaign.start_mission_file(
            QString::fromLatin1(mission_file), selected_player_id, &m_error)) {
      return false;
    }
    if (!m_campaign.current_mission_definition().has_value()) {
      return false;
    }

    const auto& mission = *m_campaign.current_mission_definition();
    const QString map_path = mission.map_path.startsWith(QStringLiteral(":/"))
                                 ? mission.map_path.mid(2)
                                 : mission.map_path;

    App::Core::SkirmishLoader loader(m_world, m_renderer, m_camera);
    const auto load_result = loader.start(map_path,
                                          build_campaign_player_configs(mission),
                                          k_local_owner,
                                          false,
                                          selected_player_id);
    if (!load_result.ok) {
      return false;
    }

    m_level.map_path = map_path;
    m_level.grid_width = load_result.grid_width;
    m_level.grid_height = load_result.grid_height;
    m_level.tile_size = load_result.tile_size;

    (void)m_coordinator.apply_mission_setup({.world = m_world,
                                             .campaign = m_campaign,
                                             .level = m_level,
                                             .selected_player_id = selected_player_id,
                                             .local_owner_id = k_local_owner,
                                             .pending_waves = m_pending_waves});
    return true;
  }

  QString m_error;
  Game::Session::SessionContext m_session;
  Game::Session::ScopedSession m_session_scope{m_session};
  Engine::Core::World& m_world = m_session.world();
  Render::GL::Renderer m_renderer{Render::ShaderQuality::None};
  Render::GL::Camera m_camera;
  CampaignManager m_campaign;
  Game::Mission::MissionSetupCoordinator m_coordinator;
  Game::Systems::LevelSnapshot m_level;
  std::vector<Game::Mission::PendingMissionWave> m_pending_waves;
  Game::Mission::MissionWaveRuntime m_waves;
};

TEST_F(MissionStartupTest, ColosseumCallsOneBoutAtATimeEvenAfterReload) {
  using namespace Engine::Core;
  using Game::Units::SpawnType;
  ASSERT_TRUE(prepare_mission(k_duels_mission)) << m_error.toStdString();
  ASSERT_TRUE(m_campaign.current_mission_definition()->start_in_commander_mode);
  ASSERT_NE(local_commander(), nullptr);
  const auto player = local_commander()->get_id();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  victory.update(m_world, 1.0F);
  ASSERT_FALSE(victory.is_game_over());

  // Who leads each bout and how many come with him. The dead have no champion.
  struct Bout {
    SpawnType first;
    std::size_t fighters;
  };
  constexpr std::array bouts{Bout{SpawnType::CarthageSpearCommander, 1U},
                             Bout{SpawnType::CarthageBowCommander, 1U},
                             Bout{SpawnType::CarthageSwordCommander, 3U},
                             Bout{SpawnType::SkeletonSwordsman, 18U}};
  ASSERT_EQ(m_waves.pending_waves().size(), bouts.size());
  for (std::size_t round = 0; round < bouts.size(); ++round) {
    SCOPED_TRACE(round);
    const auto& bout = m_waves.pending_waves()[round];
    ASSERT_FALSE(bout.spawned);
    const auto entrance = m_waves.advance(binding, 8.0F, false);
    EXPECT_TRUE(entrance.audio_cues.contains(QStringLiteral("arena.entrance")));
    const auto fighters = bout.spawned_entity_ids;
    ASSERT_EQ(fighters.size(), bouts[round].fighters);
    const auto first = fighters.front();
    ASSERT_TRUE(m_world.has<AssaultWaveComponent>(first));
    EXPECT_EQ(m_world.try_get<UnitComponent>(first)->spawn_type, bouts[round].first);
    if (m_world.has<CommanderComponent>(first)) {
      // He waits behind his gate and walks from there to the place he was sent to.
      const auto* champion = m_world.try_get<DuellistComponent>(first);
      ASSERT_NE(champion, nullptr);
      EXPECT_EQ(champion->stance, DuelStance::Entrance);
      EXPECT_FLOAT_EQ(champion->mark_x, bout.entry_world_position.x());
      EXPECT_FLOAT_EQ(champion->mark_z, bout.entry_world_position.z());
      const auto position = m_world.try_get<TransformComponent>(first)->position;
      EXPECT_GT(std::hypot(position.x, position.z),
                std::hypot(champion->mark_x, champion->mark_z) + 8.0F);
      EXPECT_TRUE(
          Game::Systems::Walkability::can_stand({position.x, 0.0F, position.z}, {}));
    }
    EXPECT_FALSE(m_waves.status().value("challenger").toString().isEmpty());

    // Let the fight run well past the interval. Time alone cannot win a bout.
    EXPECT_TRUE(m_waves.advance(binding, 60.0F, false).audio_cues.isEmpty());
    EXPECT_EQ(m_waves.status().value("live_enemies").toUInt(), fighters.size());
    EXPECT_EQ(m_waves.director().cleared_wave_count(), static_cast<int>(round));
    // The bout goes on as long as one of them is on his feet.
    for (const auto id : fighters) {
      EXPECT_EQ(m_waves.director().cleared_wave_count(), static_cast<int>(round));
      m_world.try_get<UnitComponent>(id)->health = 0;
      if (id != fighters.back()) {
        (void)m_waves.advance(binding, 0.1F, false);
      }
    }
    auto* scipio = m_world.try_get<UnitComponent>(player);
    const int wounded = round == 0 ? scipio->max_health / 4 : scipio->max_health - 1;
    scipio->health = wounded;
    const auto finish = m_waves.advance(binding, 0.1F, false);
    victory.update(m_world, 1.0F);
    EXPECT_EQ(m_waves.director().cleared_wave_count(), static_cast<int>(round + 1));
    if (round + 1 < bouts.size()) {
      EXPECT_EQ(finish.audio_cues, QStringList{QStringLiteral("arena.bout_won")});
      EXPECT_FALSE(victory.is_game_over());
      const auto dressed =
          round == 0 ? wounded + scipio->max_health / 2 : scipio->max_health;
      EXPECT_EQ(scipio->health, dressed);
      (void)m_waves.advance(binding, 8.1F, false);
      EXPECT_TRUE(m_waves.status().value("warning").toBool());
      const auto saved = m_waves.serialize();
      m_waves.restore(binding, saved);
      EXPECT_EQ(m_world.try_get<UnitComponent>(player)->health, dressed);
    } else {
      EXPECT_TRUE(finish.audio_cues.isEmpty());
      EXPECT_EQ(scipio->health, wounded);
    }
  }
  EXPECT_EQ(victory.get_victory_state(), "victory");
}

TEST_F(MissionStartupTest, ColosseumCrowdReactsOncePerMilestoneAcrossReload) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_duels_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  const auto heard = [&](float seconds) {
    return m_waves.advance(binding, seconds, false).audio_cues;
  };
  EXPECT_EQ(heard(1.0F), QStringList{QStringLiteral("arena.challenge")});
  EXPECT_EQ(heard(4.0F), QStringList{QStringLiteral("arena.entrance")});
  ASSERT_NE(local_commander(), nullptr);
  const auto player = local_commander()->get_id();
  ASSERT_FALSE(m_waves.pending_waves().empty());
  const auto& ids = m_waves.pending_waves().front().spawned_entity_ids;
  ASSERT_EQ(ids.size(), 1U);
  const auto rival = ids.front();
  --m_world.try_get<UnitComponent>(player)->health;
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.first_blood")});
  m_waves.restore(binding, m_waves.serialize());
  --m_world.try_get<UnitComponent>(rival)->health;
  EXPECT_TRUE(heard(k_tick).isEmpty());

  auto* opponent = m_world.try_get<UnitComponent>(rival);
  opponent->health = opponent->max_health / 4;
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.last_stand")});
  m_waves.restore(binding, m_waves.serialize());
  m_world.try_get<UnitComponent>(player)->health = 1;
  EXPECT_TRUE(heard(k_tick).isEmpty());
}

TEST_F(MissionStartupTest, ColosseumCrowdStillCountsAFallenElephantAfterReload) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_duels_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  const auto heard = [&](float seconds) {
    return m_waves.advance(binding, seconds, false).audio_cues;
  };
  ASSERT_GE(m_waves.pending_waves().size(), 3U);
  for (int round = 0; round < 2; ++round) {
    (void)heard(8.0F);
    const auto& fighters = m_waves.pending_waves()[round].spawned_entity_ids;
    ASSERT_EQ(fighters.size(), 1U);
    m_world.try_get<UnitComponent>(fighters.front())->health = 0;
    (void)heard(k_tick);
    (void)heard(8.1F);
  }
  (void)heard(8.0F);
  const auto fighters = m_waves.pending_waves()[2].spawned_entity_ids;
  ASSERT_EQ(fighters.size(), 3U);
  const auto health = [&](EntityID id) {
    return m_world.try_get<UnitComponent>(id)->health;
  };
  const int remaining = health(fighters[0]) + health(fighters[1]);
  const int opening = remaining + health(fighters[2]);
  m_world.destroy_entity(fighters[2]);
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.first_blood")});
  m_waves.restore(binding, m_waves.serialize());
  EXPECT_TRUE(heard(5.0F).isEmpty());

  // The elephant costs just under a fifth of the original force. A small
  // follow-up hit should now carry the bout across the first cheer threshold.
  const int damage = remaining - opening * 4 / 5;
  ASSERT_GT(damage, 0);
  m_world.try_get<UnitComponent>(fighters[0])->health -= damage;
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.cheer")});
}

TEST_F(MissionStartupTest, ColosseumCrowdFollowsTheExchangeWithoutStackingShouts) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_duels_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  const auto heard = [&](float seconds) {
    return m_waves.advance(binding, seconds, false).audio_cues;
  };
  (void)heard(5.1F);
  ASSERT_NE(local_commander(), nullptr);
  auto* player = m_world.try_get<UnitComponent>(local_commander()->get_id());
  const auto& ids = m_waves.pending_waves().front().spawned_entity_ids;
  ASSERT_EQ(ids.size(), 1U);
  auto* rival = m_world.try_get<UnitComponent>(ids.front());
  --rival->health;
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.first_blood")});
  player->health = player->max_health * 4 / 5;
  EXPECT_TRUE(heard(k_tick).isEmpty());
  EXPECT_TRUE(heard(5.0F).isEmpty());
  rival->health = rival->max_health * 4 / 5;
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.cheer")});
  m_waves.restore(binding, m_waves.serialize());
  player->health = player->max_health * 3 / 5;
  EXPECT_TRUE(heard(k_tick).isEmpty());
  EXPECT_TRUE(heard(5.0F).isEmpty());
  player->health = player->max_health * 2 / 5;
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.gasp")});
  EXPECT_TRUE(heard(5.0F).isEmpty());
  auto* defence = local_commander()->get_component<RpgHealthComponent>();
  if (!defence) {
    defence = local_commander()->add_component<RpgHealthComponent>();
  }
  defence->record({.outcome = RpgContactOutcome::PerfectGuard});
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.parry")});
  m_waves.restore(binding, m_waves.serialize());
  EXPECT_TRUE(heard(5.0F).isEmpty());
  rival->health = rival->max_health / 4;
  EXPECT_EQ(heard(k_tick), QStringList{QStringLiteral("arena.last_stand")});
}

TEST_F(MissionStartupTest, ColosseumCannotReviveAFallenChampion) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_duels_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  (void)m_waves.advance(binding, 6.0F, false);
  ASSERT_NE(local_commander(), nullptr);
  const auto player = local_commander()->get_id();
  m_world.try_get<UnitComponent>(player)->health = 0;
  clear_ambush();
  EXPECT_TRUE(m_waves.advance(binding, 0.1F, false).audio_cues.isEmpty());
  victory.update(m_world, 1.0F);
  EXPECT_EQ(m_world.try_get<UnitComponent>(player)->health, 0);
  EXPECT_EQ(victory.get_victory_state(), "defeat");
}

TEST_F(MissionStartupTest, ModdedTroopsKeepIdentityAcrossForcesAndSaves) {
  using namespace Engine::Core;
  QTemporaryDir root;
  ASSERT_TRUE(root.isValid());
  ASSERT_TRUE(QDir(root.path()).mkdir("hillwatch"));
  const auto write = [&root](const QString& name, const QByteArray& data) {
    QFile file(root.filePath(name));
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
  };
  ASSERT_TRUE(write("hillwatch/manifest.json", R"({
    "schema":1,"id":"hillwatch","version":"1.0.0","engine":"0.6","name":"Hillwatch",
    "troops":[{"id":"hillwatch.guard","name":"Hill Guard","base":"spearman",
               "health":937,"speed":2.5,"melee_damage":71,"vision_range":19}],
    "nations":[{"id":"hillwatch.watch","name":"The Watch","base":"roman_republic",
                "troops":{"spearman":"hillwatch.guard"}}]
  })"));
  ASSERT_TRUE(write("enabled.json", R"({"enabled":["hillwatch"]})"));
  auto& mods = Game::Mods::registry();
  const auto cleanup = qScopeGuard([&mods] { (void)mods.initialize(QString{}); });
  ASSERT_TRUE(mods.initialize(root.path())) << mods.error().toStdString();

  Game::Map::MapDefinition map;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_bytes(
      R"({"name":"Trial","grid":{"width":21,"height":21,"tile_size":1},
          "spawns":[{"type":"spearman","nation":"hillwatch.watch","x":7,"z":7,"player_id":1},
                    {"type":"spearman","x":8,"z":8,"player_id":2}]})",
      map,
      &m_error))
      << m_error.toStdString();
  ASSERT_EQ(map.spawns.size(), 2U);
  EXPECT_EQ(map.spawns.front().type, Game::Units::SpawnType::Spearman);
  EXPECT_EQ(map.spawns.front().mod_troop_id, "hillwatch.guard");
  EXPECT_TRUE(map.spawns.back().mod_troop_id.isEmpty());

  QFile source(QString::fromLatin1(k_mission_file));
  ASSERT_TRUE(source.open(QIODevice::ReadOnly));
  auto mission = QJsonDocument::fromJson(source.readAll()).object();
  auto player = mission.value("player_setup").toObject();
  player["nation"] = "hillwatch.watch";
  auto units = player.value("starting_units").toArray();
  units.append(QJsonObject{{"type", "spearman"},
                           {"nation", "roman_republic"},
                           {"position", QJsonObject{{"x", 36}, {"z", 66}}}});
  player["starting_units"] = units;
  mission["player_setup"] = player;
  auto opponents = mission.value("ai_setups").toArray();
  ASSERT_FALSE(opponents.isEmpty());
  auto opponent = opponents.at(0).toObject();
  auto waves = opponent.value("waves").toArray();
  ASSERT_FALSE(waves.isEmpty());
  auto wave = waves.at(0).toObject();
  wave["composition"] =
      QJsonArray{QJsonObject{{"type", "hillwatch.guard"}, {"count", 1}}};
  waves[0] = wave;
  opponent["waves"] = waves;
  opponents[0] = opponent;
  mission["ai_setups"] = opponents;
  ASSERT_TRUE(write("ford.json", QJsonDocument(mission).toJson()));
  ASSERT_TRUE(prepare_mission(root.filePath("ford.json").toLatin1().constData()))
      << m_error.toStdString();

  bool checked_variant = false;
  bool checked_base = false;
  for (auto [id, unit] : m_world.view<const UnitComponent>()) {
    if (unit.owner_id != k_local_owner ||
        unit.spawn_type != Game::Units::SpawnType::Spearman) {
      continue;
    }
    const auto saved = Serialization::serialize_entity(m_world.get_entity(id));
    const auto* variant = m_world.try_get<const ModTroopComponent>(id);
    if (variant == nullptr) {
      checked_base = true;
      EXPECT_NE(unit.max_health, 937);
      EXPECT_FALSE(saved.value("unit").toObject().contains("mod_troop_id"));
      continue;
    }
    checked_variant = true;
    EXPECT_EQ(variant->id, "hillwatch.guard");
    EXPECT_EQ(unit.health, 937);
    EXPECT_EQ(unit.max_health, 937);
    EXPECT_FLOAT_EQ(unit.speed, 2.5F);
    EXPECT_FLOAT_EQ(unit.vision_range, 19.0F);
    const auto* attack = m_world.try_get<const AttackComponent>(id);
    ASSERT_NE(attack, nullptr);
    EXPECT_EQ(attack->melee_damage, 71);
    App::World::UnitDescription description;
    ASSERT_TRUE(App::World::describe_unit(&m_world, id, description));
    EXPECT_EQ(description.name, "Hill Guard");

    StandaloneEntity restored;
    Serialization::deserialize_entity(&restored.entity(), saved);
    const auto* restored_id = restored->get_component<ModTroopComponent>();
    ASSERT_NE(restored_id, nullptr);
    EXPECT_EQ(restored_id->id, variant->id);
    ASSERT_NE(restored->get_component<UnitComponent>(), nullptr);
    EXPECT_EQ(restored->get_component<UnitComponent>()->health, 937);
  }
  EXPECT_TRUE(checked_variant);
  EXPECT_TRUE(checked_base);

  ASSERT_FALSE(m_pending_waves.empty());
  const auto result = Game::Mission::MissionWaves{}.spawn(
      {.world = m_world, .level = m_level, .campaign_mission_elapsed = 80.0F},
      m_pending_waves.front());
  ASSERT_FALSE(result.spawned_entity_ids.empty());
  const auto* enemy = m_world.try_get<UnitComponent>(result.spawned_entity_ids.front());
  ASSERT_NE(enemy, nullptr);
  EXPECT_EQ(enemy->max_health, 937);
}

TEST_F(MissionStartupTest, ParsesTheMissionMapOnce) {
  ASSERT_TRUE(prepare_mission()) << m_error.toStdString();

  const auto after_setup = Game::Map::MapContextStore::statistics();
  EXPECT_EQ(after_setup.parses, 1U)
      << "mission startup reparsed the mission map " << after_setup.parses
      << " times; every consumer must reuse Game::Map::MapContextStore";
  EXPECT_GT(after_setup.reuses, 0U)
      << "no consumer reused the loaded map context - the store is not on the "
         "startup path";

  const auto position_to_world = Game::Mission::make_mission_position_to_world(m_level);
  (void)position_to_world({.x = 0.0F, .z = 0.0F});
  (void)Game::Mission::commander_troops_for_map(m_level.map_path);

  const auto after_consumers = Game::Map::MapContextStore::statistics();
  EXPECT_EQ(after_consumers.parses, 1U)
      << "a mission subsystem reparsed the map for coordinate conversion or "
         "metadata";
}

TEST_F(MissionStartupTest, InitialAiSnapshotsAreBuiltBeforeTheFirstPlayableFrame) {
  ASSERT_TRUE(prepare_mission()) << m_error.toStdString();

  auto* ai_system = m_world.get_system<Game::Systems::AISystem>();
  ASSERT_NE(ai_system, nullptr);
  ASSERT_GT(ai_system->ai_player_count(), 0U);
  EXPECT_FALSE(ai_system->initial_decisions_ready())
      << "initial AI state must not report ready before it is prepared";

  ai_system->prepare_initial_decisions(m_world);
  EXPECT_TRUE(ai_system->await_initial_decisions(std::chrono::milliseconds(5000)));
  EXPECT_TRUE(ai_system->initial_decisions_ready());

  const auto prepared_snapshots = ai_system->snapshot_build_count();
  EXPECT_EQ(prepared_snapshots, ai_system->ai_player_count());

  for (int step = 0; step < 12; ++step) {
    m_world.update(k_tick);
  }

  EXPECT_EQ(ai_system->snapshot_build_count(), prepared_snapshots)
      << "the first playable frames rebuilt AI world snapshots that the loading "
         "phase had already produced";
  EXPECT_GT(ai_system->completed_decision_count(), 0U)
      << "the decisions prepared during loading were never applied";
}

TEST_F(MissionStartupTest, StartingUnitsStandApartOnOpenGround) {

  ASSERT_TRUE(prepare_mission("assets/missions/the_timber_levy.json"))
      << m_error.toStdString();

  struct Placed {
    Engine::Core::EntityID id;
    QVector3D root;
    float radius;
  };
  std::vector<Placed> units;
  for (auto* entity : m_world.collect_entities_with<Engine::Core::UnitComponent>()) {
    const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    if (unit == nullptr || transform == nullptr || unit->owner_id != k_local_owner ||
        entity->has_component<Engine::Core::BuildingComponent>() ||
        !entity->has_component<Engine::Core::MovementComponent>()) {
      continue;
    }
    units.push_back(
        {entity->get_id(),
         QVector3D(transform->position.x, 0.0F, transform->position.z),
         Game::Systems::CommandService::get_unit_radius(m_world, entity->get_id())});
  }
  ASSERT_GE(units.size(), 9U);

  const Game::Systems::BodyProfile point_body;
  for (std::size_t first = 0; first < units.size(); ++first) {
    EXPECT_TRUE(Game::Systems::Walkability::can_stand(units[first].root, point_body))
        << "unit " << units[first].id << " starts on ground it cannot stand on at ("
        << units[first].root.x() << ", " << units[first].root.z() << ")";
    for (std::size_t second = first + 1; second < units.size(); ++second) {
      const float gap = (units[first].root - units[second].root).length() -
                        units[first].radius - units[second].radius;
      EXPECT_GE(gap, -0.05F) << "units " << units[first].id << " and "
                             << units[second].id << " start overlapping by " << -gap
                             << " m";
    }
  }
}

TEST_F(MissionStartupTest, StartingUnitsCanFieldCarthagesAllies) {
  QFile source(QString::fromLatin1(k_mission_file));
  ASSERT_TRUE(source.open(QIODevice::ReadOnly));
  QJsonObject root = QJsonDocument::fromJson(source.readAll()).object();
  QJsonObject player = root.value(QStringLiteral("player_setup")).toObject();
  player[QStringLiteral("nation")] = QStringLiteral("carthage");
  QJsonArray units = player.value(QStringLiteral("starting_units")).toArray();
  units.append(QJsonObject{{"type", "swordsman"},
                           {"count", 1},
                           {"nation", "gauls"},
                           {"position", QJsonObject{{"x", 36.0}, {"z", 66.0}}}});
  units.append(QJsonObject{{"type", "horse_swordsman"},
                           {"count", 1},
                           {"nation", "iberians"},
                           {"position", QJsonObject{{"x", 42.0}, {"z", 66.0}}}});
  player[QStringLiteral("starting_units")] = units;
  root[QStringLiteral("player_setup")] = player;

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("sallow_ford_with_allies.json"));
  QFile out(path);
  ASSERT_TRUE(out.open(QIODevice::WriteOnly));
  out.write(QJsonDocument(root).toJson());
  out.close();

  ASSERT_TRUE(prepare_mission(path.toUtf8().constData())) << m_error.toStdString();

  int gallic_swordsmen = 0;
  int iberian_riders = 0;
  int carthaginians = 0;
  for (auto* entity : m_world.collect_entities_with<Engine::Core::UnitComponent>()) {
    const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    const auto* renderable = entity->get_component<Engine::Core::RenderableComponent>();
    if (unit == nullptr || unit->owner_id != k_local_owner ||
        entity->has_component<Engine::Core::BuildingComponent>()) {
      continue;
    }
    switch (unit->nation_id) {
    case Game::Systems::NationID::Gauls:
      EXPECT_EQ(unit->spawn_type, Game::Units::SpawnType::Swordsman);
      ASSERT_NE(renderable, nullptr);
      EXPECT_EQ(renderable->renderer_id, "troops/gauls/swordsman");
      ++gallic_swordsmen;
      break;
    case Game::Systems::NationID::Iberians:
      EXPECT_EQ(unit->spawn_type, Game::Units::SpawnType::MountedSwordsman);
      ASSERT_NE(renderable, nullptr);
      EXPECT_EQ(renderable->renderer_id, "troops/iberians/horse_swordsman");
      ++iberian_riders;
      break;
    case Game::Systems::NationID::Carthage:
      ++carthaginians;
      break;
    default:
      break;
    }
  }
  EXPECT_EQ(gallic_swordsmen, 1);
  EXPECT_EQ(iberian_riders, 1);
  EXPECT_GT(carthaginians, 0) << "the rest of the army keeps the owner's nation";
}

TEST_F(MissionStartupTest, ThirdRisingSendsUndeadRamsWithTheAssault) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_bridge_mission)) << m_error.toStdString();
  ASSERT_EQ(m_pending_waves.size(), 4U);
  const auto& third = m_pending_waves[2];
  const auto result = Game::Mission::MissionWaves{}.spawn(
      {.world = m_world, .level = m_level, .campaign_mission_elapsed = 160.0F}, third);
  int rams = 0;
  for (const auto id : result.spawned_entity_ids) {
    const auto* unit = m_world.try_get<UnitComponent>(id);
    if (unit && unit->spawn_type == Game::Units::SpawnType::Ram) {
      ++rams;
      EXPECT_EQ(unit->owner_id, third.owner_id);
      EXPECT_TRUE(m_world.has<UndeadComponent>(id));
      EXPECT_TRUE(m_world.has<AssaultWaveComponent>(id));
    }
  }
  EXPECT_EQ(rams, 2);
}

TEST_F(MissionStartupTest, BridgeEvacuationNeedsEveryArrivalAndSurvivesSaving) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_bridge_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  victory.update(m_world, 0.4F);
  ASSERT_EQ(victory.optional_objectives().size(), 2U);
  EXPECT_FALSE(victory.optional_objectives().front().complete);
  const auto opening = m_waves.status();
  EXPECT_FALSE(opening.value("gate_breached").toBool());
  EXPECT_EQ(opening.value("evacuation_total").toInt(), 0);

  const auto state = m_waves.serialize().value("evacuation").toObject();
  const EntityID gate = state.value("gate").toVariant().toULongLong();
  ASSERT_NE(gate, NULL_ENTITY);
  ASSERT_TRUE(m_world.has<GateComponent>(gate));
  EXPECT_FALSE(Game::Systems::may_be_dismantled(*m_world.get_entity(gate)))
      << "pulling it down would earn the evacuation bonus without an enemy in sight";
  m_world.destroy_entity(gate);
  (void)m_waves.advance(binding, k_tick, false);
  const auto alarm = m_waves.status();
  ASSERT_TRUE(alarm.value("gate_breached").toBool());
  const int total = alarm.value("evacuation_total").toInt();
  ASSERT_GE(total, 6);
  ASSERT_EQ(alarm.value("evacuation_safe").toInt(), 0);
  const auto waiting =
      m_waves.serialize().value("evacuation").toObject().value("waiting").toArray();
  ASSERT_EQ(waiting.size(), total);
  const QVector3D road(alarm.value("evacuation_x").toFloat(),
                       0.0F,
                       alarm.value("evacuation_z").toFloat());
  ASSERT_TRUE(Game::Systems::Walkability::can_stand(road, {}));

  // All but one have reached the road. The last still needs a player move.
  const EntityID last = waiting.last().toVariant().toULongLong();
  for (const auto saved_id : waiting) {
    const EntityID id = saved_id.toVariant().toULongLong();
    const auto* resident = m_world.try_get<SettlementResidentComponent>(id);
    ASSERT_NE(resident, nullptr);
    EXPECT_TRUE(resident->released);
    EXPECT_TRUE(resident->evacuating);
    EXPECT_FALSE(m_world.has<CivilianDeliveryComponent>(id));
    auto* at = m_world.try_get<TransformComponent>(id);
    ASSERT_NE(at, nullptr);
    at->position.x = road.x();
    at->position.z = road.z() - (id == last ? 6.0F : 0.0F);
  }
  (void)m_waves.advance(binding, k_tick, false);
  victory.update(m_world, k_tick);
  EXPECT_EQ(victory.optional_objectives().back().progress, total - 1);
  EXPECT_EQ(m_waves.status().value("evacuation_bonus").toInt(), 0);
  EXPECT_FALSE(victory.is_game_over());

  const auto partial = m_waves.serialize();
  const auto world_state = Serialization::serialize_world(&m_world);
  m_world.clear();
  Serialization::deserialize_world(&m_world, world_state);
  m_waves.restore(binding, partial);
  const auto* resident = m_world.try_get<SettlementResidentComponent>(last);
  ASSERT_NE(resident, nullptr);
  ASSERT_TRUE(resident->evacuating);
  EXPECT_EQ(m_waves.status().value("evacuation_safe").toInt(), total - 1);
  EXPECT_EQ(m_waves.status().value("gate_z"), opening.value("gate_z"));

  Game::Systems::CommandService::move_unit(m_world, last, road);
  for (int i = 0; i < 60 * 8 && m_world.has<UnitComponent>(last); ++i) {
    m_world.update(k_tick);
    (void)m_waves.advance(binding, k_tick, false);
  }
  victory.update(m_world, k_tick);
  EXPECT_EQ(m_waves.status().value("evacuation_safe").toInt(), total);
  EXPECT_EQ(m_waves.status().value("evacuation_bonus").toInt(), 1000);
  EXPECT_TRUE(victory.optional_objectives().back().complete);
  EXPECT_FALSE(victory.optional_objectives().front().complete);
  EXPECT_FALSE(victory.is_game_over());

  m_waves.restore(binding, m_waves.serialize());
  const auto next = m_waves.advance(binding, k_tick, false);
  EXPECT_TRUE(next.announcements.isEmpty());
  EXPECT_EQ(m_waves.status().value("evacuation_bonus").toInt(), 1000);
  EXPECT_EQ(m_waves.status().value("evacuation_total").toInt(), total);
}

TEST_F(MissionStartupTest, WhoeverStillWalksIsSafeOnceTheLastRisingIsBroken) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_bridge_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  const auto state = m_waves.serialize().value("evacuation").toObject();
  m_world.destroy_entity(state.value("gate").toVariant().toULongLong());
  (void)m_waves.advance(binding, k_tick, false);
  const int total = m_waves.status().value("evacuation_total").toInt();
  ASSERT_GE(total, 6);
  EXPECT_EQ(m_waves.status().value("evacuation_bonus").toInt(), 0);

  for (std::size_t i = 0; i < m_waves.pending_waves().size(); ++i) {
    m_waves.director().note_spawned(i, {});
  }
  (void)m_waves.advance(binding, k_tick, false);
  victory.update(m_world, 0.4F);
  ASSERT_TRUE(victory.is_game_over());
  EXPECT_EQ(victory.get_victory_state(), "victory");
  EXPECT_TRUE(victory.optional_objectives().back().complete);
  EXPECT_EQ(m_waves.status().value("evacuation_safe").toInt(), total);
  EXPECT_EQ(m_waves.status().value("evacuation_bonus").toInt(), 1000);
}

TEST_F(MissionStartupTest, LosingACivilianCostsOnlyTheBridgeBonus) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_bridge_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  const auto state = m_waves.serialize().value("evacuation").toObject();
  const EntityID gate = state.value("gate").toVariant().toULongLong();
  ASSERT_NE(gate, NULL_ENTITY);
  m_world.destroy_entity(gate);
  (void)m_waves.advance(binding, k_tick, false);
  const auto alarm = m_waves.status();
  const auto waiting =
      m_waves.serialize().value("evacuation").toObject().value("waiting").toArray();
  ASSERT_GE(waiting.size(), 2);
  m_world.destroy_entity(waiting.first().toVariant().toULongLong());
  (void)m_waves.advance(binding, k_tick, false);
  const auto survivors = m_waves.status();
  EXPECT_TRUE(survivors.value("evacuation_failed").toBool());
  EXPECT_EQ(survivors.value("evacuation_waiting").toInt(), waiting.size() - 1);
  for (qsizetype i = 1; i < waiting.size(); ++i) {
    const EntityID id = waiting.at(i).toVariant().toULongLong();
    auto* at = m_world.try_get<TransformComponent>(id);
    ASSERT_NE(at, nullptr);
    at->position.x = alarm.value("evacuation_x").toFloat();
    at->position.z = alarm.value("evacuation_z").toFloat();
  }
  (void)m_waves.advance(binding, k_tick, false);
  victory.update(m_world, 0.4F);
  EXPECT_TRUE(m_waves.status().value("evacuation_failed").toBool());
  EXPECT_EQ(m_waves.status().value("evacuation_waiting").toInt(), 0);
  EXPECT_EQ(m_waves.status().value("evacuation_safe").toInt(), waiting.size() - 1);
  EXPECT_EQ(m_waves.status().value("evacuation_bonus").toInt(), 0);
  EXPECT_FALSE(victory.optional_objectives().back().complete);
  EXPECT_FALSE(victory.is_game_over());
}

TEST_F(MissionStartupTest, SaltRoadWagonsStayOnTheRoadUnderRepeatedHits) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  advance_convoy(binding, 240);
  ASSERT_TRUE(m_waves.convoy_status().value("holding").toBool());
  const auto wagons = wagon_ids();
  ASSERT_EQ(wagons.size(), 3U);
  const auto id = wagons.at(1);
  const auto before = m_world.try_get<TransformComponent>(id)->position;
  auto* hit = m_world.emplace<HitFeedbackComponent>(id);
  for (int i = 0; i < 10; ++i) {
    hit->is_reacting = true;
    hit->knockback_x = -0.15F;
    hit->knockback_z = 0.1F;
    Game::Systems::Combat::process_hit_feedback(&m_world, 0.5F);
  }
  const auto after = m_world.try_get<TransformComponent>(id)->position;
  EXPECT_FLOAT_EQ(after.x, before.x);
  EXPECT_FLOAT_EQ(after.z, before.z);
}

TEST_F(MissionStartupTest, SaltRoadCheckpointsAndReliefSurviveASaveRoundTrip) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  const auto& definition = *m_campaign.current_mission_definition();
  ASSERT_TRUE(definition.start_in_commander_mode);
  ASSERT_TRUE(definition.convoy.has_value());
  const auto wagons = wagon_ids();
  ASSERT_EQ(wagons.size(), 3U);
  for (const auto wagon : wagons) {
    int guards = 0;
    for (auto [id, guard] : m_world.view<const GuardModeComponent>()) {
      guards += guard.active && guard.guarded_entity_id == wagon;
    }
    EXPECT_EQ(guards, 1) << "each wagon should leave camp with an escort";
  }
  EXPECT_EQ(m_waves.director().total_wave_count(), 3);

  const auto world_position = Game::Mission::make_mission_position_to_world(m_level);
  for (std::size_t i = 1; i < definition.convoy->route.size(); ++i) {
    const auto start = world_position(definition.convoy->route[i - 1].position);
    const auto end = world_position(definition.convoy->route[i].position);
    for (int j = 0; j <= 10; ++j) {
      EXPECT_TRUE(Game::Systems::Walkability::can_stand(
          start + (end - start) * (static_cast<float>(j) / 10.0F), {}))
          << "the escort needs walkable ground on route segment " << i;
    }
  }

  advance_convoy(binding, 240);
  const auto halted = m_waves.convoy_status();
  EXPECT_TRUE(halted.value("holding").toBool());
  EXPECT_EQ(halted.value("destination").toString(), "The Broken Arch");
  EXPECT_EQ(m_waves.status().value("live_enemies").toInt(), 2);
  ASSERT_GT(halted.value("relief_eta").toInt(), 0);

  const auto original_wagons = wagon_ids();
  m_world.try_get<UnitComponent>(original_wagons.front())->health -= 160;
  const QJsonObject mission_state = m_waves.serialize();
  const QJsonDocument world_state = Serialization::serialize_world(&m_world);
  m_world.clear();
  Serialization::deserialize_world(&m_world, world_state);
  m_waves.restore(binding, mission_state);
  EXPECT_EQ(wagon_ids().size(), 3U);
  EXPECT_EQ(m_world.try_get<UnitComponent>(original_wagons.front())->health,
            definition.convoy->wagon_health - 160);
  EXPECT_EQ(m_waves.convoy_status().value("fraction"), halted.value("fraction"));
  EXPECT_EQ(m_waves.convoy_status().value("relief_eta"), halted.value("relief_eta"));

  advance_convoy(binding, 140);
  EXPECT_EQ(m_waves.convoy_status().value("fraction"), halted.value("fraction"));
  EXPECT_FALSE(m_waves.convoy_status().contains("relief_eta"));
  EXPECT_EQ(m_waves.status().value("live_enemies").toInt(), 2);
  EXPECT_EQ(m_waves.director().cleared_wave_count(), 0);
  int escorts = 0;
  for (auto [id, unit, guard] :
       m_world.view<const UnitComponent, const GuardModeComponent>()) {
    if (unit.owner_id == k_local_owner && guard.active) {
      const auto* wagon = m_world.try_get<UnitComponent>(guard.guarded_entity_id);
      ASSERT_NE(wagon, nullptr);
      EXPECT_EQ(wagon->spawn_type, Game::Units::SpawnType::SupplyWagon);
      ASSERT_NE(m_world.try_get<TransformComponent>(id), nullptr);
      ++escorts;
    }
  }
  EXPECT_EQ(escorts, 5);

  // Losing the medicine changes the outcome report while the two surviving
  // loads still satisfy the primary escort objective.
  const auto medicine = cargo_id("medicine");
  ASSERT_NE(medicine, NULL_ENTITY);
  m_world.destroy_entity(medicine);
  Game::Systems::GateSystem gates;
  const auto entries = m_world.collect_entities_with<GateComponent>();
  ASSERT_EQ(entries.size(), 1U);
  const auto gate_id = entries.front()->get_id();
  const auto gate_x = m_world.try_get<TransformComponent>(gate_id)->position.x;
  int crossings = 0;
  for (int i = 0; i < 1800 && !victory.is_game_over(); ++i) {
    clear_ambush();
    (void)m_waves.advance(binding, 0.1F, false);
    gates.update(&m_world, 0.1F);
    for (const auto wagon : wagon_ids()) {
      if (std::abs(m_world.try_get<TransformComponent>(wagon)->position.x - gate_x) <
          2.0F) {
        ASSERT_TRUE(m_world.try_get<GateComponent>(gate_id)->is_passable());
        ++crossings;
      }
    }
    victory.update(m_world, 0.1F);
  }
  EXPECT_GT(crossings, 0);
  for (const auto wagon : wagon_ids()) {
    EXPECT_GT(m_world.try_get<TransformComponent>(wagon)->position.x, gate_x + 2.0F);
  }

  // This fixture advances the convoy without marching the troops. Both relief
  // groups must have formed up inside the post, even with its tower in sight.
  const auto gate_z = m_world.try_get<TransformComponent>(gate_id)->position.z;
  int relief_groups = 0;
  for (const auto& wave : m_waves.pending_waves()) {
    if (!wave.reinforcement || (wave.convoy_checkpoint != "terraces" &&
                                wave.convoy_checkpoint != "approach")) {
      continue;
    }
    ASSERT_FALSE(wave.spawned_entity_ids.empty());
    for (const auto id : wave.spawned_entity_ids) {
      const auto* position = m_world.try_get<TransformComponent>(id);
      ASSERT_NE(position, nullptr);
      EXPECT_GT(position->position.x, gate_x);
      EXPECT_LT(std::abs(position->position.z - gate_z), 15.0F);
    }
    ++relief_groups;
  }
  EXPECT_EQ(relief_groups, 2);
  EXPECT_EQ(m_waves.director().cleared_wave_count(), 3);
  EXPECT_EQ(m_waves.convoy_status().value("delivered").toInt(), 2);
  EXPECT_DOUBLE_EQ(m_waves.convoy_status().value("fraction").toDouble(), 1.0);
  EXPECT_EQ(m_waves.convoy_status().value("report").toString(),
            definition.convoy->wagons.at(1).loss_report);
  EXPECT_EQ(victory.get_victory_state(), "victory");
  ASSERT_EQ(victory.optional_objectives().size(), 1U);
  EXPECT_FALSE(victory.optional_objectives().front().complete);
}

TEST_F(MissionStartupTest, SaltRoadRepairsOnlyTheWorstDamageAfterAClear) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  advance_convoy(binding, 240);
  ASSERT_TRUE(m_waves.convoy_status().value("can_repair").toBool());
  const auto grain = cargo_id("grain");
  const auto medicine = cargo_id("medicine");
  ASSERT_NE(grain, NULL_ENTITY);
  ASSERT_NE(medicine, NULL_ENTITY);
  auto* food = m_world.try_get<UnitComponent>(grain);
  auto* physic = m_world.try_get<UnitComponent>(medicine);
  ASSERT_NE(food, nullptr);
  ASSERT_NE(physic, nullptr);
  food->health -= 120;
  physic->health -= 600;
  advance_convoy(binding, 1);
  EXPECT_TRUE(m_waves.convoy_status()
                  .value("wagons")
                  .toList()
                  .at(1)
                  .toMap()
                  .value("under_fire")
                  .toBool());
  clear_ambush();
  advance_convoy(binding, 25);
  EXPECT_FALSE(m_waves.convoy_status().value("holding").toBool());
  EXPECT_EQ(food->health, food->max_health - 120);
  EXPECT_EQ(physic->health, physic->max_health - 600 + 390);
  advance_convoy(binding, 10);
  EXPECT_EQ(physic->health, physic->max_health - 600 + 390);
}

TEST_F(MissionStartupTest, SaltRoadToolsCannotRepairAfterTheirWagonFalls) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  advance_convoy(binding, 240);
  const auto tools = cargo_id("tools");
  ASSERT_NE(tools, NULL_ENTITY);
  m_world.destroy_entity(tools);
  auto* grain = m_world.try_get<UnitComponent>(cargo_id("grain"));
  ASSERT_NE(grain, nullptr);
  grain->health -= 100;
  const auto loss = m_waves.advance(binding, 0.1F, false);
  EXPECT_TRUE(loss.announcements.join(' ').contains("No more repairs."));
  EXPECT_FALSE(m_waves.advance(binding, 0.1F, false)
                   .announcements.join(' ')
                   .contains("No more repairs."));
  EXPECT_FALSE(m_waves.convoy_status().value("can_repair").toBool());
  clear_ambush();
  advance_convoy(binding, 20);
  EXPECT_FALSE(m_waves.convoy_status().value("holding").toBool());
  EXPECT_EQ(grain->health, grain->max_health - 100);
  EXPECT_EQ(m_waves.convoy_status().value("available").toInt(), 2);
}

TEST_F(MissionStartupTest, SaltRoadSignalMustBeHeldAndBypassedRaidersSurvive) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  const auto status = [&] {
    return m_waves.convoy_status();
  };
  for (int i = 0; i < 250 && !status().value("holding").toBool(); ++i) {
    advance_convoy(binding, 1);
  }
  ASSERT_TRUE(status().value("signal").toBool());
  EXPECT_FALSE(status().value("signal_ready").toBool());
  EXPECT_EQ(status().value("phase").toInt(), 1);
  const auto stand_by_fire = [&](float offset) {
    for (auto [id, commander, unit, transform] : m_world.view<const CommanderComponent,
                                                              const UnitComponent,
                                                              TransformComponent>()) {
      (void)id;
      (void)commander;
      if (unit.owner_id == k_local_owner) {
        transform.position.x = status().value("target_x").toFloat() + offset;
        transform.position.z = status().value("target_z").toFloat();
        return;
      }
    }
    FAIL() << "missing convoy commander";
  };
  stand_by_fire(0);
  advance_convoy(binding, 25);
  EXPECT_FLOAT_EQ(status().value("signal_held").toFloat(), 0.0F);
  advance_convoy(binding, 35);
  ASSERT_TRUE(status().value("signal_ready").toBool());
  EXPECT_GT(status().value("signal_held").toFloat(), 0.0F);
  stand_by_fire(12);
  advance_convoy(binding, 1);
  EXPECT_FLOAT_EQ(status().value("signal_held").toFloat(), 0.0F);
  const auto grain = cargo_id("grain");
  ASSERT_NE(grain, NULL_ENTITY);
  m_world.try_get<UnitComponent>(grain)->health -= 200;
  stand_by_fire(0);
  advance_convoy(binding, 30);
  const auto holding = status();
  ASSERT_NEAR(holding.value("signal_held").toFloat(), 3.0F, 0.01F);
  const auto state = m_waves.serialize();
  const auto snapshot = Serialization::serialize_world(&m_world);
  m_world.clear();
  Serialization::deserialize_world(&m_world, snapshot);
  m_waves.restore(binding, state);
  EXPECT_EQ(status().value("signal_held"), holding.value("signal_held"));
  advance_convoy(binding, 28);
  EXPECT_TRUE(status().value("holding").toBool());
  advance_convoy(binding, 5);
  EXPECT_FALSE(status().value("holding").toBool());
  EXPECT_GT(status().value("fraction").toFloat(), holding.value("fraction").toFloat());
  EXPECT_EQ(m_waves.status().value("live_enemies").toInt(), 2);
  EXPECT_EQ(m_waves.director().cleared_wave_count(), 0);
  const auto* wagon = m_world.try_get<UnitComponent>(grain);
  ASSERT_NE(wagon, nullptr);
  EXPECT_EQ(wagon->health, wagon->max_health - 200);
  // A later ambush can still start while the first raiders are in pursuit.
  advance_convoy(binding, 300);
  ASSERT_EQ(status().value("phase").toInt(), 2);
  EXPECT_EQ(status().value("destination").toString(), "Olive Terraces");
  EXPECT_FALSE(status().value("signal_ready").toBool());
  advance_convoy(binding, 40);
  EXPECT_TRUE(status().value("signal_ready").toBool());
  for (int tick = 0; tick < 1000 && !victory.is_game_over(); ++tick) {
    if (status().value("holding").toBool()) {
      stand_by_fire(0);
    }
    advance_convoy(binding, 1);
    victory.update(m_world, 0.1F);
  }
  EXPECT_EQ(victory.get_victory_state(), "victory");
  EXPECT_EQ(status().value("delivered").toInt(), 3);
  EXPECT_EQ(status().value("report").toString(),
            m_campaign.current_mission_definition()->convoy->delivery_report);
  EXPECT_EQ(m_waves.director().cleared_wave_count(), 0);
}

TEST_F(MissionStartupTest, SaltRoadDriversKeepThePaceTheyAreCalled) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  auto* commander = local_commander();
  ASSERT_NE(commander, nullptr);
  const auto rolled = [&](const char* call) {
    EXPECT_TRUE(Game::Commander::hail_wagons(m_world, *commander, call)) << call;
    const float before = m_waves.convoy_status().value("fraction").toFloat();
    advance_convoy(binding, 20);
    return m_waves.convoy_status().value("fraction").toFloat() - before;
  };
  auto* place = commander->get_component<TransformComponent>();
  const auto* wagon = m_world.try_get<TransformComponent>(wagon_ids().front());
  place->position.x = wagon->position.x;
  place->position.z = wagon->position.z;
  const float walk = rolled("walk");
  EXPECT_GT(walk, 0.0F);
  EXPECT_FLOAT_EQ(rolled("halt"), 0.0F);
  const auto* cart = m_world.try_get<UnitComponent>(wagon_ids().front());
  EXPECT_EQ(cart->health, cart->max_health);
  EXPECT_GT(rolled("hurry"), walk * 1.5F);
  EXPECT_LT(cart->health, cart->max_health) << "a trot wears the axles";
  EXPECT_FALSE(m_waves.convoy_status()
                   .value("wagons")
                   .toList()
                   .front()
                   .toMap()
                   .value("under_fire")
                   .toBool())
      << "wear is not a hit";
  place->position.x += 60.0F;
  EXPECT_FALSE(Game::Commander::hail_wagons(m_world, *commander, "halt"));
}

TEST_F(MissionStartupTest, SaltRoadCampsCanBeFoundBeforeTheWagonsReachThem) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  std::vector<QVector3D> camps;
  for (const auto& wave : m_pending_waves) {
    if (wave.camp.has_value()) {
      camps.push_back(*wave.camp);
    }
  }
  ASSERT_EQ(camps.size(), 3U) << "every ambush waits somewhere";
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  auto* commander = local_commander();
  ASSERT_NE(commander, nullptr);
  auto* place = commander->get_component<TransformComponent>();
  const auto start =
      Game::Systems::NavGrid::world_to_grid(place->position.x, place->position.z);
  for (const auto& camp : camps) {
    const auto goal = Game::Systems::NavGrid::world_to_grid(camp.x(), camp.z());
    const auto path = Game::Systems::NavGrid::get_pathfinder()->find_path(start, goal);
    ASSERT_FALSE(path.empty());
    EXPECT_LE(std::hypot(path.back().x - goal.x, path.back().y - goal.y), 5.0F)
        << "no way up to the camp at " << camp.x() << ", " << camp.z();
  }

  // The terraces keep riders back for the horn, so finding that camp costs them.
  place->position.x = camps.at(1).x() + 6.0F;
  place->position.z = camps.at(1).z();
  const auto found = m_waves.advance(binding, 0.1F, false);
  EXPECT_TRUE(found.announcements.join(' ').contains("Raider camp found"));
  const auto state = m_waves.serialize();
  m_waves.restore(binding, state);
  int raiders = 0;
  for (int i = 0; i < 60; ++i) {
    advance_convoy(binding, 1);
  }
  for (auto [id, unit, assault] :
       m_world.view<const UnitComponent, const AssaultWaveComponent>()) {
    (void)id;
    (void)assault;
    EXPECT_NE(unit.spawn_type, Game::Units::SpawnType::MountedSwordsman);
    ++raiders;
  }
  EXPECT_GT(raiders, 0) << "the camp turns out at once";
  EXPECT_LT(m_waves.convoy_status().value("fraction").toFloat(), 0.4F)
      << "with the wagons still well short of it";
  clear_ambush();
  for (int i = 0;
       i < 1200 && m_waves.convoy_status().value("destination") != "Beacon Rise";
       ++i) {
    advance_convoy(binding, 1);
    if (m_waves.convoy_status().value("phase").toInt() == 1) {
      clear_ambush();
    }
  }
  EXPECT_EQ(m_waves.convoy_status().value("destination").toString(), "Beacon Rise")
      << "the terraces no longer hold the column up";
}

TEST_F(MissionStartupTest, SaltRoadIsLostWhenTheRaidersDestroyTwoWagons) {
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  const auto wagons = wagon_ids();
  ASSERT_EQ(wagons.size(), 3U);
  m_world.destroy_entity(wagons.front());
  (void)m_waves.advance(binding, 1.0F, false);
  victory.update(m_world, 1.0F);
  EXPECT_FALSE(victory.is_game_over());
  m_world.destroy_entity(wagons.back());
  (void)m_waves.advance(binding, 1.0F, false);
  victory.update(m_world, 1.0F);
  EXPECT_EQ(victory.get_victory_state(), "defeat");
  EXPECT_TRUE(victory.get_outcome_reason().contains("Two supply wagons"));
}

TEST_F(MissionStartupTest, SaltRoadRaidersCanDamageAnUnprotectedWagon) {
  using namespace Engine::Core;
  ASSERT_TRUE(prepare_mission(k_convoy_mission)) << m_error.toStdString();
  auto victory = victory_service();
  const auto binding = bind_mission(victory);
  std::vector<EntityID> escort;
  for (auto [id, unit] : m_world.view<const UnitComponent>()) {
    if (unit.owner_id == k_local_owner &&
        Game::Units::is_combatant_spawn(unit.spawn_type)) {
      if (m_world.has<CommanderComponent>(id)) {
        m_world.try_get<TransformComponent>(id)->position.x -= 14.0F;
      } else {
        escort.push_back(id);
      }
    }
  }
  for (const auto id : escort) {
    m_world.destroy_entity(id);
  }

  const auto wagons = wagon_ids();
  ASSERT_EQ(wagons.size(), 3U);
  bool cargo_hit = false;
  for (int i = 0; i < 60 * 62 && !cargo_hit; ++i) {
    (void)m_session.advance(1.0 / 60.0,
                            1,
                            Game::Session::SessionContext::OverloadPolicy::KeepBacklog,
                            [&](float dt) {
                              (void)m_waves.advance(binding, dt, false);
                              m_session.step();
                            });
    for (const auto id : wagons) {
      const auto* unit = m_world.try_get<UnitComponent>(id);
      cargo_hit |= unit != nullptr && unit->health < unit->max_health;
    }
  }
  EXPECT_TRUE(cargo_hit);
}

} // namespace
