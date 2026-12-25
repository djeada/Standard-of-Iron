#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

#include "game/commander/commander_input_snapshot.h"

namespace Engine::Core {
class World;
class Entity;
class CommanderComponent;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Commander {

class CommanderTargeting;
struct CommanderHandles;

struct CommanderAbilityContext {
  Engine::Core::World& world;
  const CommanderHandles& body;
  const CommanderTargeting& targeting;
  Engine::Core::EntityID commander_id{0};
  int owner{0};
  float view_yaw{0.0F};
  // How long until his body is free for something else.
  float busy_seconds{0.0F};
};

struct CommanderAbilityOutcome {
  // Asked for a moment too early: he does it as soon as he can.
  CommanderAbilityRequest waiting;
  // How it pushes the lens.
  QVector3D camera_push;
};

struct CommanderRefusal {
  std::uint32_t sequence{0};
  const char* action{""};
};

class CommanderAbilities {
public:
  [[nodiscard]] auto
  activate(const CommanderAbilityRequest& request,
           const CommanderAbilityContext& context) -> CommanderAbilityOutcome;

  void reset() { m_rush = {}; }
  [[nodiscard]] auto rushing() const -> bool { return m_rush.duration > 0.0F; }
  [[nodiscard]] auto rush_remaining() const -> float {
    return m_rush.duration - m_rush.elapsed;
  }
  [[nodiscard]] auto rush_step(Engine::Core::World& world,
                               const CommanderHandles& body,
                               float dt) -> std::optional<QVector3D>;
  void
  resolve_rush(Engine::Core::World& world, const CommanderHandles& body, bool blocked);
  // On horseback it is the horse that rushes. Whether it still does.
  [[nodiscard]] auto horse_rushes(float dt) -> bool;

  void refuse(const char* action, int owner = 0);
  [[nodiscard]] auto last_refusal() const -> const CommanderRefusal& {
    return m_last_refusal;
  }

private:
  friend class CommanderRuntime;

  // Whether he did it, and how that pushes the lens.
  using Deed = std::optional<QVector3D>;

  struct Rush {
    QVector3D travel{};
    float duration{0.0F};
    float elapsed{0.0F};
    Engine::Core::EntityID target_id{0};
    std::uint16_t target_slot{0};
  };
  auto shield_bash(const CommanderAbilityContext& context) -> Deed;
  auto vanguard_rush(const CommanderAbilityContext& context) -> Deed;
  auto second_wind(const CommanderAbilityContext& context) -> Deed;

  CommanderRefusal m_last_refusal;
  Rush m_rush;
};

} // namespace Game::Commander
