#include <cmath>
#include <gtest/gtest.h>
#include <memory>

#include "core/component_commander.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "map/map_definition.h"
#include "map/terrain_service.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_actions/combat_action_service.h"
#include "systems/combat_system/combat_action_processor.h"
#include "systems/combat_system/combat_state_processor.h"
#include "systems/owner_registry.h"
#include "systems/projectile_system.h"
#include "systems/rpg_combat_system/rpg_bow_aim.h"
#include "systems/rpg_combat_system/rpg_bow_draw.h"
#include "systems/rpg_combat_system/rpg_bow_shot.h"

using namespace Engine::Core;

namespace {

using Game::Systems::CombatActions::CombatActionId;
using Game::Systems::CombatActions::find_combat_action_definition;

auto bow_definition() -> const Game::Systems::CombatActions::CombatActionDefinition& {
  auto const* definition = find_combat_action_definition(CombatActionId::RpgBowShot);
  EXPECT_NE(definition, nullptr);
  return *definition;
}

auto release_gate() -> float {
  auto const& definition = bow_definition();
  return definition.duration_seconds *
         Game::Systems::CombatActions::action_event_normalized_time(
             definition,
             Game::Systems::CombatActions::CombatActionEventType::ProjectileRelease,
             0.46F);
}

auto draw_for(RpgCommanderAimComponent& aim,
              RpgCommanderActionComponent& action,
              float seconds,
              float step = 1.0F / 60.0F) -> Game::Systems::RpgCombat::BowDrawTick {
  Game::Systems::RpgCombat::BowDrawTick tick;
  for (float elapsed = 0.0F; elapsed < seconds; elapsed += step) {
    auto const frame = Game::Systems::RpgCombat::update_bow_draw(
        aim, action, bow_definition(), 1.0F, step);
    action.action_elapsed_time += frame.allowed_delta;

    bool const loosed = tick.loosed || frame.loosed;
    bool const relaxed = tick.relaxed || frame.relaxed;
    bool const reached_full_draw = tick.reached_full_draw || frame.reached_full_draw;
    bool const started_straining = tick.started_straining || frame.started_straining;
    tick = frame;
    tick.loosed = loosed;
    tick.relaxed = relaxed;
    tick.reached_full_draw = reached_full_draw;
    tick.started_straining = started_straining;
  }
  return tick;
}

auto make_archer_commander(World& world, float x, float z) -> Entity* {
  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(x, 0.0F, z);
  auto* unit = entity->add_component<UnitComponent>();
  unit->health = 100;
  unit->max_health = 100;
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::RomanFieldCommander;
  entity->add_component<CommanderComponent>()->fpv_controlled = true;
  auto* attack = entity->add_component<AttackComponent>();
  attack->can_ranged = true;
  attack->can_melee = true;
  attack->range = 14.0F;
  attack->damage = 40;
  attack->melee_damage = 12;
  return entity;
}

auto make_enemy(World& world, float x, float z) -> Entity* {
  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(x, 0.0F, z);
  auto* unit = entity->add_component<UnitComponent>();
  unit->health = 100;
  unit->max_health = 100;
  unit->owner_id = 2;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  return entity;
}

class RpgBowTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().register_owner_with_id(
        1, Game::Systems::OwnerType::Player, "Player");
    Game::Systems::OwnerRegistry::instance().register_owner_with_id(
        2, Game::Systems::OwnerType::AI, "Enemy");
  }

  World world;
};

TEST_F(RpgBowTest, HeldStringStopsTheShotAtFullDraw) {
  RpgCommanderAimComponent aim;
  RpgCommanderActionComponent action;
  aim.draw_held = true;
  action.action_duration = bow_definition().duration_seconds;

  auto const tick = draw_for(aim, action, release_gate() + 0.5F);

  EXPECT_TRUE(tick.at_full_draw);
  EXPECT_FALSE(tick.loosed);
  EXPECT_FLOAT_EQ(tick.allowed_delta, 0.0F);
  EXPECT_FLOAT_EQ(aim.draw_progress, 1.0F);
  EXPECT_EQ(aim.draw_stage, BowDrawStage::FullDraw);
  EXPECT_LT(action.action_elapsed_time, release_gate());
  EXPECT_GT(aim.full_draw_hold, 0.4F);
}

TEST_F(RpgBowTest, RefusedShotDoesNotStartDrawing) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim =
      Game::Systems::RpgCombat::sync_commander_aim(*commander, {.primary_held = true});
  commander->add_component<StaminaComponent>()->stamina = 0.0F;

  auto const result = Game::Systems::CombatActions::CombatActionService::request_attack(
      world, {.attacker_id = commander->get_id()});

  EXPECT_FALSE(result.accepted);
  EXPECT_EQ(result.outcome, CombatIntentOutcome::InsufficientStamina);
  EXPECT_FALSE(aim->is_drawing());
  EXPECT_EQ(aim->draw_stage, BowDrawStage::None);
}

