#pragma once

#include <QPointF>
#include <QString>
#include <QVector3D>

#include <vector>

#include "app/orders/order_feedback.h"
#include "game/core/entity.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/movement/order_service.h"

namespace Engine::Core {
class World;
}
namespace Game::Systems {
class PickingService;
}
namespace Render::GL {
class Camera;
}

namespace App::Utils {

auto snap_to_walkable_ground(const QVector3D& world_position) -> QVector3D;

// The hover cursor and the button press must allow the same small correction.
[[nodiscard]] auto ground_click_allowed(const QVector3D& clicked) -> bool;
[[nodiscard]] auto blocked_ground_reason(const QVector3D& at) -> App::Core::OrderRefusal;

[[nodiscard]] auto preview_ground_move(
    Engine::Core::World& world,
    const std::vector<Engine::Core::EntityID>& selected,
    const QVector3D& destination,
    int owner_id) -> std::vector<Game::Systems::CommandService::GroupSlot>;

auto issue_civilian_delivery_command(
    Engine::Core::World* world,
    const std::vector<Engine::Core::EntityID>& selected,
    Game::Systems::PickingService* picking_service,
    Render::GL::Camera* camera,
    qreal sx,
    qreal sy,
    int viewport_width,
    int viewport_height,
    int local_owner_id) -> App::Core::OrderOutcome;

auto issue_builder_repair_command(Engine::Core::World* world,
                                  const std::vector<Engine::Core::EntityID>& selected,
                                  Game::Systems::PickingService* picking_service,
                                  Render::GL::Camera* camera,
                                  qreal sx,
                                  qreal sy,
                                  int viewport_width,
                                  int viewport_height,
                                  int local_owner_id) -> App::Core::OrderOutcome;

auto issue_builder_dismantle_command(
    Engine::Core::World* world,
    const std::vector<Engine::Core::EntityID>& selected,
    Game::Systems::PickingService* picking_service,
    Render::GL::Camera* camera,
    qreal sx,
    qreal sy,
    int viewport_width,
    int viewport_height,
    int local_owner_id) -> App::Core::OrderOutcome;

// What hovering a selection over a wall should say: a refusal when it cannot
// go up there at all, or a hint naming who climbs and who waits below.
struct WallWalkHover {
  QString refusal;
  QString hint;
};

[[nodiscard]] auto wall_walk_hover(Engine::Core::World& world,
                                   const std::vector<Engine::Core::EntityID>& units,
                                   int owner_id,
                                   const QVector3D& ground) -> WallWalkHover;

// What hovering a selection over forest ground should say about who may not
// follow it into the trees; empty off the woods or when everyone may go.
[[nodiscard]] auto forest_entry_hint(const Engine::Core::World& world,
                                     const std::vector<Engine::Core::EntityID>& units,
                                     const QVector3D& ground) -> QString;

auto submit_ground_move(
    Engine::Core::World& world,
    const std::vector<Engine::Core::EntityID>& units,
    const QVector3D& destination,
    int owner_id,
    Game::Systems::MoveOrderKind kind = Game::Systems::MoveOrderKind::PlayerMove,
    bool queue = false) -> App::Core::OrderOutcome;

[[nodiscard]] auto
pick_enemy_unit_at_screen(Engine::Core::World* world,
                          Render::GL::Camera* camera,
                          qreal sx,
                          qreal sy,
                          int viewport_width,
                          int viewport_height,
                          int local_owner_id) -> Engine::Core::EntityID;

[[nodiscard]] auto
only_engines_selected(Engine::Core::World* world,
                      const std::vector<Engine::Core::EntityID>& selected) -> bool;

[[nodiscard]] auto
pick_enemy_structure_for_engines(Engine::Core::World* world,
                                 const std::vector<Engine::Core::EntityID>& selected,
                                 Render::GL::Camera* camera,
                                 qreal sx,
                                 qreal sy,
                                 int viewport_width,
                                 int viewport_height,
                                 int local_owner_id) -> Engine::Core::EntityID;

auto issue_attack_command(Engine::Core::World* world,
                          const std::vector<Engine::Core::EntityID>& selected,
                          Engine::Core::EntityID target_id,
                          int local_owner_id) -> App::Core::OrderOutcome;

auto issue_move_or_attack_command(Engine::Core::World* world,
                                  const std::vector<Engine::Core::EntityID>& selected,
                                  Game::Systems::PickingService* picking_service,
                                  Render::GL::Camera* camera,
                                  qreal sx,
                                  qreal sy,
                                  int viewport_width,
                                  int viewport_height,
                                  int local_owner_id,
                                  bool queue = false) -> App::Core::OrderOutcome;

} // namespace App::Utils
