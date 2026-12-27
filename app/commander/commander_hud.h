#pragma once

#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <cstdint>

#include "app/core/published.h"
#include "game/core/entity_id.h"

class CommanderControlController;

namespace Engine::Core {
class World;
}

namespace App::Core {

// QML only reads the last completed frame. The inventory badge is acknowledged
// against that same frame, even when the next frame is already being built.
class CommanderHud {
public:
  void publish_army(Engine::Core::World* world, int owner);
  void publish_commander(Engine::Core::World* world,
                         Engine::Core::EntityID id,
                         const CommanderControlController& control,
                         bool rally_placing,
                         bool panel_open);
  void mark_equipment_seen();
  void reset();

  [[nodiscard]] auto status() const -> QVariantMap;
  [[nodiscard]] auto battle_marks() const -> QVariantList;

private:
  struct Frame {
    QVariantMap status;
    QVariantList battle_marks;
  };

  Published<Frame> m_frame;
  std::atomic<std::uint32_t> m_seen_weapon_serial{0};
};

} // namespace App::Core
