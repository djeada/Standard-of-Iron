#pragma once

#include "../../core/component_commander.h"
#include "../rpg_combat_system/rpg_commander_damage.h"
#include "combat_hit_types.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

void launch_new_casualties(Engine::Core::Entity& casualty_unit,
                           const Engine::Core::Entity& impact_source,
                           int casualty_count,
                           float impact_speed);

// `share` is how much of the toss of an elephant or a boulder the blow has in it.
void launch_new_casualties_along(Engine::Core::World& world,
                                 Engine::Core::EntityID casualty_unit,
                                 float direction_x,
                                 float direction_z,
                                 int casualty_count,
                                 float impact_speed,
                                 float share = 1.0F);

struct CombatHitResult {
  CombatHitContact contact;
  Game::Systems::RpgCombat::CommanderDamageResult damage;
  int raw_damage{0};
  bool attempted{false};
  bool interrupted_charge{false};

  [[nodiscard]] auto applied() const noexcept -> bool {
    return damage.effective_damage > 0;
  }
};

struct ProjectileAreaImpactResult {
  int attempted_hits{0};
  int applied_hits{0};
  bool fire_patch_spawned{false};
};

void queue_melee_contact_burst(Engine::Core::Entity& target,
                               const QVector3D& contact_point,
                               Engine::Core::RpgContactOutcome outcome,
                               float intensity);

[[nodiscard]] auto
resolve_commander_action_hit(Engine::Core::World* world,
                             const CombatHitRequest& request) -> CombatHitResult;

[[nodiscard]] auto
resolve_projectile_impact_hit(Engine::Core::World* world,
                              const CombatHitRequest& request) -> CombatHitResult;

// Lays an enchanted weapon's burn, chill or venom on a unit a blow has just
// wounded. `blow_damage` is what the blow itself took off it.
void apply_weapon_magic(Engine::Core::Entity& target,
                        const Engine::Core::EquippedWeaponEffect& weapon,
                        int blow_damage,
                        Engine::Core::EntityID attacker_id);

[[nodiscard]] auto resolve_projectile_area_impact_hit(
    Engine::Core::World* world,
    const ProjectileAreaImpactRequest& request) -> ProjectileAreaImpactResult;

[[nodiscard]] auto
apply_fire_patch_contact_effect(Engine::Core::World* world,
                                Engine::Core::Entity& fire_patch_entity,
                                Engine::Core::Entity& target) -> bool;

[[nodiscard]] auto
resolve_mounted_charge_impact_hit(Engine::Core::World* world,
                                  const CombatHitRequest& request) -> CombatHitResult;

} // namespace Game::Systems::Combat
