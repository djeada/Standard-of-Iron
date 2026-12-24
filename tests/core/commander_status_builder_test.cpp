#include <QJsonArray>
#include <QJsonObject>

#include <cmath>
#include <gtest/gtest.h>
#include <memory>

#include "app/commander/commander_equipment_status.h"
#include "app/commander/commander_status_builder.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/save/entity_codec.h"
#include "game/session/session_context.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/rpg_combat_system/body_wounds.h"
#include "game/systems/rpg_combat_system/rpg_commander_damage.h"

namespace {

auto make_commander(Engine::Core::World& world) -> Engine::Core::Entity* {
  auto* entity = world.create_entity();
  if (entity == nullptr) {
    return nullptr;
  }
  entity->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  auto* commander = entity->add_component<Engine::Core::CommanderComponent>();
  if (unit == nullptr || commander == nullptr) {
    return nullptr;
  }
  unit->health = 500;
  unit->max_health = 500;
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::RomanFieldCommander;
  commander->fpv_controlled = true;
  return entity;
}

auto ring_angle_degrees(float facing_x,
                        float facing_z,
                        float to_x,
                        float to_z) -> float {
  float const length = std::hypot(to_x, to_z);
  to_x /= length;
  to_z /= length;
  float const dot = (facing_x * to_x) + (facing_z * to_z);
  float const cross = (facing_z * to_x) - (facing_x * to_z);
  return std::atan2(cross, dot) * 57.29577951308232F;
}

auto status_with_attacker_at(float x, float z) -> QVariantMap {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  EXPECT_NE(commander, nullptr);
  auto* engagement = commander->add_component<Engine::Core::RpgEngagementComponent>();
  EXPECT_NE(engagement, nullptr);
  engagement->fight_context = Engine::Core::FightContext::Skirmish;
  Engine::Core::RpgEngagementComponent::Slot slot;
  slot.entity_id = 99;
  slot.distance = std::hypot(x, z);

  slot.signed_angle_degrees = ring_angle_degrees(0.0F, 1.0F, x, z);
  slot.pressing = true;
  engagement->engagement_slots.push_back(slot);

  App::Core::CommanderStatusInput input;
  input.world = &world;
  input.controlled_commander_id = commander->get_id();
  return App::Core::build_controlled_commander_status(input);
}

} // namespace

TEST(CommanderStatusBuilder, SkillCardsFollowTheCommandersTraining) {
  Engine::Core::World world;
  auto* hero = make_commander(world);
  auto& training = hero->get_component<Engine::Core::CommanderComponent>()->progression;
  training.earn(110);
  const auto progress = [&](bool open) {
    return App::Core::build_commander_equipment_status(
               {.world = &world, .commander_id = hero->get_id(), .panel_open = open})
        .value("progress")
        .toMap();
  };
  const auto hud = progress(false);
  EXPECT_EQ(hud.value("level").toInt(), 3);
  EXPECT_EQ(hud.value("xp").toInt(), 10);
  EXPECT_EQ(hud.value("total_xp").toInt(), 110);
  EXPECT_EQ(hud.value("next_xp").toInt(), 80);
  EXPECT_TRUE(hud.value("skills").toList().isEmpty());
  auto skills = progress(true).value("skills").toList();
  ASSERT_EQ(skills.size(), 6);
  EXPECT_FALSE(skills.at(3).toMap().value("available").toBool());
  EXPECT_EQ(skills.at(3).toMap().value("requires"), skills.at(0).toMap().value("name"));
  ASSERT_TRUE(training.learn("blade"));
  skills = progress(true).value("skills").toList();
  EXPECT_TRUE(skills.at(0).toMap().value("learned").toBool());
  EXPECT_TRUE(skills.at(3).toMap().value("available").toBool());
  EXPECT_TRUE(skills.at(3).toMap().value("requires").toString().isEmpty());
}

