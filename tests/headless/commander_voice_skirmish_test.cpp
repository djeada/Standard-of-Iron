#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <vector>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/core/component.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/mission/commander_message_director.h"
#include "game/mission/commander_speaker_roster.h"
#include "game/mission/commander_voice_bank.h"
#include "game/mission/commander_voice_observer.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/ai_system.h"
#include "game/systems/ai_system/ai_commander_doctrine.h"
#include "game/systems/alliance_board.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/marketplace_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::EntityID;
using Game::Session::SessionContext;

constexpr int k_map_size = 128;

constexpr int k_player = 2;
constexpr int k_enemy = 3;
constexpr int k_player_grid = 26;
constexpr int k_enemy_grid = k_map_size - 26;
constexpr int k_minutes_to_wait = 30;

auto asset_dir_path(const QString& relative_path) -> QString {
  return QDir(QCoreApplication::applicationDirPath())
      .absoluteFilePath(QStringLiteral("../../assets/%1").arg(relative_path));
}

class CommanderVoiceSkirmishTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NavGrid::initialize(k_map_size, k_map_size);
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
  }

  void TearDown() override {
    m_director.clear();
    m_observer.clear();
    m_scope.reset();
    m_session.reset();
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    Game::Map::TerrainService::instance().clear();
    Engine::Core::EventManager::instance().clear_all_subscriptions();
  }

  auto make_match() -> SessionContext& {
    m_session = std::make_unique<SessionContext>();
    auto& session = *m_session;
    session.world().set_presentation_enabled(false);
    m_scope = std::make_unique<Game::Session::ScopedSession>(session);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
    Game::Systems::NavGrid::initialize(k_map_size, k_map_size);

    auto& owners = session.owners();
    owners.register_owner_with_id(k_player, Game::Systems::OwnerType::AI, "player");
    owners.register_owner_with_id(k_enemy, Game::Systems::OwnerType::AI, "enemy");
    owners.set_local_player_id(k_player);
    owners.set_owner_team(k_player, 1);
    owners.set_owner_team(k_enemy, 2);

    Game::Systems::initialize_default_content(session.nations());
    session.nations().set_player_nation(k_player,
                                        Game::Systems::NationID::RomanRepublic);
    session.nations().set_player_nation(k_enemy, Game::Systems::NationID::Carthage);

    Game::Map::MapDefinition map_definition;
    map_definition.grid.width = k_map_size;
    map_definition.grid.height = k_map_size;
    map_definition.grid.tile_size = 1.0F;
    scatter_resources(map_definition, k_player_grid, k_player_grid);
    scatter_resources(map_definition, k_enemy_grid, k_enemy_grid);
    session.terrain().initialize(map_definition);

    Game::Systems::register_runtime_systems(session.world());

    for (const int owner : {k_player, k_enemy}) {
      auto& economy = session.economy();
      economy.ensure_owner(owner);
      economy.set(owner, Game::Systems::ResourceType::Gold, 500);
      economy.set(owner, Game::Systems::ResourceType::Food, 200);
      economy.set(owner, Game::Systems::ResourceType::Wood, 250);
      economy.set(owner, Game::Systems::ResourceType::Stone, 120);
      economy.set(owner, Game::Systems::ResourceType::Iron, 80);
    }

    seat_town(
        session, k_player, k_player_grid, Game::Units::SpawnType::RomanVeteranConsul);
    seat_town(
        session, k_enemy, k_enemy_grid, Game::Units::SpawnType::CarthageSwordCommander);

    if (auto* ai = session.world().get_system<Game::Systems::AISystem>()) {
      ai->reinitialize();
      for (const int owner : {k_player, k_enemy}) {
        auto profile =
            Game::Systems::AI::doctrine_profile_for_owner(session.world(), owner);
        if (profile.has_value()) {
          ai->set_ai_profile(owner, *profile);
        }
      }
    }
    return session;
  }

  auto make_alliance_match(bool second_commander = false) -> SessionContext& {
    m_session = std::make_unique<SessionContext>();
    auto& session = *m_session;
    session.world().set_presentation_enabled(false);
    m_scope = std::make_unique<Game::Session::ScopedSession>(session);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
    Game::Systems::NavGrid::initialize(k_map_size, k_map_size);

    auto& owners = session.owners();
    owners.register_owner_with_id(k_human, Game::Systems::OwnerType::Player, "you");
    owners.register_owner_with_id(k_player, Game::Systems::OwnerType::AI, "ally");
    owners.register_owner_with_id(k_enemy, Game::Systems::OwnerType::AI, "enemy");
    owners.set_local_player_id(k_human);
    owners.set_owner_team(k_human, 1);
    owners.set_owner_team(k_player, 1);
    owners.set_owner_team(k_enemy, 2);
    if (second_commander) {
      owners.register_owner_with_id(k_second, Game::Systems::OwnerType::AI, "second");
      owners.set_owner_team(k_second, 1);
    }

    Game::Systems::initialize_default_content(session.nations());
    for (const int owner : {k_human, k_player, k_second}) {
      session.nations().set_player_nation(owner,
                                          Game::Systems::NationID::RomanRepublic);
    }
    session.nations().set_player_nation(k_enemy, Game::Systems::NationID::Carthage);

    Game::Map::MapDefinition map_definition;
    map_definition.grid.width = k_map_size;
    map_definition.grid.height = k_map_size;
    map_definition.grid.tile_size = 1.0F;
    session.terrain().initialize(map_definition);
    Game::Systems::register_runtime_systems(session.world());

    for (const int owner : {k_human, k_player, k_enemy, k_second}) {
      auto& economy = session.economy();
      economy.ensure_owner(owner);
      economy.set(owner, Game::Systems::ResourceType::Gold, 500);
      economy.set(owner, Game::Systems::ResourceType::Food, 300);
    }

    seat_town(
        session, k_player, k_player_grid, Game::Units::SpawnType::RomanFieldCommander);
    for (int index = 0; index < 12; ++index) {
      spawn(session,
            Game::Units::SpawnType::Spearman,
            k_player,
            world_of(k_player_grid + 6 + (index % 4) * 2,
                     k_player_grid + 6 + (index / 4) * 2));
    }
    if (second_commander) {
      spawn(session,
            Game::Units::SpawnType::Barracks,
            k_second,
            world_of(k_second_grid_x, k_player_grid));
      spawn(session,
            Game::Units::SpawnType::RomanFieldCommander,
            k_second,
            world_of(k_second_grid_x + 2, k_player_grid + 2));
      for (int index = 0; index < 6; ++index) {
        spawn(session,
              Game::Units::SpawnType::Spearman,
              k_second,
              world_of(k_second_grid_x + 6 + (index % 3) * 2,
                       k_player_grid + 6 + (index / 3) * 2));
      }
    }
    m_enemy_barracks = spawn(session,
                             Game::Units::SpawnType::Barracks,
                             k_enemy,
                             world_of(k_enemy_grid, k_enemy_grid));
    m_human_barracks = spawn(session,
                             Game::Units::SpawnType::Barracks,
                             k_human,
                             world_of(k_player_grid, k_enemy_grid));

    if (auto* ai = session.world().get_system<Game::Systems::AISystem>()) {
      ai->reinitialize();
      if (auto profile =
              Game::Systems::AI::doctrine_profile_for_owner(session.world(), k_player);
          profile.has_value()) {
        ai->set_ai_profile(k_player, *profile);
      }
    }
    return session;
  }

  static void run_for(SessionContext& session, double seconds) {
    const double step = session.clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      session.clock().advance(step);
      while (session.clock().consume_tick()) {
        session.world().update(static_cast<float>(step));
      }
    }
  }

  static void scatter_resources(Game::Map::MapDefinition& map, int grid_x, int grid_z) {
    const auto add = [&map](Game::Map::WorldProp::Type type, int x, int z) {
      if (x < 2 || z < 2 || x >= k_map_size - 2 || z >= k_map_size - 2) {
        return;
      }
      Game::Map::WorldProp prop;
      prop.type = type;
      prop.x = static_cast<float>(x);
      prop.z = static_cast<float>(z);
      map.world_props.push_back(prop);
    };
    for (int ring = 0; ring < 8; ++ring) {
      const int offset = 10 + ring * 2;
      for (int lane = -2; lane <= 2; ++lane) {
        const int shift = lane * 3;
        add(Game::Map::WorldProp::Type::OliveTree, grid_x + offset, grid_z + shift);
        add(Game::Map::WorldProp::Type::OliveTree, grid_x - offset, grid_z + shift);
        add(Game::Map::WorldProp::Type::PineTree, grid_x + shift, grid_z + offset);
        add(Game::Map::WorldProp::Type::PineTree, grid_x + shift, grid_z - offset);
      }
      add(Game::Map::WorldProp::Type::Boulder, grid_x + offset, grid_z + 6);
      add(Game::Map::WorldProp::Type::Boulder, grid_x + offset, grid_z + 9);
      add(Game::Map::WorldProp::Type::Boulder, grid_x - offset, grid_z + 9);
      add(Game::Map::WorldProp::Type::IronOre, grid_x - offset, grid_z - 6);
      add(Game::Map::WorldProp::Type::IronOre, grid_x - offset, grid_z - 9);
    }
  }

  void seat_town(SessionContext& session,
                 int owner,
                 int grid,
                 Game::Units::SpawnType commander) {
    spawn(session, Game::Units::SpawnType::Barracks, owner, world_of(grid, grid));
    spawn(session, commander, owner, world_of(grid + 2, grid + 2));
    for (int index = 0; index < 4; ++index) {
      spawn(session,
            Game::Units::SpawnType::Builder,
            owner,
            world_of(grid + 4, grid - 3 + index * 2));
    }
  }

  auto spawn(SessionContext& session,
             Game::Units::SpawnType type,
             int owner_id,
             QVector3D position) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = owner_id;
    params.spawn_type = type;
    params.ai_controlled = true;
    params.is_initial_spawn = true;
    params.max_population = 630;
    params.enables_production = true;
    const auto* nation = session.nations().get_nation_for_player(owner_id);
    params.nation_id =
        nation != nullptr ? nation->id : Game::Systems::NationID::RomanRepublic;
    auto unit = m_factory->create(type, session.world(), params);
    return unit ? unit->id() : 0;
  }

  static auto world_of(int grid_x, int grid_z) -> QVector3D {
    return Game::Systems::NavGrid::grid_to_world(Game::Systems::Point(grid_x, grid_z));
  }

  auto run_until_line(SessionContext& session,
                      double seconds,
                      Game::Mission::CommanderMessageTrigger trigger) -> bool {
    const double step = session.clock().tick_seconds();
    auto* ai = session.world().get_system<Game::Systems::AISystem>();
    const Game::Mission::AiSystemAttackPlanSource plans(ai);
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      session.clock().advance(step);
      while (session.clock().consume_tick()) {
        session.world().update(static_cast<float>(step));
        m_observer.update(session.world(), &plans, static_cast<float>(step));
        m_director.update(static_cast<float>(step));
        if (m_director.has_active()) {
          const auto& cue = m_director.active();
          if (m_shown_ids.empty() || m_shown_ids.back() != cue.id) {
            m_shown_ids.push_back(cue.id);
            m_shown_triggers.push_back(m_last_trigger_of(cue.id));
          }
          if (m_shown_triggers.back() == trigger) {
            return true;
          }
          m_director.dismiss_active();
        }
      }
    }
    return false;
  }

  static auto
  m_last_trigger_of(const QString& rule_id) -> Game::Mission::CommanderMessageTrigger {
    if (rule_id.contains(QStringLiteral(".attack_launched."))) {
      return Game::Mission::CommanderMessageTrigger::AttackLaunched;
    }
    if (rule_id.contains(QStringLiteral(".match_start."))) {
      return Game::Mission::CommanderMessageTrigger::MissionStart;
    }
    if (rule_id.contains(QStringLiteral(".first_contact."))) {
      return Game::Mission::CommanderMessageTrigger::FirstContact;
    }
    if (rule_id.contains(QStringLiteral(".under_attack."))) {
      return Game::Mission::CommanderMessageTrigger::UnderAttack;
    }
    return Game::Mission::CommanderMessageTrigger::HeavyLosses;
  }

  struct AppealLog {
    std::vector<Game::Systems::AllyAppeal> opened;
    std::vector<Game::Systems::AllyAppealReply> replies;

    [[nodiscard]] auto count(Game::Systems::AllyAppealKind kind) const -> int {
      return static_cast<int>(
          std::count_if(opened.begin(), opened.end(), [kind](const auto& a) {
            return a.kind == kind;
          }));
    }
    [[nodiscard]] auto first(Game::Systems::AllyAppealKind kind) const
        -> std::optional<Game::Systems::AllyAppeal> {
      for (const auto& appeal : opened) {
        if (appeal.kind == kind) {
          return appeal;
        }
      }
      return std::nullopt;
    }
  };

  // Runs the match with the ally kept penniless in gold while it holds plenty
  // of everything else, so the only thing it can ever want is gold from the
  // player. Stops early once `stop_on` has been opened.
  static auto starve_ally_of_gold(SessionContext& session,
                                  double seconds,
                                  std::optional<Game::Systems::AllyAppealKind> stop_on =
                                      std::nullopt) -> AppealLog {
    auto& economy = session.economy();
    for (const auto type : Game::Systems::k_all_resource_types) {
      economy.set(k_player, type, 10000);
    }
    AppealLog log;
    for (double waited = 0.0; waited < seconds; waited += 1.0) {
      economy.set(k_player, Game::Systems::ResourceType::Gold, 0);
      run_for(session, 1.0);
      for (const auto& opened : session.alliance().take_new_appeals()) {
        log.opened.push_back(opened);
      }
      for (const auto& reply : session.alliance().take_appeal_replies()) {
        log.replies.push_back(reply);
      }
      if (stop_on.has_value() && log.count(*stop_on) > 0) {
        break;
      }
    }
    return log;
  }

  auto give_human_marketplace(SessionContext& session) -> EntityID {
    return spawn(session,
                 Game::Units::SpawnType::Marketplace,
                 k_human,
                 world_of(k_player_grid + 10, k_enemy_grid));
  }

  static constexpr int k_human = 1;
  static constexpr int k_second = 4;
  static constexpr int k_second_grid_x = k_enemy_grid;

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  EntityID m_enemy_barracks = 0;
  EntityID m_human_barracks = 0;
  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
  Game::Mission::CommanderVoiceLibrary m_library;
  Game::Mission::CommanderMessageDirector m_director;
  Game::Mission::CommanderVoiceObserver m_observer;
  std::vector<QString> m_shown_ids;
  std::vector<Game::Mission::CommanderMessageTrigger> m_shown_triggers;
};

} // namespace