TEST_F(RpgBowTest, PowerShotDoesNotLeaveAHeldDrawAfterItsAutomaticRelease) {
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});

  auto const result = Game::Systems::CombatActions::CombatActionService::request_attack(
      world,
      {.attacker_id = commander->get_id(),
       .intent_type = CommanderCombatIntentType::Heavy});
  ASSERT_TRUE(result.accepted);
  ASSERT_FALSE(result.buffered);
  ASSERT_EQ(result.action_id, CombatActionId::CommanderBowPowerShot);

  auto* presentation = commander->get_component<CombatStateComponent>();
  for (int frame = 0; frame < 180; ++frame) {
    Game::Systems::Combat::process_authored_combat_action(
        &world, *commander, presentation, 1.0F / 60.0F);
    EXPECT_FALSE(aim->is_drawing());
  }
  auto const& arrows =
      world.get_system<Game::Systems::ProjectileSystem>()->projectiles();
  ASSERT_EQ(arrows.size(), 1U);
  EXPECT_EQ(arrows.front()->get_damage(), 80);
  EXPECT_EQ(aim->shot_sequence, 1U);
}

TEST_F(RpgBowTest, EarlyReleaseFiresOnceOnButtonUpAtPartialPower) {
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim =
      Game::Systems::RpgCombat::sync_commander_aim(*commander, {.primary_held = true});
  auto const result = Game::Systems::CombatActions::CombatActionService::request_attack(
      world, {.attacker_id = commander->get_id()});
  ASSERT_TRUE(result.accepted);
  ASSERT_EQ(result.action_id, CombatActionId::RpgBowShot);
  auto const& arrows =
      world.get_system<Game::Systems::ProjectileSystem>()->projectiles();
  auto* presentation = commander->get_component<CombatStateComponent>();
  ASSERT_NE(presentation, nullptr);
  auto const* action = commander->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  auto advance = [&](float dt) {
    Game::Systems::Combat::process_combat_state(&world, dt);
  };
  advance(release_gate() * 0.35F);
  ASSERT_TRUE(arrows.empty());
  EXPECT_EQ(presentation->animation_state, CombatAnimationState::WindUp);
  aim->draw_held = false;
  advance(0.0F);
  EXPECT_TRUE(arrows.empty());
  advance(1.0F / 120.0F);
  ASSERT_EQ(arrows.size(), 1U);
  EXPECT_GT(aim->shot_power, RpgCommanderAimComponent::k_min_shot_power);
  EXPECT_LT(aim->shot_power, 1.0F);
  EXPECT_NEAR(action->action_elapsed_time, release_gate() + 1.0F / 120.0F, 1.0e-5F);
  EXPECT_EQ(presentation->animation_state, CombatAnimationState::Strike);
  advance(1.0F / 60.0F);
  EXPECT_FALSE(aim->is_drawing());
  EXPECT_NEAR(aim->draw_progress, 0.35F, 1.0e-5F);
  EXPECT_FLOAT_EQ(Game::Systems::RpgCombat::aim_spread_degrees(*aim, 1.0F),
                  Game::Systems::RpgCombat::aim_spread_degrees({}, 1.0F));
  for (int i = 0; i < 80; ++i) {
    advance(1.0F / 60.0F);
    if (!action->action_running) {
      EXPECT_EQ(presentation->animation_state, CombatAnimationState::Idle);
    }
  }
  EXPECT_FALSE(action->action_running);
  EXPECT_FLOAT_EQ(aim->draw_progress, 0.0F);
  EXPECT_EQ(arrows.size(), 1U);
  EXPECT_EQ(aim->shot_sequence, 1U);
}

TEST_F(RpgBowTest, FullDrawBeginsOnTheTickThatReachesTheAnchor) {
  RpgCommanderAimComponent aim;
  aim.draw_held = true;
  RpgCommanderActionComponent action;
  action.action_duration = bow_definition().duration_seconds;
  float const dt = release_gate() + 0.025F;
  auto const frame = Game::Systems::RpgCombat::update_bow_draw(
      aim, action, bow_definition(), 1.0F, dt);
  EXPECT_TRUE(frame.reached_full_draw);
  EXPECT_TRUE(frame.at_full_draw);
  EXPECT_FALSE(frame.loosed);
  EXPECT_FLOAT_EQ(aim.draw_progress, 1.0F);
  EXPECT_NEAR(aim.full_draw_hold, 0.025F, 0.002F);
  EXPECT_FLOAT_EQ(aim.full_draw_hold + frame.allowed_delta, dt);
}

TEST_F(RpgBowTest, CancelledDrawCannotRestartOrDrainStaminaWhileTheButtonStaysHeld) {
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim =
      Game::Systems::RpgCombat::sync_commander_aim(*commander, {.primary_held = true});
  auto* action = commander->add_component<RpgCommanderActionComponent>();
  action->combat_action_id = static_cast<std::uint8_t>(CombatActionId::RpgBowShot);
  action->action_duration = bow_definition().duration_seconds;
  action->action_running = false;
  draw_for(*aim, *action, release_gate() + 0.5F);
  ASSERT_TRUE(aim->is_drawing());
  auto* stamina = commander->add_component<StaminaComponent>();
  stamina->stamina = 40.0F;

  for (int frame = 0; frame < 120; ++frame) {
    Game::Systems::Combat::process_authored_combat_action(
        &world, *commander, nullptr, 1.0F / 60.0F);
  }

  EXPECT_FALSE(aim->is_drawing());
  EXPECT_FLOAT_EQ(aim->draw_progress, 0.0F);
  EXPECT_FLOAT_EQ(aim->full_draw_hold, 0.0F);
  EXPECT_TRUE(aim->draw_held);
  EXPECT_FALSE(aim->relaxed_from_overhold);
  EXPECT_FLOAT_EQ(stamina->stamina, 40.0F);
  EXPECT_TRUE(
      world.get_system<Game::Systems::ProjectileSystem>()->projectiles().empty());

  aim->relaxed_from_overhold = true;
  Game::Systems::Combat::process_authored_combat_action(
      &world, *commander, nullptr, 1.0F / 60.0F);
  EXPECT_TRUE(aim->relaxed_from_overhold);
}

