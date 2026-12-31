#include <algorithm>
#include <gtest/gtest.h>
#include <vector>

#include "game/core/component_combat.h"
#include "game/systems/ai_system/ai_attack_wave.h"
#include "game/systems/ai_system/ai_doctrine_catalog.h"
#include "game/systems/ai_system/ai_reasoner.h"
#include "game/systems/ai_system/ai_snapshot_builder.h"
#include "game/systems/ai_system/ai_strategy.h"
#include "game/systems/ai_system/ai_tribute.h"
#include "game/systems/ai_system/behaviors/ally_aid_behavior.h"
#include "game/systems/ai_system/behaviors/commander_behavior.h"
#include "game/systems/ai_system/behaviors/squad_discipline_behavior.h"
#include "tests/systems/ai_system/ai_system_fixture.h"

namespace {

using TestSupport::AISystemTest;

TEST_F(AISystemTest, SquadDisciplineFoldsTwoDecimatedSquadsBackTogether) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto left = make_unit(1, 40.0F, 40.0F);
  left.squad_strength = 6;
  left.squad_establishment = 24;
  auto right = make_unit(2, 42.0F, 40.0F);
  right.squad_strength = 7;
  right.squad_establishment = 24;
  auto whole = make_unit(3, 44.0F, 40.0F);
  whole.squad_strength = 24;
  whole.squad_establishment = 24;

  snapshot.friendly_units = {make_barracks(50, 40.0F, 44.0F), left, right, whole};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  Game::Systems::AI::SquadDisciplineBehavior behavior;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 10.0F, commands);

  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().type, Game::Systems::AI::AICommandType::MergeSquads);
  ASSERT_EQ(commands.front().units.size(), 2U);
  EXPECT_NE(commands.front().units[0], 3U)
      << "a squad already at full strength has nothing to take on";
  EXPECT_NE(commands.front().units[1], 3U);
}

TEST_F(AISystemTest, ACommanderIsNeverDraftedIntoARaidingParty) {
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.player_id = 3;
  snapshot.game_time = 10.0F;

  auto commander = make_unit(9, 90.0F, 40.0F);
  commander.is_commander = true;
  commander.spawn_type = Game::Units::SpawnType::RomanVeteranConsul;

  snapshot.friendly_units = {make_barracks(50, 40.0F, 40.0F),
                             commander,
                             make_unit(1, 41.0F, 40.0F),
                             make_unit(2, 42.0F, 40.0F)};
  snapshot.visible_enemies = {make_enemy(200, 120.0F, 40.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.strategy_config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Harasser);

  Game::Systems::AI::AIReasoner::update_context(snapshot, context);

  EXPECT_EQ(std::find(context.harass_unit_ids.begin(),
                      context.harass_unit_ids.end(),
                      Engine::Core::EntityID{9}),
            context.harass_unit_ids.end())
      << "the lord is the one unit a nation cannot spend on a raid";
}

TEST_F(AISystemTest, ARaidWaveDoesNotDrawTheCommanderOutOfHisCamp) {
  Game::Systems::AI::CommanderBehavior behavior;

  Game::Systems::AI::AISnapshot snapshot;
  auto commander = make_unit(1, 0.0F, 0.0F);
  commander.is_commander = true;
  snapshot.friendly_units.push_back(commander);
  for (Engine::Core::EntityID id = 10; id < 16; ++id) {
    auto raider = make_unit(id, 20.0F, static_cast<float>(id - 10));
    raider.is_assault = true;
    snapshot.friendly_units.push_back(raider);
  }
  snapshot.visible_enemies = {make_enemy(50, 30.0F, 0.0F)};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.commander_ids = {1};
  context.has_base_anchor = true;
  context.station.x = 0.0F;
  context.station.z = 0.0F;

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);

  for (const auto& command : commands) {
    if (command.type != Game::Systems::AI::AICommandType::MoveUnits) {
      continue;
    }
    ASSERT_FALSE(command.move_target_x.empty());
    EXPECT_LT(command.move_target_x.front(), 8.0F)
        << "the commander marched after a mission raid wave he does not lead";
  }
}