TEST_F(CommanderVoiceSkirmishTest, HannibalAnnouncesHisOwnAttackOnThePlayer) {
  auto& session = make_match();

  QString error;
  m_library = Game::Mission::CommanderVoiceLibrary::load_from_directory(
      asset_dir_path(QStringLiteral("data/commanders/voices")), &error);
  ASSERT_TRUE(error.isEmpty()) << error.toStdString();

  Game::Mission::CommanderMessageScript script;
  script.speakers = Game::Mission::build_commander_speaker_roster(
      session.world(), session.owners(), session.nations(), k_player);
  ASSERT_EQ(script.speakers.size(), 1U);
  EXPECT_EQ(script.speakers.front().owner_id, k_enemy);
  EXPECT_EQ(script.speakers.front().troop_type,
            QStringLiteral("carthage_sword_commander"));
  EXPECT_EQ(script.speakers.front().relationship,
            Game::Mission::CommanderRelationship::Enemy);
  script.voices = &m_library;
  m_director.configure(script, k_player, nullptr);
  m_director.set_relationship_lookup(
      [&session](int a, int b) { return session.owners().are_allies(a, b); });
  m_observer.configure({k_player, k_enemy}, k_player);

  m_director.notify_mission_start();
  m_director.update(3.0F);
  ASSERT_TRUE(m_director.has_active()) << "Hannibal has no opening line";
  EXPECT_EQ(m_director.active().speaker_name, QStringLiteral("Hannibal Barca"));
  EXPECT_EQ(m_director.active().relationship, QStringLiteral("enemy"));
  m_director.dismiss_active();

  int attacks_seen = 0;
  const auto attacks =
      Engine::Core::ScopedEventSubscription<Engine::Core::AiAttackLaunchedEvent>(
          [&attacks_seen](const auto& e) {
            if (e.attacker_owner_id == k_enemy && e.target_owner_id == k_player) {
              ++attacks_seen;
            }
          });

  const bool spoke =
      run_until_line(session,
                     k_minutes_to_wait * 60.0,
                     Game::Mission::CommanderMessageTrigger::AttackLaunched);
  ASSERT_TRUE(spoke) << "in " << k_minutes_to_wait
                     << " minutes Hannibal never announced an attack; the observer saw "
                     << attacks_seen << " attack commitments";
  EXPECT_GE(attacks_seen, 1);
  ASSERT_TRUE(m_director.has_active());
  const auto& cue = m_director.active();
  EXPECT_EQ(cue.speaker_id, QStringLiteral("carthage_sword_commander"));
  EXPECT_EQ(cue.speaker_owner_id, k_enemy);
  EXPECT_TRUE(cue.id.startsWith(QStringLiteral("3:hannibal.enemy.attack_launched.")))
      << cue.id.toStdString();
  EXPECT_FALSE(cue.text.isEmpty());
}

