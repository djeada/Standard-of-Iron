#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <cstdint>

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace App::Core {

struct CommanderStatusInput {
  const Engine::Core::World* world = nullptr;
  Engine::Core::EntityID controlled_commander_id = 0;
  bool dodge_active = false;
  Engine::Core::EntityID locked_target_id = 0;
  float view_yaw = 0.0F;
  bool rally_placing = false;
  std::uint32_t refusal_sequence = 0;
  const char* refusal_action = "";
};

[[nodiscard]] auto battle_commander_marks(Engine::Core::World* world,
                                          int local_owner) -> QVariantList;

auto build_controlled_commander_status(const CommanderStatusInput& input)
    -> QVariantMap;

} // namespace App::Core