TEST_F(RpgBowTest, StaggerImmediatelyClearsDrawAndItStaysClearAfterRecovery) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim =
      Game::Systems::RpgCombat::sync_commander_aim(*commander, {.primary_held = true});
  auto* action = commander->add_component<RpgCommanderActionComponent>();
  action->combat_action_id = static_cast<std::uint8_t>(CombatActionId::RpgBowShot);
  action->action_duration = bow_definition().duration_seconds;
  action->action_running = true;
  draw_for(*aim, *action, release_gate() + 0.5F);
  auto* stagger = commander->add_component<StaggerComponent>();
  stagger->tier = StaggerTier::HeavyStagger;

  Game::Systems::Combat::process_authored_combat_action(
      &world, *commander, nullptr, 1.0F / 60.0F);
  EXPECT_FALSE(action->action_running);
  EXPECT_FALSE(aim->is_drawing());
  commander->remove_component<StaggerComponent>();
  Game::Systems::Combat::process_authored_combat_action(
      &world, *commander, nullptr, 1.0F / 60.0F);
  EXPECT_FALSE(aim->is_drawing());
}

TEST_F(RpgBowTest, ReleasingEarlyLoosesAWeakerArrowThanAFullDraw) {
  RpgCommanderAimComponent snap;
  RpgCommanderActionComponent snap_action;
  snap.draw_held = true;
  snap_action.action_duration = bow_definition().duration_seconds;
  draw_for(snap, snap_action, release_gate() * 0.3F);
  snap.draw_held = false;
  auto const snap_tick = draw_for(snap, snap_action, 0.5F);

  RpgCommanderAimComponent full;
  RpgCommanderActionComponent full_action;
  full.draw_held = true;
  full_action.action_duration = bow_definition().duration_seconds;
  draw_for(full, full_action, release_gate() + 0.2F);
  full.draw_held = false;
  auto const full_tick = draw_for(full, full_action, 0.2F);

  EXPECT_TRUE(snap_tick.loosed);
  EXPECT_TRUE(full_tick.loosed);
  EXPECT_GT(snap.shot_power, 0.0F);
  EXPECT_LT(snap.shot_power, full.shot_power);
  EXPECT_FLOAT_EQ(full.shot_power, 1.0F);
  EXPECT_GE(snap.shot_power, RpgCommanderAimComponent::k_min_shot_power);
}

TEST_F(RpgBowTest, HoldingPastTheLimitRelaxesTheStringInsteadOfShooting) {
  RpgCommanderAimComponent aim;
  RpgCommanderActionComponent action;
  aim.draw_held = true;
  action.action_duration = bow_definition().duration_seconds;

  auto const tick =
      draw_for(aim,
               action,
               release_gate() + RpgCommanderAimComponent::k_max_hold_seconds + 0.5F);

  EXPECT_TRUE(tick.relaxed);
  EXPECT_FALSE(tick.loosed);
  EXPECT_EQ(aim.draw_stage, BowDrawStage::None);
  EXPECT_LT(action.action_elapsed_time, release_gate());
}

TEST_F(RpgBowTest, ALongHoldTiresTheArmAndCostsTheShotPower) {
  RpgCommanderAimComponent steady;
  RpgCommanderActionComponent steady_action;
  steady.draw_held = true;
  steady_action.action_duration = bow_definition().duration_seconds;
  draw_for(steady, steady_action, release_gate() + 0.2F);
  float const steady_spread = steady.spread_degrees;
  steady.draw_held = false;
  draw_for(steady, steady_action, 0.2F);

  RpgCommanderAimComponent tired;
  RpgCommanderActionComponent tired_action;
  tired.draw_held = true;
  tired_action.action_duration = bow_definition().duration_seconds;
  draw_for(tired,
           tired_action,
           release_gate() + RpgCommanderAimComponent::k_steady_hold_seconds + 1.5F);
  float const tired_spread = tired.spread_degrees;
  tired.draw_held = false;
  draw_for(tired, tired_action, 0.2F);

  EXPECT_GT(tired_spread, steady_spread);
  EXPECT_LT(tired.shot_power, steady.shot_power);
}

TEST_F(RpgBowTest, EachAudibleDrawMomentIsAnnouncedExactlyOnce) {
  RpgCommanderAimComponent aim;
  RpgCommanderActionComponent action;
  aim.draw_held = true;
  aim.draw_stage = BowDrawStage::Drawing;
  action.action_duration = bow_definition().duration_seconds;

  constexpr float k_step = 1.0F / 60.0F;
  int started = 0;
  int reached_full = 0;
  int strained = 0;
  float const run =
      release_gate() + RpgCommanderAimComponent::k_steady_hold_seconds + 1.0F;
  for (float elapsed = 0.0F; elapsed < run; elapsed += k_step) {
    auto const frame = Game::Systems::RpgCombat::update_bow_draw(
        aim, action, bow_definition(), 1.0F, k_step);
    action.action_elapsed_time += frame.allowed_delta;
    started += frame.started_draw ? 1 : 0;
    reached_full += frame.reached_full_draw ? 1 : 0;
    strained += frame.started_straining ? 1 : 0;
  }

  EXPECT_EQ(started, 1) << "the draw creak would retrigger every frame";
  EXPECT_EQ(reached_full, 1);
  EXPECT_EQ(strained, 1) << "the strain warning would machine-gun once past the hold";
  EXPECT_GE(aim.full_draw_hold, RpgCommanderAimComponent::k_steady_hold_seconds);
}