TEST_F(CommanderVoiceSkirmishTest,
       AnAllyAnswersACallToAttackAndMarchesOnTheNamedBarracks) {
  auto& session = make_alliance_match();
  ASSERT_NE(m_enemy_barracks, 0U);
  run_for(session, 8.0);

  ASSERT_TRUE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyCall{.target = m_enemy_barracks,
                              .kind = Game::Systems::AllyCallKind::Attack}));
  run_for(session, 1.0);
  const auto answers = session.alliance().take_call_answers();
  ASSERT_EQ(answers.size(), 1U) << "the one AI ally answers, and only once";
  EXPECT_EQ(answers.front().ally, k_player);
  EXPECT_EQ(answers.front().requester, k_human);
  ASSERT_EQ(answers.front().verdict, Game::Systems::AllyCallVerdict::Accepted)
      << "Marcellus with a dozen idle spearmen should agree to attack, got verdict "
      << static_cast<int>(answers.front().verdict);

  auto* ai = session.world().get_system<Game::Systems::AISystem>();
  ASSERT_NE(ai, nullptr);
  bool marched = false;
  const double step = 1.0;
  for (double waited = 0.0; waited < 40.0 && !marched; waited += step) {
    run_for(session, step);
    const auto* plan = ai->plan_for(k_player);
    marched = plan != nullptr && plan->wave.committed &&
              plan->wave.target_id == m_enemy_barracks;
  }
  EXPECT_TRUE(marched) << "the ally agreed but never sent a wave at the barracks";
}

