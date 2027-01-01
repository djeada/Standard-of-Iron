#include "rpg_damage_resolver.h"

#include <algorithm>
#include <cmath>

#include "../../core/component_commander.h"
#include "../../core/duellist.h"
#include "../../core/world.h"
#include "../combat_system/damage_application.h"
#include "body_wounds.h"

namespace Game::Systems::RpgCombat {

namespace {

// How much more a blow weighs on a commander than on a company. Both share the health
// bar of the army view. A field commander can weather several exchanges, but cannot
// absorb a formation's entire HP pool worth of individual weapon contacts.
[[nodiscard]] auto weight_on_a_commander(const Engine::Core::World& world,
                                         Engine::Core::EntityID struck,
                                         int max_health,
                                         Engine::Core::EntityID attacker_id) -> float {
  constexpr float k_direct_combat_health = 600.0F;
  // A rival already deals hero-scale damage and can link it into a dive.
  // Leave enough health to read the route and answer a second exchange.
  constexpr float k_duel_health = 1800.0F;
  // In the arena two men have nobody but each other to wear them down, and the crowd
  // wants to see a fight. How long a champion lasts is for his own health to say.
  constexpr float k_arena_health = 2000.0F;
  constexpr float k_weight_on_a_champion = 1.8F;
  if (world.has<Engine::Core::DuellistComponent>(struck)) {
    return k_weight_on_a_champion;
  }
  auto const* commander = world.try_get<Engine::Core::CommanderComponent>(struck);
  if (commander == nullptr || !commander->fpv_controlled) {
    return 1.0F;
  }
  float const lasts = world.has<Engine::Core::DuellistComponent>(attacker_id)
                          ? k_arena_health
                      : world.has<Engine::Core::CommanderComponent>(attacker_id)
                          ? k_duel_health
                          : k_direct_combat_health;
  return std::max(1.0F, static_cast<float>(max_health) / lasts);
}

} // namespace

RpgDamageResult resolve_rpg_damage(Engine::Core::World* world,
                                   Engine::Core::Entity* target,
                                   int raw_damage,
                                   Engine::Core::EntityID attacker_id,
                                   Engine::Core::BodyRegion struck,
                                   const Combat::HitManner& manner) {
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

  if (world != nullptr) {
    effective = static_cast<int>(
        std::lround(static_cast<float>(effective) *
                    weight_on_a_commander(
                        *world, target->get_id(), unit->max_health, attacker_id)));
  }

  // Where the blow lands decides how much of it gets through, and the body
  // remembers which part took it.
  effective = std::max(1,
                       static_cast<int>(std::lround(static_cast<float>(effective) *
                                                    region_damage_scale(struck))));

  auto const application = Game::Systems::Combat::apply_unit_damage(
      world, target, effective, attacker_id, manner);
  result.effective_damage = application.applied_damage;
  result.killed = application.killed;
  rpg->region_damage[static_cast<std::size_t>(struck)] +=
      static_cast<float>(application.applied_damage);
  return result;
}

} // namespace Game::Systems::RpgCombat
