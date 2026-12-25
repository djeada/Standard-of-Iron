#include <gtest/gtest.h>

#include "app/mission/commander_message_runtime.h"
#include "app/viewmodels/commander_message_view_model.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/nation_id.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"

namespace {

constexpr int k_local = 1;
constexpr int k_enemy = 2;
constexpr int k_ally = 3;

// A skirmish has no mission definition, so no CampaignManager and no authored lines.
// Every commander on the field must still be configured to speak from the generic
// voice banks; this is the path that silently produced an empty panel.
class CommanderMessageRuntimeSkirmishTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& owners = m_session.owners();
    owners.register_owner_with_id(k_local, Game::Systems::OwnerType::Player, "you");
    owners.register_owner_with_id(k_enemy, Game::Systems::OwnerType::AI, "enemy");
    owners.register_owner_with_id(k_ally, Game::Systems::OwnerType::AI, "ally");
    owners.set_local_player_id(k_local);
    owners.set_owner_team(k_local, 1);
    owners.set_owner_team(k_ally, 1);
    owners.set_owner_team(k_enemy, 2);

    Game::Systems::initialize_default_content(m_session.nations());
    m_session.nations().set_player_nation(k_local, Game::Systems::NationID::Carthage);
    m_session.nations().set_player_nation(k_ally, Game::Systems::NationID::Carthage);
    m_session.nations().set_player_nation(k_enemy,
                                          Game::Systems::NationID::RomanRepublic);

    spawn_commander(k_local,
                    Game::Units::SpawnType::CarthageSwordCommander,
                    Game::Systems::NationID::Carthage);
    spawn_commander(k_enemy,
                    Game::Units::SpawnType::RomanVeteranConsul,
                    Game::Systems::NationID::RomanRepublic);
    spawn_commander(k_ally,
                    Game::Units::SpawnType::CarthageBowCommander,
                    Game::Systems::NationID::Carthage);
  }

  void TearDown() override { m_session.owners().clear(); }

  void spawn_commander(int owner_id,
                       Game::Units::SpawnType spawn_type,
                       Game::Systems::NationID nation) {
    auto* entity = m_session.world().create_entity();
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->owner_id = owner_id;
    unit->spawn_type = spawn_type;
    unit->nation_id = nation;
    unit->health = 100;
    entity->add_component<Engine::Core::CommanderComponent>();
  }

  [[nodiscard]] auto binding() -> App::Mission::CommanderMessageBinding {
    return {.world = &m_session.world(),
            .session = &m_session,
            .campaign = nullptr,
            .level = &m_level,
            .local_owner_id = k_local};
  }

  Game::Session::SessionContext m_session;
  Game::Systems::LevelSnapshot m_level;
  App::Mission::CommanderMessageRuntime m_runtime{nullptr};
};

TEST_F(CommanderMessageRuntimeSkirmishTest, ConfiguresWithoutAMissionDefinition) {
  m_runtime.configure(binding());

  EXPECT_TRUE(m_runtime.has_messages())
      << "a match with no mission must still build its commanders' voice rules";
  EXPECT_FALSE(m_runtime.speaker_ids().isEmpty());
}

TEST_F(CommanderMessageRuntimeSkirmishTest, EveryOtherCommanderIsASpeaker) {
  m_runtime.configure(binding());

  bool enemy_rule = false;
  bool ally_rule = false;
  m_runtime.director().notify_mission_start();
  for (int step = 0; step < 200 && !(enemy_rule && ally_rule); ++step) {
    m_runtime.director().update(0.5F);
    if (!m_runtime.director().has_active()) {
      continue;
    }
    const auto& cue = m_runtime.director().active();
    enemy_rule = enemy_rule || cue.speaker_owner_id == k_enemy;
    ally_rule = ally_rule || cue.speaker_owner_id == k_ally;
    EXPECT_NE(cue.speaker_owner_id, k_local) << "the local commander never speaks";
    m_runtime.director().dismiss_active();
  }
  EXPECT_TRUE(enemy_rule) << "the enemy commander introduces itself";
  EXPECT_TRUE(ally_rule) << "the allied commander introduces itself";
}

TEST_F(CommanderMessageRuntimeSkirmishTest, IntroIsReleasedByTheStartCue) {
  m_runtime.configure(binding());
  m_runtime.arm_start_cue();

  m_runtime.update(binding(), {.may_release_start_cue = false}, 5.0F);
  EXPECT_FALSE(m_runtime.director().has_active())
      << "the intro waits while the match is paused or loading";

  for (int step = 0; step < 40 && !m_runtime.director().has_active(); ++step) {
    m_runtime.update(binding(), {.may_release_start_cue = true}, 0.5F);
  }
  EXPECT_TRUE(m_runtime.director().has_active());
}

// The panel takes a moment to fade out, and it shows what the model holds.
TEST(CommanderMessageViewModel, WhatHeSaidStaysReadableWhenHeIsDone) {
  const QVariantMap line{{"speaker_name", "Hannibal Barca"},
                         {"nation", "carthage"},
                         {"text", "Somebody else's barley."}};
  App::ViewModels::CommanderMessageViewModel model;
  int changes = 0;
  QObject::connect(&model,
                   &App::ViewModels::CommanderMessageViewModel::message_changed,
                   [&changes] { ++changes; });

  model.set_message(line);
  model.end_message();
  EXPECT_FALSE(model.active());
  EXPECT_EQ(model.speaker_name(), "Hannibal Barca");
  EXPECT_EQ(model.nation(), "carthage");
  EXPECT_EQ(model.text(), "Somebody else's barley.");

  model.set_message(line);
  EXPECT_TRUE(model.active()) << "he may say the same line twice";
  EXPECT_EQ(changes, 3);
}

} // namespace