TEST_F(CommanderVoiceSkirmishTest, ACallOnTheWrongSideIsRejectedBeforeAnyAllyHearsIt) {
  auto& session = make_alliance_match();
  EXPECT_FALSE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyCall{.target = m_enemy_barracks,
                              .kind = Game::Systems::AllyCallKind::Defend}))
      << "nobody defends the enemy's barracks";
  EXPECT_FALSE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyCall{.target = m_human_barracks,
                              .kind = Game::Systems::AllyCallKind::Attack}))
      << "nobody attacks the player's own barracks";
  EXPECT_TRUE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyCall{.target = m_human_barracks,
                              .kind = Game::Systems::AllyCallKind::Defend}));
}

TEST_F(CommanderVoiceSkirmishTest,
       AnAllyUnderAttackAsksThePlayerForMenAndNoticesThemArrive) {
  auto& session = make_alliance_match();
  run_for(session, 4.0);
  const auto ally_base = world_of(k_player_grid, k_player_grid);
  for (int index = 0; index < 6; ++index) {
    spawn(session,
          Game::Units::SpawnType::Spearman,
          k_enemy,
          world_of(k_player_grid - 4 + index, k_player_grid - 5));
  }

  std::optional<Game::Systems::AllyAppeal> appeal;
  for (double waited = 0.0; waited < 30.0 && !appeal.has_value(); waited += 0.5) {
    run_for(session, 0.5);
    for (const auto& opened : session.alliance().take_new_appeals()) {
      if (opened.kind == Game::Systems::AllyAppealKind::Defend) {
        appeal = opened;
      }
    }
  }
  ASSERT_TRUE(appeal.has_value()) << "the besieged ally never asked the player for men";
  EXPECT_EQ(appeal->from_ally, k_player);
  EXPECT_EQ(appeal->to_owner, k_human);
  EXPECT_NEAR(appeal->target_x, ally_base.x(), 1.0F);

  ASSERT_TRUE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyAppealAnswer{.appeal_id = appeal->appeal_id, .accept = true}));
  run_for(session, 1.0);
  auto replies = session.alliance().take_appeal_replies();
  ASSERT_EQ(replies.size(), 1U);
  EXPECT_EQ(replies.front().follow_up, Game::Systems::AllyAppealFollowUp::AwaitingAid);

  for (int index = 0; index < 3; ++index) {
    spawn(session,
          Game::Units::SpawnType::Spearman,
          k_human,
          world_of(k_player_grid + 3 + index, k_player_grid + 3));
  }
  run_for(session, 1.0);
  replies = session.alliance().take_appeal_replies();
  ASSERT_EQ(replies.size(), 1U);
  EXPECT_EQ(replies.front().follow_up, Game::Systems::AllyAppealFollowUp::AidArrived);
  auto* ai = session.world().get_system<Game::Systems::AISystem>();
  ASSERT_NE(ai, nullptr);
  EXPECT_GT(ai->ally_goodwill(k_player, k_human), 0.0F);
}