TEST_F(AISystemTest, ACommanderAnswersAPlayerCommandersChallengeOnlyWhenItIsOneOnOne) {
  auto commands_for =
      [](const std::vector<Game::Systems::AI::ContactSnapshot>& enemies) {
        Game::Systems::AI::CommanderBehavior behavior;
        Game::Systems::AI::AISnapshot snapshot;
        auto commander = make_unit(1, 0.0F, 0.0F);
        commander.is_commander = true;
        snapshot.friendly_units.push_back(commander);
        snapshot.visible_enemies = enemies;
        Game::Systems::AI::AIContext context;
        context.player_id = 3;
        context.commander_ids = {1};
        context.has_base_anchor = true;
        context.base_pos_x = 40.0F;
        context.station.x = 40.0F;
        std::vector<Game::Systems::AI::AICommand> commands;
        behavior.execute(snapshot, context, 5.0F, commands);
        return commands;
      };
  auto attacks = [](const std::vector<Game::Systems::AI::AICommand>& commands,
                    Engine::Core::EntityID target) {
    return std::any_of(commands.begin(), commands.end(), [&](const auto& command) {
      return command.type == Game::Systems::AI::AICommandType::AttackTarget &&
             command.target_id == target;
    });
  };

  auto challenger = make_enemy(50, 8.0F, 0.0F);
  challenger.spawn_type = Game::Units::SpawnType::CarthageSwordCommander;
  challenger.player_driven = true;
  EXPECT_TRUE(attacks(commands_for({challenger}), 50))
      << "the enemy commander ran from the player's commander, so the duel the "
         "player walked up to never happened";

  auto rts_commander = challenger;
  rts_commander.player_driven = false;
  EXPECT_FALSE(attacks(commands_for({rts_commander}), 50));

  EXPECT_FALSE(attacks(commands_for({challenger, make_enemy(51, 10.0F, 2.0F)}), 50))
      << "a challenger who brought his troops is still a threat to step away from";

  auto approaching = challenger;
  approaching.pos_x = 21.0F;
  EXPECT_TRUE(attacks(commands_for({approaching}), 50))
      << "the enemy commander walked home in front of a challenger twenty metres "
         "away, so he could never be caught";

  auto distant = challenger;
  distant.pos_x = 30.0F;
  EXPECT_FALSE(attacks(commands_for({distant}), 50));
}

TEST_F(AISystemTest, AGatherStationDoesNotHoldACommanderBackFromADuel) {
  Game::Systems::AI::CommanderBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 30.0F;
  auto commander = make_unit(1, 0.0F, 0.0F);
  commander.is_commander = true;
  snapshot.friendly_units.push_back(commander);
  auto challenger = make_enemy(50, 12.0F, 0.0F);
  challenger.spawn_type = Game::Units::SpawnType::CarthageSwordCommander;
  challenger.player_driven = true;
  snapshot.visible_enemies = {challenger};

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.commander_ids = {1};
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.station.x = 40.0F;
  context.assigned_units[1] = {
      Game::Systems::AI::BehaviorPriority::Low, snapshot.game_time, "gathering"};

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 5.0F, commands);
  EXPECT_TRUE(std::any_of(commands.begin(),
                          commands.end(),
                          [](const auto& command) {
                            return command.type ==
                                       Game::Systems::AI::AICommandType::AttackTarget &&
                                   command.target_id == 50;
                          }))
      << "the gather station re-claimed the commander every update, so the duel "
         "claim could never take him and Scipio walked off to his muster point";
}

auto commander_config(Game::Systems::AI::AIStrategy strategy,
                      float aggression,
                      float defense) -> Game::Systems::AI::AIStrategyConfig {
  Game::Systems::AI::AIStrategyConfig config;
  config.strategy = strategy;
  config.personality.aggression = aggression;
  config.personality.defense = defense;
  config.personality.harassment = 0.2F;
  return config;
}