TEST_F(RpgBowTest, AShortDrawNeverReportsStrain) {
  RpgCommanderAimComponent aim;
  RpgCommanderActionComponent action;
  aim.draw_held = true;
  action.action_duration = bow_definition().duration_seconds;

  auto const tick = draw_for(aim, action, release_gate() + 0.3F);
  EXPECT_TRUE(tick.reached_full_draw);
  EXPECT_FALSE(tick.started_straining);
}

TEST_F(RpgBowTest, MovementOpensTheAimConeAndAFullDrawClosesIt) {
  RpgCommanderAimComponent planted;
  planted.draw_progress = 1.0F;

  RpgCommanderAimComponent half_drawn;
  half_drawn.draw_progress = 0.4F;

  RpgCommanderAimComponent sprinting;
  sprinting.draw_progress = 1.0F;
  sprinting.move_speed = 4.0F;
  sprinting.running = true;

  float const planted_spread =
      Game::Systems::RpgCombat::aim_spread_degrees(planted, 1.0F);
  EXPECT_LT(planted_spread,
            Game::Systems::RpgCombat::aim_spread_degrees(half_drawn, 1.0F));
  EXPECT_LT(planted_spread,
            Game::Systems::RpgCombat::aim_spread_degrees(sprinting, 1.0F));
  EXPECT_LT(planted_spread,
            Game::Systems::RpgCombat::aim_spread_degrees(planted, 0.1F));
}

TEST_F(RpgBowTest, TheAimRayHitsWhatTheCrosshairCoversAndMissesWhatItDoesNot) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* enemy = make_enemy(world, 0.0F, 8.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  RpgCommanderAimComponent aim;
  aim.view_yaw_degrees = 0.0F;
  aim.view_pitch_degrees = -3.0F;
  auto const forward = Game::Systems::RpgCombat::crosshair_ray(*commander, aim);
  auto const hit = Game::Systems::RpgCombat::raycast_enemy_bodies(
      world, *commander, forward, 20.0F, 0.05F);
  ASSERT_TRUE(hit.has_value());
  EXPECT_EQ(hit->entity_id, enemy->get_id());

  EXPECT_GT(hit->distance, 3.0F);
  EXPECT_LT(hit->distance, 8.5F);

  aim.view_yaw_degrees = 90.0F;
  auto const sideways = Game::Systems::RpgCombat::crosshair_ray(*commander, aim);
  EXPECT_FALSE(Game::Systems::RpgCombat::raycast_enemy_bodies(
                   world, *commander, sideways, 20.0F, 0.05F)
                   .has_value());

  aim.view_yaw_degrees = 0.0F;
  aim.view_pitch_degrees = 45.0F;
  auto const skyward = Game::Systems::RpgCombat::crosshair_ray(*commander, aim);
  EXPECT_FALSE(Game::Systems::RpgCombat::raycast_enemy_bodies(
                   world, *commander, skyward, 20.0F, 0.05F)
                   .has_value());
}

TEST_F(RpgBowTest, ASteepShotMeetsTheTopOfAScaledBodyFirst) {
  namespace Bow = Game::Systems::RpgCombat;
  auto* archer = make_archer_commander(world, 0.0F, 0.0F);
  auto* target = make_enemy(world, 0.0F, 4.0F);
  target->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;
  target->get_component<TransformComponent>()->scale.y = 0.6F;
  Bow::AimRay sight{{0.0F, 3.0F, 4.0F}, {0.0F, -1.0F, 0.0F}};
  auto const hit = Bow::raycast_enemy_bodies(world, *archer, sight, 12.0F, 0.0F);
  ASSERT_TRUE(hit);
  EXPECT_NEAR(hit->point.y(), 0.6F * Bow::k_aim_body_height, 0.001F);
  sight.origin.setX(0.30F);
  EXPECT_FALSE(Bow::raycast_enemy_bodies(world, *archer, sight, 12.0F, 0.0F));
}