TEST_F(CommanderVoiceSkirmishTest, AnAppealTheAllyNeverHearsBackOnIsWithdrawn) {
  auto& session = make_alliance_match();
  run_for(session, 4.0);
  for (int index = 0; index < 6; ++index) {
    spawn(session,
          Game::Units::SpawnType::Spearman,
          k_enemy,
          world_of(k_player_grid - 4 + index, k_player_grid - 5));
  }
  bool asked = false;
  for (double waited = 0.0; waited < 30.0 && !asked; waited += 0.5) {
    run_for(session, 0.5);
    asked = !session.alliance().take_new_appeals().empty();
  }
  ASSERT_TRUE(asked);
  run_for(session, Game::Systems::k_ally_appeal_answer_seconds + 2.0);
  bool withdrawn = false;
  for (const auto& reply : session.alliance().take_appeal_replies()) {
    withdrawn =
        withdrawn || reply.follow_up == Game::Systems::AllyAppealFollowUp::Withdrawn;
  }
  EXPECT_TRUE(withdrawn) << "an unanswered appeal must close rather than hang forever";
}

TEST_F(CommanderVoiceSkirmishTest, AnAllyShortOfGoldAsksThePlayerAndTheGiftArrives) {
  auto& session = make_alliance_match();
  auto& economy = session.economy();
  economy.set(k_human, Game::Systems::ResourceType::Gold, 2000);
  ASSERT_NE(give_human_marketplace(session), 0U);

  for (const auto type : Game::Systems::k_all_resource_types) {
    economy.set(k_player, type, 10000);
  }
  std::optional<Game::Systems::AllyAppeal> appeal;
  for (double waited = 0.0; waited < 320.0 && !appeal.has_value(); waited += 1.0) {
    economy.set(k_player, Game::Systems::ResourceType::Gold, 0);
    run_for(session, 1.0);
    for (const auto& opened : session.alliance().take_new_appeals()) {
      if (opened.kind == Game::Systems::AllyAppealKind::Resources) {
        appeal = opened;
      }
    }
  }
  ASSERT_TRUE(appeal.has_value()) << "a penniless ally never asked for gold";
  ASSERT_EQ(appeal->resource, Game::Systems::ResourceType::Gold);
  ASSERT_GT(appeal->amount, 0);

  const int human_before = economy.get(k_human, Game::Systems::ResourceType::Gold);
  ASSERT_TRUE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyAppealAnswer{.appeal_id = appeal->appeal_id, .accept = true}));
  EXPECT_EQ(economy.get(k_human, Game::Systems::ResourceType::Gold),
            human_before - appeal->amount);
  run_for(session, 1.0);
  std::vector<Game::Systems::AllyAppealReply> replies;
  for (const auto& reply : session.alliance().take_appeal_replies()) {
    if (reply.appeal_id == appeal->appeal_id) {
      replies.push_back(reply);
    }
  }
  ASSERT_EQ(replies.size(), 1U);
  EXPECT_EQ(replies.front().follow_up, Game::Systems::AllyAppealFollowUp::Grateful);
  EXPECT_EQ(replies.front().amount, appeal->amount);
  EXPECT_EQ(replies.front().resource, appeal->resource)
      << "the thanks must name what was given";
  EXPECT_FALSE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyAppealAnswer{.appeal_id = appeal->appeal_id, .accept = true}))
      << "an appeal is answered once";
}