auto stock_of(Game::Systems::ResourceType type,
              int amount) -> Game::Systems::ResourceAmounts {
  Game::Systems::ResourceAmounts stock{};
  stock.set(type, amount);
  return stock;
}

TEST_F(AISystemTest, AnEconomicCommanderIsMoreGenerousThanARusher) {
  using Game::Systems::AI::AIStrategy;
  const auto hanno = commander_config(AIStrategy::Economic, 0.35F, 0.75F);
  const auto marcellus = commander_config(AIStrategy::Rusher, 0.9F, 0.3F);
  EXPECT_GT(Game::Systems::AI::ally_generosity(hanno),
            Game::Systems::AI::ally_generosity(marcellus) + 0.3F);

  const Game::Systems::AllyTributeRequest ask{.requester = 1,
                                              .giver = 3,
                                              .resource =
                                                  Game::Systems::ResourceType::Wood,
                                              .amount = 100};
  const auto rich = stock_of(Game::Systems::ResourceType::Wood, 600);
  const auto generous = Game::Systems::AI::answer_ally_request(hanno, rich, ask, false);
  EXPECT_EQ(generous.verdict, Game::Systems::AllyTributeVerdict::Granted);
  EXPECT_EQ(generous.granted, 100);

  const auto stingy =
      Game::Systems::AI::answer_ally_request(marcellus, rich, ask, false);
  EXPECT_NE(stingy.verdict, Game::Systems::AllyTributeVerdict::Granted)
      << "a rusher keeps its wood for the next wave";
}

TEST_F(AISystemTest, AnAllyWithNothingToSpareRefusesAndOneUnderAttackGivesLess) {
  using Game::Systems::AI::AIStrategy;
  const auto hanno = commander_config(AIStrategy::Economic, 0.35F, 0.75F);
  const Game::Systems::AllyTributeRequest ask{.requester = 1,
                                              .giver = 3,
                                              .resource =
                                                  Game::Systems::ResourceType::Iron,
                                              .amount = 100};
  const auto poor = Game::Systems::AI::answer_ally_request(
      hanno, stock_of(Game::Systems::ResourceType::Iron, 70), ask, false);
  EXPECT_EQ(poor.verdict, Game::Systems::AllyTributeVerdict::RefusedShort);
  EXPECT_EQ(poor.granted, 0);

  const auto rich = stock_of(Game::Systems::ResourceType::Iron, 400);
  const auto calm = Game::Systems::AI::answer_ally_request(hanno, rich, ask, false);
  const auto besieged = Game::Systems::AI::answer_ally_request(hanno, rich, ask, true);
  EXPECT_LT(besieged.granted, calm.granted)
      << "a commander defending his own walls keeps more of his iron";
}

TEST_F(AISystemTest, AnAllyRemembersHowItsOwnAppealsWereAnswered) {
  using Game::Systems::AllyCallKind;
  using Game::Systems::AllyCallVerdict;
  using Game::Systems::AI::AIStrategy;
  const auto hanno = commander_config(AIStrategy::Balanced, 0.5F, 0.5F);
  const Game::Systems::AllyTributeRequest ask{.requester = 1,
                                              .giver = 3,
                                              .resource =
                                                  Game::Systems::ResourceType::Wood,
                                              .amount = 200};
  const auto rich = stock_of(Game::Systems::ResourceType::Wood, 700);
  const auto friendly =
      Game::Systems::AI::answer_ally_request(hanno, rich, ask, false, 1.0F);
  const auto slighted =
      Game::Systems::AI::answer_ally_request(hanno, rich, ask, false, -1.0F);
  EXPECT_GT(friendly.granted, slighted.granted)
      << "an ally who was refused and let down gives less than one who was helped";

  auto cautious = commander_config(AIStrategy::Balanced, 0.5F, 0.5F);
  cautious.aggression_modifier = 1.0F;
  const Game::Systems::AI::AllyCallStanding ready{.under_threat = false,
                                                  .spare_units = 10};
  EXPECT_EQ(
      Game::Systems::AI::answer_ally_call(cautious, ready, AllyCallKind::Attack, 0.0F),
      AllyCallVerdict::Accepted);
  EXPECT_EQ(
      Game::Systems::AI::answer_ally_call(cautious, ready, AllyCallKind::Attack, -1.0F),
      AllyCallVerdict::RefusedUnwilling)
      << "promises broken to this commander make him stay home";
}

