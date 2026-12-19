#pragma once

#include <QVector3D>

#include <optional>

#include "nation_registry.h"

namespace Engine::Core {
class Entity;
}

namespace Game::Systems {

struct DefensiveUnitLayoutDamageContext {
  bool is_missile{false};
  bool is_cavalry_impact{false};
  QVector3D attack_origin;
};

class DefensiveUnitLayoutService {
public:
  [[nodiscard]] static auto
  profile_for(const Engine::Core::Entity& entity) -> const DefensiveUnitLayoutProfile*;

  [[nodiscard]] static auto is_active(const Engine::Core::Entity& entity) -> bool;
  [[nodiscard]] static auto is_formed(const Engine::Core::Entity& entity) -> bool;

  [[nodiscard]] static auto
  damage_multiplier(const Engine::Core::Entity& target,
                    const DefensiveUnitLayoutDamageContext& context) -> float;

  // World height where the raised shield surface intercepts a volley.
  [[nodiscard]] static auto
  shield_surface_y(const Engine::Core::Entity& target) -> std::optional<float>;

  // What a blow struck at the troop's front is scaled by while it holds its
  // defensive layout (1 when it does not): the "front guard" a player reads.
  [[nodiscard]] static auto
  frontal_damage_multiplier(const Engine::Core::Entity& target, bool missile) -> float;

  [[nodiscard]] static auto
  attack_output_multiplier(const Engine::Core::Entity& entity) -> float;

  [[nodiscard]] static auto
  move_speed_multiplier(const Engine::Core::Entity& entity) -> float;

  [[nodiscard]] static auto
  turn_speed_multiplier(const Engine::Core::Entity& entity) -> float;

  [[nodiscard]] static auto blocks_charge(const Engine::Core::Entity& entity) -> bool;
  [[nodiscard]] static auto holds_position(const Engine::Core::Entity& entity) -> bool;
};

} // namespace Game::Systems
