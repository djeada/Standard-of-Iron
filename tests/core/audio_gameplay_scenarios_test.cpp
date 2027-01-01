#include <QString>
#include <QVector3D>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#include "app/audio/audio_coordinator.h"
#include "app/audio/audio_resource_loader.h"
#include "app/audio/audio_system_proxy.h"
#include "game/audio/audio_clock.h"
#include "game/audio/audio_cues.h"
#include "game/audio/audio_event_handler.h"
#include "game/audio/cue_trace.h"
#include "game/audio/spatial.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/entity.h"
#include "game/core/event_manager.h"
#include "game/core/local_audience.h"
#include "game/core/world.h"
#include "game/formation/unit_layout.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/render_bridge/selection_controller.h"
#include "game/session/selection_service.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "game/systems/combat_system/damage_application.h"
#include "game/systems/combat_system/iron_dragon_breath.h"
#include "game/systems/combat_system/rts_commander_attack.h"
#include "game/systems/combat_system/structure_fire.h"
#include "game/systems/commander_system.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/economy/production_system.h"
#include "game/systems/gate_system.h"
#include "game/systems/healing_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/projectile_system.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "game/wildlife/bird_flock.h"
#include "game/wildlife/wildlife_config.h"
#include "game/wildlife/wildlife_system.h"

namespace {

using Engine::Core::Entity;
using Engine::Core::World;
using Game::Audio::CueTrace;

constexpr int k_local_owner = 1;
constexpr int k_enemy_owner = 2;

class AudioGameplayScenarioTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() {
    auto& audio = AudioSystem::get_instance();
    audio.shutdown();
    s_audio_ready = audio.initialize();
    if (!s_audio_ready) {
      return;
    }

    s_saved_master = audio.get_master_volume();
    s_saved_sound = audio.get_sound_volume();
    audio.set_master_volume(1.0F);
    audio.set_sound_volume(1.0F);

    AudioResourceLoader::load_audio_resources(AudioLoadPolicy::Startup);
    AudioResourceLoader::load_audio_resources(AudioLoadPolicy::Mission);
    AudioResourceLoader::load_audio_cues();
  }

  static void TearDownTestSuite() {
    Game::Audio::CueRegistry::instance().clear();
    auto& audio = AudioSystem::get_instance();
    if (s_audio_ready) {
      audio.set_master_volume(s_saved_master);
      audio.set_sound_volume(s_saved_sound);
    }
    audio.shutdown();
    s_audio_ready = false;
  }

  void SetUp() override {
    if (!s_audio_ready) {
      GTEST_SKIP() << "Audio backend is unavailable in this environment";
    }

    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();

    Game::Map::MapDefinition map_definition;
    map_definition.grid.width = 64;
    map_definition.grid.height = 64;
    map_definition.grid.tile_size = 1.0F;
    Game::Map::TerrainService::instance().initialize(map_definition);
    Game::Systems::NavGrid::initialize(map_definition.grid.width,
                                       map_definition.grid.height);

    auto& resources = Game::Systems::PlayerResourceRegistry::instance();
    resources.clear();
    resources.set(k_local_owner, Game::Systems::ResourceType::Wood, 1000);
    resources.set(k_local_owner, Game::Systems::ResourceType::Stone, 1000);
    resources.set(k_local_owner, Game::Systems::ResourceType::Iron, 1000);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    nations.set_player_nation(k_local_owner, Game::Systems::NationID::RomanRepublic);

    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(
        k_local_owner, Game::Systems::OwnerType::Player, "Defender");
    owners.register_owner_with_id(
        k_enemy_owner, Game::Systems::OwnerType::AI, "Raider");
    owners.set_owner_team(k_local_owner, 1);
    owners.set_owner_team(k_enemy_owner, 2);
    owners.set_local_player_id(k_local_owner);

    AudioResourceLoader::load_audio_cues();
    auto& audio = AudioSystem::get_instance();
    audio.stop_all_sounds();
    audio.wait_until_idle();
    Game::Audio::CueRegistry::instance().reset_cooldowns();
    audio.reset_playback_throttles();
    CueTrace::instance().reset();

    m_handler = std::make_unique<Game::Audio::AudioEventHandler>(&m_world);
    ASSERT_TRUE(m_handler->initialize());
    m_handler->set_local_owner_id(k_local_owner);
  }

  void TearDown() override {
    m_handler.reset();
    Game::Wildlife::BirdFlockManager::instance().reset();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::PlayerResourceRegistry::instance().clear();
    Game::Systems::GateService::clear_blockers();
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    CueTrace::instance().reset();
  }

  static auto heard(const char* cue_id) -> bool {
    for (int attempt = 0; attempt < 200; ++attempt) {
      if (CueTrace::instance().record_for(cue_id).accepted > 0U) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
  }

  auto mend_a_wounded_soldier(Game::Systems::NationID nation) -> bool {
    auto* healer = m_world.create_entity();
    healer->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
    auto* healer_unit =
        healer->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    healer_unit->owner_id = k_local_owner;
    healer_unit->nation_id = nation;
    auto* healing = healer->add_component<Engine::Core::HealerComponent>();
    healing->healing_range = 8.0F;
    healing->healing_amount = 20;
    healing->healing_cooldown = 1.0F;
    healing->time_since_last_heal = 1.0F;

    auto* wounded = m_world.create_entity();
    wounded->add_component<Engine::Core::TransformComponent>(2.0F, 0.0F, 0.0F);
    auto* wounded_unit =
        wounded->add_component<Engine::Core::UnitComponent>(40, 100, 1.0F, 12.0F);
    wounded_unit->owner_id = k_local_owner;

    Game::Systems::HealingSystem system;
    system.update(&m_world, 0.1F);
    return wounded_unit->health > 40;
  }

  static auto outcomes_of(const char* cue_id) -> std::string {
    const auto record = CueTrace::instance().record_for(cue_id);
    std::string text = std::to_string(record.requests) + " requested";
    for (std::size_t index = 0; index < Game::Audio::k_cue_outcome_count; ++index) {
      if (record.outcomes[index] > 0U) {
        text += ", ";
        text +=
            Game::Audio::cue_outcome_name(static_cast<Game::Audio::CueOutcome>(index));
        text += "=" + std::to_string(record.outcomes[index]);
      }
    }
    return text + ", " +
           std::to_string(AudioSystem::get_instance().get_active_channel_count()) +
           " channels active";
  }

  static auto requests(const char* cue_id) -> std::uint64_t {
    return CueTrace::instance().record_for(cue_id).requests;
  }

  static void let_the_trace_catch_up(const char* cue_id, std::uint64_t expected) {
    for (int attempt = 0; attempt < 400 && requests(cue_id) < expected; ++attempt) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }

  auto add_soldier(int owner_id, Game::Units::SpawnType type, float x) -> Entity* {
    auto* entity = m_world.create_entity();
    auto* transform =
        entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, 0.0F);
    transform->scale = {0.55F, 0.55F, 0.55F};
    auto* unit =
        entity->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = type;
    auto* attack = entity->add_component<Engine::Core::AttackComponent>();
    attack->can_melee = true;
    attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
    return entity;
  }