TEST_F(AISystemTest, SpareTroopsMarchToAnAllyWhoseBarracksIsUnderAttack) {
  Game::Systems::AI::AllyAidBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 100.0F;
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 40.0F + static_cast<float>(id), 50.0F));
  }
  snapshot.allies_under_attack.push_back(Game::Systems::AI::AllyCall{
      .owner_id = 4, .pos_x = 120.0F, .pos_z = 50.0F, .strength = 5});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.5F, commands);
  ASSERT_EQ(commands.size(), 1U);
  EXPECT_EQ(commands.front().units.size(), 3U) << "half the spare troops go, half stay";
  EXPECT_NEAR(commands.front().move_target_x.front(), 120.0F, 4.0F);

  context.barracks_under_threat = true;
  EXPECT_FALSE(behavior.should_execute(snapshot, context))
      << "an AI under attack itself looks to its own walls first";
}

TEST_F(AISystemTest, ACallForHelpIsAnsweredByTemperamentAndCircumstance) {
  using Game::Systems::AllyCallKind;
  using Game::Systems::AllyCallVerdict;
  using Game::Systems::AI::AIStrategy;
  auto cautious = commander_config(AIStrategy::Defensive, 0.25F, 0.85F);
  cautious.aggression_modifier = 1.0F;
  auto warlike = commander_config(AIStrategy::Rusher, 0.9F, 0.3F);
  warlike.aggression_modifier = 1.0F;
  const Game::Systems::AI::AllyCallStanding ready{.under_threat = false,
                                                  .spare_units = 10};

  EXPECT_EQ(Game::Systems::AI::answer_ally_call(cautious, ready, AllyCallKind::Defend),
            AllyCallVerdict::Accepted);
  EXPECT_EQ(Game::Systems::AI::answer_ally_call(cautious, ready, AllyCallKind::Attack),
            AllyCallVerdict::RefusedUnwilling)
      << "a cautious commander will not storm a camp on request";
  EXPECT_EQ(Game::Systems::AI::answer_ally_call(warlike, ready, AllyCallKind::Attack),
            AllyCallVerdict::Accepted);

  const Game::Systems::AI::AllyCallStanding besieged{.under_threat = true,
                                                     .spare_units = 10};
  EXPECT_EQ(
      Game::Systems::AI::answer_ally_call(cautious, besieged, AllyCallKind::Defend),
      AllyCallVerdict::RefusedUnderThreat);
  const Game::Systems::AI::AllyCallStanding spent{.under_threat = false,
                                                  .spare_units = 1};
  EXPECT_EQ(Game::Systems::AI::answer_ally_call(warlike, spent, AllyCallKind::Attack),
            AllyCallVerdict::RefusedNoArmy);

  auto timid = warlike;
  timid.aggression_modifier = 0.0F;
  EXPECT_EQ(Game::Systems::AI::answer_ally_call(timid, ready, AllyCallKind::Attack),
            AllyCallVerdict::RefusedUnwilling)
      << "a commander that never attacks cannot promise to";
}

