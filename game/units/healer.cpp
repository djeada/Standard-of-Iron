#include "healer.h"

#include <memory>

#include "../core/component_gameplay.h"
#include "../core/event_manager.h"
#include "../core/ownership_constants.h"
#include "../core/world.h"
#include "../systems/owner_queries.h"
#include "../systems/recruitment_rules.h"
#include "../systems/troop_profile_service.h"
#include "units/troop_type.h"
#include "units/unit.h"

namespace Game::Units {

Healer::Healer(Engine::Core::World& world)
    : Unit(world, TroopType::Healer) {
}

auto Healer::Create(Engine::Core::World& world,
                    const SpawnParams& params) -> std::unique_ptr<Healer> {
  if (!params.is_initial_spawn && !Game::Core::is_neutral_owner(params.player_id) &&
      Game::Systems::squads_fielded_or_training(
          world, params.player_id, TroopType::Healer) >=
          Game::Systems::k_healer_limit) {
    return nullptr;
  }
  auto unit = std::unique_ptr<Healer>(new Healer(world));
  unit->init(params);
  return unit;
}

void Healer::init(const SpawnParams& params) {

  auto* e = m_world->create_entity();
  m_id = e->get_id();

  const auto nation_id = resolve_nation_id(params);
  auto profile = Game::Systems::TroopProfileService::instance().get_profile(
      nation_id, TroopType::Healer);

  m_t = e->add_component<Engine::Core::TransformComponent>();
  m_t->position = {params.position.x(), params.position.y(), params.position.z()};
  float const scale = profile.visuals.render_scale;
  m_t->scale = {scale, scale, scale};

  m_r = e->add_component<Engine::Core::RenderableComponent>();
  m_r->visible = true;
  m_r->renderer_id = profile.visuals.renderer_id;

  m_u = e->add_component<Engine::Core::UnitComponent>();
  m_u->uses_nation_formation_profile = true;
  m_u->spawn_type = SpawnType::Healer;
  m_u->health = profile.combat.health;
  m_u->max_health = profile.combat.max_health;
  m_u->speed = profile.combat.speed;
  m_u->owner_id = params.player_id;
  m_u->vision_range = profile.combat.vision_range;
  m_u->nation_id = nation_id;

  if (params.ai_controlled) {
    e->add_component<Engine::Core::AIControlledComponent>();
  }

  m_mv = e->add_component<Engine::Core::MovementComponent>();
  if (m_mv != nullptr) {
    m_mv->set_rest_position(params.position.x(), params.position.z());
  }

  m_atk = e->add_component<Engine::Core::AttackComponent>();
  if (m_atk != nullptr) {
    m_atk->range = profile.combat.ranged_range;
    m_atk->damage = profile.combat.ranged_damage;
    m_atk->cooldown = profile.combat.ranged_cooldown;

    m_atk->melee_range = profile.combat.melee_range;
    m_atk->melee_damage = profile.combat.melee_damage;
    m_atk->melee_cooldown = profile.combat.melee_cooldown;

    m_atk->preferred_mode = profile.combat.can_ranged
                                ? Engine::Core::AttackComponent::CombatMode::Ranged
                                : Engine::Core::AttackComponent::CombatMode::Melee;
    m_atk->current_mode = profile.combat.can_ranged
                              ? Engine::Core::AttackComponent::CombatMode::Ranged
                              : Engine::Core::AttackComponent::CombatMode::Melee;
    m_atk->can_ranged = profile.combat.can_ranged;
    m_atk->can_melee = profile.combat.can_melee;
  }

  auto* healer_comp = e->add_component<Engine::Core::HealerComponent>();
  if (healer_comp != nullptr) {
    healer_comp->healing_range = profile.combat.vision_range * 0.6F;
    healer_comp->healing_amount =
        profile.combat.ranged_damage > 0 ? profile.combat.ranged_damage : 5;
    healer_comp->healing_cooldown = profile.combat.ranged_cooldown;
  }

  Engine::Core::EventManager::instance().publish(Engine::Core::UnitSpawnedEvent(
      m_id, m_u->owner_id, m_u->spawn_type, params.is_initial_spawn));
}

} // namespace Game::Units