  auto add_barracks(int owner_id, float x) -> Entity* {
    auto* entity = m_world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, 0.0F);
    auto* unit =
        entity->add_component<Engine::Core::UnitComponent>(900, 900, 0.0F, 0.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::Barracks;
    entity->add_component<Engine::Core::BuildingComponent>();
    return entity;
  }

  auto add_gate(int owner_id, float x, float z) -> Entity* {
    auto* entity = m_world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    entity->add_component<Engine::Core::RenderableComponent>();
    auto* unit =
        entity->add_component<Engine::Core::UnitComponent>(700, 700, 0.0F, 0.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::WallGate;
    entity->add_component<Engine::Core::BuildingComponent>();
    entity->add_component<Engine::Core::WallSegmentComponent>();
    entity->add_component<Engine::Core::GateComponent>();
    Game::Systems::BuildingCollisionRegistry::instance().register_building(
        entity->get_id(), "wall_gate", x, z, owner_id);
    return entity;
  }

  void tick_gates(float seconds) {
    Game::Systems::GateSystem system;
    for (float elapsed = 0.0F; elapsed < seconds; elapsed += 0.05F) {
      system.update(&m_world, 0.05F);
    }
  }

  World m_world;
  std::unique_ptr<Game::Audio::AudioEventHandler> m_handler;

  static bool s_audio_ready;
  static float s_saved_master;
  static float s_saved_sound;
};

bool AudioGameplayScenarioTest::s_audio_ready = false;
float AudioGameplayScenarioTest::s_saved_master = 1.0F;
float AudioGameplayScenarioTest::s_saved_sound = 1.0F;

TEST_F(AudioGameplayScenarioTest, ASwordLandingOnAPlayerSoldierIsHeard) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10, attacker->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_sword))
      << "a swordsman struck a player soldier and the blow was silent";
}

TEST_F(AudioGameplayScenarioTest, ABlowTurnedOnAShieldSoundsLikeAShield) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(
      &m_world,
      target,
      10,
      attacker->get_id(),
      {.reaction = Engine::Core::HitReactionKind::Block});

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_shield))
      << "a turned blow must be told apart from one that landed";
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_hit_sword), 0U)
      << "the shield took it: the blade-on-body sound has no business here";
}

TEST_F(AudioGameplayScenarioTest, AShieldWallUsesOneThrottledCueForSimultaneousBlows) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Spearman, 0.0F);
  auto* wall = add_soldier(k_local_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  attacker->get_component<Engine::Core::TransformComponent>()->position.z = 3.0F;
  wall->get_component<Engine::Core::UnitComponent>()->nation_id =
      Game::Systems::NationID::Carthage;
  auto* layout = wall->add_component<Engine::Core::UnitLayoutStateComponent>();
  layout->state =
      static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Defensive);

  Game::Audio::Clock::use_rendered_time(true);
  for (int i = 0; i < 4; ++i) {
    Game::Systems::Combat::apply_unit_damage(&m_world, wall, 10, attacker->get_id());
  }
  Game::Audio::Clock::use_rendered_time(false);
  auto const* cue = Game::Audio::Cue::k_combat_hit_shield;
  EXPECT_TRUE(heard(cue));
  EXPECT_EQ(CueTrace::instance().record_for(cue).accepted, 1U);
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_hit_spear), 0U);
}

TEST_F(AudioGameplayScenarioTest, ACommandersBlowSoundsLikeTheWeaponHeSwings) {
  auto* commander =
      add_soldier(k_local_owner, Game::Units::SpawnType::CarthageSpearCommander, 0.0F);
  auto* target = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10, commander->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_spear))
      << "a commander's spear fell back to the sound of no weapon at all";
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_hit_generic), 0U);
}

TEST_F(AudioGameplayScenarioTest, TheAttackersWeaponPicksTheImpactSound) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Spearman, 0.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Swordsman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10, attacker->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_spear));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_hit_sword), 0U)
      << "a spear thrust played the sword impact";
}

TEST_F(AudioGameplayScenarioTest, ADenseMeleeIsScatteredBlowsNotABeat) {
  auto* swordsman = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* spearman = add_soldier(k_enemy_owner, Game::Units::SpawnType::Spearman, 0.5F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);
  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();

  struct RenderedClock {
    RenderedClock() { Game::Audio::Clock::use_rendered_time(true); }
    ~RenderedClock() { Game::Audio::Clock::use_rendered_time(false); }
    RenderedClock(const RenderedClock&) = delete;
    auto operator=(const RenderedClock&) -> RenderedClock& = delete;
  } const rendered_clock;

  const auto held_back = [] {
    std::uint64_t total = 0;
    for (const char* cue :
         {Game::Audio::Cue::k_combat_hit_sword, Game::Audio::Cue::k_combat_hit_spear}) {
      total += CueTrace::instance().record_for(cue).outcomes.at(
          static_cast<std::size_t>(Game::Audio::CueOutcome::CueCooldown));
    }
    return total;
  };

  constexpr double k_step = 0.03;
  constexpr int k_blows = 300;
  std::vector<double> played_at;
  for (int blow = 0; blow < k_blows; ++blow) {
    const auto before = held_back();
    auto* attacker = blow % 2 == 0 ? swordsman : spearman;
    Game::Systems::Combat::apply_unit_damage(&m_world, target, 1, attacker->get_id());
    target_unit->health = target_unit->max_health;
    if (held_back() == before) {
      played_at.push_back(blow * k_step);
    }
    Game::Audio::Clock::advance_rendered(k_step);
  }

  const double seconds = k_blows * k_step;
  ASSERT_GE(played_at.size(), 4U) << "the melee was silent";
  const double per_second = static_cast<double>(played_at.size()) / seconds;
  EXPECT_GE(per_second, 2.0) << "a melee this dense should still be heard as one";
  EXPECT_LE(per_second, 6.0)
      << "thirty-three blows a second each played a clash: a buzz, not a fight";

  std::vector<double> gaps;
  for (std::size_t index = 1; index < played_at.size(); ++index) {
    gaps.push_back(played_at[index] - played_at[index - 1]);
  }
  const double shortest = *std::min_element(gaps.begin(), gaps.end());
  EXPECT_GE(
      shortest + 1e-6,
      std::chrono::duration<double>(Game::Audio::AudioEventHandler::k_clash_gap_min)
          .count())
      << "two clashes played closer together than the clash gap";

  const double mean =
      std::accumulate(gaps.begin(), gaps.end(), 0.0) / static_cast<double>(gaps.size());
  double variance = 0.0;
  for (const double gap : gaps) {
    variance += (gap - mean) * (gap - mean);
  }
  variance /= static_cast<double>(gaps.size());
  EXPECT_GT(std::sqrt(variance) / mean, 0.15)
      << "the clashes fell on a steady beat (mean gap " << mean
      << " s): a metronome, not a melee";
}

