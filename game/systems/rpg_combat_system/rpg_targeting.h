#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <vector>

#include "../../core/component_combat.h"
#include "../../core/entity.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::RpgCombat {

// A formation centre can be well behind the nearest soldier in its line.
inline constexpr float k_formation_reach = 14.0F;

struct SoldierTarget {
  Engine::Core::Entity* entity{nullptr};
  Engine::Core::EntityID entity_id{0};
  std::uint16_t soldier_slot{
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot};
  QVector3D position{0.0F, 0.0F, 0.0F};
  float yaw_degrees{0.0F};
  // How large the body is drawn, against the 1.8 m figure every pose and
  // weapon is authored for. A weapon and the body it meets are measured at
  // this size, so a blow lands where the picture shows it landing.
  float scale{1.0F};
  // The part of the body a weapon can find.
  float body_radius{0.5F};

  [[nodiscard]] auto has_soldier_slot() const noexcept -> bool {
    return soldier_slot != Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot;
  }
};

[[nodiscard]] auto
live_soldier_targets(Engine::Core::Entity& entity) -> std::vector<SoldierTarget>;

// Both tactical choices and area attacks count exposed individual soldiers.
[[nodiscard]] auto nearby_melee_foes(Engine::Core::World& world,
                                     const Engine::Core::Entity& attacker,
                                     const QVector3D& origin,
                                     float radius) -> std::vector<SoldierTarget>;

[[nodiscard]] auto
resolve_soldier_target(Engine::Core::Entity& entity,
                       std::uint16_t soldier_slot) -> std::optional<SoldierTarget>;

[[nodiscard]] auto resolve_damage_carrier(Engine::Core::Entity& entity,
                                          Engine::Core::EntityID opponent_id)
    -> std::optional<SoldierTarget>;

inline constexpr float k_telegraph_range = 12.0F;

struct IncomingStrike {
  SoldierTarget source;
  bool unblockable{false};
};

// Shared by the weapon glint and the HUD. A formation fighting someone
// else beside the player must not signal a strike at the player.
[[nodiscard]] auto
incoming_strike(Engine::Core::Entity& attacker,
                Engine::Core::EntityID defender) -> std::optional<IncomingStrike>;

// Heights and widths on the authored 1.8 m figure. A drawn body is this,
// times its scale.
inline constexpr float k_hurt_body_min_height = 0.30F;
inline constexpr float k_hurt_body_max_height = 1.70F;
inline constexpr float k_hurt_body_chest_height = 1.05F;
// A man's own width: his shoulders and the arms beside them. Ranks stand a
// wider circle apart than that, and a point through the gap has missed.
inline constexpr float k_hurt_body_radius = 0.30F;

[[nodiscard]] auto hurt_body_contact_point(const SoldierTarget& target,
                                           const QVector3D& from) noexcept -> QVector3D;

[[nodiscard]] auto horizontal_distance(const QVector3D& lhs,
                                       const QVector3D& rhs) noexcept -> float;

[[nodiscard]] auto target_in_melee_envelope(const Engine::Core::Entity& attacker,
                                            const SoldierTarget& target,
                                            float weapon_reach) -> bool;

} // namespace Game::Systems::RpgCombat