TEST_F(RpgBowTest, ARooftopShotClearsTheEavesButCannotPassThroughTheRoof) {
  namespace Bow = Game::Systems::RpgCombat;
  Game::Map::MapDefinition map;
  map.coordSystem = Game::Map::CoordSystem::World;
  map.grid.width = 48;
  map.grid.height = 48;
  map.grid.tile_size = 1.0F;
  map.biome.procedural_boulders_enabled = false;
  map.biome.procedural_trees_enabled = false;
  map.biome.procedural_iron_ore_enabled = false;
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map);
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  buildings.register_building(77U, "home", 0.0F, 2.0F, 1, 0.0F);
  auto* archer = make_archer_commander(world, 0.0F, 2.0F);
  auto* target = make_enemy(world, 0.0F, 12.0F);
  target->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;
  float const ground = terrain.resolve_surface_world_y(0.0F, 2.0F, 0.0F, 0.0F);
  archer->get_component<TransformComponent>()->position.y = ground;
  constexpr float k_ridge = 3.26F;
  archer->get_component<CommanderComponent>()->jump_height_offset = k_ridge;
  auto* aim = Bow::sync_commander_aim(*archer, {});
  auto sight = Bow::commander_aim_ray(*archer, *aim);
  EXPECT_NEAR(sight.origin.y(), ground + k_ridge + aim->eye_height, 1.0e-5F);
  sight.direction = (QVector3D(0.0F, 1.0F, 12.0F) - sight.origin).normalized();
  auto const clear = Bow::resolve_bow_shot(world, *archer, *aim, sight, 26.0F);
  EXPECT_NEAR(clear.start.y(), ground + k_ridge + Bow::k_bow_hand_height, 1.0e-5F);
  EXPECT_TRUE(clear.hit_body);
  EXPECT_EQ(clear.hit.entity_id, target->get_id());

  sight.direction = QVector3D(0.0F, -1.0F, 0.0F);
  auto const blocked = Bow::resolve_bow_shot(world, *archer, *aim, sight, 26.0F);
  EXPECT_FALSE(blocked.hit_body);
  EXPECT_NEAR(blocked.impact.y(), ground + k_ridge, 0.09F);

  archer->get_component<CommanderComponent>()->fpv_controlled = false;
  auto const planar = Bow::commander_aim_ray(*archer, *aim);
  EXPECT_NEAR(planar.origin.y(), ground + aim->eye_height, 1.0e-5F);
  auto const shot = Bow::resolve_bow_shot(world, *archer, *aim, planar, 26.0F);
  EXPECT_NEAR(shot.start.y(), ground + Bow::k_bow_hand_height, 1.0e-5F);
  EXPECT_FALSE(shot.hit_body);
  buildings.unregister_building(77U);
  terrain.clear();
}

TEST_F(RpgBowTest, AVisibleBodyBeyondARidgeCannotBeHitThroughTheGround) {
  namespace Bow = Game::Systems::RpgCombat;
  Game::Map::MapDefinition map;
  map.coordSystem = Game::Map::CoordSystem::World;
  map.grid.width = 48;
  map.grid.height = 48;
  map.grid.tile_size = 1.0F;
  map.biome.procedural_boulders_enabled = false;
  map.biome.procedural_trees_enabled = false;
  map.biome.procedural_iron_ore_enabled = false;
  auto& ridge = map.terrain.emplace_back();
  ridge.type = Game::Map::TerrainType::Hill;
  ridge.width = 8.0F;
  ridge.depth = 8.0F;
  ridge.height = 4.0F;
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map);
  auto* archer = make_archer_commander(world, 0.0F, -9.0F);
  auto* target = make_enemy(world, 0.0F, 9.0F);
  target->get_component<UnitComponent>()->render_individuals_per_unit_override = 1;
  auto* aim = Bow::sync_commander_aim(*archer, {});
  QVector3D const eye(0.0F, 10.0F, -9.0F);
  QVector3D const chest(0.0F, 1.0F, 9.0F);
  Bow::AimRay const sight{eye, (chest - eye).normalized()};
  auto const hit = Bow::raycast_enemy_bodies(world, *archer, sight, 26.0F, 0.04F);
  auto const shot = Bow::resolve_bow_shot(world, *archer, *aim, sight, 26.0F);
  terrain.clear();
  ASSERT_TRUE(hit);
  EXPECT_EQ(hit->entity_id, target->get_id());
  EXPECT_FALSE(shot.hit_body);
  EXPECT_GT(shot.end.z(), -8.0F);
  EXPECT_LT(shot.end.z(), 0.0F);
}

TEST_F(RpgBowTest, TheArrowFliesAtWhatTheChaseCameraHasTheCrosshairOn) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* enemy = make_enemy(world, 2.4F, 9.0F);
  ASSERT_NE(commander, nullptr);

  QVector3D const camera(1.1F, 2.6F, -2.9F);
  QVector3D const chest(2.4F, 1.1F, 9.0F);
  QVector3D const to_target = chest - camera;
  float const flat = std::hypot(to_target.x(), to_target.z());

  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);
  aim->view_yaw_degrees =
      std::atan2(to_target.x(), to_target.z()) * 180.0F / 3.14159265F;
  aim->view_pitch_degrees = std::atan2(to_target.y(), flat) * 180.0F / 3.14159265F;
  aim->camera_origin_x = camera.x();
  aim->camera_origin_y = camera.y();
  aim->camera_origin_z = camera.z();
  aim->camera_origin_valid = true;

  auto const ray = Game::Systems::RpgCombat::commander_aim_ray(*commander, *aim);
  auto const shot =
      Game::Systems::RpgCombat::resolve_bow_shot(world, *commander, *aim, ray, 26.0F);
  EXPECT_TRUE(shot.hit_body);
  EXPECT_EQ(shot.hit.entity_id, enemy->get_id());

  auto const sight = Game::Systems::RpgCombat::crosshair_ray(*commander, *aim);

  EXPECT_GT(QVector3D::dotProduct(ray.direction, sight.direction), 0.99999F);

  QVector3D const to_origin = ray.origin - sight.origin;
  EXPECT_LT(to_origin.length() - QVector3D::dotProduct(to_origin, sight.direction),
            1.0e-3F);

  auto const muzzle = Game::Systems::RpgCombat::bow_muzzle(*commander, *aim);
  EXPECT_LT((shot.start - muzzle).length(), 1.0e-3F);
  EXPECT_LT((shot.end - shot.impact).length(), 1.0e-3F);
}

