#include <algorithm>
#include <cstddef>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <memory>
#include <vector>

#include "app/session/skirmish_loader.h"
#include "core/component_commander.h"
#include "core/component_gameplay.h"
#include "core/event_manager.h"
#include "core/world.h"
#include "game/audio/cue_ids.h"
#include "game/map/campaign_definition.h"
#include "game/map/campaign_loader.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/mission_definition_view.h"
#include "game/mission/mission_setup_coordinator.h"
#include "game/mission/mission_wave_director.h"
#include "game/mission/mission_waves.h"
#include "game/save/entity_codec.h"
#include "game/session/session_context.h"
#include "game/systems/combat_system/iron_dragon_breath.h"
#include "game/systems/default_content.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/healing_beam_system.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/movement/movement_system.h"
#include "game/systems/movement/route_follow_system_gate.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/iron_dragon_geometry.h"
#include "game/units/spawn_type.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"

namespace {

using Engine::Core::EntityID;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;

constexpr char k_campaign[] = "second_punic_war";
constexpr char k_campaign_path[] = "assets/campaigns/second_punic_war.json";
constexpr int k_local_owner = 1;
constexpr float k_tick = 1.0F / 60.0F;

class CampaignWaveAssaultTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::GlobalStatsRegistry::instance().clear();
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Map::VisibilityService::instance().reset();
    Game::Systems::GlobalStatsRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }
};

auto position_of(Engine::Core::World& world, EntityID id) -> QVector3D {
  auto* entity = world.get_entity(id);
  if (entity == nullptr) {
    return {};
  }
  const auto* transform = entity->get_component<TransformComponent>();
  return transform == nullptr
             ? QVector3D()
             : QVector3D(transform->position.x, 0.0F, transform->position.z);
}

auto closest_living(Engine::Core::World& world,
                    const std::vector<EntityID>& units,
                    const QVector3D& point) -> float {
  float best = std::numeric_limits<float>::max();
  for (const auto id : units) {
    if (world.get_entity(id) == nullptr) {
      continue;
    }
    best = std::min(best, (position_of(world, id) - point).length());
  }
  return best;
}

struct WaveMarch {
  float spawn_distance = 0.0F;
  float closest_approach = 0.0F;
  float furthest_from_camp = 0.0F;
  bool met_a_defender = false;
  bool engaged_the_camp = false;
  bool engaged_a_barrier = false;
  int first_barrier_engagement_second = 0;
  bool wiped_out = false;
};

class MissionUnderTest {
public:
  auto load(const QString& mission_id) -> bool {
    m_world.set_presentation_enabled(false);
    Game::Systems::register_runtime_systems(m_world);

    int selected_player_id = k_local_owner;
    m_campaign.start_campaign_mission(
        QStringLiteral("%1/%2").arg(QLatin1String(k_campaign), mission_id),
        selected_player_id);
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
      m_error = load_result.error_message;
      return false;
    }

    m_level.map_path = map_path;
    m_level.grid_width = load_result.grid_width;
    m_level.grid_height = load_result.grid_height;
    m_level.tile_size = load_result.tile_size;