TEST_F(AudioGameplayScenarioTest, BlowsOnABuildingKeepTheMeleeRhythm) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* barracks = add_barracks(k_local_owner, 3.0F);
  auto* building = barracks->get_component<Engine::Core::UnitComponent>();

  struct RenderedClock {
    RenderedClock() { Game::Audio::Clock::use_rendered_time(true); }
    ~RenderedClock() { Game::Audio::Clock::use_rendered_time(false); }
    RenderedClock(const RenderedClock&) = delete;
    auto operator=(const RenderedClock&) -> RenderedClock& = delete;
  } const rendered_clock;

  constexpr double k_step = 0.03;
  constexpr int k_blows = 200;
  for (int blow = 0; blow < k_blows; ++blow) {
    Game::Systems::Combat::apply_unit_damage(&m_world, barracks, 1, attacker->get_id());
    building->health = building->max_health;
    Game::Audio::Clock::advance_rendered(k_step);
  }

  let_the_trace_catch_up(Game::Audio::Cue::k_combat_hit_structure, k_blows);
  const auto record =
      CueTrace::instance().record_for(Game::Audio::Cue::k_combat_hit_structure);
  const auto held_back = record.outcomes.at(
      static_cast<std::size_t>(Game::Audio::CueOutcome::CueCooldown));
  ASSERT_EQ(record.requests, static_cast<std::uint64_t>(k_blows))
      << "not every blow on the barracks reached the audio system";
  const double per_second =
      static_cast<double>(record.requests - held_back) / (k_blows * k_step);
  EXPECT_GE(per_second, 2.0) << "a building under the axe went quiet";
  EXPECT_LE(per_second, 6.0)
      << "every blow on the barracks played: the stone-impact cue became a drum roll";
}

TEST_F(AudioGameplayScenarioTest, ADyingSoldierIsHeardAndReportedLost) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10000, attacker->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_death));
  EXPECT_TRUE(heard(Game::Audio::Cue::k_alert_unit_lost))
      << "the player lost a soldier and was never told";
}

TEST_F(AudioGameplayScenarioTest, KillingAnEnemyDoesNotRaiseTheLostUnitAlert) {
  auto* attacker = add_soldier(k_local_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* target = add_soldier(k_enemy_owner, Game::Units::SpawnType::Spearman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10000, attacker->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_death));
  EXPECT_EQ(requests(Game::Audio::Cue::k_alert_unit_lost), 0U)
      << "killing an enemy told the player they had lost someone";
}

TEST_F(AudioGameplayScenarioTest, TwoRivalArmiesFightingIsNotThePlayersBusiness) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* target = add_soldier(3, Game::Units::SpawnType::Spearman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10, attacker->get_id());

  const auto record =
      CueTrace::instance().record_for(Game::Audio::Cue::k_combat_hit_sword);
  EXPECT_EQ(record.accepted, 0U) << "the player heard a fight they cannot see";
  EXPECT_EQ(record.outcomes.at(
                static_cast<std::size_t>(Game::Audio::CueOutcome::AudienceFiltered)),
            0U)
      << "the handler filtered by audience before the cue was ever requested, so this "
         "drop should not be attributed to the cue path";
}

TEST_F(AudioGameplayScenarioTest, AnAttackOnThePlayersBuildingRaisesTheAlarm) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* barracks = add_barracks(k_local_owner, 3.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, barracks, 25, attacker->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_alert_base_under_attack))
      << "the player's barracks was struck and no alarm was raised";
}

TEST_F(AudioGameplayScenarioTest, ASpectatorHasNoBaseToRaiseTheAlarmFor) {
  m_handler->set_local_owner_id(Engine::Core::k_owner_everyone);
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* barracks = add_barracks(k_local_owner, 3.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, barracks, 25, attacker->get_id());

  EXPECT_EQ(requests(Game::Audio::Cue::k_alert_base_under_attack), 0U)
      << "a spectator owns no base, yet every building struck anywhere blew the "
         "alarm horn";
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_structure))
      << "the blow itself should still be heard";
}

TEST_F(AudioGameplayScenarioTest, AGateOpeningAndClosingIsHeard) {
  auto* gate = add_gate(k_local_owner, 0.0F, 0.0F);
  auto* troop = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 0.0F);
  troop->get_component<Engine::Core::TransformComponent>()->position.z = -3.0F;

  tick_gates(2.0F);
  ASSERT_TRUE(gate->get_component<Engine::Core::GateComponent>()->is_passable());
  EXPECT_TRUE(heard(Game::Audio::Cue::k_build_gate_open))
      << "the gate swung open in silence";

  troop->get_component<Engine::Core::TransformComponent>()->position.z = -20.0F;
  tick_gates(4.0F);

  EXPECT_TRUE(heard(Game::Audio::Cue::k_build_gate_close))
      << "the gate shut in silence";
}