TEST_F(RpgBowTest, TheArrowRestTiltsWithTheArcherAndStaysOnTheBowSide) {
  namespace Bow = Game::Systems::RpgCombat;
  auto* archer = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim = Bow::sync_commander_aim(*archer, {});
  auto const level = Bow::bow_muzzle(*archer, *aim);
  aim->view_pitch_degrees = 25.0F;
  auto const high = Bow::bow_muzzle(*archer, *aim);
  aim->view_pitch_degrees = -25.0F;
  auto const low = Bow::bow_muzzle(*archer, *aim);
  EXPECT_GT(high.y(), level.y() + 0.20F);
  EXPECT_LT(low.y(), level.y() - 0.20F);
  EXPECT_NEAR(high.x(), level.x(), 0.001F);
  EXPECT_NEAR(low.x(), level.x(), 0.001F);
  EXPECT_LT(level.x(), 0.0F);
  EXPECT_GT(low.z(), high.z());
}

TEST_F(RpgBowTest, TheAimRayIgnoresBodiesBehindTheCommander) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* behind = make_enemy(world, 0.0F, -3.5F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(behind, nullptr);

  QVector3D const camera(0.0F, 2.6F, -6.0F);
  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);
  aim->view_yaw_degrees = 0.0F;
  aim->view_pitch_degrees = -25.0F;
  aim->camera_origin_x = camera.x();
  aim->camera_origin_y = camera.y();
  aim->camera_origin_z = camera.z();
  aim->camera_origin_valid = true;

  auto const sight = Game::Systems::RpgCombat::crosshair_ray(*commander, *aim);
  EXPECT_TRUE(Game::Systems::RpgCombat::raycast_enemy_bodies(
                  world, *commander, sight, 26.0F, 0.05F)
                  .has_value());

  auto const ray = Game::Systems::RpgCombat::commander_aim_ray(*commander, *aim);
  EXPECT_FALSE(Game::Systems::RpgCombat::raycast_enemy_bodies(
                   world, *commander, ray, 26.0F, 0.05F)
                   .has_value());
}

TEST_F(RpgBowTest, TheBowCannotShootThroughAWagonEvenIfTheCameraCanSeePastIt) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(make_enemy(world, 0.0F, 9.0F), nullptr);
  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);
  const QVector3D camera(3.0F, 1.4F, 0.0F);
  const QVector3D target(0.0F, 1.1F, 9.0F);
  const Game::Systems::RpgCombat::AimRay sight{camera, (target - camera).normalized()};

  auto* wagon = world.create_entity();
  wagon->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 2.0F);
  auto* cargo = wagon->add_component<Engine::Core::UnitComponent>();
  cargo->owner_id = commander->get_component<Engine::Core::UnitComponent>()->owner_id;
  cargo->spawn_type = Game::Units::SpawnType::SupplyWagon;
  world.spatial_index().rebuild(world);

  ASSERT_TRUE(Game::Systems::RpgCombat::raycast_enemy_bodies(
                  world, *commander, sight, 26.0F, 0.04F)
                  .has_value());
  const auto shot =
      Game::Systems::RpgCombat::resolve_bow_shot(world, *commander, *aim, sight, 26.0F);
  EXPECT_FALSE(shot.hit_body);
  EXPECT_LT(shot.end.z(), 3.0F);
}

TEST_F(RpgBowTest, TheCameraForwardOverridesRawYawAndPitch) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* enemy = make_enemy(world, 0.0F, 9.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);

  aim->view_yaw_degrees = 137.0F;
  aim->view_pitch_degrees = 41.0F;

  QVector3D const camera(0.0F, 2.6F, -3.1F);
  QVector3D const chest(0.0F, 1.1F, 9.0F);
  QVector3D const forward = (chest - camera).normalized();
  aim->camera_origin_x = camera.x();
  aim->camera_origin_y = camera.y();
  aim->camera_origin_z = camera.z();
  aim->camera_origin_valid = true;
  aim->camera_forward_x = forward.x();
  aim->camera_forward_y = forward.y();
  aim->camera_forward_z = forward.z();
  aim->camera_forward_valid = true;

  auto const ray = Game::Systems::RpgCombat::commander_aim_ray(*commander, *aim);
  auto const shot =
      Game::Systems::RpgCombat::resolve_bow_shot(world, *commander, *aim, ray, 26.0F);
  EXPECT_TRUE(shot.hit_body);
  EXPECT_EQ(shot.hit.entity_id, enemy->get_id());
}

TEST_F(RpgBowTest, TheAimRayStopsAtTheNearerOfTwoBodies) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* near_enemy = make_enemy(world, 0.0F, 4.0F);
  make_enemy(world, 0.0F, 9.0F);

  RpgCommanderAimComponent aim;
  auto const hit = Game::Systems::RpgCombat::raycast_enemy_bodies(
      world,
      *commander,
      Game::Systems::RpgCombat::crosshair_ray(*commander, aim),
      20.0F,
      0.05F);
  ASSERT_TRUE(hit.has_value());
  EXPECT_EQ(hit->entity_id, near_enemy->get_id());
}

