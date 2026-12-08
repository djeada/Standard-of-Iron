#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

#include "../../core/component_combat.h"
#include "../../core/entity.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::RpgCombat {

inline constexpr float k_riposte_window_seconds = 1.0F;

struct CommanderDamageResult {
  int effective_damage{0};
  int queued_soldier_casualties{0};
  bool blocked{false};
  bool perfect_guarded{false};
  bool dodged{false};
  bool guard_broken{false};
  bool killed{false};

  // The one way the contact ended, or nothing when it never touched. The blow
  // record, the sparks and the sound all name it from here.
  [[nodiscard]] auto
  outcome() const noexcept -> std::optional<Engine::Core::RpgContactOutcome> {
    using Engine::Core::RpgContactOutcome;
    if (dodged) {
      return RpgContactOutcome::Dodge;
    }
    if (perfect_guarded) {
      return RpgContactOutcome::PerfectGuard;
    }
    if (guard_broken) {
      return RpgContactOutcome::GuardBreak;
    }
    if (blocked) {
      return RpgContactOutcome::Block;
    }
    return effective_damage > 0 ? std::optional(RpgContactOutcome::Damage)
                                : std::nullopt;
  }
};

struct CommanderDamageProfile {
  float posture_damage{0.0F};
  float guard_pressure{0.0F};
  // How the blow was swung, when it was swung at all.
  std::optional<Engine::Core::AttackDirection> swing{};

  bool unblockable{false};
};

CommanderDamageResult deal_commander_attack_damage(
    Engine::Core::World* world,
    Engine::Core::Entity* target,
    int raw_damage,
    Engine::Core::EntityID commander_id,
    CommanderDamageProfile profile = {},
    std::optional<std::uint16_t> target_soldier_slot = std::nullopt,
    std::optional<QVector3D> contact_point = std::nullopt,
    float impact_speed = 0.0F);

CommanderDamageResult
deal_damage_to_rpg_commander(Engine::Core::World* world,
                             Engine::Core::Entity* commander,
                             int raw_damage,
                             Engine::Core::EntityID attacker_id,
                             CommanderDamageProfile profile = {},
                             std::optional<QVector3D> contact_point = std::nullopt,
                             float impact_speed = 0.0F);

} // namespace Game::Systems::RpgCombat