TEST_F(AudioGameplayScenarioTest, SelectingAndDeselectingTroopsIsHeard) {
  Game::Session::SelectionService test_selection;
  auto* selection_system = &test_selection;
  ASSERT_NE(selection_system, nullptr);
  Game::Systems::SelectionController controller(&m_world, selection_system, nullptr);

  auto* first = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 0.0F);
  add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);

  controller.select_single_unit(first->get_id(), k_local_owner);
  EXPECT_TRUE(heard(Game::Audio::Cue::k_ui_select_unit))
      << "clicking a soldier gave no acknowledgement";

  add_soldier(k_local_owner, Game::Units::SpawnType::Philosopher, 4.0F);
  controller.select_all_player_troops(k_local_owner);
  EXPECT_EQ(test_selection.get_selected_units().size(), 2U)
      << "selecting the army also called an unarmed scholar away from the temple";
  EXPECT_TRUE(heard(Game::Audio::Cue::k_ui_select_group))
      << "selecting the whole army sounded like selecting one man";

  controller.on_right_click_clear_selection();
  EXPECT_TRUE(heard(Game::Audio::Cue::k_ui_deselect));
}

TEST_F(AudioGameplayScenarioTest, ABuilderReachingItsSiteStartsTheWorkSound) {
  auto* builder = m_world.create_entity();
  builder->add_component<Engine::Core::TransformComponent>(4.0F, 0.0F, 4.0F);
  builder->add_component<Engine::Core::MovementComponent>();
  auto* unit = builder->add_component<Engine::Core::UnitComponent>();
  unit->owner_id = k_local_owner;
  unit->spawn_type = Game::Units::SpawnType::Builder;

  auto* production = builder->add_component<Engine::Core::BuilderProductionComponent>();
  production->product_type = "barracks";
  production->has_construction_site = true;
  production->at_construction_site = false;
  production->construction_site_x = 4.0F;
  production->construction_site_z = 4.0F;

  Game::Systems::ProductionSystem system;
  system.update(&m_world, 0.1F);

  EXPECT_TRUE(heard(Game::Audio::Cue::k_build_construction_started))
      << "the builder started work on site and nothing was heard";
}

TEST_F(AudioGameplayScenarioTest, AWolfPackStartingAHuntIsHeard) {
  Game::Wildlife::WildlifeSettings settings = Game::Wildlife::default_settings();
  settings.enabled = true;
  settings.seed = 4242U;
  settings.sheep.enabled = true;
  settings.sheep.group_count = 1;
  settings.sheep.group_size_min = 4;
  settings.sheep.group_size_max = 4;
  settings.sheep.roam_radius = 8.0F;
  settings.sheep.alert_radius = 9.0F;
  settings.sheep.spawn_areas = {{0.0F, 0.0F, 2.0F}};
  settings.wolves.enabled = true;
  settings.wolves.group_count = 1;
  settings.wolves.group_size_min = 1;
  settings.wolves.group_size_max = 1;
  settings.wolves.aggression = 1.0F;
  settings.wolves.roam_radius = 12.0F;
  settings.wolves.spawn_areas = {{4.0F, 0.0F, 1.0F}};
  settings.birds.enabled = false;
  settings.birds.group_count = 0;

  Game::Wildlife::WildlifeSystem system;
  system.configure(settings, 1U);
  system.update(&m_world, 0.1F);

  for (float elapsed = 0.0F; elapsed < 2.0F; elapsed += 0.1F) {
    system.update(&m_world, 0.1F);
  }

  EXPECT_GT(system.stats().hunt_events, 0U) << "no hunt started, so nothing to hear";
  EXPECT_TRUE(heard(Game::Audio::Cue::k_wildlife_wolf_hunt))
      << "the pack began a hunt in silence";
}

TEST_F(AudioGameplayScenarioTest, MountedAndElephantAttacksHaveTheirOwnImpacts) {
  auto* rider =
      add_soldier(k_enemy_owner, Game::Units::SpawnType::MountedSwordsman, 0.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);
  Game::Systems::Combat::apply_unit_damage(&m_world, target, 5, rider->get_id());
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_cavalry));

  auto* elephant = add_soldier(k_enemy_owner, Game::Units::SpawnType::Elephant, 4.0F);
  auto* second = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 6.0F);
  Game::Systems::Combat::apply_unit_damage(&m_world, second, 5, elephant->get_id());
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_elephant));
}

TEST_F(AudioGameplayScenarioTest, ABuildingComingDownIsHeardAsAStructureNotASoldier) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* barracks = add_barracks(k_local_owner, 3.0F);

  Game::Systems::Combat::apply_unit_damage(
      &m_world, barracks, 10000, attacker->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_build_building_destroyed))
      << "the player's barracks was levelled without a sound";
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_death), 0U)
      << "a falling building cried out like a man";
}

TEST_F(AudioGameplayScenarioTest, ADragonRisesAndDiesWithoutAHumanDeathCry) {
  using Game::Units::SpawnType;
  auto* dragon = add_soldier(k_enemy_owner, SpawnType::IronDragon, 4.0F);
  auto* archer = add_soldier(k_local_owner, SpawnType::Archer, 0.0F);
  auto& events = Engine::Core::EventManager::instance();
  events.publish(Engine::Core::UnitSpawnedEvent(
      dragon->get_id(), k_enemy_owner, SpawnType::IronDragon, true));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_dragon_rouse), 0U);
  events.publish(Engine::Core::UnitSpawnedEvent(
      dragon->get_id(), k_enemy_owner, SpawnType::IronDragon, false));
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_dragon_rouse));

  Game::Systems::Combat::apply_unit_damage(&m_world, dragon, 10000, archer->get_id());
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_dragon_fall));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_death), 0U);
}