    const auto effects =
        m_coordinator.apply_mission_setup({.world = m_world,
                                           .campaign = m_campaign,
                                           .level = m_level,
                                           .selected_player_id = selected_player_id,
                                           .local_owner_id = k_local_owner,
                                           .pending_waves = m_pending_waves});
    (void)effects;
    return true;
  }

  [[nodiscard]] auto error() const -> QString { return m_error; }
  [[nodiscard]] auto
  waves() const -> const std::vector<Game::Mission::PendingMissionWave>& {
    return m_pending_waves;
  }

  auto march(const Game::Mission::PendingMissionWave& wave, int seconds) -> WaveMarch {
    WaveMarch result;
    const QVector3D camp = wave.defense_reference_world_position;
    result.spawn_distance = (wave.entry_world_position - camp).length();

    const auto effects = m_waves.spawn({.world = m_world,
                                        .level = m_level,
                                        .campaign_mission_elapsed = wave.trigger_time},
                                       wave);
    m_spawned = effects.spawned_entity_ids;
    if (m_spawned.empty()) {
      return result;
    }

    result.closest_approach = closest_living(m_world, m_spawned, camp);
    result.furthest_from_camp = result.closest_approach;

    for (int second = 0; second < seconds; ++second) {
      for (int step = 0; step < 60; ++step) {
        m_session->advance(
            k_tick, 1, Game::Session::SessionContext::OverloadPolicy::KeepBacklog);
      }

      const float distance = closest_living(m_world, m_spawned, camp);
      if (distance == std::numeric_limits<float>::max()) {
        result.wiped_out = true;
        break;
      }
      result.closest_approach = std::min(result.closest_approach, distance);
      result.furthest_from_camp = std::max(result.furthest_from_camp, distance);
      const auto engagement = current_engagement();
      result.met_a_defender = result.met_a_defender || engagement.defender;
      result.engaged_the_camp = result.engaged_the_camp || engagement.anything;
      if (engagement.barrier && !result.engaged_a_barrier) {
        result.engaged_a_barrier = true;
        result.first_barrier_engagement_second = second + 1;
      }
    }

    return result;
  }

  [[nodiscard]] auto spawned() const -> const std::vector<EntityID>& {
    return m_spawned;
  }

  [[nodiscard]] auto
  living_commanders_by_owner() -> std::map<int, std::vector<QString>> {
    std::map<int, std::vector<QString>> by_owner;
    for (auto* entity :
         m_world.collect_entities_with<Engine::Core::CommanderComponent>()) {
      if (entity == nullptr) {
        continue;
      }
      const auto* unit = entity->get_component<UnitComponent>();
      if (unit == nullptr || unit->health <= 0) {
        continue;
      }
      by_owner[unit->owner_id].push_back(
          Game::Units::spawn_typeToQString(unit->spawn_type));
    }
    return by_owner;
  }

  [[nodiscard]] auto force_count() const -> std::size_t {
    const auto& mission = m_campaign.current_mission_definition();
    return mission.has_value() ? 1 + mission->ai_setups.size() : 0;
  }

private:
  struct Engagement {

    bool defender = false;

    bool anything = false;

    bool barrier = false;
  };

  [[nodiscard]] auto current_engagement() -> Engagement {
    Engagement engagement;
    for (const auto id : m_spawned) {
      auto* entity = m_world.get_entity(id);
      if (entity == nullptr) {
        continue;
      }
      const auto* attack = entity->get_component<Engine::Core::AttackTargetComponent>();
      if (attack == nullptr) {
        continue;
      }
      auto* target = m_world.get_entity(attack->target_id);
      const auto* target_unit =
          target == nullptr ? nullptr : target->get_component<UnitComponent>();
      if (target_unit == nullptr || target_unit->owner_id != k_local_owner) {
        continue;
      }
      engagement.anything = true;
      engagement.defender = engagement.defender ||
                            !target->has_component<Engine::Core::BuildingComponent>();
      engagement.barrier =
          engagement.barrier ||
          (target_unit->spawn_type == Game::Units::SpawnType::WallSegment ||
           target_unit->spawn_type == Game::Units::SpawnType::WallGate);
    }
    return engagement;
  }

  std::unique_ptr<Game::Session::SessionContext> m_session{
      std::make_unique<Game::Session::SessionContext>()};
  Game::Session::ScopedSession m_scope{*m_session};
  Engine::Core::World& m_world{m_session->world()};
  Render::GL::Renderer m_renderer{Render::ShaderQuality::None};
  Render::GL::Camera m_camera;
  CampaignManager m_campaign;
  Game::Mission::MissionSetupCoordinator m_coordinator;
  Game::Mission::MissionWaves m_waves;
  Game::Systems::LevelSnapshot m_level;
  std::vector<Game::Mission::PendingMissionWave> m_pending_waves;
  std::vector<EntityID> m_spawned;
  QString m_error;
};

