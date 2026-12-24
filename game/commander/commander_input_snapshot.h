#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <utility>

#include "game/command/commander_input.h"
#include "game/core/entity_id.h"

// Which abilities the player asks for.
struct CommanderAbilityRequest {
  bool shield_bash = false;
  bool vanguard_rush = false;
  bool second_wind = false;

  [[nodiscard]] auto any() const -> bool {
    return shield_bash || vanguard_rush || second_wind;
  }
  void add(const CommanderAbilityRequest& other) {
    shield_bash |= other.shield_bash;
    vanguard_rush |= other.vanguard_rush;
    second_wind |= other.second_wind;
  }
};

struct CommanderInputSnapshot {

  bool forward = false;
  bool backward = false;
  bool left = false;
  bool right = false;
  bool turn_left = false;
  bool turn_right = false;
  bool run = false;
  bool primary_held = false;
  bool guard_held = false;
  bool jump_held = false;

  bool primary_pressed = false;
  bool heavy_pressed = false;
  bool dodge_pressed = false;
  bool jump_pressed = false;
  bool special_pressed = false;
  CommanderAbilityRequest abilities;

  bool has_dodge_direction = false;
  QVector3D dodge_direction{0.0F, 0.0F, 0.0F};

  std::uint64_t sequence = 0;

  [[nodiscard]] auto has_pending_edge() const -> bool {
    return primary_pressed || heavy_pressed || dodge_pressed || jump_pressed ||
           special_pressed || abilities.any();
  }

  [[nodiscard]] auto forward_axis() const -> int {
    return (forward ? 1 : 0) - (backward ? 1 : 0);
  }

  [[nodiscard]] auto right_axis() const -> int {
    return (right ? 1 : 0) - (left ? 1 : 0);
  }

  [[nodiscard]] auto
  to_record(Engine::Core::EntityID commander,
            float view_yaw,
            float view_pitch,
            const std::optional<std::pair<QVector3D, QVector3D>>& aim_ray) const
      -> Game::Command::CommanderInputFrame {
    using Frame = Game::Command::CommanderInputFrame;
    Frame frame;
    frame.commander = commander;
    frame.view_yaw = view_yaw;
    frame.view_pitch = view_pitch;
    frame.sequence = sequence;
    frame.dodge_direction = dodge_direction;
    frame.set(Frame::Forward, forward);
    frame.set(Frame::Backward, backward);
    frame.set(Frame::Left, left);
    frame.set(Frame::Right, right);
    frame.set(Frame::TurnLeft, turn_left);
    frame.set(Frame::TurnRight, turn_right);
    frame.set(Frame::Run, run);
    frame.set(Frame::PrimaryHeld, primary_held);
    frame.set(Frame::GuardHeld, guard_held);
    frame.set(Frame::JumpHeld, jump_held);
    frame.set(Frame::PrimaryPressed, primary_pressed);
    frame.set(Frame::HeavyPressed, heavy_pressed);
    frame.set(Frame::DodgePressed, dodge_pressed);
    frame.set(Frame::JumpPressed, jump_pressed);
    frame.set(Frame::SpecialPressed, special_pressed);
    frame.set(Frame::ShieldBashPressed, abilities.shield_bash);
    frame.set(Frame::VanguardRushPressed, abilities.vanguard_rush);
    frame.set(Frame::SecondWindPressed, abilities.second_wind);
    frame.set(Frame::HasDodgeDirection, has_dodge_direction);
    if (aim_ray.has_value()) {
      frame.aim_origin = aim_ray->first;
      frame.aim_forward = aim_ray->second;
      frame.set(Frame::HasAimRay, true);
    }
    return frame;
  }

  [[nodiscard]] static auto from_record(const Game::Command::CommanderInputFrame& frame)
      -> CommanderInputSnapshot {
    using Frame = Game::Command::CommanderInputFrame;
    CommanderInputSnapshot snapshot;
    snapshot.forward = frame.held(Frame::Forward);
    snapshot.backward = frame.held(Frame::Backward);
    snapshot.left = frame.held(Frame::Left);
    snapshot.right = frame.held(Frame::Right);
    snapshot.turn_left = frame.held(Frame::TurnLeft);
    snapshot.turn_right = frame.held(Frame::TurnRight);
    snapshot.run = frame.held(Frame::Run);
    snapshot.primary_held = frame.held(Frame::PrimaryHeld);
    snapshot.guard_held = frame.held(Frame::GuardHeld);
    snapshot.jump_held = frame.held(Frame::JumpHeld);
    snapshot.primary_pressed = frame.held(Frame::PrimaryPressed);
    snapshot.heavy_pressed = frame.held(Frame::HeavyPressed);
    snapshot.dodge_pressed = frame.held(Frame::DodgePressed);
    snapshot.jump_pressed = frame.held(Frame::JumpPressed);
    snapshot.special_pressed = frame.held(Frame::SpecialPressed);
    snapshot.abilities = {.shield_bash = frame.held(Frame::ShieldBashPressed),
                          .vanguard_rush = frame.held(Frame::VanguardRushPressed),
                          .second_wind = frame.held(Frame::SecondWindPressed)};
    snapshot.has_dodge_direction = frame.held(Frame::HasDodgeDirection);
    snapshot.dodge_direction = frame.dodge_direction;
    snapshot.sequence = frame.sequence;
    return snapshot;
  }
};