TEST(CommanderStatusBuilder, ClosedPackSkipsComparisonsAndShopMatchesThePack) {
  using Game::Systems::CommanderLootSystem;
  Game::Session::SessionContext session;
  Game::Session::ScopedSession active{session};
  auto& world = session.world();
  auto* hero = make_commander(world);
  const auto id = hero->get_id();
  world.add_system(std::make_unique<CommanderLootSystem>(
      CommanderLootSystem::Services{.owners = session.owners(), .match_seed = {}}));
  auto* loot = world.get_system<CommanderLootSystem>();
  ASSERT_TRUE(loot->grant(world, 1, "gallic_longsword", "test/sword"));
  auto* stall = world.create_entity();
  auto* seller = stall->add_component<Engine::Core::UnitComponent>();
  seller->owner_id = 1;
  seller->spawn_type = Game::Units::SpawnType::Marketplace;
  stall->add_component<Engine::Core::BuildingComponent>();
  stall->add_component<Engine::Core::TransformComponent>(4.0F, 0.0F, 0.0F);
  const auto status = [&](bool open) {
    return App::Core::build_commander_equipment_status(
        {.world = &world, .commander_id = id, .panel_open = open});
  };
  const auto hud = status(false);
  EXPECT_TRUE(hud.value("slots").toList().isEmpty());
  EXPECT_TRUE(hud.value("bag").toList().isEmpty());
  EXPECT_EQ(hud.value("unseen").toInt(), 1);
  EXPECT_EQ(hud.value("count").toInt(), 1);
  EXPECT_TRUE(hud.value("market").toMap().value("in_reach").toBool());
  EXPECT_TRUE(hud.value("market").toMap().value("offers").toList().isEmpty());

  const auto panel = status(true);
  ASSERT_EQ(panel.value("bag").toList().size(), 1);
  const auto offers = panel.value("market").toMap().value("offers").toList();
  ASSERT_EQ(offers.size(), 6);
  EXPECT_EQ(offers.at(3).toMap().value("ware").toString(), QStringLiteral("dressing"));
  EXPECT_FALSE(offers.at(3).toMap().value("needed").toBool());
  const auto sword = offers.first().toMap();
  EXPECT_TRUE(sword.value("owned").toBool());
  const auto stats = sword.value("stats").toList();
  ASSERT_GE(stats.size(), 3);
  EXPECT_EQ(stats, panel.value("bag").toList().first().toMap().value("stats").toList());
  EXPECT_EQ(stats.first().toMap().value("key").toString(), QStringLiteral("damage"));
  auto& training = hero->get_component<Engine::Core::CommanderComponent>()->progression;
  training.earn(40);
  ASSERT_TRUE(training.learn("blade"));
  const auto trained =
      status(true).value("bag").toList().first().toMap().value("stats").toList();
  ASSERT_GE(trained.size(), 3);
  EXPECT_EQ(
      trained.first().toMap().value("value").toInt(),
      std::lround(static_cast<float>(stats.first().toMap().value("value").toInt()) *
                  1.1F));
}

TEST(CommanderStatusBuilder, AnAttackerOnTheRightLightsTheRightHandPip) {
  auto const status = status_with_attacker_at(-3.0F, 1.5F);
  ASSERT_TRUE(status.value("has_commander").toBool());
  EXPECT_TRUE(status.value("threat_right").toBool());
  EXPECT_FALSE(status.value("threat_left").toBool());
}

TEST(CommanderStatusBuilder, AnAttackerOnTheLeftLightsTheLeftHandPip) {
  auto const status = status_with_attacker_at(3.0F, 1.5F);
  ASSERT_TRUE(status.value("has_commander").toBool());
  EXPECT_TRUE(status.value("threat_left").toBool());
  EXPECT_FALSE(status.value("threat_right").toBool());
}

TEST(CommanderStatusBuilder, AnAttackerDeadAheadLightsNeitherPip) {
  auto const status = status_with_attacker_at(0.2F, 3.0F);
  EXPECT_FALSE(status.value("threat_left").toBool());
  EXPECT_FALSE(status.value("threat_right").toBool());
}