TEST_F(AISystemTest, APledgedDefenceMarchesBeyondTheUsualReachWithNoThreatInSight) {
  Game::Systems::AI::AllyAidBehavior behavior;
  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 100.0F;
  for (Engine::Core::EntityID id = 1; id <= 6; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 40.0F + static_cast<float>(id), 50.0F));
  }
  const float far_x = 40.0F + Game::Systems::AI::k_ally_aid_reach + 60.0F;
  snapshot.pledges.push_back({.kind = Game::Systems::AllyCallKind::Defend,
                              .requester = 1,
                              .target = 77,
                              .pos_x = far_x,
                              .pos_z = 50.0F,
                              .expires_at = 150.0F});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  ASSERT_TRUE(behavior.should_execute(snapshot, context));

  std::vector<Game::Systems::AI::AICommand> commands;
  behavior.execute(snapshot, context, 3.5F, commands);
  ASSERT_EQ(commands.size(), 1U);
  EXPECT_NEAR(commands.front().move_target_x.front(), far_x, 4.0F);

  snapshot.game_time = 151.0F;
  EXPECT_FALSE(behavior.should_execute(snapshot, context)) << "the pledge has lapsed";
}

TEST_F(AISystemTest, AnAttackPledgeSendsTheWaveAtTheCalledBuilding) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 8;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 600.0F;
  for (Engine::Core::EntityID id = 1; id <= 5; ++id) {
    snapshot.friendly_units.push_back(
        make_unit(id, 40.0F + static_cast<float>(id), 50.0F));
  }
  snapshot.visible_enemies = {make_enemy(90, 70.0F, 50.0F)};
  snapshot.strategic_objectives = {make_enemy_building(95, 220.0F, 180.0F)};
  snapshot.pledges.push_back({.kind = Game::Systems::AllyCallKind::Attack,
                              .requester = 1,
                              .target = 95,
                              .pos_x = 220.0F,
                              .pos_z = 180.0F,
                              .expires_at = 690.0F});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 41.0F;
  context.station.z = 50.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;
  context.wave.ended_at = 590.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_FALSE(context.wave.committed) << "the men rest a moment after the last wave";

  context.wave.ended_at = 500.0F;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed)
      << "five men are short of a wave of eight, but a promise is a promise";
  EXPECT_EQ(context.wave.target_id, 95U)
      << "the wave goes to the building the player named, not the nearest enemy";

  context.wave.target_id = 90;
  Game::Systems::AI::update_attack_wave(snapshot, context);
  EXPECT_EQ(context.wave.target_id, 95U) << "a wave already out turns toward the call";
}

TEST_F(AISystemTest, AnAllyAsksThePlayerOnlyForWhatItLacksAndThePlayerHas) {
  using Game::Systems::ResourceType;
  Game::Systems::ResourceAmounts ai{};
  ai.set(ResourceType::Food, 10);
  ai.set(ResourceType::Wood, 400);
  ai.set(ResourceType::Gold, 400);
  ai.set(ResourceType::Stone, 400);
  ai.set(ResourceType::Iron, 400);
  Game::Systems::ResourceAmounts player{};
  player.set(ResourceType::Food, 800);

  const auto plea = Game::Systems::AI::pick_ally_plea(ai, player);
  ASSERT_TRUE(plea.has_value());
  EXPECT_EQ(plea->resource, ResourceType::Food);
  EXPECT_GE(plea->amount, 50);
  EXPECT_LE(plea->amount, 200);
  EXPECT_EQ(plea->amount % 25, 0);

  Game::Systems::ResourceAmounts poor_player{};
  poor_player.set(ResourceType::Food, 60);
  EXPECT_FALSE(Game::Systems::AI::pick_ally_plea(ai, poor_player).has_value())
      << "never ask a player who cannot spare it";

  ai.set(ResourceType::Food, 400);
  EXPECT_FALSE(Game::Systems::AI::pick_ally_plea(ai, player).has_value())
      << "a well-stocked ally does not beg";
}