TEST_F(AudioGameplayScenarioTest, ADragonWarnsBeforeReleaseAndAPriestKeepsItsSpell) {
  using Game::Units::SpawnType;
  namespace Combat = Game::Systems::Combat;
  auto* dragon = add_soldier(k_enemy_owner, SpawnType::IronDragon, 0.0F);
  auto* target = add_soldier(k_local_owner, SpawnType::Archer, 6.0F);
  auto* priest = add_soldier(k_enemy_owner, SpawnType::GravePriest, 1.0F);
  m_world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* shots = m_world.get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(shots, nullptr);
  for (auto* caster : {dragon, priest}) {
    auto* spell =
        m_world.emplace<Engine::Core::SpecialAttackComponent>(caster->get_id());
    spell->projectile_kind = Game::Systems::ProjectileKind::Fireball;
    spell->use_projectile_system = true;
  }
  Combat::begin_rts_bow_action(m_world, dragon, target, 60, 2.8F);
  Combat::commit_dragon_breath(m_world, *dragon, *target);
  auto const* action =
      m_world.try_get<Engine::Core::RpgCommanderActionComponent>(dragon->get_id());
  ASSERT_NE(action, nullptr);
  float const duration = action->action_duration;
  Combat::process_authored_combat_action(&m_world, *dragon, duration * 0.40F);
  shots->update(&m_world, 0.01F);
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_dragon_inhale));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_dragon_fire), 0U);

  Combat::process_authored_combat_action(&m_world, *dragon, duration * 0.1F);
  shots->update(&m_world, 0.01F);
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_dragon_fire));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_spell_cast), 0U);

  Combat::begin_rts_bow_action(m_world, priest, target, 30, 2.3F);
  Combat::process_authored_combat_action(&m_world, *priest, 0.5F);
  shots->update(&m_world, 0.01F);
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_dragon_inhale), 1U);
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_spell_cast));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_dragon_fire), 1U);
}

TEST_F(AudioGameplayScenarioTest, AnArrowLeavingTheBowIsHeard) {
  auto* archer = add_soldier(k_local_owner, Game::Units::SpawnType::Archer, 0.0F);
  auto* target = add_soldier(k_enemy_owner, Game::Units::SpawnType::Spearman, 8.0F);

  Game::Systems::ProjectileSystem projectiles;
  projectiles.spawn_arrow(QVector3D(0.0F, 1.0F, 0.0F),
                          QVector3D(8.0F, 1.0F, 0.0F),
                          QVector3D(1.0F, 1.0F, 1.0F),
                          12.0F,
                          false,
                          Game::Systems::ProjectileKind::Arrow,
                          false,
                          0,
                          archer->get_id(),
                          target->get_id());
  projectiles.update(&m_world, 0.05F);

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_arrow_launch))
      << "an arrow left the bow in silence";
}

TEST_F(AudioGameplayScenarioTest, TheInterfaceAnswersEveryButtonItIsGiven) {
  App::Models::AudioSystemProxy proxy;

  proxy.play_ui_hover();
  EXPECT_TRUE(heard(Game::Audio::Cue::k_ui_hover));

  proxy.play_ui_click();
  EXPECT_TRUE(heard(Game::Audio::Cue::k_ui_click));

  proxy.play_ui_back();
  EXPECT_TRUE(heard(Game::Audio::Cue::k_ui_back));

  proxy.play_ui_error();
  EXPECT_TRUE(heard(Game::Audio::Cue::k_ui_error));

  proxy.play_cue(QStringLiteral("ui.notification"));
  EXPECT_TRUE(heard(Game::Audio::Cue::k_ui_notification));
}

TEST_F(AudioGameplayScenarioTest, AVolleyOfArrowsIsHeardAsAVolley) {
  auto* archer = add_soldier(k_local_owner, Game::Units::SpawnType::Archer, 0.0F);

  Game::Systems::ProjectileSystem projectiles;
  for (int arrow = 0; arrow < 12; ++arrow) {
    projectiles.spawn_arrow(QVector3D(0.0F, 1.0F, static_cast<float>(arrow)),
                            QVector3D(8.0F, 1.0F, static_cast<float>(arrow)),
                            QVector3D(1.0F, 1.0F, 1.0F),
                            12.0F,
                            false,
                            Game::Systems::ProjectileKind::Arrow,
                            false,
                            0,
                            archer->get_id());
  }
  projectiles.update(&m_world, 0.05F);

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_arrow_volley))
      << "a dozen arrows went up and the sky stayed quiet";
}

TEST_F(AudioGameplayScenarioTest, ASiegeShotIsHeardLeavingTheEngine) {
  auto* engine = add_soldier(k_local_owner, Game::Units::SpawnType::Ballista, 0.0F);

  Game::Systems::ProjectileSystem projectiles;
  projectiles.spawn_arrow(QVector3D(0.0F, 1.0F, 0.0F),
                          QVector3D(12.0F, 1.0F, 0.0F),
                          QVector3D(1.0F, 1.0F, 1.0F),
                          14.0F,
                          true,
                          Game::Systems::ProjectileKind::Arrow,
                          false,
                          0,
                          engine->get_id());
  projectiles.update(&m_world, 0.05F);

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_siege_launch))
      << "the ballista loosed a bolt in silence";
}

TEST_F(AudioGameplayScenarioTest, AHealerMendingASoldierIsHeard) {
  ASSERT_TRUE(mend_a_wounded_soldier(Game::Systems::NationID::Carthage))
      << "nothing was healed, so nothing to hear";
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_heal));
}

TEST_F(AudioGameplayScenarioTest, AMedicusBindsTheWoundRatherThanCastingOnIt) {
  ASSERT_TRUE(mend_a_wounded_soldier(Game::Systems::NationID::RomanRepublic))
      << "nothing was healed, so nothing to hear";
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_heal_bind));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_heal), 0U);
}

TEST_F(AudioGameplayScenarioTest, PlantingTheCommandersStandardSoundsTheRally) {
  auto* commander_entity = m_world.create_entity();
  commander_entity->add_component<Engine::Core::TransformComponent>(4.0F, 0.0F, 4.0F);
  auto* commander_unit = commander_entity->add_component<Engine::Core::UnitComponent>(
      200, 200, 1.0F, 12.0F);
  commander_unit->owner_id = k_local_owner;
  auto* commander = commander_entity->add_component<Engine::Core::CommanderComponent>();
  commander->begin_flag_rally(4.0F, 4.0F, true);

  Game::Systems::CommanderSystem system;
  system.update(&m_world, commander->flag_rally_cost + 0.1F);

  ASSERT_TRUE(commander->flag_rally_flag_active)
      << "the standard was never planted, so there is no rally to hear";
  EXPECT_TRUE(heard(Game::Audio::Cue::k_order_commander_rally));
}

TEST_F(AudioGameplayScenarioTest, QueueingATroopAcknowledgesTheOrder) {
  auto* barracks = m_world.create_entity();
  barracks->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit = barracks->add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Barracks;
  unit->owner_id = k_local_owner;
  auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
  production->max_units = 10000;
  production->manpower_available = 1000;

  const auto result = Game::Systems::ProductionService::start_production(
      m_world, barracks->get_id(), Game::Units::TroopType::Swordsman);
  ASSERT_EQ(result, Game::Systems::ProductionResult::Success)
      << "the barracks refused the order, so there is no cue to judge";

  EXPECT_TRUE(heard(Game::Audio::Cue::k_build_unit_queued))
      << "a troop went into the queue with no acknowledgement";
}