TEST(CommanderStatusBuilder, IncomingBlowsAndThreatsFollowTheViewAcrossTheYawSeam) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* body = commander->get_component<Engine::Core::TransformComponent>();
  body->rotation.y = 90.0F;
  auto* health = commander->add_component<Engine::Core::RpgHealthComponent>();
  health->last_blow.sequence = 4;
  health->last_blow.bearing_degrees =
      Game::Systems::RpgCombat::blow_bearing_degrees(*body, -1.0F, 0.0F);
  auto* ring = commander->add_component<Engine::Core::RpgEngagementComponent>();
  auto& slot = ring->engagement_slots.emplace_back();
  slot.signed_angle_degrees = health->last_blow.bearing_degrees;
  slot.pressing = true;
  App::Core::CommanderStatusInput input{.world = &world,
                                        .controlled_commander_id = commander->get_id(),
                                        .view_yaw = 355.0F};
  auto status = App::Core::build_controlled_commander_status(input);
  EXPECT_NEAR(status.value("blow_screen_bearing").toDouble(), 85.0, 0.01);
  EXPECT_TRUE(status.value("threat_right").toBool());
  EXPECT_FALSE(status.value("threat_left").toBool());
  input.view_yaw = 180.0F;
  status = App::Core::build_controlled_commander_status(input);
  EXPECT_NEAR(status.value("blow_screen_bearing").toDouble(), -90.0, 0.01);
  EXPECT_TRUE(status.value("threat_left").toBool());
  EXPECT_FALSE(status.value("threat_right").toBool());
}

TEST(CommanderStatusBuilder, OnlyAnIncomingSwingSignalsAnAttack) {
  Game::Session::SessionContext session;
  auto& world = session.world();
  auto* commander = make_commander(world);
  auto* enemy = make_commander(world);
  enemy->get_component<Engine::Core::UnitComponent>()->owner_id = 2;
  enemy->get_component<Engine::Core::TransformComponent>()->position.x = 2.0F;
  auto* ring = commander->add_component<Engine::Core::RpgEngagementComponent>();
  ring->engagement_slots.emplace_back().entity_id = enemy->get_id();
  auto* state = enemy->add_component<Engine::Core::CombatStateComponent>();
  state->telegraph_intensity = 0.8F;
  state->telegraph_cue = Engine::Core::TelegraphCue::Warning;
  auto* target = enemy->add_component<Engine::Core::AttackTargetComponent>();
  target->target_id = 9999U;
  App::Core::CommanderStatusInput input{.world = &world,
                                        .controlled_commander_id = commander->get_id()};
  auto status = [&] {
    return App::Core::build_controlled_commander_status(input);
  };
  EXPECT_EQ(status().value("incoming_tell_intensity").toDouble(), 0.0);
  target->target_id = commander->get_id();
  EXPECT_GT(status().value("incoming_tell_intensity").toDouble(), 0.7);
  EXPECT_LT(status().value("incoming_tell_bearing").toDouble(), -30.0);
  auto* action = enemy->add_component<Engine::Core::RpgCommanderActionComponent>();
  action->combat_action_id = static_cast<std::uint16_t>(
      Game::Systems::CombatActions::CombatActionId::RtsHeavyOverhead);
  EXPECT_FALSE(status().value("incoming_unblockable").toBool());
  action->action_running = true;
  EXPECT_TRUE(status().value("incoming_unblockable").toBool());
  action->active_target_id = 9999U;
  EXPECT_EQ(status().value("incoming_tell_intensity").toDouble(), 0.0);
  action->active_target_id = commander->get_id();
  state->telegraph_cue = Engine::Core::TelegraphCue::Settling;
  EXPECT_EQ(status().value("incoming_tell_intensity").toDouble(), 0.0);
}