TEST_F(AISystemTest, AnAllyOnTheAttackIsJoinedBeforeTheFullWaveHasGathered) {
  Game::Systems::AI::AIDoctrine doctrine;
  doctrine.wave.size = 8;
  doctrine.wave.target_priority = {Game::Systems::AI::DoctrineTarget::Any};
  doctrine.garrison.minimum_units = 0;
  doctrine.garrison.fraction = 0.0F;

  Game::Systems::AI::AISnapshot snapshot;
  snapshot.game_time = 600.0F;
  snapshot.friendly_units = {make_unit(1, 40.0F, 50.0F),
                             make_unit(2, 41.0F, 50.0F),
                             make_unit(3, 42.0F, 50.0F),
                             make_unit(4, 43.0F, 50.0F)};
  snapshot.visible_enemies = {make_enemy(90, 150.0F, 60.0F),
                              make_enemy(91, 60.0F, 150.0F)};
  snapshot.ally_attacks.push_back(Game::Systems::AI::AllyCall{
      .owner_id = 4, .pos_x = 145.0F, .pos_z = 58.0F, .strength = 6});

  Game::Systems::AI::AIContext context;
  context.player_id = 3;
  context.has_base_anchor = true;
  context.anchor_is_structural = true;
  context.base_pos_x = 40.0F;
  context.base_pos_z = 50.0F;
  context.station.x = 41.0F;
  context.station.z = 50.0F;
  context.macro_targets.assembly_radius = 8.0F;
  context.strategy_config.doctrine = &doctrine;
  context.strategy_config.aggression_modifier = 1.0F;

  Game::Systems::AI::update_attack_wave(snapshot, context);
  ASSERT_TRUE(context.wave.committed)
      << "four men are short of a wave of eight, but enough to join an ally's fight";
  EXPECT_EQ(context.wave.target_id, 90U)
      << "the target is the enemy the ally is fighting";
}

TEST_F(AISystemTest, AnAllySharesItsSightAndCallsForHelpAndAttacks) {
  Engine::Core::World world;
  auto& owners = Game::Systems::OwnerRegistry::instance();
  owners.register_owner_with_id(3, Game::Systems::OwnerType::AI, "AI");
  owners.register_owner_with_id(4, Game::Systems::OwnerType::Player, "Ally");
  owners.register_owner_with_id(7, Game::Systems::OwnerType::AI, "Enemy");
  owners.set_owner_team(3, 1);
  owners.set_owner_team(4, 1);
  owners.set_owner_team(7, 2);

  (void)add_world_unit(world, 3, 0.0F, 0.0F, 12.0F, true, false);
  (void)add_world_unit(
      world, 4, 100.0F, 0.0F, 14.0F, false, true, Game::Units::SpawnType::Barracks);
  auto* raider_a = add_world_unit(world, 7, 108.0F, 0.0F, 10.0F, false, false);
  (void)add_world_unit(world, 7, 110.0F, 4.0F, 10.0F, false, false);

  auto* far_enemy = add_world_unit(world, 7, 200.0F, 60.0F, 10.0F, false, false);
  for (int i = 0; i < 3; ++i) {
    auto* fighter = add_world_unit(
        world, 4, 195.0F + static_cast<float>(i), 58.0F, 12.0F, false, false);
    auto* target = fighter->add_component<Engine::Core::AttackTargetComponent>();
    target->target_id = far_enemy->get_id();
  }

  const auto snapshot = Game::Systems::AI::AISnapshotBuilder::build(world, 3);
  const bool sees_raider = std::any_of(
      snapshot.visible_enemies.begin(),
      snapshot.visible_enemies.end(),
      [&](const auto& contact) { return contact.id == raider_a->get_id(); });
  EXPECT_TRUE(sees_raider) << "the ally's barracks sees what the AI cannot";
  ASSERT_EQ(snapshot.allies_under_attack.size(), 1U);
  EXPECT_EQ(snapshot.allies_under_attack.front().owner_id, 4);
  ASSERT_EQ(snapshot.ally_attacks.size(), 1U);
  EXPECT_NEAR(snapshot.ally_attacks.front().pos_x, 196.0F, 1.0F);
}

} // namespace