TEST_F(CommanderVoiceSkirmishTest, AnAllyAsksForAMarketplaceBeforeAskingForSupplies) {
  using Game::Systems::AllyAppealFollowUp;
  using Game::Systems::AllyAppealKind;
  auto& session = make_alliance_match();
  session.economy().set(k_human, Game::Systems::ResourceType::Gold, 2000);
  auto* ai = session.world().get_system<Game::Systems::AISystem>();
  ASSERT_NE(ai, nullptr);

  auto log = starve_ally_of_gold(session, 320.0, AllyAppealKind::BuildMarketplace);
  const auto ask = log.first(AllyAppealKind::BuildMarketplace);
  ASSERT_TRUE(ask.has_value())
      << "a penniless ally must ask a player without a marketplace to build one";
  EXPECT_EQ(ask->from_ally, k_player);
  EXPECT_EQ(ask->to_owner, k_human);
  EXPECT_EQ(log.count(AllyAppealKind::Resources), 0)
      << "a request for supplies the player cannot send must never be issued";

  EXPECT_FALSE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyAppealAnswer{.appeal_id = ask->appeal_id + 1000,
                                      .accept = true}));
  ASSERT_TRUE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyAppealAnswer{.appeal_id = ask->appeal_id, .accept = false}));
  const float goodwill_before = ai->ally_goodwill(k_player, k_human);
  run_for(session, 1.0);
  const auto replies = session.alliance().take_appeal_replies();
  ASSERT_EQ(replies.size(), 1U);
  EXPECT_EQ(replies.front().follow_up, AllyAppealFollowUp::MarketplaceDeclined);
  EXPECT_FLOAT_EQ(ai->ally_goodwill(k_player, k_human), goodwill_before)
      << "turning down a marketplace must not cost goodwill";

  log = starve_ally_of_gold(session, 640.0);
  EXPECT_EQ(log.count(AllyAppealKind::BuildMarketplace), 0)
      << "the ally asks for the marketplace once, not every plea";
  EXPECT_EQ(log.count(AllyAppealKind::Resources), 0);

  ASSERT_NE(give_human_marketplace(session), 0U);
  log = starve_ally_of_gold(session, 60.0, AllyAppealKind::Resources);
  const auto plea = log.first(AllyAppealKind::Resources);
  ASSERT_TRUE(plea.has_value())
      << "once the marketplace stands the ally's request must follow shortly";
  EXPECT_EQ(plea->resource, Game::Systems::ResourceType::Gold);
  EXPECT_EQ(plea->to_owner, k_human);
}

