#include <Qt>

#include <cmath>
#include <gtest/gtest.h>

#include "app/commander/commander_look.h"
#include "game/commander/commander_body_facing.h"
#include "game/commander/commander_heading.h"
#include "game/commander/commander_input_port.h"
#include "game/commander/commander_strike.h"
#include "game/core/component_combat.h"
#include "game/core/entity.h"
#include "game/systems/combat_actions/combat_action_definition.h"

namespace {
TEST(CommanderStrikeTest, DeliberateFollowUpTakesPriorityOverHeldLight) {
  using Intent = Engine::Core::CommanderCombatIntentType;
  Engine::Core::StandaloneEntity commander(1);
  for (auto type : {Intent::Heavy, Intent::Special}) {
    Game::Commander::CommanderStrike strike;
    Engine::Core::CombatIntentQueueComponent queue;
    CommanderInputSnapshot input{};
    input.primary_held = true;
    input.heavy_pressed = type == Intent::Heavy;
    input.special_pressed = type == Intent::Special;
    ASSERT_TRUE(strike.queue_intents(commander.entity(), queue, input, {}));
    ASSERT_EQ(queue.count, 1U);
    EXPECT_EQ(queue.entries[0].type, type);
  }
}

TEST(CommanderStrikeTest, HeldAttackSpacesRetriesDuringRecoveryWithoutDelayingAPress) {
  using namespace Engine::Core;
  using Game::Systems::CombatActions::CombatActionId;
  StandaloneEntity commander(1);
  auto* action = commander.entity().add_component<RpgCommanderActionComponent>();
  action->action_running = true;
  action->combat_action_id =
      static_cast<std::uint16_t>(CombatActionId::RpgSwordSlashLeft);
  action->normalized_action_time = 0.78F;
  auto* fighter = commander.entity().add_component<CommanderComponent>();
  Game::Commander::CommanderStrike strike;
  CombatIntentQueueComponent queue;
  CommanderInputSnapshot input{};
  input.primary_held = true;
  EXPECT_FALSE(strike.queue_intents(commander.entity(), queue, input, {}));
  EXPECT_TRUE(queue.empty()) << "a missed swing still owes recovery";
  fighter->combo_window_remaining = CommanderComponent::k_combo_window_seconds;
  EXPECT_FALSE(strike.queue_intents(commander.entity(), queue, input, {}));
  ASSERT_EQ(queue.count, 1U);
  queue.pop_front();

  strike.advance_hold_timers(true, 0.02F);
  EXPECT_FALSE(strike.queue_intents(commander.entity(), queue, input, {}));
  EXPECT_TRUE(queue.empty());
  input.heavy_pressed = true;
  EXPECT_TRUE(strike.queue_intents(commander.entity(), queue, input, {}));
  ASSERT_EQ(queue.count, 1U);
  EXPECT_EQ(queue.front()->type, CommanderCombatIntentType::Heavy);
  queue.pop_front();

  input.heavy_pressed = false;
  fighter->break_combo();
  action->normalized_action_time = 0.96F;
  strike.advance_hold_timers(true, 0.11F);
  EXPECT_FALSE(strike.queue_intents(commander.entity(), queue, input, {}));
  ASSERT_EQ(queue.count, 1U);
  EXPECT_EQ(queue.front()->type, CommanderCombatIntentType::Light);
}

using App::Core::CommanderLook;
using Game::Commander::BodyFacingInput;
using Game::Commander::CommanderBodyFacing;
using Game::Commander::CommanderInputPort;
using Game::Commander::EdgeOutcome;

TEST(CommanderInputPortTest, AnUnconsumedPressIsCarriedWhileHeldThenDropped) {
  CommanderInputPort port;
  port.primary_action_down();
  port.apply_snapshot(port.take_snapshot());
  EXPECT_TRUE(port.tick().primary_pressed);
  EXPECT_TRUE(port.tick().primary_held);

  port.settle_primary_press();
  port.apply_snapshot(port.take_snapshot());
  EXPECT_TRUE(port.tick().primary_pressed)
      << "an unconsumed press is carried to the next tick while held";

  port.settle_primary_press();
  port.primary_action_up();
  port.apply_snapshot(port.take_snapshot());
  ASSERT_TRUE(port.tick().primary_pressed);
  ASSERT_FALSE(port.tick().primary_held);

  port.settle_primary_press();
  EXPECT_EQ(port.edges().primary_dropped_sequence, 1U)
      << "the press dies with the button, and is counted";
  port.apply_snapshot(port.take_snapshot());
  EXPECT_FALSE(port.tick().primary_pressed);
}

TEST(CommanderInputPortTest, AReleasedPressIsCountedAsDropped) {
  CommanderInputPort port;
  port.primary_action_down();
  port.primary_action_up();
  port.apply_snapshot(port.take_snapshot());
  ASSERT_TRUE(port.tick().primary_pressed);
  ASSERT_FALSE(port.tick().primary_held);

  port.settle_primary_press();
  EXPECT_FALSE(port.tick().primary_pressed);
  EXPECT_EQ(port.edges().primary_dropped_sequence, 1U);
  EXPECT_EQ(port.edges().primary_consumed_sequence, 0U);
}

TEST(CommanderInputPortTest, ConsumingAPressCountsItOnceAndClearsTheEdges) {
  CommanderInputPort port;
  port.primary_action_down();
  port.request_heavy_action();
  port.apply_snapshot(port.take_snapshot());

  port.consume_press_edges(port.tick().primary_pressed);
  EXPECT_FALSE(port.tick().primary_pressed);
  EXPECT_FALSE(port.tick().heavy_pressed);
  EXPECT_EQ(port.edges().primary_consumed_sequence, 1U);
}

TEST(CommanderInputPortTest, HoldingJumpRecordsOnePressAndAContinuousHold) {
  CommanderInputPort port;
  port.key_down(Qt::Key_Space);
  auto const first = port.take_snapshot();
  EXPECT_TRUE(first.jump_pressed);
  EXPECT_TRUE(first.jump_held);

  port.key_down(Qt::Key_Space);
  auto const held = port.take_snapshot();
  EXPECT_FALSE(held.has_pending_edge());
  EXPECT_TRUE(held.jump_held);
  EXPECT_EQ(port.edges().jump_request_sequence, 1U);

  auto const record = held.to_record(1, 0.0F, 0.0F, std::nullopt);
  auto const decoded =
      Game::Command::commander_input_from_json(Game::Command::to_json(record));
  ASSERT_TRUE(decoded.has_value());
  auto const replay = CommanderInputSnapshot::from_record(*decoded);
  EXPECT_TRUE(replay.jump_held);
  EXPECT_FALSE(replay.jump_pressed);

  port.key_up(Qt::Key_Space);
  EXPECT_FALSE(port.take_snapshot().jump_held);
}

TEST(CommanderInputPortTest, TapsAndScriptedJumpsDoNotLatchAClimb) {
  CommanderInputPort port;
  port.key_down(Qt::Key_Space);
  port.key_up(Qt::Key_Space);
  auto const tap = port.take_snapshot();
  EXPECT_TRUE(tap.jump_pressed);
  EXPECT_FALSE(tap.jump_held);
  port.request_jump();
  auto const scripted = port.take_snapshot();
  EXPECT_TRUE(scripted.jump_pressed);
  EXPECT_FALSE(scripted.jump_held);
  EXPECT_FALSE(port.take_snapshot().has_pending_edge());
}

TEST(CommanderInputPortTest, ReleaseAllDiscardsEveryPendingEdge) {
  CommanderInputPort port;
  port.key_down(Qt::Key_W);
  port.primary_action_down();
  port.key_down(Qt::Key_Space);
  port.request_dodge();
  port.secondary_action_down();

  port.release_all();

  EXPECT_FALSE(port.held().forward);
  EXPECT_FALSE(port.held().primary_action);
  EXPECT_FALSE(port.held().secondary_action);
  EXPECT_FALSE(port.held().jump_held);
  EXPECT_EQ(port.edges().primary_dropped_sequence, 1U);
  EXPECT_EQ(port.edges().jump_refused_sequence, 1U);
  EXPECT_EQ(port.edges().dodge_refused_sequence, 1U);
  EXPECT_EQ(port.edges().primary_release_sequence, 1U);
  EXPECT_EQ(port.edges().guard_release_sequence, 1U);

  port.apply_snapshot(port.take_snapshot());
  EXPECT_FALSE(port.tick().has_pending_edge());
  EXPECT_FALSE(port.tick().forward);
}

TEST(CommanderInputPortTest, EdgeOutcomesFeedTheSequenceCounters) {
  CommanderInputPort port;
  port.record_jump(EdgeOutcome::Consumed);
  port.record_jump(EdgeOutcome::Refused);
  port.record_jump(EdgeOutcome::None);
  port.record_dodge(EdgeOutcome::Refused);
  EXPECT_EQ(port.edges().jump_consumed_sequence, 1U);
  EXPECT_EQ(port.edges().jump_refused_sequence, 1U);
  EXPECT_EQ(port.edges().dodge_consumed_sequence, 0U);
  EXPECT_EQ(port.edges().dodge_refused_sequence, 1U);
}

TEST(CommanderBodyFacingTest, TheBodySnapsToTheViewOnFirstUse) {
  CommanderBodyFacing facing;
  BodyFacingInput input;
  input.view_yaw = 120.0F;
  input.dt = 0.016F;
  EXPECT_FLOAT_EQ(facing.advance(input), 120.0F);
}

TEST(CommanderBodyFacingTest, FacingTheViewTurnsQuicklyButNeverTeleports) {
  CommanderBodyFacing facing;
  BodyFacingInput input;
  input.view_yaw = 120.0F;
  input.dt = 0.016F;
  static_cast<void>(facing.advance(input));

  input.view_yaw = 200.0F;
  input.must_face_view = true;
  float const first = facing.advance(input);
  EXPECT_GT(first, 120.0F);
  EXPECT_LT(first, 200.0F) << "a quarter turn in one tick reads as a twitch";

  float yaw = first;
  for (int tick = 0; tick < 6; ++tick) {
    yaw = facing.advance(input);
  }
  EXPECT_FLOAT_EQ(yaw, 200.0F) << "the turn still lines up within a tenth of a second";
}

TEST(CommanderBodyFacingTest, APlantedSwingSnapsToTheView) {
  CommanderBodyFacing facing;
  BodyFacingInput input;
  input.view_yaw = 120.0F;
  input.dt = 0.016F;
  static_cast<void>(facing.advance(input));

  input.view_yaw = 200.0F;
  input.must_face_view = true;
  input.snap_to_view = true;
  EXPECT_FLOAT_EQ(facing.advance(input), 200.0F);
}

TEST(CommanderBodyFacingTest, MovingStrikeTurnsThroughTheWindup) {
  CommanderBodyFacing facing;
  BodyFacingInput input;
  input.view_yaw = 180.0F;
  input.dt = 1.0F / 60.0F;
  float yaw = facing.advance(input);
  input.travel_yaw = 180.0F;
  input.must_face_view = true;
  input.snap_to_view = true;
  input.view_yaw = 0.0F;
  for (int tick = 0; tick < 12; ++tick) {
    float const next = facing.advance(input);
    EXPECT_LE(std::abs(std::remainder(next - yaw, 360.0F)), 18.01F);
    yaw = next;
  }
  EXPECT_NEAR(std::remainder(yaw, 360.0F), 0.0F, 0.01F);
}

TEST(CommanderBodyFacingTest, SmallViewOffsetsDoNotTurnAStandingBody) {
  CommanderBodyFacing facing;
  BodyFacingInput input;
  input.view_yaw = 10.0F;
  input.dt = 0.016F;
  static_cast<void>(facing.advance(input));

  input.view_yaw = 40.0F;
  EXPECT_FLOAT_EQ(facing.advance(input), 10.0F)
      << "under the turn-in-place threshold the body stays put";
}

TEST(CommanderBodyFacingTest, AStandingBodyKeepsItsFacingWhileTheCameraOrbits) {
  CommanderBodyFacing facing;
  BodyFacingInput input;
  input.view_yaw = 0.0F;
  input.dt = 0.05F;
  static_cast<void>(facing.advance(input));

  for (float const view : {90.0F, 170.0F, 260.0F}) {
    input.view_yaw = view;
    EXPECT_FLOAT_EQ(facing.advance(input), 0.0F)
        << "looking around must not drag an idle body after the camera";
  }
}

TEST(CommanderBodyFacingTest, FreeMovementTurnsTheBodyToItsTravelNotTheView) {
  CommanderBodyFacing facing;
  BodyFacingInput input;
  input.view_yaw = 0.0F;
  input.dt = 0.05F;
  static_cast<void>(facing.advance(input));

  input.travel_yaw = 90.0F;
  float const first = facing.advance(input);
  EXPECT_NEAR(first, 720.0F * 0.05F, 1.0e-3F) << "the turn is quick but not a flip";

  float yaw = first;
  for (int tick = 0; tick < 3; ++tick) {
    yaw = facing.advance(input);
  }
  EXPECT_FLOAT_EQ(yaw, 90.0F);

  input.travel_yaw.reset();
  input.view_yaw = 200.0F;
  EXPECT_FLOAT_EQ(facing.advance(input), 90.0F)
      << "releasing the stick leaves him facing the way he ran";
}

TEST(CommanderBodyFacingTest, SquaringUpToTheViewOutranksTravel) {
  CommanderBodyFacing facing;
  BodyFacingInput input;
  input.view_yaw = 0.0F;
  input.dt = 0.05F;
  static_cast<void>(facing.advance(input));

  input.travel_yaw = 90.0F;
  input.must_face_view = true;
  EXPECT_FLOAT_EQ(facing.advance(input), 0.0F)
      << "locked on or guarding, sideways input is a strafe, not a turn";
}

TEST(CommanderLookTest, MouseDeltasWrapYawAndClampPitch) {
  CommanderLook look;
  look.set_yaw(359.0F);
  look.apply_mouse_delta(1000.0, 100000.0, 1.0F);
  EXPECT_GE(look.yaw(), 0.0F);
  EXPECT_LT(look.yaw(), 360.0F);
  EXPECT_LE(std::abs(look.pitch()),
            Game::Commander::k_commander_view_pitch_limit_degrees);

  look.set_pitch(500.0F);
  EXPECT_FLOAT_EQ(look.pitch(), Game::Commander::k_commander_view_pitch_limit_degrees);
}

TEST(CommanderLookTest, FrameIntentReportsLookDeltaSinceTheLastSample) {
  CommanderLook look;
  Game::Commander::CommanderHeldInput held;
  held.forward = true;
  held.right = true;

  look.set_yaw(10.0F);
  auto first = look.sample_frame_intent(held);
  EXPECT_FLOAT_EQ(first.look_delta.x(), 0.0F);
  EXPECT_FLOAT_EQ(first.move.x(), 1.0F);
  EXPECT_FLOAT_EQ(first.move.y(), 1.0F);

  look.set_yaw(25.0F);
  auto second = look.sample_frame_intent(held);
  EXPECT_FLOAT_EQ(second.look_delta.x(), -15.0F);
  EXPECT_EQ(second.frame_index, first.frame_index + 1);
}

} // namespace
