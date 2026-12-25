#include "commander_input.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QLatin1String>

#include <array>
#include <cmath>
#include <limits>

#include "json_u64.h"

namespace Game::Command {
namespace {

struct CommanderActionName {
  CommanderAction action;
  const char* name;
};

constexpr std::array<CommanderActionName, 18> k_commander_action_names{{
    {CommanderAction::EnterControl, "enter_control"},
    {CommanderAction::ExitControl, "exit_control"},
    {CommanderAction::ToggleControl, "toggle_control"},
    {CommanderAction::CycleLockOn, "cycle_lock_on"},
    {CommanderAction::ToggleCameraMode, "toggle_camera_mode"},
    {CommanderAction::ToggleWeaponStance, "toggle_weapon_stance"},
    {CommanderAction::ReleaseForRally, "release_for_rally"},
    {CommanderAction::ToggleLockOn, "toggle_lock_on"},
    {CommanderAction::SwitchLockLeft, "switch_lock_left"},
    {CommanderAction::SwitchLockRight, "switch_lock_right"},
    {CommanderAction::ReleaseInput, "release_input"},
    {CommanderAction::EquipItem, "equip_item"},
    {CommanderAction::DropItem, "drop_item"},
    {CommanderAction::TakeItem, "take_item"},
    {CommanderAction::LearnSkill, "learn_skill"},
    {CommanderAction::BuyWeapon, "buy_weapon"},
    {CommanderAction::HailWagons, "hail_wagons"},
    {CommanderAction::Ride, "ride"},
}};

[[nodiscard]] auto names_an_item(CommanderAction action) -> bool {
  return action == CommanderAction::EquipItem || action == CommanderAction::DropItem ||
         action == CommanderAction::TakeItem || action == CommanderAction::LearnSkill ||
         action == CommanderAction::BuyWeapon || action == CommanderAction::HailWagons;
}

// Taking up a weapon may name the one meant, or leave it to the nearest.
[[nodiscard]] auto item_is_optional(CommanderAction action) -> bool {
  return action == CommanderAction::TakeItem;
}

// Long enough for any key the loot system mints, short enough that a hostile
// log cannot make the simulation carry a novel around.
constexpr qsizetype k_max_item_key_length = 256;

auto finite_float(const QJsonValue& value) -> std::optional<float> {
  const double number = value.toDouble(std::numeric_limits<double>::infinity());
  if (!std::isfinite(number) || std::abs(number) > std::numeric_limits<float>::max()) {
    return std::nullopt;
  }
  return static_cast<float>(number);
}

auto read_vector(const QJsonArray& values, int index) -> std::optional<QVector3D> {
  const auto x = finite_float(values.at(index));
  const auto y = finite_float(values.at(index + 1));
  const auto z = finite_float(values.at(index + 2));
  if (!x || !y || !z) {
    return std::nullopt;
  }
  return QVector3D(*x, *y, *z);
}

} // namespace

auto to_json(const CommanderInputFrame& frame) -> QJsonObject {
  QJsonObject object;
  object["commander_input"] = u64_to_json(frame.commander);
  object["buttons"] = u64_to_json(frame.buttons);
  object["view_yaw"] = static_cast<double>(frame.view_yaw);
  object["view_pitch"] = static_cast<double>(frame.view_pitch);
  object["camera_fov"] = static_cast<double>(frame.camera_fov);
  object["sequence"] = u64_to_json(frame.sequence);
  if (frame.held(CommanderInputFrame::HasDodgeDirection)) {
    QJsonArray direction;
    direction.append(static_cast<double>(frame.dodge_direction.x()));
    direction.append(static_cast<double>(frame.dodge_direction.y()));
    direction.append(static_cast<double>(frame.dodge_direction.z()));
    object["dodge"] = direction;
  }
  if (frame.held(CommanderInputFrame::HasAimRay)) {
    object["aim"] = QJsonArray{static_cast<double>(frame.aim_origin.x()),
                               static_cast<double>(frame.aim_origin.y()),
                               static_cast<double>(frame.aim_origin.z()),
                               static_cast<double>(frame.aim_forward.x()),
                               static_cast<double>(frame.aim_forward.y()),
                               static_cast<double>(frame.aim_forward.z())};
  }
  return object;
}

auto commander_input_from_json(const QJsonObject& object)
    -> std::optional<CommanderInputFrame> {
  const auto commander = u64_from_json(object.value(QLatin1String("commander_input")));
  const auto buttons = u64_from_json(object.value(QLatin1String("buttons")));
  const auto sequence = u64_from_json(object.value(QLatin1String("sequence")));
  const auto yaw = finite_float(object.value(QLatin1String("view_yaw")));
  const auto pitch = finite_float(object.value(QLatin1String("view_pitch")));
  const auto fov_value = object.value(QLatin1String("camera_fov"));
  const auto fov =
      fov_value.isUndefined() ? std::optional<float>(68.0F) : finite_float(fov_value);
  constexpr std::uint64_t all_buttons = (CommanderInputFrame::JumpHeld << 1U) - 1U;
  if (!commander || !buttons || *buttons > all_buttons || !sequence || !yaw || !pitch ||
      !fov || *fov <= 0.0F || *fov >= 180.0F) {
    return std::nullopt;
  }
  CommanderInputFrame frame{.commander = *commander,
                            .buttons = static_cast<std::uint32_t>(*buttons),
                            .view_yaw = *yaw,
                            .view_pitch = *pitch,
                            .camera_fov = *fov,
                            .sequence = *sequence};
  if (frame.held(CommanderInputFrame::HasDodgeDirection)) {
    const auto values = object.value(QLatin1String("dodge")).toArray();
    const auto direction = values.size() == 3 ? read_vector(values, 0) : std::nullopt;
    if (!direction) {
      return std::nullopt;
    }
    frame.dodge_direction = *direction;
  }
  if (frame.held(CommanderInputFrame::HasAimRay)) {
    const auto values = object.value(QLatin1String("aim")).toArray();
    if (values.size() != 6) {
      return std::nullopt;
    }
    const auto origin = read_vector(values, 0);
    const auto forward = read_vector(values, 3);
    if (!origin || !forward) {
      return std::nullopt;
    }
    frame.aim_origin = *origin;
    frame.aim_forward = *forward;
  }
  return frame;
}

auto to_json(const CommanderActionRecord& record) -> QJsonObject {
  QJsonObject object;
  for (const auto& entry : k_commander_action_names) {
    if (entry.action == record.action) {
      object["commander_action"] = QLatin1String(entry.name);
      break;
    }
  }
  object["view_yaw"] = static_cast<double>(record.view_yaw);
  object["view_pitch"] = static_cast<double>(record.view_pitch);
  if (names_an_item(record.action)) {
    object["item_key"] = QString::fromStdString(record.item_key);
  }
  return object;
}

auto commander_action_from_json(const QJsonObject& object)
    -> std::optional<CommanderActionRecord> {
  const QString name = object.value(QLatin1String("commander_action")).toString();
  for (const auto& entry : k_commander_action_names) {
    if (name == QLatin1String(entry.name)) {
      const auto yaw = finite_float(object.value(QLatin1String("view_yaw")));
      const auto pitch = finite_float(object.value(QLatin1String("view_pitch")));
      if (!yaw || !pitch) {
        return std::nullopt;
      }
      CommanderActionRecord record{
          .action = entry.action, .view_yaw = *yaw, .view_pitch = *pitch};
      if (names_an_item(entry.action)) {
        const QString key = object.value(QLatin1String("item_key")).toString();
        if ((key.isEmpty() && !item_is_optional(entry.action)) ||
            key.size() > k_max_item_key_length) {
          return std::nullopt;
        }
        record.item_key = key.toStdString();
      }
      return record;
    }
  }
  return std::nullopt;
}

} // namespace Game::Command
