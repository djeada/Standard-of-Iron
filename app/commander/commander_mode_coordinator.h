#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

#include "game/render_bridge/selection_controller.h"

class CommanderControlController;

namespace Engine::Core {
class Entity;
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Systems {
class SelectionController;
} // namespace Game::Systems

namespace Render::GL {
class Camera;
}

namespace App::Core {

enum class CommanderModeState : std::uint8_t {
  Inactive,
  Entering,
  Active,
  Exiting
};

[[nodiscard]] auto to_string(CommanderModeState state) -> const char*;

struct CommanderSelectionContext {
  Engine::Core::World* world = nullptr;
  Game::Systems::SelectionController* selection_controller = nullptr;
  Engine::Core::EntityID controlled_commander_id = 0;
  int local_owner_id = 0;
  std::vector<Engine::Core::EntityID> const* saved_rts_selection_ids = nullptr;
};

struct CommanderModeContext {
  Engine::Core::World* world = nullptr;
  Engine::Core::Entity* commander = nullptr;
  Render::GL::Camera* commander_camera = nullptr;
  CommanderControlController* commander_control = nullptr;
  Engine::Core::EntityID controlled_commander_id = 0;
  int local_owner_id = 0;
  bool is_spectator_mode = false;
};

struct CommanderModeEffects {
  bool entered = false;
  Engine::Core::EntityID controlled_commander_id = 0;
  std::optional<float> commander_view_yaw;
};

struct CommanderUpdateContext {
  Engine::Core::World* world = nullptr;
  Render::GL::Camera* commander_camera = nullptr;
  CommanderControlController* commander_control = nullptr;
  Engine::Core::EntityID controlled_commander_id = 0;
  int local_owner_id = 0;
  float dt = 0.0F;
};

struct CommanderUpdateEffects {
  bool should_exit_commander_mode = false;
};

struct CommanderDirectControlContext {
  Engine::Core::World* world = nullptr;
  Engine::Core::EntityID controlled_commander_id = 0;
  bool commander_mode_active = false;
  bool placing_commander_rally = false;
};

struct CommanderDirectControlEffects {
  bool reset_commander_input = false;
};

class CommanderModeCoordinator {
public:
  [[nodiscard]] auto state() const -> CommanderModeState {
    return m_state.load(std::memory_order_acquire);
  }
  [[nodiscard]] auto is_active() const -> bool {
    return state() == CommanderModeState::Active;
  }
  [[nodiscard]] auto is_transitioning() const -> bool {
    const auto current = state();
    return current == CommanderModeState::Entering ||
           current == CommanderModeState::Exiting;
  }

  [[nodiscard]] auto begin_enter() -> bool;
  [[nodiscard]] auto begin_exit() -> bool;
  void complete_transition();
  void abort_transition();
  void force_inactive();

  [[nodiscard]] auto store_rts_selection(const CommanderSelectionContext& context) const
      -> std::vector<Engine::Core::EntityID>;
  void select_controlled_commander(const CommanderSelectionContext& context) const;
  [[nodiscard]] auto
  restore_rts_selection(const CommanderSelectionContext& context) const -> bool;

  [[nodiscard]] auto enter_commander_control_mode(
      const CommanderModeContext& context) const -> CommanderModeEffects;
  [[nodiscard]] auto exit_commander_control_mode(
      const CommanderModeContext& context) const -> CommanderModeEffects;
  void clear_controlled_commander_state(const CommanderModeContext& context) const;

  [[nodiscard]] auto update_commander_control_mode(
      const CommanderUpdateContext& context) const -> CommanderUpdateEffects;
  [[nodiscard]] auto restore_controlled_commander_direct_control_if_ready(
      const CommanderDirectControlContext& context) const
      -> CommanderDirectControlEffects;

private:
  std::atomic<CommanderModeState> m_state{CommanderModeState::Inactive};

  void clear_controlled_commander_state_impl(
      Engine::Core::World* world, Engine::Core::EntityID controlled_commander_id) const;
};

} // namespace App::Core