auto campaign_mission_ids() -> std::vector<QString> {
  Game::Campaign::CampaignDefinition campaign;
  QString error;
  if (!Game::Campaign::CampaignLoader::load_from_json_file(
          QString::fromLatin1(k_campaign_path), campaign, &error)) {
    return {};
  }
  auto missions = campaign.missions;
  std::stable_sort(missions.begin(),
                   missions.end(),
                   [](const Game::Campaign::CampaignMission& lhs,
                      const Game::Campaign::CampaignMission& rhs) {
                     return lhs.order_index < rhs.order_index;
                   });
  std::vector<QString> ids;
  ids.reserve(missions.size());
  for (const auto& mission : missions) {
    ids.push_back(mission.mission_id);
  }
  return ids;
}

} // namespace

TEST_F(CampaignWaveAssaultTest, FirstMissionWaveChargesThePlayerCamp) {
  const auto ids = campaign_mission_ids();
  ASSERT_FALSE(ids.empty()) << "the campaign must list its missions";

  MissionUnderTest mission;
  ASSERT_TRUE(mission.load(ids.front())) << mission.error().toStdString();
  ASSERT_FALSE(mission.waves().empty()) << "the first mission authors an assault wave";

  const auto& wave = mission.waves().front();
  const auto march = mission.march(wave, 60);
  ASSERT_FALSE(mission.spawned().empty()) << "the wave spawned nothing";
  ASSERT_GT(march.spawn_distance, 20.0F)
      << "the wave is supposed to start away from the camp it marches on";

  EXPECT_LT(march.closest_approach, march.spawn_distance - 1.0F)
      << "the wave never closed on the camp: spawned " << march.spawn_distance
      << " away, got no nearer than " << march.closest_approach;
  EXPECT_LT(march.furthest_from_camp, march.spawn_distance + 5.0F)
      << "the wave wandered away from the camp instead of marching on it";
  EXPECT_TRUE(march.engaged_the_camp) << "the wave never reached the camp's defences";
  EXPECT_TRUE(march.engaged_a_barrier)
      << "the wave ignored the intact wall between it and the camp";
  EXPECT_LE(march.first_barrier_engagement_second, 12)
      << "the wave waited at the wall instead of committing to a breach";
}

TEST_F(CampaignWaveAssaultTest, EveryCampaignWaveAnnouncesItselfBeforeItLands) {
  const auto ids = campaign_mission_ids();
  ASSERT_FALSE(ids.empty()) << "the campaign must list its missions";

  int announced = 0;
  for (const auto& mission_id : ids) {
    MissionUnderTest mission;
    ASSERT_TRUE(mission.load(mission_id)) << mission.error().toStdString();
    auto waves = mission.waves();
    if (waves.empty()) {
      continue;
    }

    Engine::Core::World world;
    Game::Mission::MissionWaveDirector director;
    director.bind(&waves, &world);

    float earliest = std::numeric_limits<float>::max();
    for (const auto& wave : waves) {
      if (wave.trigger == Game::Mission::WaveTriggerMode::Time) {
        earliest = std::min(earliest, wave.trigger_time);
      }
    }
    if (earliest == std::numeric_limits<float>::max()) {
      continue;
    }

    director.set_elapsed(earliest - waves.front().warning_seconds + 1.0F);
    const auto warned = director.advance();

    ASSERT_FALSE(warned.audio_cues.isEmpty())
        << mission_id.toStdString() << " warns of its first wave in silence";
    EXPECT_TRUE(warned.audio_cues.contains(
        QString::fromLatin1(Game::Audio::Cue::k_alert_enemy_reinforcements)))
        << mission_id.toStdString() << " announced a wave without the enemy horn";
    EXPECT_TRUE(warned.waves_to_spawn.empty())
        << mission_id.toStdString()
        << " spawns the wave in the same breath as the warning, so the horn is "
           "pointless";
    ++announced;
  }

  EXPECT_GT(announced, 0) << "no campaign mission authors a timed wave any more";
}

