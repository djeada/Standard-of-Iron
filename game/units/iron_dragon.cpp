#include "iron_dragon.h"

#include <memory>

#include "../core/component_combat.h"
#include "../core/component_gameplay.h"
#include "../core/event_manager.h"
#include "../core/world.h"
#include "../systems/troop_profile_service.h"
#include "iron_dragon_geometry.h"

namespace Game::Units {

auto IronDragonGeometry::flight_height(const Engine::Core::Entity& dragon) -> float {
  auto const* registry = dragon.registry();
  if (registry == nullptr) {
    return k_flight_height;
  }
  auto const* action =
      registry->try_get<Engine::Core::RpgCommanderActionComponent>(dragon.get_id());
  return flight_height(action && action->action_running ? action->normalized_action_time
                                                        : 0.F);
}

auto IronDragon::Create(Engine::Core::World& world,
                        const SpawnParams& params) -> std::unique_ptr<IronDragon> {
  return std::unique_ptr<IronDragon>(new IronDragon(world, params));
}

IronDragon::IronDragon(Engine::Core::World& world, const SpawnParams& params)
    : Unit(world, TroopType::IronDragon) {
  m_id = world.create_entity()->get_id();
  const auto nation = resolve_nation_id(params);
  const auto& profile = Game::Systems::TroopProfileService::instance().get_profile_ref(
      nation, TroopType::IronDragon);

  m_t = world.emplace<Engine::Core::TransformComponent>(m_id);
  m_t->position = {params.position.x(), params.position.y(), params.position.z()};
  m_t->rotation.y = params.rotation_y;
  const float scale = profile.visuals.render_scale;
  m_t->scale = {scale, scale, scale};

  m_r = world.emplace<Engine::Core::RenderableComponent>(m_id);
  m_r->renderer_id = profile.visuals.renderer_id;

  m_u = world.emplace<Engine::Core::UnitComponent>(m_id);
  m_u->uses_nation_formation_profile = true;
  m_u->spawn_type = SpawnType::IronDragon;
  m_u->owner_id = params.player_id;
  m_u->nation_id = nation;
  m_u->health = profile.combat.health;
  m_u->max_health = profile.combat.max_health;
  m_u->speed = profile.combat.speed;
  m_u->vision_range = profile.combat.vision_range;
  world.emplace<Engine::Core::UndeadComponent>(m_id);
  if (params.ai_controlled) {
    world.emplace<Engine::Core::AIControlledComponent>(m_id);
  }
  m_mv = world.emplace<Engine::Core::MovementComponent>(m_id);

  m_atk = world.emplace<Engine::Core::AttackComponent>(m_id);
  m_atk->range = profile.combat.ranged_range;
  m_atk->damage = profile.combat.ranged_damage;
  m_atk->cooldown = profile.combat.ranged_cooldown;
  m_atk->time_since_last = m_atk->cooldown;
  m_atk->can_ranged = profile.combat.can_ranged;
  m_atk->can_melee = profile.combat.can_melee;
  m_atk->melee_range = profile.combat.melee_range;
  m_atk->melee_damage = profile.combat.melee_damage;
  m_atk->melee_cooldown = profile.combat.melee_cooldown;
  m_atk->preferred_mode = Engine::Core::AttackComponent::CombatMode::Ranged;
  m_atk->current_mode = m_atk->preferred_mode;

  if (profile.has_ability("fireball")) {
    auto* fire = world.emplace<Engine::Core::SpecialAttackComponent>(m_id);
    fire->projectile_kind = Game::Systems::ProjectileKind::Fireball;
    fire->use_projectile_system = true;
    fire->friendly_fire = false;
    fire->splash_radius = 3.4F;
    fire->splash_damage_multiplier = 0.80F;
    fire->bonus_damage_multiplier_vs_fire_vulnerable = 1.7F;
    fire->fire_patch_duration = 4.0F;
    fire->fire_patch_radius = 2.5F;
    fire->burn_duration = 1.5F;
    fire->burn_tick_interval = 0.5F;
    fire->burn_damage_per_tick = 6;
  }

  Engine::Core::EventManager::instance().publish(Engine::Core::UnitSpawnedEvent(
      m_id, m_u->owner_id, m_u->spawn_type, params.is_initial_spawn));
}

} // namespace Game::Units