TEST_F(RpgBowTest, ScatterStaysInsideTheConeAndRepeatsForTheSameShot) {
  Game::Systems::RpgCombat::AimRay ray;
  ray.direction = QVector3D(0.0F, 0.0F, 1.0F);

  auto const first = Game::Systems::RpgCombat::scatter_ray(ray, 4.0F, 7U);
  auto const again = Game::Systems::RpgCombat::scatter_ray(ray, 4.0F, 7U);
  auto const other = Game::Systems::RpgCombat::scatter_ray(ray, 4.0F, 8U);

  EXPECT_FLOAT_EQ(first.direction.x(), again.direction.x());
  EXPECT_FLOAT_EQ(first.direction.y(), again.direction.y());
  EXPECT_NE(first.direction.x(), other.direction.x());

  float const cone_cos = std::cos(4.0F * 3.14159265F / 180.0F);
  EXPECT_GE(QVector3D::dotProduct(first.direction, ray.direction), cone_cos - 1.0e-4F);
  EXPECT_GE(QVector3D::dotProduct(other.direction, ray.direction), cone_cos - 1.0e-4F);
  EXPECT_FLOAT_EQ(Game::Systems::RpgCombat::scatter_ray(ray, 0.0F, 3U).direction.z(),
                  1.0F);
}

TEST_F(RpgBowTest, ABowCommanderStartsWithTheBowOutAndCanSwapToSteel) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  EXPECT_EQ(Game::Systems::RpgCombat::default_weapon_stance(*commander),
            FpvWeaponStance::Bow);

  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);
  EXPECT_EQ(aim->stance, FpvWeaponStance::Bow);

  ASSERT_TRUE(Game::Systems::RpgCombat::toggle_weapon_stance(*commander));
  EXPECT_EQ(aim->stance, FpvWeaponStance::Melee);
  ASSERT_TRUE(Game::Systems::RpgCombat::toggle_weapon_stance(*commander));
  EXPECT_EQ(aim->stance, FpvWeaponStance::Bow);
}

TEST_F(RpgBowTest, ABlowSetsBackADrawAndAHeavyOneLosesIt) {
  using Engine::Core::BowDrawStage;
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);
  ASSERT_EQ(aim->stance, FpvWeaponStance::Bow);
  auto* action = commander->add_component<RpgCommanderActionComponent>();
  action->action_running = true;
  action->action_duration = 1.0F;

  action->action_elapsed_time = 0.40F;
  aim->draw_stage = BowDrawStage::FullDraw;
  aim->draw_progress = 1.0F;
  aim->full_draw_hold = 0.8F;
  EXPECT_TRUE(Game::Systems::RpgCombat::unsettle_bow_draw(*aim, *action, false));
  EXPECT_EQ(aim->draw_stage, BowDrawStage::Drawing);
  EXPECT_GT(aim->draw_progress, 0.2F);
  EXPECT_LT(aim->draw_progress, 0.7F) << "a blow cost him nothing of his draw";
  EXPECT_LT(action->action_elapsed_time, 0.40F);
  EXPECT_FLOAT_EQ(aim->full_draw_hold, 0.0F);

  EXPECT_TRUE(Game::Systems::RpgCombat::unsettle_bow_draw(*aim, *action, true));
  EXPECT_FLOAT_EQ(aim->draw_progress, 0.0F);
  EXPECT_FLOAT_EQ(action->action_elapsed_time, 0.0F);
  EXPECT_EQ(aim->stance, FpvWeaponStance::Bow)
      << "the bow stays in his hand: only the player changes weapons";

  aim->draw_stage = BowDrawStage::Drawing;
  aim->draw_progress = 0.6F;
  EXPECT_FALSE(Game::Systems::RpgCombat::unsettle_bow_draw(*aim, *action, false))
      << "a company hacking at him would keep him drawing for ever";
  EXPECT_FLOAT_EQ(aim->draw_progress, 0.6F);

  Game::Systems::RpgCombat::clear_bow_draw(*aim);
  aim->draw_stage = BowDrawStage::Drawing;
  aim->draw_progress = 0.6F;
  EXPECT_TRUE(Game::Systems::RpgCombat::unsettle_bow_draw(*aim, *action, false))
      << "a fresh draw can be shaken again";

  aim->draw_stage = BowDrawStage::None;
  EXPECT_FALSE(Game::Systems::RpgCombat::unsettle_bow_draw(*aim, *action, true))
      << "there was no draw to set back";
}

TEST_F(RpgBowTest, ASwordCommanderHasNothingToSwapTo) {
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* attack = commander->get_component<AttackComponent>();
  auto* unit = commander->get_component<UnitComponent>();
  attack->can_ranged = false;
  unit->spawn_type = Game::Units::SpawnType::CarthageSwordCommander;

  EXPECT_EQ(Game::Systems::RpgCombat::default_weapon_stance(*commander),
            FpvWeaponStance::Melee);
  Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  EXPECT_FALSE(Game::Systems::RpgCombat::toggle_weapon_stance(*commander));
}

TEST_F(RpgBowTest, AnArrowFliesEvenWhenTheShotHitsNothing) {
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* projectiles = world.get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);

  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);
  aim->shot_power = 1.0F;

  auto const empty_shot =
      Game::Systems::RpgCombat::loose_aimed_arrow(world, *commander, bow_definition());
  EXPECT_TRUE(empty_shot.released);
  EXPECT_EQ(empty_shot.target_id, 0U);
  EXPECT_EQ(empty_shot.damage, 0);
  ASSERT_EQ(projectiles->projectiles().size(), 1U);
  EXPECT_GT((projectiles->projectiles().front()->get_end() -
             projectiles->projectiles().front()->get_start())
                .length(),
            10.0F);

  auto* enemy = make_enemy(world, 0.0F, 6.0F);
  auto const aimed_shot =
      Game::Systems::RpgCombat::loose_aimed_arrow(world, *commander, bow_definition());
  EXPECT_TRUE(aimed_shot.released);
  EXPECT_EQ(aimed_shot.target_id, enemy->get_id());
  EXPECT_GT(aimed_shot.damage, 0);
}