TEST_F(CampaignWaveAssaultTest, EveryCampaignMissionWaveClosesOnThePlayerCamp) {
  const auto ids = campaign_mission_ids();
  ASSERT_FALSE(ids.empty()) << "the campaign must list its missions";

  for (const auto& mission_id : ids) {
    SCOPED_TRACE(mission_id.toStdString());

    MissionUnderTest mission;
    ASSERT_TRUE(mission.load(mission_id)) << mission.error().toStdString();
    if (mission.waves().empty()) {
      continue;
    }

    const auto& wave = mission.waves().front();

    const float spawn_reach =
        (wave.entry_world_position - wave.defense_reference_world_position).length();
    const int seconds = std::clamp(static_cast<int>(spawn_reach / 3.0F), 30, 150);
    const auto march = mission.march(wave, seconds);
    ASSERT_FALSE(mission.spawned().empty()) << "the wave spawned nothing";
    ASSERT_GT(march.spawn_distance, 1.0F);

    constexpr float k_min_ground_gained = 25.0F;
    EXPECT_TRUE(march.closest_approach <= march.spawn_distance - k_min_ground_gained ||
                march.engaged_the_camp)
        << "the wave neither closed on the camp nor found the player: spawned "
        << march.spawn_distance << " away, got no nearer than "
        << march.closest_approach;
    EXPECT_LT(march.furthest_from_camp, march.spawn_distance + 10.0F)
        << "the wave drifted away from the camp instead of marching on it";
  }
}

TEST_F(CampaignWaveAssaultTest, EveryCampaignForceLoadsWithExactlyOneCommander) {
  const auto ids = campaign_mission_ids();
  ASSERT_FALSE(ids.empty()) << "the campaign must list its missions";

  for (const auto& mission_id : ids) {
    SCOPED_TRACE(mission_id.toStdString());

    MissionUnderTest mission;
    ASSERT_TRUE(mission.load(mission_id)) << mission.error().toStdString();

    const auto commanders = mission.living_commanders_by_owner();
    const std::size_t forces = mission.force_count();
    ASSERT_GT(forces, 0U);

    for (std::size_t index = 0; index < forces; ++index) {
      const int owner_id = static_cast<int>(index) + 1;
      const auto it = commanders.find(owner_id);
      ASSERT_NE(it, commanders.end())
          << "owner " << owner_id << " went into battle with no commander";
      EXPECT_EQ(it->second.size(), 1U) << "owner " << owner_id << " fielded "
                                       << it->second.size() << " commanders at once";
    }

    EXPECT_EQ(commanders.size(), forces)
        << "the world holds commanders for owners the mission never declared";
  }
}

TEST(SepulcherCombatTest, EachRisingLeavesWalkersBehindThePack) {
  using Engine::Core::BridgeRush;
  EXPECT_EQ(BridgeRush::runner_count(1, 6), 0);
  EXPECT_EQ(BridgeRush::runner_count(2, 9), 2);
  EXPECT_EQ(BridgeRush::runner_count(3, 12), 4);
  EXPECT_EQ(BridgeRush::runner_count(4, 18), 8);
  EXPECT_EQ(BridgeRush::runner_count(12, 36), 16);
}