TEST_F(AudioGameplayScenarioTest, ABlowOnAWallSoundsLikeStoneNotLikeAMan) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* barracks = add_barracks(k_local_owner, 3.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, barracks, 20, attacker->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_structure))
      << "a sword on masonry played nothing of the kind";
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_hit_sword), 0U)
      << "hitting a building sounded like hitting a shield";
}

TEST_F(AudioGameplayScenarioTest, ASiegeEngineKeepsItsOwnImpactAgainstAWall) {
  auto* engine = add_soldier(k_enemy_owner, Game::Units::SpawnType::Catapult, 0.0F);
  auto* barracks = add_barracks(k_local_owner, 3.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, barracks, 20, engine->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_siege))
      << "a catapult hit lost its own weight to the generic masonry cue";
}

TEST_F(AudioGameplayScenarioTest, FinishingWorkOnAStructureIsHeard) {
  auto* barracks = add_barracks(k_local_owner, 6.0F);

  auto* builder = m_world.create_entity();
  builder->add_component<Engine::Core::TransformComponent>(6.0F, 0.0F, 0.0F);
  builder->add_component<Engine::Core::MovementComponent>();
  auto* unit = builder->add_component<Engine::Core::UnitComponent>();
  unit->owner_id = k_local_owner;
  unit->spawn_type = Game::Units::SpawnType::Builder;

  auto* production = builder->add_component<Engine::Core::BuilderProductionComponent>();
  production->product_type = std::string(Game::Systems::k_builder_product_repair);
  production->in_progress = true;
  production->time_remaining = 0.0F;
  production->structure_task_entity_id = barracks->get_id();

  Game::Systems::ProductionSystem system;
  system.update(&m_world, 0.1F);

  EXPECT_TRUE(production->construction_complete)
      << "the work never finished, so there is no completion to hear";
  EXPECT_TRUE(heard(Game::Audio::Cue::k_build_construction_complete))
      << "the builder downed tools in silence";
}

TEST_F(AudioGameplayScenarioTest, AFightAcrossTheMapIsNotHeardAtTheCamera) {
  AudioSystem::get_instance().set_listener({.position = {0.0F, 40.0F, 0.0F},
                                            .right_x = 1.0F,
                                            .right_z = 0.0F,
                                            .valid = true});

  auto* attacker =
      add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 400.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 402.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10, attacker->get_id());

  for (int settle = 0; settle < 60; ++settle) {
    if (requests(Game::Audio::Cue::k_combat_hit_sword) > 0U) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }

  const auto record =
      CueTrace::instance().record_for(Game::Audio::Cue::k_combat_hit_sword);
  EXPECT_EQ(record.requests, 1U) << "the blow never reached the audio system";
  EXPECT_EQ(record.accepted, 0U)
      << "a fight 400 metres away took a voice from the mixer";
  EXPECT_EQ(
      record.outcomes.at(static_cast<std::size_t>(Game::Audio::CueOutcome::Muted)), 1U)
      << "distance should silence it, and say so";

  AudioSystem::get_instance().set_listener({});
}

TEST_F(AudioGameplayScenarioTest, AFightAtTheCameraIsHeardInFull) {
  AudioSystem::get_instance().set_listener({.position = {2.0F, 8.0F, 0.0F},
                                            .right_x = 1.0F,
                                            .right_z = 0.0F,
                                            .valid = true});

  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10, attacker->get_id());

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_hit_sword))
      << "a blow under the camera was silenced by the spatial mix";

  AudioSystem::get_instance().set_listener({});
}

TEST_F(AudioGameplayScenarioTest, ADistantBattleIsCarriedAsOneMassNotAsSilence) {
  AudioSystem::get_instance().set_listener({.position = {0.0F, 40.0F, 0.0F},
                                            .right_x = 1.0F,
                                            .right_z = 0.0F,
                                            .valid = true});

  auto* attacker =
      add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 400.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 402.0F);

  constexpr const char* k_distant_mass = "sfx.combat.battlefield_distant_mass_01";
  bool ready = false;
  for (int attempt = 0; attempt < 2000 && !ready; ++attempt) {
    ready = AudioSystem::get_instance().is_resource_ready(k_distant_mass);
    if (!ready) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }
  ASSERT_TRUE(ready) << k_distant_mass << " never finished loading";

  for (int blow = 0; blow < 8; ++blow) {
    Game::Systems::Combat::apply_unit_damage(&m_world, target, 1, attacker->get_id());
  }

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_distant_battle))
      << "a battle raged out of earshot and the player heard nothing at all ("
      << outcomes_of(Game::Audio::Cue::k_combat_distant_battle) << ")";
  EXPECT_EQ(
      CueTrace::instance().record_for(Game::Audio::Cue::k_combat_hit_sword).accepted,
      0U)
      << "the individual blows should still be silent at that distance";

  AudioSystem::get_instance().set_listener({});
}

TEST_F(AudioGameplayScenarioTest, ATradedBlowOrTwoFarAwayIsNotABattle) {
  AudioSystem::get_instance().set_listener({.position = {0.0F, 40.0F, 0.0F},
                                            .right_x = 1.0F,
                                            .right_z = 0.0F,
                                            .valid = true});

  auto* attacker =
      add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 400.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 402.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 1, attacker->get_id());
  Game::Systems::Combat::apply_unit_damage(&m_world, target, 1, attacker->get_id());

  std::this_thread::sleep_for(std::chrono::milliseconds(120));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_distant_battle), 0U)
      << "two blows in the distance summoned a whole battle";

  AudioSystem::get_instance().set_listener({});
}

TEST_F(AudioGameplayScenarioTest, FightingUnderTheCameraNeverBecomesADistantBed) {
  AudioSystem::get_instance().set_listener({.position = {2.0F, 8.0F, 0.0F},
                                            .right_x = 1.0F,
                                            .right_z = 0.0F,
                                            .valid = true});

  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);

  for (int blow = 0; blow < 10; ++blow) {
    Game::Systems::Combat::apply_unit_damage(&m_world, target, 1, attacker->get_id());
  }

  std::this_thread::sleep_for(std::chrono::milliseconds(120));
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_distant_battle), 0U)
      << "a melee at the camera was replaced by a distant rumble";

  AudioSystem::get_instance().set_listener({});
}

