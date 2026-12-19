#include "rpg_damage_resolver.h"

#include <algorithm>
#include <cmath>

#include "../../core/component_commander.h"
#include "../../core/world.h"
#include "../combat_system/damage_application.h"
#include "body_wounds.h"

namespace Game::Systems::RpgCombat {

RpgDamageResult resolve_rpg_damage(Engine::Core::World* world,
                                   Engine::Core::Entity* target,
                                   int raw_damage,
                                   Engine::Core::EntityID attacker_id,
                                   Engine::Core::BodyRegion struck,
                                   std::optional<QVector3D> contact_point,
                                   float impact_speed,
                                   Combat::HitManner manner) {
  RpgDamageResult result;
  if (target == nullptr || raw_damage <= 0) {
    return result;
  }

  auto* rpg = target->get_component<Engine::Core::RpgHealthComponent>();
  auto const* unit = target->get_component<Engine::Core::UnitComponent>();
  if (rpg == nullptr || !rpg->active || unit == nullptr || unit->health <= 0) {
    return result;
  }

  if (unit->health >= unit->max_health) {
    rpg->region_damage = {};
  }

  float const scaled = static_cast<float>(raw_damage) *
                       std::clamp(rpg->incoming_damage_scale, 0.05F, 1.0F);
  int effective = std::max(1,
                           static_cast<int>(std::lround(scaled)) -
                               static_cast<int>(std::lround(rpg->armor)));

  // Keep the shared RTS health bar across handoffs. A field commander can
  // weather several exchanges, but cannot absorb a formation's entire HP pool
  // worth of individual weapon contacts.
  constexpr float k_direct_combat_health = 600.0F;
  // A rival already deals hero-scale damage and can link it into a dive.
  // Leave enough health to read the route and answer a second exchange.
  constexpr float k_duel_health = 1800.0F;
  auto const* commander =
      world != nullptr
          ? world->try_get<Engine::Core::CommanderComponent>(target->get_id())
          : nullptr;
  if (commander != nullptr && commander->fpv_controlled) {
    bool const duel = world->has<Engine::Core::CommanderComponent>(attacker_id);
    float const pool = duel ? k_duel_health : k_direct_combat_health;
    effective = static_cast<int>(
        std::lround(effective * std::max(1.0F, unit->max_health / pool)));
  }

  // Where the blow lands decides how much of it gets through, and the body
  // remembers which part took it.
  effective = std::max(1,
                       static_cast<int>(std::lround(static_cast<float>(effective) *
                                                    region_damage_scale(struck))));

  auto const application = Game::Systems::Combat::apply_unit_damage(world,
                                                                    target,
                                                                    effective,
                                                                    attacker_id,
                                                                    contact_point,
                                                                    std::nullopt,
                                                                    impact_speed,
                                                                    manner);
  result.effective_damage = application.applied_damage;
  result.killed = application.killed;
  rpg->region_damage[static_cast<std::size_t>(struck)] +=
      static_cast<float>(application.applied_damage);
  return result;
}

} // namespace Game::Systems::RpgCombat
