#include "app/commander/commander_hud.h"

#include <utility>

#include "app/commander/commander_control_controller.h"
#include "app/commander/commander_equipment_status.h"
#include "app/commander/commander_status_builder.h"

namespace App::Core {

auto CommanderHud::status() const -> QVariantMap {
  const auto frame = m_frame.read();
  return frame ? frame->status : QVariantMap{};
}

auto CommanderHud::battle_marks() const -> QVariantList {
  const auto frame = m_frame.read();
  return frame ? frame->battle_marks : QVariantList{};
}

void CommanderHud::mark_equipment_seen() {
  const auto equipment = status().value(QStringLiteral("equipment")).toMap();
  if (!equipment.isEmpty()) {
    const auto serial = equipment.value(QStringLiteral("newest_serial")).toUInt();
    m_seen_weapon_serial.store(serial, std::memory_order_release);
  }
}

void CommanderHud::reset() {
  m_frame.clear();
  m_seen_weapon_serial.store(0, std::memory_order_release);
}

void CommanderHud::publish_army(Engine::Core::World* world, int owner) {
  auto marks = battle_commander_marks(world, owner);
  if (marks.isEmpty()) {
    m_frame.clear();
    return;
  }
  m_frame.publish({{}, std::move(marks)});
}

void CommanderHud::publish_commander(Engine::Core::World* world,
                                     Engine::Core::EntityID id,
                                     const CommanderControlController& control,
                                     bool rally_placing,
                                     bool panel_open) {
  const auto& refusal = control.last_refusal();
  auto published =
      build_controlled_commander_status({.world = world,
                                         .controlled_commander_id = id,
                                         .dodge_active = control.is_dodge_rolling(),
                                         .locked_target_id = control.locked_target_id(),
                                         .view_yaw = control.view_yaw(),
                                         .rally_placing = rally_placing,
                                         .refusal_sequence = refusal.sequence,
                                         .refusal_action = refusal.action});
  published[QStringLiteral("equipment_bag_open")] = panel_open;
  published[QStringLiteral("equipment")] = build_commander_equipment_status(
      {.world = world,
       .commander_id = id,
       .seen_serial = m_seen_weapon_serial.load(std::memory_order_acquire),
       .panel_open = panel_open});
  m_frame.publish({std::move(published), {}});
}

} // namespace App::Core