TEST(SepulcherCombatTest, FirstRunnerOnTheBridgeSignalsOneRushForThePack) {
  using namespace Engine::Core;
  using Game::Systems::classify_movement_gate;
  using Game::Systems::formation_navigation_speed;
  using Game::Systems::MovementGate;
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope(session);
  auto& world = session.world();
  Game::Map::MapDefinition map;
  map.bridges.push_back({QVector3D(0, 0, -6), QVector3D(0, 0, 6)});
  session.terrain().initialize(map);

  std::vector<Game::Mission::PendingMissionWave> waves(4);
  for (int i = 0; i < 4; ++i) {
    auto& wave = waves[static_cast<std::size_t>(i)];
    wave.ai_id = QStringLiteral("the_risen_barrows");
    wave.phase_index = i + 1;
    wave.owner_id = 2;
  }
  auto spawn = [&](float z, bool waiting) {
    auto const id = world.create_entity()->get_id();
    auto* unit = world.emplace<UnitComponent>(id, 100, 100, 2.0F);
    unit->spawn_type = Game::Units::SpawnType::SkeletonSwordsman;
    unit->owner_id = 2;
    world.emplace<TransformComponent>(id, 0.0F, 0.0F, z);
    world.emplace<UndeadComponent>(id)->bridge_rush.waiting = waiting;
    world.emplace<MovementComponent>(id);
    return id;
  };
  const auto lead = spawn(-12.0F, true);
  const auto second = spawn(-14.0F, true);
  const auto walker = spawn(0.0F, false);
  Game::Mission::MissionWaveDirector director;
  director.bind(&waves, &world);
  director.note_spawned(1, {lead, second, walker});
  auto const cue = QString::fromLatin1(Game::Audio::Cue::k_alert_undead_awakening);
  EXPECT_FALSE(director.advance(&session.terrain()).audio_cues.contains(cue));

  world.try_get<TransformComponent>(lead)->position.z = 0.0F;
  EXPECT_EQ(director.advance(&session.terrain()).audio_cues.count(cue), 1);
  EXPECT_FALSE(director.advance(&session.terrain()).audio_cues.contains(cue));
  auto* runner = world.get_entity(lead);
  EXPECT_EQ(classify_movement_gate(*runner), MovementGate::RushWindup);
  EXPECT_EQ(classify_movement_gate(*world.get_entity(second)),
            MovementGate::RushWindup);
  EXPECT_EQ(classify_movement_gate(*world.get_entity(walker)),
            MovementGate::RouteFollowing);

  Game::Systems::MovementSystem motor;
  world.try_get<MovementComponent>(lead)->set_manual_velocity(0.0F, 2.0F);
  motor.update(&world, 1.5F);
  EXPECT_FLOAT_EQ(world.try_get<MovementComponent>(lead)->get_vz(), 0.0F);
  EXPECT_EQ(classify_movement_gate(*runner), MovementGate::RouteFollowing);
  const auto speed = [&] {
    return formation_navigation_speed(
        *runner, *world.try_get<UnitComponent>(lead), nullptr);
  };
  EXPECT_FLOAT_EQ(speed(), 3.4F);
  motor.update(&world, 7.5F);
  EXPECT_FLOAT_EQ(speed(), 2.0F);
  EXPECT_FALSE(director.advance(&session.terrain()).audio_cues.contains(cue));
}

