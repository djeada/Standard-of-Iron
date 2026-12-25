#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <vector>

#include "command_service.h"
#include "core/component_combat.h"
#include "core/system.h"
#include "core/world.h"
#include "movement_system_duel_footwork.h"

class QJsonObject;

namespace Engine::Core {
class Entity;
}

namespace Game::Systems {

class Pathfinding;

class MovementSystem : public Engine::Core::System {
public:
  using MoveOptions = CommandService::MoveOptions;
  using MoveIntent = CommandService::MoveIntent;

  void update(Engine::Core::World* world, float delta_time) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;

  [[nodiscard]] auto capture_checkpoint() const -> QJsonObject;
  [[nodiscard]] auto restore_checkpoint(const QJsonObject& state) -> bool;

  class Assignment;
  class GroupIssue;
  class Motor;
  class Gates;

private:
  friend class CommandService;
  friend class RouteFollowSystem;

  // A search for a road that is not straight takes a while: so many at once, the rest
  // in the ticks after.
  static constexpr std::size_t k_searches_per_tick = 8U;

  static void follow_formation_slot(Engine::Core::World& world,
                                    const MoveIntent& intent,
                                    const MoveOptions& options);

  static void issue_move(Engine::Core::World& world,
                         Engine::Core::EntityID unit_id,
                         const QVector3D& target);
  static void issue_move(Engine::Core::World& world,
                         Engine::Core::EntityID unit_id,
                         const QVector3D& target,
                         const MoveOptions& options);
  static void issue_move_units(Engine::Core::World& world,
                               const std::vector<Engine::Core::EntityID>& units,
                               const std::vector<QVector3D>& targets);
  static void issue_move_units(Engine::Core::World& world,
                               const std::vector<Engine::Core::EntityID>& units,
                               const std::vector<QVector3D>& targets,
                               const MoveOptions& options);
  static void issue_move_units(Engine::Core::World& world,
                               const std::vector<MoveIntent>& intents);
  static void issue_move_units(Engine::Core::World& world,
                               const std::vector<MoveIntent>& intents,
                               const MoveOptions& options);

  void
  move_unit(Engine::Core::Entity* entity, Engine::Core::World* world, float delta_time);

  void prepare_routes(Engine::Core::World& world);

  // Something opened up: whoever's road falls short may get further now.
  void look_again_after_a_release(Engine::Core::World& world,
                                  const Pathfinding& pathfinder);
  void look_for_a_road_later(Engine::Core::EntityID entity_id);
  void search_for_roads(Engine::Core::World& world);

  // Every world is looked over once before anything in it has opened up.
  std::uint64_t m_obstruction_revision{std::numeric_limits<std::uint64_t>::max()};
  DuelFootwork m_duel_footwork;
  // They look for a road one after the other, if their orders still need one by then.
  std::deque<Engine::Core::EntityID> m_waiting_for_a_road;
};

} // namespace Game::Systems