TEST(CommanderStatusBuilder, OnlyContactAdvancesHitFeedbackAgainstAnotherCommander) {
  Engine::Core::World world;
  auto* commander = make_commander(world);
  auto* enemy = make_commander(world);
  auto* unit = enemy->get_component<Engine::Core::UnitComponent>();
  unit->owner_id = 2;
  enemy->get_component<Engine::Core::TransformComponent>()->position.z = 1.0F;
  auto* health = enemy->add_component<Engine::Core::RpgHealthComponent>();
  health->active = true;
  App::Core::CommanderStatusInput input{.world = &world,
                                        .controlled_commander_id = commander->get_id()};
  auto status = [&] {
    return App::Core::build_controlled_commander_status(input);
  };
  EXPECT_EQ(status().value("hit_confirm_sequence").toInt(), 0);
  auto const hit = Game::Systems::RpgCombat::deal_commander_attack_damage(
      &world, enemy, 10, commander->get_id());
  ASSERT_GT(hit.effective_damage, 0);
  EXPECT_EQ(status().value("hit_confirm_sequence").toInt(), 1);
  EXPECT_FALSE(status().value("recent_hit_killed").toBool());
  EXPECT_FALSE(status().value("recent_hit_blocked").toBool());
  auto* guard = commander->add_component<Engine::Core::CommanderGuardComponent>();
  guard->perfect_guard_remaining = 0.25F;
  EXPECT_FALSE(status().value("perfect_guard_active").toBool());
  guard->active = true;
  EXPECT_TRUE(status().value("perfect_guard_active").toBool());
}

TEST(CommanderStatusBuilder, ReachAndChainCuesRequireTheRightBodyAndAnOpenWindow) {
  using namespace Engine::Core;
  World world;
  auto* player = make_commander(world);
  auto* opponent = make_commander(world);
  auto* unit = opponent->get_component<UnitComponent>();
  unit->owner_id = 2;
  unit->render_individuals_per_unit_override = 4;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  auto* targets = player->add_component<RpgCommanderTargetComponent>();
  targets->explicit_lock_target_id = opponent->get_id();
  targets->explicit_lock_soldier_slot = 1U;
  targets->aim_candidate_id = opponent->get_id();
  targets->aim_candidate_soldier_slot = 2U;
  targets->aim_candidate_in_range = true;
  auto status = [&] {
    return App::Core::build_controlled_commander_status(
        {.world = &world, .controlled_commander_id = player->get_id()});
  };
  EXPECT_FALSE(status().value("focus_in_reach").toBool());
  targets->aim_candidate_soldier_slot = 1U;
  EXPECT_TRUE(status().value("focus_in_reach").toBool());
  targets->aim_candidate_in_range = false;
  EXPECT_FALSE(status().value("focus_in_reach").toBool());
  auto* fighter = player->get_component<CommanderComponent>();
  auto* action = player->add_component<RpgCommanderActionComponent>();
  action->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::CommanderSwordSpin);
  fighter->combo_step = 2;
  EXPECT_FALSE(status().value("finisher_ready").toBool());
  fighter->combo_window_remaining = 0.3F;
  EXPECT_TRUE(status().value("finisher_ready").toBool());
  EXPECT_EQ(status().value("combo_light").toString(), "finish");
  EXPECT_EQ(status().value("combo_step").toInt(), 3);
  EXPECT_DOUBLE_EQ(status().value("combo_remaining").toDouble(), 0.5);
  fighter->combo_window_remaining = 0.0F;
  EXPECT_FALSE(status().value("finisher_ready").toBool());
}

TEST(CommanderStatusBuilder, OnlyShowsAffordableFollowupsAtTheCurrentHeight) {
  using namespace Engine::Core;
  using Id = Game::Systems::CombatActions::CombatActionId;
  World world;
  auto* player = make_commander(world);
  auto* commander = player->get_component<CommanderComponent>();
  auto* action = player->add_component<RpgCommanderActionComponent>();
  auto* stamina = player->add_component<StaminaComponent>();
  auto status = [&] {
    return App::Core::build_controlled_commander_status(
        {.world = &world, .controlled_commander_id = player->get_id()});
  };
  action->combat_action_id = static_cast<std::uint8_t>(Id::RpgSwordSlashLeft);
  commander->combo_window_remaining = CommanderComponent::k_combo_window_seconds;
  stamina->stamina = CombatStateComponent::k_stamina_cost_commander_light_attack;
  EXPECT_EQ(status().value("combo_light").toString(), "cut");
  EXPECT_TRUE(status().value("combo_heavy").toString().isEmpty());
  EXPECT_TRUE(status().value("combo_jump").toString().isEmpty());
  stamina->stamina += CombatStateComponent::k_stamina_cost_jump;
  EXPECT_EQ(status().value("combo_jump").toString(), "air");
  action->combat_action_id = static_cast<std::uint8_t>(Id::CommanderSwordAirLight);
  commander->jump_active = true;
  EXPECT_EQ(status().value("combo_heavy").toString(), "dive");
  commander->jump_active = false;
  EXPECT_TRUE(status().value("combo_heavy").toString().isEmpty());
  EXPECT_FALSE(status().contains("combo_remaining"));
}