TEST(SepulcherCombatTest, PriestRaisesNearbySkeletonsOnceAndKeepsTheWaveSize) {
  using namespace Engine::Core;
  using Game::Units::SpawnType;
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope(session);
  Game::Systems::initialize_default_content(session.nations());
  auto registry = std::make_shared<Game::Units::UnitFactoryRegistry>();
  Game::Units::register_built_in_units(*registry);
  session.set_units(registry);
  auto& world = session.world();

  Game::Mission::PendingMissionWave wave;
  wave.ai_id = QStringLiteral("the_risen_barrows");
  wave.owner_id = 2;
  wave.phase_index = 2;
  auto spawn = [&](SpawnType type, float x) {
    auto const id = world.create_entity()->get_id();
    auto* unit = world.emplace<UnitComponent>(id, 100, 100);
    unit->spawn_type = type;
    unit->owner_id = wave.owner_id;
    unit->nation_id = Game::Systems::NationID::IronSepulcher;
    world.emplace<TransformComponent>(id, x, 0.0F, 0.0F);
    world.emplace<UndeadComponent>(id);
    wave.spawned_entity_ids.push_back(id);
    return id;
  };
  auto fall = [&](EntityID id) {
    world.try_get<UnitComponent>(id)->health = 0;
    world.emplace<DeathAnimationComponent>(id)->state = DeathSequenceState::DeadHold;
  };

  auto const priest = spawn(SpawnType::GravePriest, 0.0F);
  world.emplace<HealerComponent>(priest)->healing_range = 9.0F;
  auto const far = spawn(SpawnType::SkeletonArcher, 15.0F);
  auto const dragon = spawn(SpawnType::IronDragon, 2.0F);
  auto const nearby = spawn(SpawnType::SkeletonSwordsman, 3.0F);
  auto const next = spawn(SpawnType::SkeletonArcher, 4.0F);
  fall(far);
  fall(dragon);
  fall(nearby);
  fall(next);

  world.add_system(std::make_unique<Game::Systems::HealingBeamSystem>());
  auto const* beams = world.get_system<Game::Systems::HealingBeamSystem>();
  ASSERT_NE(beams, nullptr);
  int warnings = 0;
  ScopedEventSubscription<AudioCueEvent> warning([&](const AudioCueEvent& cue) {
    if (cue.cue_id == Game::Audio::Cue::k_combat_spell_cast && cue.positioned) {
      ++warnings;
    }
  });

  auto const& ids = wave.spawned_entity_ids;
  Game::Mission::raise_fallen_undead(world, wave, 10.0F);
  ASSERT_EQ(ids[3], nearby);
  ASSERT_EQ(beams->get_beam_count(), 1U);
  EXPECT_FLOAT_EQ(beams->get_beams().front()->get_end().x(), 3.0F);
  EXPECT_FLOAT_EQ(beams->get_beams().front()->get_duration(), 2.0F);
  EXPECT_EQ(warnings, 1);
  Game::Mission::raise_fallen_undead(world, wave, 11.99F);
  EXPECT_EQ(ids[3], nearby);
  Game::Mission::raise_fallen_undead(world, wave, 12.0F);
  EXPECT_EQ(warnings, 1);
  EXPECT_EQ(beams->get_beam_count(), 1U);
  ASSERT_EQ(ids.size(), 5U);
  EXPECT_EQ(ids[1], far);
  EXPECT_EQ(ids[2], dragon);
  ASSERT_NE(ids[3], nearby);
  auto const raised = ids[3];
  auto const* unit = world.try_get<UnitComponent>(raised);
  ASSERT_NE(unit, nullptr);
  EXPECT_EQ(unit->health, unit->max_health / 2);
  EXPECT_EQ(unit->spawn_type, SpawnType::SkeletonSwordsman);
  EXPECT_EQ(unit->owner_id, wave.owner_id);
  EXPECT_EQ(world.try_get<AssaultWaveComponent>(raised)->wave_phase, wave.phase_index);
  EXPECT_TRUE(world.has<PendingRemovalComponent>(nearby));
  fall(raised);
  Game::Mission::raise_fallen_undead(world, wave, 20.99F);
  EXPECT_EQ(warnings, 1);
  Game::Mission::raise_fallen_undead(world, wave, 21.0F);
  EXPECT_EQ(warnings, 2);
  EXPECT_EQ(ids[4], next);
  Game::Mission::raise_fallen_undead(world, wave, 23.0F);
  EXPECT_EQ(ids[3], raised);
  EXPECT_NE(ids[4], next);

  world.try_get<TransformComponent>(far)->position.x = 2.0F;
  Game::Mission::raise_fallen_undead(world, wave, 32.0F);
  ASSERT_EQ(warnings, 3);
  fall(priest);
  Game::Mission::raise_fallen_undead(world, wave, 34.0F);
  EXPECT_EQ(ids[1], far);
  EXPECT_FALSE(world.has<PendingRemovalComponent>(far));
}