TEST_F(AudioGameplayScenarioTest, ColosseumScoreFollowsTheGatesThroughTheLastBout) {
  using namespace Engine::Core;
  AudioCoordinator coordinator(m_handler.get(),
                               Game::Systems::NationRegistry::instance());
  coordinator.configure_audio_ambient_mappings(k_local_owner);
  coordinator.apply_mission_ambience(
      nullptr, QStringLiteral("assets/maps/map_colosseum.json"), k_local_owner);
  auto& events = EventManager::instance();
  EXPECT_EQ(m_handler->current_music_id(), "music.arena.hanno");
  events.publish(MissionWaveIncomingEvent(k_local_owner, 4, 4, true));
  EXPECT_EQ(m_handler->current_music_id(), "music.arena.hanno");
  const std::vector<std::string> score = {"music.arena.hanno",
                                          "music.arena.hasdrubal",
                                          "music.arena.hannibal",
                                          "music.arena.unburied"};
  for (int phase = 1; phase <= 4; ++phase) {
    events.publish(MissionWaveIncomingEvent(k_enemy_owner, phase, 4, phase == 4));
    const auto& bout = score[static_cast<std::size_t>(phase - 1)];
    EXPECT_EQ(m_handler->current_music_id(), bout);
    events.publish(AmbientStateChangedEvent(AmbientState::COMBAT, AmbientState::TENSE));
    events.publish(
        AmbientStateChangedEvent(AmbientState::PEACEFUL, AmbientState::COMBAT));
    EXPECT_EQ(m_handler->current_music_id(), bout);
    events.publish(MissionWaveClearedEvent(k_enemy_owner, phase, 4, phase == 4));
    EXPECT_EQ(m_handler->current_music_id(),
              phase == 4 ? bout : "music.combat.last_defensive_wall");
  }
  coordinator.ensure_result_audio_ready(QStringLiteral("victory"), k_local_owner);
  events.publish(AmbientStateChangedEvent(AmbientState::VICTORY, AmbientState::COMBAT));
  EXPECT_EQ(m_handler->current_music_id(), "music.stinger.victory_carthage_triumph");
  AudioSystem::get_instance().wait_until_idle();
  EXPECT_TRUE(heard(Game::Audio::Cue::k_arena_bout_won));
  EXPECT_EQ(requests(Game::Audio::Cue::k_arena_bout_won), 1U);
  EXPECT_EQ(requests(Game::Audio::Cue::k_state_victory), 0U);
  coordinator.stop_mission_ambience();
  EXPECT_FALSE(m_handler->arena_score_active());
  EXPECT_TRUE(m_handler->rotate_ambient_music(AmbientState::PEACEFUL));
  EXPECT_FALSE(m_handler->current_music_id().starts_with("music.arena."));
  AudioSystem::get_instance().stop_music();
}

TEST_F(AudioGameplayScenarioTest, ColosseumRestoresTheIntervalAndDefeatGetsNoApplause) {
  using namespace Engine::Core;
  AudioCoordinator coordinator(m_handler.get(),
                               Game::Systems::NationRegistry::instance());
  const auto map = QStringLiteral("assets/maps/map_colosseum.json");
  coordinator.apply_mission_ambience(
      nullptr, map, k_local_owner, {{"current", 2}, {"state", "lull"}});
  EXPECT_EQ(m_handler->current_music_id(), "music.combat.last_defensive_wall");
  coordinator.apply_mission_ambience(
      nullptr, map, k_local_owner, {{"current", 3}, {"state", "incoming"}});
  EXPECT_EQ(m_handler->current_music_id(), "music.arena.hannibal");
  coordinator.apply_mission_ambience(
      nullptr, map, k_local_owner, {{"current", 4}, {"state", "engaged"}});
  EXPECT_EQ(m_handler->current_music_id(), "music.arena.unburied");
  auto& events = EventManager::instance();
  events.publish(AmbientStateChangedEvent(AmbientState::DEFEAT, AmbientState::COMBAT));
  coordinator.ensure_result_audio_ready(QStringLiteral("defeat"), k_local_owner);
  events.publish(MissionWaveClearedEvent(k_enemy_owner, 4, 4, true));
  EXPECT_EQ(m_handler->current_music_id(), "music.base.legion_at_dusk");
  AudioSystem::get_instance().wait_until_idle();
  EXPECT_TRUE(heard(Game::Audio::Cue::k_arena_defeat));
  EXPECT_EQ(requests(Game::Audio::Cue::k_arena_defeat), 1U);
  EXPECT_EQ(requests(Game::Audio::Cue::k_arena_bout_won), 0U);
  coordinator.stop_mission_ambience();
}

TEST_F(AudioGameplayScenarioTest, TheLastWaveHoldsTheHardestMusicUntilItIsDecided) {
  const std::string calm = "music.base.sunlight_olive_groves";
  const std::string battle = "music.combat.dust_of_trasimene";
  const std::string finale = "music.combat.siege_at_dawn";
  const std::string fanfare = "music.stinger.victory_fanfare";
  for (const auto& id : {calm, battle, finale, fanfare}) {
    AudioResourceLoader::ensure_audio_resource_loaded(QString::fromStdString(id));
  }
  m_handler->load_ambient_music(Engine::Core::AmbientState::PEACEFUL,
                                std::vector<std::string>{calm});
  m_handler->load_ambient_music(Engine::Core::AmbientState::COMBAT,
                                std::vector<std::string>{battle});
  m_handler->load_ambient_music(Engine::Core::AmbientState::VICTORY,
                                std::vector<std::string>{fanfare});
  m_handler->load_final_assault_music({finale});

  m_handler->rotate_ambient_music(Engine::Core::AmbientState::COMBAT);
  ASSERT_EQ(m_handler->current_music_id(), battle);

  Engine::Core::EventManager::instance().publish(
      Engine::Core::MissionWaveIncomingEvent(k_enemy_owner, 3, 4, false));
  EXPECT_EQ(m_handler->current_music_id(), battle)
      << "an ordinary wave keeps the battle rotation";

  Engine::Core::EventManager::instance().publish(
      Engine::Core::MissionWaveIncomingEvent(k_enemy_owner, 4, 4, true));
  EXPECT_EQ(m_handler->current_music_id(), finale)
      << "the last wave is announced with the hardest track";

  m_handler->rotate_ambient_music(Engine::Core::AmbientState::PEACEFUL);
  EXPECT_EQ(m_handler->current_music_id(), finale)
      << "a lull while the last wave marches must not fall back to a peaceful bed";
  m_handler->rotate_ambient_music(Engine::Core::AmbientState::COMBAT);
  EXPECT_EQ(m_handler->current_music_id(), finale);

  m_handler->rotate_ambient_music(Engine::Core::AmbientState::VICTORY);
  EXPECT_EQ(m_handler->current_music_id(), fanfare);

  auto& audio = AudioSystem::get_instance();
  audio.stop_music();
  audio.wait_until_idle();
}

