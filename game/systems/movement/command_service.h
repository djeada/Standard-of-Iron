#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "formation/army_formation_types.h"
#include "order_service.h"
#include "systems/formation_combat_geometry.h"

namespace Game::Map {
class TerrainService;
}

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
class MovementComponent;
} // namespace Engine::Core

namespace Game::Formation {
struct ArmyFormationResult;
} // namespace Game::Formation

namespace Game::Systems {

class Pathfinding;
struct Point;

class CommandService {
public:
  using SlotPlacement = Game::Formation::SlotStatus;

  struct GroupSlot {
    Engine::Core::EntityID member{0};
    QVector3D position;
    int stable_slot_id{Game::Formation::k_invalid_slot};
    float facing_angle{0.0F};
    SlotPlacement placement{SlotPlacement::Valid};
  };

  struct GroundMovePlan {
    QVector3D resolved_target;
    std::vector<GroupSlot> member_slots;
    bool preserve_formation_mode = false;
    // Set when the target is a wall walk: companies going up, companies that
    // cannot climb, and climbers left below because the wall is full there.
    std::size_t wall_climbing = 0;
    std::size_t wall_cannot_climb = 0;
    std::size_t wall_full = 0;

    [[nodiscard]] auto
    matches_members(const std::vector<Engine::Core::EntityID>& units) const -> bool;
    [[nodiscard]] auto
    fully_placeable_for(const std::vector<Engine::Core::EntityID>& units) const -> bool;

    [[nodiscard]] auto anyone_can_move() const -> bool;
    [[nodiscard]] auto target_positions() const -> std::vector<QVector3D>;
    [[nodiscard]] auto facing_angles() const -> std::vector<float>;
  };

  // How a company stands where it is sent.
  enum class Standing : std::uint8_t {
    BattleLine, // in the ranks its nation fights in
    AnyOrder,   // close together, everybody at the place nearest to him
    AsTheyStand // the way it stands now
  };

  struct MoveOptions {
    MoveOrderKind kind = MoveOrderKind::PlayerMove;
    bool preserve_formation_mode = false;

    bool follow_formation_slots = false;
    bool prefer_own_routes = false;

    // Where the whole company is sent. The targets are then only what everybody
    // walks towards until it gets there and finds its places.
    std::optional<QVector3D> company_spot;

    // Caps the walking speed for this order (0 = the unit's own speed). An
    // escort keeping pace beside a moving wagon walks at the wagon's speed
    // instead of running ahead and stopping.
    float pace = 0.0F;
  };

  struct MoveIntent {
    Engine::Core::EntityID unit_id{};
    QVector3D target;
    std::optional<float> facing_angle;
    float pace = 0.0F;
  };

  static constexpr int DIRECT_PATH_THRESHOLD = 8;

  static constexpr float WAYPOINT_SKIP_THRESHOLD_SQ = 0.16F;
  static constexpr float k_unit_radius_threshold =
      FormationCombat::k_body_core_radius_floor;

  static void march_into_formation(Engine::Core::World& world,
                                   const std::vector<Engine::Core::EntityID>& units,
                                   const Game::Formation::ArmyFormationResult& result,
                                   MoveOrderKind kind = MoveOrderKind::FormationMove);

  // Where everybody would stand around `target` if they were there now: on its
  // side of a wall, and not where others of their side already stand.
  static auto plan_places(Engine::Core::World& world,
                          const std::vector<Engine::Core::EntityID>& units,
                          const QVector3D& target,
                          Standing standing) -> GroundMovePlan;

  // The same, or up on a wall if the target is one they can climb.
  static auto
  plan_ground_move(Engine::Core::World& world,
                   const std::vector<Engine::Core::EntityID>& units,
                   const QVector3D& target,
                   Standing standing = Standing::BattleLine) -> GroundMovePlan;

  // A walk ends in any order, an advance ready to fight.
  [[nodiscard]] static constexpr auto standing_after(MoveOrderKind kind) -> Standing {
    return kind == MoveOrderKind::PlayerMove ? Standing::AnyOrder
                                             : Standing::BattleLine;
  }

  // Sends the whole company to one spot.
  static void send_company(Engine::Core::World& world,
                           const std::vector<Engine::Core::EntityID>& units,
                           const QVector3D& spot,
                           MoveOrderKind kind);

  // The way for its last order is still being worked out.
  [[nodiscard]] static auto awaits_route(Engine::Core::World& world,
                                         Engine::Core::EntityID unit_id) -> bool;
  static void issue_ground_move(Engine::Core::World& world,
                                const std::vector<Engine::Core::EntityID>& units,
                                const GroundMovePlan& plan);

  struct UnitRadii {
    float core{0.5F};
    float envelope{0.5F};
  };

  static auto get_unit_radii(Engine::Core::World& world,
                             Engine::Core::EntityID entity_id) -> UnitRadii;

  static auto get_unit_radius(Engine::Core::World& world,
                              Engine::Core::EntityID entity_id) -> float;

  // A normal move ends when the troop's footprint covers the post.
  [[nodiscard]] static auto arrival_radius(Engine::Core::World& world,
                                           Engine::Core::EntityID entity_id) -> float;

  static auto structure_work_position(const QVector3D& worker_position,
                                      const QVector3D& structure_position,
                                      const std::string& structure_key,
                                      float unit_radius) -> QVector3D;

  static auto world_prop_work_position(Game::Map::TerrainService& terrain,
                                       const QVector3D& worker_position,
                                       std::uint64_t world_prop_id) -> QVector3D;
  static void move_unit(Engine::Core::World& world,
                        Engine::Core::EntityID unit_id,
                        const QVector3D& target);

  static void move_unit(Engine::Core::World& world,
                        Engine::Core::EntityID unit_id,
                        const QVector3D& target,
                        const MoveOptions& options);

  static void move_units(Engine::Core::World& world,
                         const std::vector<Engine::Core::EntityID>& units,
                         const std::vector<QVector3D>& targets);

  static void move_units(Engine::Core::World& world,
                         const std::vector<Engine::Core::EntityID>& units,
                         const std::vector<QVector3D>& targets,
                         const MoveOptions& options);

  static void move_units(Engine::Core::World& world,
                         const std::vector<MoveIntent>& intents);

  static void move_units(Engine::Core::World& world,
                         const std::vector<MoveIntent>& intents,
                         const MoveOptions& options);

  static void attack_target(Engine::Core::World& world,
                            const std::vector<Engine::Core::EntityID>& units,
                            Engine::Core::EntityID target_id,
                            bool should_chase = true);

private:
  static auto plan_wall_walk(Engine::Core::World& world,
                             const std::vector<Engine::Core::EntityID>& units,
                             const QVector3D& target,
                             GroundMovePlan& plan) -> bool;
};

} // namespace Game::Systems
