#include "damage_processor.h"

#include <algorithm>
#include <limits>

#include "../../core/component_core.h"
#include "../../core/world.h"
#include "../../units/spawn_type.h"
#include "../combat_rules.h"
#include "../rpg_combat_system/rpg_commander_damage.h"
#include "combat_hit_resolver.h"
#include "combat_utils.h"
#include "damage_application.h"

namespace Game::Systems::Combat {

auto melee_damage_against(const Engine::Core::Entity& target, int damage) -> int {
  constexpr int k_healer_melee_vulnerability = 4;
  const auto* unit = target.get_component<Engine::Core::UnitComponent>();
  if (unit != nullptr && unit->spawn_type == Game::Units::SpawnType::Healer &&
      damage > 0) {
    return std::min(damage,
                    std::numeric_limits<int>::max() / k_healer_melee_vulnerability) *
           k_healer_melee_vulnerability;
  }
  return damage;
}

void deal_damage(Engine::Core::World* world,
                 Engine::Core::Entity* target,
                 int damage,
                 Engine::Core::EntityID attacker_id,
                 const HitManner& manner) {
  if (Game::Systems::CombatRules::uses_rpg_combat_rules(target)) {
    Game::Systems::RpgCombat::deal_damage_to_rpg_commander(world,
                                                           target,
                                                           damage,
                                                           attacker_id,
                                                           {},
                                                           manner.contact_point,
                                                           manner.weapon_speed);
    return;
  }
  auto const application =
      apply_unit_damage(world, target, damage, attacker_id, manner);
  if (world == nullptr || target == nullptr || attacker_id == 0 ||
      application.queued_soldier_casualties <= 0) {
    return;
  }

  auto* attacker = world->get_entity(attacker_id);
  auto const* attacker_unit =
      attacker != nullptr ? attacker->get_component<Engine::Core::UnitComponent>()
                          : nullptr;
  auto const* target_unit = target->get_component<Engine::Core::UnitComponent>();
  if (attacker == nullptr || attacker_unit == nullptr || target_unit == nullptr ||
      attacker_unit->spawn_type != Game::Units::SpawnType::Elephant) {
    return;
  }

  if (is_infantry_spawn(target_unit->spawn_type)) {
    launch_new_casualties(
        *target, *attacker, application.queued_soldier_casualties, 5.5F);
  }
}

} // namespace Game::Systems::Combat