TEST_F(AudioGameplayScenarioTest, EveryScenarioCueReachedTheMixerFromRealGameplay) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 2.0F);

  Game::Systems::Combat::apply_unit_damage(&m_world, target, 10, attacker->get_id());
  AudioSystem::get_instance().wait_until_idle();
  constexpr auto* k_hit = Game::Audio::Cue::k_combat_hit_sword;
  ASSERT_GT(CueTrace::instance().record_for(k_hit).accepted, 0U) << outcomes_of(k_hit);

  const auto silent = CueTrace::instance().never_accepted_cues();
  std::string joined;
  for (const auto& cue_id : silent) {
    joined += cue_id + " ";
  }
  EXPECT_TRUE(silent.empty()) << "gameplay asked for cues the player never heard: "
                              << joined;
}

TEST_F(AudioGameplayScenarioTest, FpvCommanderHitsAreNeverSilencedByNearbyAiMelees) {
  auto* ai_attacker =
      add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 4.0F);
  auto* ai_target = add_soldier(k_local_owner, Game::Units::SpawnType::Spearman, 5.0F);
  auto* commander = add_soldier(k_local_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* commander_comp = commander->add_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_comp, nullptr);
  commander_comp->fpv_controlled = true;
  auto* rpg_foe = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 1.5F);

  // The clash beside him has just taken the crowd's turn to be heard. His own
  // blow and the one he takes have cues of their own and never wait for it.
  Game::Systems::Combat::apply_unit_damage(
      &m_world, ai_target, 5, ai_attacker->get_id());
  Game::Systems::Combat::apply_unit_damage(&m_world, rpg_foe, 10, commander->get_id());
  Game::Systems::Combat::apply_unit_damage(&m_world, commander, 5, rpg_foe->get_id());
  AudioSystem::get_instance().wait_until_idle();

  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_strike_sword))
      << outcomes_of(Game::Audio::Cue::k_combat_strike_sword);
  EXPECT_TRUE(heard(Game::Audio::Cue::k_combat_struck))
      << outcomes_of(Game::Audio::Cue::k_combat_struck);
  EXPECT_EQ(requests(Game::Audio::Cue::k_combat_hit_sword), 1U)
      << "only the clash beside him belongs to the crowd";
}

TEST_F(AudioGameplayScenarioTest, ABlowThatGotThroughIsNeverHeardAsOneThatWasStopped) {
  using Game::Units::SpawnType;
  namespace Cue = Game::Audio::Cue;
  auto* commander = add_soldier(k_local_owner, SpawnType::RomanVeteranConsul, 0.0F);
  commander->add_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  auto* man = add_soldier(k_enemy_owner, SpawnType::CarthageSwordCommander, 1.0F);
  auto* risen = add_soldier(k_enemy_owner, SpawnType::SkeletonSwordsman, 1.0F);
  risen->add_component<Engine::Core::UndeadComponent>();
  auto* dragon = add_soldier(k_enemy_owner, SpawnType::IronDragon, 1.0F);
  auto* bowman = add_soldier(k_enemy_owner, SpawnType::CarthageBowCommander, 1.0F);
  bowman->get_component<Engine::Core::AttackComponent>()->can_ranged = true;

  auto const strike = [&](Engine::Core::Entity* struck, bool stopped) {
    Engine::Core::EventManager::instance().publish(
        Engine::Core::CombatHitEvent(commander->get_id(),
                                     struck->get_id(),
                                     50,
                                     SpawnType::RomanVeteranConsul,
                                     false,
                                     k_local_owner,
                                     k_enemy_owner,
                                     false,
                                     0,
                                     stopped));
    AudioSystem::get_instance().wait_until_idle();
  };
  strike(man, false);
  EXPECT_EQ(requests(Cue::k_combat_strike_sword), 1U);
  strike(man, true);
  EXPECT_EQ(requests(Cue::k_combat_strike_shield), 1U);
  strike(bowman, true);
  EXPECT_EQ(requests(Cue::k_combat_strike_blade), 1U) << "he has no shield";
  strike(risen, false);
  EXPECT_EQ(requests(Cue::k_combat_strike_bone), 1U);
  strike(dragon, false);
  EXPECT_EQ(requests(Cue::k_combat_strike_iron), 1U);
  EXPECT_EQ(requests(Cue::k_combat_strike_sword), 1U);
}

TEST_F(AudioGameplayScenarioTest,
       BurningBuildingEmitsASpatialBurnCueAtTheStructurePosition) {
  auto* attacker = add_soldier(k_enemy_owner, Game::Units::SpawnType::Swordsman, 0.0F);
  auto* barracks = add_barracks(k_local_owner, 6.0F);

  bool saw_event = false;
  bool was_positioned = false;
  float pos_x = 0.0F;
  Engine::Core::ScopedEventSubscription<Engine::Core::AudioCueEvent> sub(
      [&](const Engine::Core::AudioCueEvent& event) {
        if (event.cue_id == "build.building_burning") {
          saw_event = true;
          was_positioned = event.positioned;
          pos_x = event.x;
        }
      });

  ASSERT_TRUE(Game::Systems::Combat::apply_structure_incendiary_damage(
      *barracks, 1000, attacker->get_id()));
  EXPECT_TRUE(saw_event);
  EXPECT_TRUE(was_positioned);
  EXPECT_FLOAT_EQ(pos_x, 6.0F);
  AudioSystem::get_instance().wait_until_idle();
  EXPECT_GT(CueTrace::instance().record_for("build.building_burning").accepted, 0U)
      << outcomes_of("build.building_burning");
}

} // namespace
