#include "defensive_unit_layout_service.h"

#include <cmath>
#include <numbers>

#include "../core/component_gameplay.h"
#include "../core/entity.h"
#include "../formation/unit_layout.h"
#include "../units/spawn_type.h"
#include "../util/planar_math.h"

namespace Game::Systems {

namespace {

auto active_profile(const Engine::Core::Entity& entity,
                    bool require_formed) -> const DefensiveUnitLayoutProfile* {
  const auto* layout = entity.get_component<Engine::Core::UnitLayoutStateComponent>();
  if (layout == nullptr ||
      layout->state !=
          static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Defensive) ||
      (require_formed && !layout->is_formed())) {
    return nullptr;
  }
  return DefensiveUnitLayoutService::profile_for(entity);
}

auto frontal_multiplier(const DefensiveUnitLayoutProfile& profile,
                        bool missile) -> float {
  return missile ? profile.frontal_missile_multiplier
                 : profile.frontal_melee_multiplier;
}

} // namespace

auto DefensiveUnitLayoutService::profile_for(const Engine::Core::Entity& entity)
    -> const DefensiveUnitLayoutProfile* {
  const auto* unit = entity.get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {
    return nullptr;
  }
  const auto* nation = NationRegistry::instance().get_nation(unit->nation_id);
  if (nation == nullptr || !nation->defensive_unit_layout) {
    return nullptr;
  }
  const auto& profile = *nation->defensive_unit_layout;
  auto const troop = Game::Units::spawn_typeToTroopType(unit->spawn_type);
  return troop && profile.is_eligible_troop(*troop) ? &profile : nullptr;
}

auto DefensiveUnitLayoutService::is_active(const Engine::Core::Entity& entity) -> bool {
  return active_profile(entity, false) != nullptr;
}

auto DefensiveUnitLayoutService::is_formed(const Engine::Core::Entity& entity) -> bool {
  return active_profile(entity, true) != nullptr;
}

auto DefensiveUnitLayoutService::damage_multiplier(
    const Engine::Core::Entity& target,
    const DefensiveUnitLayoutDamageContext& context) -> float {
  const auto* profile = active_profile(target, true);
  const auto* transform = target.get_component<Engine::Core::TransformComponent>();
  if (profile == nullptr || transform == nullptr) {
    return 1.0F;
  }

  float const dx = context.attack_origin.x() - transform->position.x;
  float const dz = context.attack_origin.z() - transform->position.z;
  if ((dx * dx) + (dz * dz) <= 1.0e-6F) {
    return context.is_missile ? profile->roof_missile_multiplier.value_or(1.0F) : 1.0F;
  }
  float const incoming = std::atan2(dx, dz) * 180.0F / std::numbers::pi_v<float>;
  float const delta = std::abs(signed_yaw_delta(transform->rotation.y, incoming));
  float const half_arc = profile->frontal_arc_degrees * 0.5F;
  float const exposed =
      delta >= 180.0F - half_arc ? profile->rear_multiplier : profile->flank_multiplier;
  if (context.is_missile && delta > half_arc) {
    return profile->roof_missile_multiplier.value_or(exposed);
  }
  float const base =
      delta <= half_arc ? frontal_multiplier(*profile, context.is_missile) : exposed;
  return context.is_cavalry_impact ? base * profile->cavalry_impact_multiplier : base;
}

auto DefensiveUnitLayoutService::shield_surface_y(const Engine::Core::Entity& target)
    -> std::optional<float> {
  const auto* profile = active_profile(target, true);
  const auto* transform = target.get_component<Engine::Core::TransformComponent>();
  if (profile == nullptr || transform == nullptr) {
    return std::nullopt;
  }
  float const height = profile->roof_missile_multiplier ? 1.82F : 1.16F;
  return transform->position.y + height * transform->scale.y;
}

auto DefensiveUnitLayoutService::frontal_damage_multiplier(
    const Engine::Core::Entity& target, bool missile) -> float {
  const auto* profile = active_profile(target, true);
  return profile != nullptr ? frontal_multiplier(*profile, missile) : 1.0F;
}

auto DefensiveUnitLayoutService::attack_output_multiplier(
    const Engine::Core::Entity& entity) -> float {
  const auto* profile = active_profile(entity, true);
  return profile != nullptr ? profile->attack_output_multiplier : 1.0F;
}

auto DefensiveUnitLayoutService::move_speed_multiplier(
    const Engine::Core::Entity& entity) -> float {
  const auto* profile = active_profile(entity, true);
  return profile != nullptr ? profile->move_speed_multiplier : 1.0F;
}

auto DefensiveUnitLayoutService::turn_speed_multiplier(
    const Engine::Core::Entity& entity) -> float {
  const auto* profile = active_profile(entity, false);
  return profile != nullptr ? profile->turn_speed_multiplier : 1.0F;
}

auto DefensiveUnitLayoutService::blocks_charge(const Engine::Core::Entity& entity)
    -> bool {
  const auto* profile = active_profile(entity, false);
  return profile != nullptr && !profile->allows_charge;
}

auto DefensiveUnitLayoutService::holds_position(const Engine::Core::Entity& entity)
    -> bool {
  return is_active(entity);
}

} // namespace Game::Systems