TEST_F(CommanderVoiceSkirmishTest, AnUnansweredMarketplaceRequestCostsNoGoodwill) {
  auto& session = make_alliance_match();
  session.economy().set(k_human, Game::Systems::ResourceType::Gold, 2000);
  auto log = starve_ally_of_gold(
      session, 320.0, Game::Systems::AllyAppealKind::BuildMarketplace);
  ASSERT_EQ(log.count(Game::Systems::AllyAppealKind::BuildMarketplace), 1);
  const auto ask_id =
      log.first(Game::Systems::AllyAppealKind::BuildMarketplace)->appeal_id;
  auto* ai = session.world().get_system<Game::Systems::AISystem>();
  ASSERT_NE(ai, nullptr);
  bool withdrawn = false;
  for (double waited = 0.0;
       waited < Game::Systems::k_ally_appeal_answer_seconds + 2.0 && !withdrawn;
       waited += 1.0) {
    const float goodwill_before = ai->ally_goodwill(k_player, k_human);
    const auto step = starve_ally_of_gold(session, 1.0);
    for (const auto& reply : step.replies) {
      if (reply.appeal_id != ask_id) {
        continue;
      }
      withdrawn = true;
      EXPECT_EQ(reply.follow_up, Game::Systems::AllyAppealFollowUp::Withdrawn);
      if (step.replies.size() == 1U) {
        EXPECT_FLOAT_EQ(ai->ally_goodwill(k_player, k_human), goodwill_before)
            << "an ignored marketplace request must not cost goodwill";
      }
    }
  }
  EXPECT_TRUE(withdrawn) << "an unanswered marketplace request must close";
}