TEST(CommanderStatusBuilder, ABlowOnItsWayAlreadyShowsWhatItOpens) {
  using namespace Engine::Core;
  using Id = Game::Systems::CombatActions::CombatActionId;
  World world;
  auto* player = make_commander(world);
  auto* commander = player->get_component<CommanderComponent>();
  auto* action = player->add_component<RpgCommanderActionComponent>();
  auto status = [&] {
    return App::Core::build_controlled_commander_status(
        {.world = &world, .controlled_commander_id = player->get_id()});
  };
  action->combat_action_id = static_cast<std::uint8_t>(Id::RpgSwordSlashLeft);
  action->action_running = true;
  auto const coming = status();
  EXPECT_EQ(coming.value("combo_light").toString(), "cut");
  EXPECT_FLOAT_EQ(coming.value("combo_remaining").toFloat(), 0.0F)
      << "nothing to use yet";

  action->action_running = false;
  EXPECT_TRUE(status().value("combo_light").toString().isEmpty())
      << "a blow that met nobody opens nothing";

  commander->combo_window_remaining = CommanderComponent::k_combo_window_seconds;
  auto const landed = status();
  EXPECT_EQ(landed.value("combo_light"), coming.value("combo_light"));
  EXPECT_EQ(landed.value("combo_heavy"), coming.value("combo_heavy"));
  EXPECT_EQ(landed.value("combo_jump"), coming.value("combo_jump"));
}

TEST(CommanderStatusBuilder, OnlyAManOffHisBalanceIsCalledStaggered) {
  Engine::Core::StaggerComponent stagger{};
  stagger.remaining = 0.15F;
  stagger.tier = Engine::Core::StaggerTier::LightFlinch;
  EXPECT_FALSE(stagger.off_balance());
  stagger.tier = Engine::Core::StaggerTier::HeavyStagger;
  EXPECT_TRUE(stagger.off_balance());
  stagger.remaining = 0.0F;
  EXPECT_FALSE(stagger.off_balance());
}

TEST(CommanderStatusBuilder, LegacyComboClockOnlySurvivesAConfirmedStrike) {
  using namespace Engine::Core;
  World world;
  auto* source = world.create_entity();
  auto* fighter = source->add_component<CommanderComponent>();
  fighter->combo_step = 2;
  fighter->combo_window_remaining = 0.3F;
  fighter->jump_active = true;
  fighter->air_clearance = 0.4F;
  fighter->riposte_target_id = 43;
  fighter->close_camera_mode = true;
  source->add_component<CommanderBodyControlComponent>()->rest_dir_y = 0.7F;
  QJsonObject data;
  EntityCodec::write_checkpoint_components(*source, data);
  auto* restored = world.create_entity();
  ASSERT_TRUE(EntityCodec::read_checkpoint_components(*restored, data));
  auto const* loaded = restored->get_component<CommanderComponent>();
  ASSERT_NE(loaded, nullptr);
  EXPECT_EQ(loaded->combo_step, 2);
  EXPECT_FLOAT_EQ(loaded->combo_window_remaining, 0.3F);

  auto parts = data.value("checkpoint_components").toObject();
  auto row = parts.value("direct_control").toArray();
  auto body = parts.value("commander_body").toArray();
  row.removeLast();     // Came later: how long he takes over a landing
  row.removeLast();     // and whether he rolls out of it
  row.insert(7, true);  // Signature strike in progress
  row.insert(10, 5);    // Previous action
  row[11] = 1.8;        // Original, longer window
  row.insert(16, true); // Connected
  row.insert(17, 1);    // Last strike
  body.append(true);    // Rest pose valid
  body.append(0.1);
  body.append(0.2);
  body.append(1.9);
  parts["commander_body"] = body;
  for (bool const hit : {true, false}) {
    row[16] = hit;
    parts["direct_control"] = row;
    data["checkpoint_components"] = parts;
    ASSERT_TRUE(EntityCodec::read_checkpoint_components(*restored, data));
    EXPECT_EQ(loaded->combo_step, hit ? 2 : 0);
    EXPECT_FLOAT_EQ(loaded->combo_window_remaining,
                    hit ? CommanderComponent::k_combo_window_seconds : 0.0F);
    EXPECT_TRUE(loaded->jump_active);
    EXPECT_FLOAT_EQ(loaded->air_clearance, 0.0F) << "the next tick measures it";
    EXPECT_EQ(loaded->riposte_target_id, 43U);
    EXPECT_TRUE(loaded->close_camera_mode);
    EXPECT_FLOAT_EQ(
        restored->get_component<CommanderBodyControlComponent>()->rest_dir_y, 0.7F);
  }
}

