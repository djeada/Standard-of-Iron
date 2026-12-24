#pragma once

#include <QVector3D>

#include <optional>

#include "../core/entity.h"
#include "../core/system.h"

namespace Game::Systems {

// Where a siege tower has to drive to lay its bridge on a wall near this one.
[[nodiscard]] auto
siege_tower_dock_approach(const Engine::Core::World& world,
                          Engine::Core::EntityID tower,
                          Engine::Core::EntityID wall_id) -> std::optional<QVector3D>;

// Siege towers draw up to a hostile wall, lay their bridge on it and call up the troops
// that came with them.
class SiegeTowerSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;
};

} // namespace Game::Systems
