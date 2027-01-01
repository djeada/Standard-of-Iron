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
  using Contact = Engine::Core::RpgContactOutcome;
  Contact contact{Contact::Damage};
  bool poise_broken{false};
  bool killed{false};
  bool critical{false};

  [[nodiscard]] auto blocked() const noexcept -> bool {
    return contact == Contact::Block || contact == Contact::PerfectGuard;
  }
  [[nodiscard]] auto perfect_guarded() const noexcept -> bool {
    return contact == Contact::PerfectGuard;
  }
  [[nodiscard]] auto guard_broken() const noexcept -> bool {
    return contact == Contact::GuardBreak;
  }
  [[nodiscard]] auto dodged() const noexcept -> bool {
    return contact == Contact::Dodge;
  }
  [[nodiscard]] auto killed_body() const noexcept -> bool {
    return killed || queued_soldier_casualties > 0;
  }

  // An ordinary attack that dealt no damage made no reportable contact.
  [[nodiscard]] auto outcome() const noexcept -> std::optional<Contact> {
    if (contact == Contact::Damage && effective_damage <= 0) {
      return std::nullopt;
    }
    return contact;
  }
};

struct CommanderDamageProfile {
  float posture_damage{0.0F};
  float guard_pressure{0.0F};
  // How the blow was swung, when it was swung at all.
  std::optional<Engine::Core::AttackDirection> swing{};
  // Which way the weapon was going as it landed.
  QVector3D travel{0.0F, 0.0F, 0.0F};

  bool unblockable{false};
  std::optional<QVector3D> projectile_origin{};
  bool direct_attack{false};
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
