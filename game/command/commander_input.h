#pragma once

#include <QJsonObject>
#include <QVector3D>

#include <cstdint>
#include <optional>
#include <string>

#include "../core/entity_id.h"

namespace Game::Command {

struct CommanderInputFrame {
  enum Button : std::uint32_t {
    Forward = 1U << 0U,
    Backward = 1U << 1U,
    Left = 1U << 2U,
    Right = 1U << 3U,
    TurnLeft = 1U << 4U,
    TurnRight = 1U << 5U,
    Run = 1U << 6U,
    PrimaryHeld = 1U << 7U,
    GuardHeld = 1U << 8U,
    PrimaryPressed = 1U << 9U,
    HeavyPressed = 1U << 10U,
    DodgePressed = 1U << 11U,
    JumpPressed = 1U << 12U,
    SpecialPressed = 1U << 13U,
    ShieldBashPressed = 1U << 14U,
    VanguardRushPressed = 1U << 15U,
    SecondWindPressed = 1U << 16U,
    HasDodgeDirection = 1U << 17U,
    HasAimRay = 1U << 18U,
    JumpHeld = 1U << 19U
  };

  Engine::Core::EntityID commander = 0;
  std::uint32_t buttons = 0;
  float view_yaw = 0.0F;
  float view_pitch = 0.0F;
  float camera_fov = 68.0F;
  QVector3D dodge_direction;
  QVector3D aim_origin;
  QVector3D aim_forward;
  std::uint64_t sequence = 0;

  [[nodiscard]] auto held(Button button) const -> bool {
    return (buttons & static_cast<std::uint32_t>(button)) != 0U;
  }

  void set(Button button, bool value) {
    if (value) {
      buttons |= static_cast<std::uint32_t>(button);
    } else {
      buttons &= ~static_cast<std::uint32_t>(button);
    }
  }
};

[[nodiscard]] auto to_json(const CommanderInputFrame& frame) -> QJsonObject;

[[nodiscard]] auto commander_input_from_json(const QJsonObject& object)
    -> std::optional<CommanderInputFrame>;

enum class CommanderAction : std::uint8_t {
  EnterControl,
  ExitControl,
  ToggleControl,
  CycleLockOn,
  ToggleCameraMode,
  ToggleWeaponStance,
  ReleaseForRally,
  ToggleLockOn,
  SwitchLockLeft,
  SwitchLockRight,
  ReleaseInput,
  // Draw a carried weapon, named by its key, into the commander's hand.
  EquipItem,
  // Put a carried weapon on the ground.
  DropItem,
  // Take up a weapon lying within reach: the one the key names, or the
  // nearest when the key is empty.
  TakeItem,
  LearnSkill,
  BuyWeapon,
  // Call a pace to the wagon drivers within earshot, by its name.
  HailWagons,
  // Get on the animal he stands by, or off the one he is on.
  Ride
};

struct CommanderActionRecord {
  CommanderAction action = CommanderAction::EnterControl;
  float view_yaw = 0.0F;
  float view_pitch = 0.0F;
  // A carried or dropped weapon key, a skill id, a merchant catalogue id or a
  // wagon pace.
  // An empty TakeItem means the nearest weapon.
  std::string item_key;
};

[[nodiscard]] auto to_json(const CommanderActionRecord& record) -> QJsonObject;

[[nodiscard]] auto commander_action_from_json(const QJsonObject& object)
    -> std::optional<CommanderActionRecord>;

} // namespace Game::Command