TEST_F(CommanderVoiceSkirmishTest,
       AMarketplaceLostWhileAllyWaitsWithdrawsTheRequestWithoutBlame) {
  using Game::Systems::AllyAppealFollowUp;
  using Game::Systems::AllyAppealKind;
  auto& session = make_alliance_match();
  session.economy().set(k_human, Game::Systems::ResourceType::Gold, 2000);
  const auto marketplace = give_human_marketplace(session);
  ASSERT_NE(marketplace, 0U);

  auto log = starve_ally_of_gold(session, 320.0, AllyAppealKind::Resources);
  const auto plea = log.first(AllyAppealKind::Resources);
  ASSERT_TRUE(plea.has_value());
  EXPECT_EQ(log.count(AllyAppealKind::BuildMarketplace), 0)
      << "a player who already trades is never asked to build a marketplace";

  auto* ai = session.world().get_system<Game::Systems::AISystem>();
  ASSERT_NE(ai, nullptr);
  const float goodwill_before = ai->ally_goodwill(k_player, k_human);
  auto* unit = session.world().try_get<Engine::Core::UnitComponent>(marketplace);
  ASSERT_NE(unit, nullptr);
  unit->health = 0;
  const int gold_before =
      session.economy().get(k_human, Game::Systems::ResourceType::Gold);
  EXPECT_FALSE(Game::Command::dispatch_immediately(
      session.world(),
      Game::Command::Source::LocalPlayer,
      k_human,
      Game::Command::AllyAppealAnswer{.appeal_id = plea->appeal_id, .accept = true}))
      << "supplies cannot be sent without a marketplace";
  EXPECT_EQ(session.economy().get(k_human, Game::Systems::ResourceType::Gold),
            gold_before);

  run_for(session, 1.0);
  const auto replies = session.alliance().take_appeal_replies();
  ASSERT_EQ(replies.size(), 1U);
  EXPECT_EQ(replies.front().appeal_id, plea->appeal_id);
  EXPECT_EQ(replies.front().follow_up, AllyAppealFollowUp::MarketplaceLost);
  EXPECT_EQ(session.alliance().open_appeal(plea->appeal_id), nullptr);
  EXPECT_FLOAT_EQ(ai->ally_goodwill(k_player, k_human), goodwill_before)
      << "the player must not be blamed for a request that became impossible";

  log = starve_ally_of_gold(session, 320.0, AllyAppealKind::BuildMarketplace);
  EXPECT_EQ(log.count(AllyAppealKind::BuildMarketplace), 1)
      << "with the marketplace gone the ally asks for it to be rebuilt";
  EXPECT_EQ(log.count(AllyAppealKind::Resources), 0);
}

TEST_F(CommanderVoiceSkirmishTest, AnAllyRemembersItsMarketplaceRequestAcrossASave) {
  auto& session = make_alliance_match();
  session.economy().set(k_human, Game::Systems::ResourceType::Gold, 2000);
  const auto log = starve_ally_of_gold(
      session, 320.0, Game::Systems::AllyAppealKind::BuildMarketplace);
  ASSERT_EQ(log.count(Game::Systems::AllyAppealKind::BuildMarketplace), 1);
  auto* ai = session.world().get_system<Game::Systems::AISystem>();
  ASSERT_NE(ai, nullptr);
  const auto asked_of = [](const QJsonObject& state) {
    for (const auto player : state.value("players").toArray()) {
      const auto entry = player.toObject();
      if (entry.value("player_id").toInt() == k_player) {
        return entry.value("marketplace_asked").toArray();
      }
    }
    return QJsonArray{};
  };
  const auto saved = ai->serialize_state();
  ASSERT_EQ(asked_of(saved), QJsonArray{k_human});
  ai->restore_state(saved);
  EXPECT_EQ(asked_of(ai->serialize_state()), QJsonArray{k_human});
}

TEST_F(CommanderVoiceSkirmishTest, AlliedCommandersAskEachOtherForGoods) {
  auto& session = make_alliance_match(true);
  auto& economy = session.economy();
  economy.set(k_player, Game::Systems::ResourceType::Gold, 3000);
  bool answered = false;
  for (double waited = 0.0; waited < 320.0 && !answered; waited += 1.0) {
    economy.set(k_second, Game::Systems::ResourceType::Gold, 0);
    run_for(session, 1.0);
    for (const auto& answer : session.marketplace().take_ally_answers()) {
      answered = answered || (answer.requester == k_second && answer.giver == k_player);
    }
  }
  EXPECT_TRUE(answered) << "the broke commander never asked its allied commander";
}

TEST_F(CommanderVoiceSkirmishTest, AlliedCommandersCallEachOtherToDefend) {
  auto& session = make_alliance_match(true);
  run_for(session, 4.0);
  for (int index = 0; index < 6; ++index) {
    spawn(session,
          Game::Units::SpawnType::Spearman,
          k_enemy,
          world_of(k_second_grid_x - 4 + index, k_player_grid - 5));
  }
  bool called = false;
  for (double waited = 0.0; waited < 30.0 && !called; waited += 0.5) {
    run_for(session, 0.5);
    for (const auto& answer : session.alliance().take_call_answers()) {
      called = called || (answer.requester == k_second && answer.ally == k_player &&
                          answer.kind == Game::Systems::AllyCallKind::Defend);
    }
  }
  EXPECT_TRUE(called) << "a besieged commander never called its allied commander";
}