TEST(SepulcherCombatTest, AnotherPriestCannotInheritAnInterruptedCast) {
  using namespace Engine::Core;
  using Game::Units::SpawnType;
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope(session);
  auto& world = session.world();
  Game::Mission::PendingMissionWave wave;
  wave.ai_id = QStringLiteral("the_risen_barrows");
  wave.owner_id = 2;
  for (auto type : {SpawnType::GravePriest,
                    SpawnType::GravePriest,
                    SpawnType::SkeletonSwordsman}) {
    auto const id = world.create_entity()->get_id();
    auto* unit = world.emplace<UnitComponent>(id, 100, 100);
    unit->spawn_type = type;
    unit->owner_id = wave.owner_id;
    world.emplace<TransformComponent>(id);
    world.emplace<UndeadComponent>(id);
    if (type == SpawnType::GravePriest) {
      world.emplace<HealerComponent>(id)->healing_range = 9.0F;
    } else {
      unit->health = 0;
      world.emplace<DeathAnimationComponent>(id)->state = DeathSequenceState::DeadHold;
    }
    wave.spawned_entity_ids.push_back(id);
  }

  auto const first = wave.spawned_entity_ids[0];
  auto const second = wave.spawned_entity_ids[1];
  auto const body = wave.spawned_entity_ids[2];
  Game::Mission::raise_fallen_undead(world, wave, 10.0F);
  EXPECT_EQ(world.try_get<UndeadComponent>(first)->raising_target, body);
  EXPECT_EQ(world.try_get<UndeadComponent>(second)->raising_target, NULL_ENTITY);
  world.try_get<UnitComponent>(first)->health = 0;
  Game::Mission::raise_fallen_undead(world, wave, 11.0F);
  EXPECT_EQ(world.try_get<UndeadComponent>(first)->raising_target, NULL_ENTITY);
  EXPECT_EQ(world.try_get<UndeadComponent>(second)->raising_target, body);

  QJsonObject saved;
  EntityCodec::write_status(world.get_entity(second), saved);
  world.remove<UndeadComponent>(second);
  EntityCodec::read_status(world.get_entity(second), saved);
  auto const* caster = world.try_get<UndeadComponent>(second);
  ASSERT_NE(caster, nullptr);
  EXPECT_EQ(caster->raising_target, body);
  EXPECT_FLOAT_EQ(caster->next_raising_at, 13.0F);
  // A normal save omits the body. The missing target must cancel the cast.
  world.destroy_entity(body);
  Game::Mission::raise_fallen_undead(world, wave, 11.5F);
  EXPECT_EQ(world.try_get<UndeadComponent>(second)->raising_target, NULL_ENTITY);
  EXPECT_FLOAT_EQ(world.try_get<UndeadComponent>(second)->next_raising_at, 0.0F);
}

TEST(SepulcherCombatTest, WardenMarksOnePointAndChangesPhaseOnlyOnInhale) {
  using namespace Engine::Core;
  using Game::Systems::Combat::commit_dragon_breath;
  using Game::Systems::Combat::dragon_warning_seconds;
  World world;
  auto* dragon = world.create_entity();
  auto* target = world.create_entity();
  auto const id = dragon->get_id();
  auto* unit = world.emplace<UnitComponent>(id, 900, 900);
  unit->spawn_type = Game::Units::SpawnType::IronDragon;
  auto* attack = world.emplace<AttackComponent>(id);
  auto* action = world.emplace<RpgCommanderActionComponent>(id);
  auto* undead = world.emplace<UndeadComponent>(id);
  auto* fire = world.emplace<SpecialAttackComponent>(id);
  auto* at = world.emplace<TransformComponent>(target->get_id(), 3.0F, 0.0F, 1.0F);
  action->action_running = true;
  commit_dragon_breath(world, *dragon, *target);
  EXPECT_FLOAT_EQ(action->action_duration, 2.4F); // A regular dragon.

  undead->warden_phase = 1;
  commit_dragon_breath(world, *dragon, *target);
  ASSERT_TRUE(fire->breath_target);
  float const opening_radius = fire->splash_radius;
  float const opening_fire = fire->fire_patch_duration;
  EXPECT_GE(dragon_warning_seconds(*action), 2.0F);
  at->position.x = 12.0F;
  unit->health = 600;
  EXPECT_FLOAT_EQ(fire->breath_target->x(), 3.0F);
  EXPECT_EQ(undead->warden_phase, 1);
  action->normalized_action_time = Game::Units::IronDragonGeometry::k_breath_release;
  EXPECT_FLOAT_EQ(dragon_warning_seconds(*action), 0.0F);

  action->normalized_action_time = 0.0F;
  commit_dragon_breath(world, *dragon, *target);
  EXPECT_EQ(undead->warden_phase, 2);
  EXPECT_GT(fire->splash_radius, opening_radius);
  EXPECT_GT(fire->fire_patch_duration, opening_fire);
  float const lingering_cooldown = attack->cooldown;
  unit->health = 300;
  commit_dragon_breath(world, *dragon, *target);
  EXPECT_EQ(undead->warden_phase, 3);
  EXPECT_LT(attack->cooldown, lingering_cooldown);
  EXPECT_GE(dragon_warning_seconds(*action), 1.8F);
  unit->health = 900;
  commit_dragon_breath(world, *dragon, *target);
  EXPECT_EQ(undead->warden_phase, 3);
  action->action_running = false;
  EXPECT_FLOAT_EQ(dragon_warning_seconds(*action), 0.0F);
}