TEST_F(RpgBowTest, ArcheryAppliesToAimedArrowsWithoutChangingBaseDamage) {
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);
  aim->spread_degrees = 0.0F;
  aim->shot_power = 1.0F;
  make_enemy(world, 0.0F, 6.0F);
  const auto shoot = [&]() {
    return Game::Systems::RpgCombat::loose_aimed_arrow(
               world, *commander, bow_definition())
        .damage;
  };
  const int base = shoot();
  ASSERT_GT(base, 0);
  auto* data = commander->get_component<CommanderComponent>();
  auto& training = data->progression;
  training.earn(40);
  ASSERT_TRUE(training.learn("archery"));
  const int trained = shoot();
  EXPECT_GT(trained, base);
  EXPECT_EQ(shoot(), trained);
  EXPECT_EQ(commander->get_component<AttackComponent>()->damage, 40);
  data->fpv_controlled = false;
  EXPECT_EQ(shoot(), base);
}

TEST_F(RpgBowTest, OnlyAimedShotsThatDealDamageEarnExperienceOnImpact) {
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* projectiles = world.get_system<Game::Systems::ProjectileSystem>();
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  auto* enemy = make_enemy(world, 0.0F, 6.0F);
  auto* unit = enemy->get_component<UnitComponent>();
  unit->health = unit->max_health = 1200;
  auto* data = commander->get_component<CommanderComponent>();
  // Taking control while an RTS arrow is in flight must not claim its damage.
  data->fpv_controlled = false;
  projectiles->spawn_arrow({0, 1, 0},
                           {0, 1, 6},
                           {},
                           20.0F,
                           false,
                           Game::Systems::ProjectileKind::Arrow,
                           true,
                           10,
                           commander->get_id(),
                           enemy->get_id());
  data->fpv_controlled = true;
  projectiles->update(&world, 1.0F);
  EXPECT_LT(unit->health, unit->max_health);
  EXPECT_EQ(data->progression.experience(), 0);

  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);
  aim->spread_degrees = 0.0F;
  aim->shot_power = 1.0F;
  const auto shoot = [&](int damage) {
    commander->get_component<AttackComponent>()->damage = damage;
    const auto shot = Game::Systems::RpgCombat::loose_aimed_arrow(
        world, *commander, bow_definition());
    EXPECT_EQ(shot.target_id, enemy->get_id());
    return shot.damage;
  };
  EXPECT_EQ(shoot(0), 0);
  projectiles->update(&world, 1.0F);
  EXPECT_EQ(data->progression.experience(), 0);
  EXPECT_GT(shoot(10), 0);
  EXPECT_EQ(data->progression.experience(), 0);
  projectiles->update(&world, 1.0F);
  EXPECT_EQ(data->progression.experience(), 4);

  enemy->add_component<CommanderComponent>();
  enemy->add_component<RpgHealthComponent>()->active = true;
  EXPECT_GT(shoot(10), 0);
  projectiles->update(&world, 1.0F);
  EXPECT_EQ(data->progression.experience(), 8);
}

TEST_F(RpgBowTest, TheShotWaitsOnTheHeldButtonAndLeavesOnTheRelease) {
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* projectiles = world.get_system<Game::Systems::ProjectileSystem>();
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  make_enemy(world, 0.0F, 7.0F);

  auto* aim =
      Game::Systems::RpgCombat::sync_commander_aim(*commander, {.primary_held = true});
  ASSERT_NE(aim, nullptr);
  auto* action = commander->add_component<RpgCommanderActionComponent>();
  action->combat_action_id = static_cast<std::uint8_t>(CombatActionId::RpgBowShot);
  action->action_duration = bow_definition().duration_seconds;
  action->action_running = true;

  auto* presentation = commander->add_component<CombatStateComponent>();
  for (int frame = 0; frame < 120; ++frame) {
    Game::Systems::Combat::process_authored_combat_action(
        &world, *commander, presentation, 1.0F / 60.0F);
  }

  EXPECT_EQ(aim->draw_stage, BowDrawStage::FullDraw);
  EXPECT_TRUE(projectiles->projectiles().empty())
      << "the arrow left the bow while the string was still held";

  aim->draw_held = false;
  for (int frame = 0; frame < 60; ++frame) {
    Game::Systems::Combat::process_authored_combat_action(
        &world, *commander, presentation, 1.0F / 60.0F);
  }

  EXPECT_EQ(projectiles->projectiles().size(), 1U);
}

TEST_F(RpgBowTest, DrawPowerScalesTheDamageTheArrowCarries) {
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* commander = make_archer_commander(world, 0.0F, 0.0F);
  make_enemy(world, 0.0F, 6.0F);
  auto* aim = Game::Systems::RpgCombat::sync_commander_aim(*commander, {});
  ASSERT_NE(aim, nullptr);

  aim->shot_power = 1.0F;
  auto const strong =
      Game::Systems::RpgCombat::loose_aimed_arrow(world, *commander, bow_definition());
  aim->shot_power = RpgCommanderAimComponent::k_min_shot_power;
  auto const weak =
      Game::Systems::RpgCombat::loose_aimed_arrow(world, *commander, bow_definition());

  EXPECT_GT(strong.damage, weak.damage);
  EXPECT_GT(weak.damage, 0);
}

} // namespace