TEST(CommanderStatusBuilder, ASwingSavedWithTheOldFlagsStillLoads) {
  using namespace Engine::Core;
  World world;
  auto* source = world.create_entity();
  source->add_component<CombatStateComponent>()->telegraph_intensity = 0.6F;
  auto* swing = source->add_component<RpgCommanderActionComponent>();
  swing->action_running = true;
  swing->normalized_action_time = 0.5F;
  swing->next_event_index = 3U;
  QJsonObject data;
  EntityCodec::write_checkpoint_components(*source, data);

  auto parts = data.value("checkpoint_components").toObject();
  auto pose = parts.value("combat_state_extras").toArray();
  pose.insert(15, true);  // Damage dealt this swing
  pose.insert(16, false); // Tired swing
  parts["combat_state_extras"] = pose;
  auto action = parts.value("commander_action").toObject();
  auto state = action.value("state").toArray();
  state.removeAt(16);     // Where the weapon met something
  state.insert(17, 2);    // Last event
  state.insert(18, true); // It is valid
  state.insert(19, true); // Active
  state.insert(20, true); // Weapon trace active
  action["state"] = state;
  parts["commander_action"] = action;
  data["checkpoint_components"] = parts;

  auto* restored = world.create_entity();
  ASSERT_TRUE(EntityCodec::read_checkpoint_components(*restored, data));
  EXPECT_FLOAT_EQ(restored->get_component<CombatStateComponent>()->telegraph_intensity,
                  0.6F);
  auto const* loaded = restored->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(loaded, nullptr);
  EXPECT_TRUE(loaded->action_running);
  EXPECT_FALSE(loaded->action_completed);
  EXPECT_FLOAT_EQ(loaded->normalized_action_time, 0.5F);
  EXPECT_FLOAT_EQ(loaded->contact_normalized_time, 0.0F);
  EXPECT_EQ(loaded->next_event_index, 3U);
}

TEST(CommanderStatusBuilder, ContactFeedbackSurvivesNewAndLegacyCheckpoints) {
  using namespace Engine::Core;
  World world;
  auto* source = world.create_entity();
  source->add_component<RpgCommanderTargetComponent>()->confirm_contact(
      17, 5, false, true);
  QJsonObject data;
  EntityCodec::write_checkpoint_components(*source, data);
  auto* restored = world.create_entity();
  ASSERT_TRUE(EntityCodec::read_checkpoint_components(*restored, data));
  auto const* feedback = restored->get_component<RpgCommanderTargetComponent>();
  ASSERT_NE(feedback, nullptr);
  EXPECT_EQ(feedback->hit_confirm_sequence, 1U);
  EXPECT_TRUE(feedback->recent_hit_blocked);

  auto parts = data.value("checkpoint_components").toObject();
  auto targets = parts.value("commander_targets").toArray();
  ASSERT_EQ(targets.size(), 11);
  targets.removeLast();
  parts["commander_targets"] = targets;
  data["checkpoint_components"] = parts;
  ASSERT_TRUE(EntityCodec::read_checkpoint_components(*restored, data));
  EXPECT_EQ(feedback->recent_hit_target_id, 17U);
  EXPECT_EQ(feedback->recent_hit_soldier_slot, 5U);
  EXPECT_FALSE(feedback->recent_hit_blocked);
}
