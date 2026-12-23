#pragma once

#include <cstdint>

namespace Engine::Core {
class Entity;
class PlayerOrderIntentComponent;
class World;
} // namespace Engine::Core

namespace Game::Systems {

enum class MoveOrderKind : std::uint8_t {
  PlayerMove,
  FormationMove,
  AttackMove,
  AttackChase,
  GuardReturn,
  RecoveryMove,
  ScriptedMove,
  PlannerMove
};

class OrderService {
public:
  static void reset_movement(Engine::Core::Entity* entity);
  static void clear_civilian_delivery(Engine::Core::Entity* entity);

  static void clear_builder_task(Engine::Core::World& world,
                                 Engine::Core::Entity* entity);
  static void clear_builder_gather_order(Engine::Core::Entity* entity);

  static void release_settlement_resident(Engine::Core::Entity* entity);
  static void clear_patrol(Engine::Core::Entity* entity);
  static void clear_attack_target(Engine::Core::Entity* entity);
  static void clear_player_order_intent(Engine::Core::Entity* entity);
  // The troop is free to fight. Where it was sent stays open until it gets there.
  static void pause_for_fight(Engine::Core::Entity* entity);
  // A troop held in a melee is told to move. It will once the fight lets it go.
  static void wait_out_fight(Engine::Core::Entity* entity, MoveOrderKind kind);
  // The walk is over, and the order with it, unless it led to an enemy on the way.
  static void finish_walk(Engine::Core::Entity* entity);
  static void exit_hold_mode(Engine::Core::Entity* entity);
  static void set_guard_mode_active(Engine::Core::Entity* entity, bool active);
  static void set_formation_mode_active(Engine::Core::Entity* entity, bool active);
  static void prepare_for_move(Engine::Core::Entity* entity,
                               MoveOrderKind kind,
                               bool preserve_formation_mode);
  static void prepare_for_attack(Engine::Core::Entity* entity);
  static void apply_stop(Engine::Core::Entity* entity);
  [[nodiscard]] static auto move_ends_builder_job(MoveOrderKind kind) -> bool;
};

[[nodiscard]] auto move_order_kind_name(MoveOrderKind kind) -> const char*;

// The move that carries on with what the player told a troop.
[[nodiscard]] auto
move_kind_of(const Engine::Core::PlayerOrderIntentComponent& order) -> MoveOrderKind;

} // namespace Game::Systems
