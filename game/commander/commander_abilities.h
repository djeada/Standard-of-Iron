#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

namespace Engine::Core {
class World;
class Entity;
class CommanderComponent;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace Game::Commander {

class CommanderTargeting;
struct CommanderHandles;

struct CommanderAbilityRequest {
  bool shield_bash{false};
  bool vanguard_rush{false};
  bool second_wind{false};

  [[nodiscard]] auto any() const -> bool {
    return shield_bash || vanguard_rush || second_wind;
  }
};

struct CommanderAbilityContext {
  Engine::Core::World* world{nullptr};
  Engine::Core::Entity* commander{nullptr};
  Engine::Core::EntityID commander_id{0};
  int local_owner_id{0};
  float view_yaw{0.0F};
  bool dodging{false};
  bool airborne{false};
  const CommanderTargeting* targeting{nullptr};
};

struct CommanderRefusal {
  std::uint32_t sequence{0};
  const char* action{""};
};

class CommanderAbilities {
public:
  void activate(const CommanderAbilityRequest& request,
                const CommanderAbilityContext& context);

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

  void refuse(const char* action, int owner = 0);
  [[nodiscard]] auto last_refusal() const -> const CommanderRefusal& {
    return m_last_refusal;
  }

private:
  friend class CommanderRuntime;

  struct Rush {
    QVector3D travel{};
    float duration{0.0F};
    float elapsed{0.0F};
    Engine::Core::EntityID target_id{0};
    std::uint16_t target_slot{0};
  };
  auto try_shield_bash(const CommanderAbilityContext& context) -> bool;
  auto try_vanguard_rush(const CommanderAbilityContext& context) -> bool;
  auto try_second_wind(const CommanderAbilityContext& context) -> bool;

  CommanderRefusal m_last_refusal;
  Rush m_rush;
};

} // namespace Game::Commander
