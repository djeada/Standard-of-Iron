#include "wildlife_unit.h"

#include "../core/component.h"
#include "../core/component_economy.h"
#include "../core/entity.h"
#include "../core/ownership_constants.h"
#include "../core/world.h"
#include "../systems/troop_profile_service.h"
#include "spawn_type.h"

namespace Game::Units {

WildlifeUnit::WildlifeUnit(Engine::Core::World& world, Game::Wildlife::Species species)
    : Unit(world, wildlife_troop(species))
    , m_species(species) {
}

auto WildlifeUnit::Create(Engine::Core::World& world,
                          const SpawnParams& params,
                          Game::Wildlife::Species species)
    -> std::unique_ptr<WildlifeUnit> {
  auto unit = std::unique_ptr<WildlifeUnit>(new WildlifeUnit(world, species));
  unit->init(params);
  return unit;
}

void WildlifeUnit::init(const SpawnParams& params) {
  auto& entity = *m_world->create_entity();
  m_id = entity.get_id();
  TroopType const troop_type = wildlife_troop(m_species);
  auto profile = Game::Systems::TroopProfileService::instance().get_profile(
      Game::Systems::NationID::RomanRepublic, troop_type);

  m_t = entity.add_component<Engine::Core::TransformComponent>();
  m_t->position = {params.position.x(), params.position.y(), params.position.z()};
  float const scale = profile.visuals.render_scale;
  m_t->scale = {scale, scale, scale};
  m_t->rotation.y = params.rotation_y;

  m_r = entity.add_component<Engine::Core::RenderableComponent>();
  m_r->visible = true;
  m_r->renderer_id = profile.visuals.renderer_id;

  m_u = entity.add_component<Engine::Core::UnitComponent>();
  m_u->spawn_type = spawn_typeFromTroopType(troop_type);
  m_u->health = profile.combat.health;
  m_u->max_health = profile.combat.max_health;
  m_u->speed = profile.combat.speed;
  m_u->owner_id = Game::Core::NEUTRAL_OWNER_ID;
  m_u->vision_range = profile.combat.vision_range;
  m_u->uses_nation_formation_profile = false;

  m_mv = entity.add_component<Engine::Core::MovementComponent>();
  m_mv->set_rest_position(params.position.x(), params.position.z());

  if (profile.combat.can_melee) {
    m_atk = entity.add_component<Engine::Core::AttackComponent>();
    m_atk->range = profile.combat.melee_range;
    m_atk->damage = profile.combat.melee_damage;
    m_atk->cooldown = profile.combat.melee_cooldown;
    m_atk->melee_range = profile.combat.melee_range;
    m_atk->melee_damage = profile.combat.melee_damage;
    m_atk->melee_cooldown = profile.combat.melee_cooldown;
    m_atk->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
    m_atk->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
    m_atk->can_ranged = false;
    m_atk->can_melee = true;
  }

  auto* wildlife = entity.add_component<Engine::Core::WildlifeComponent>();
  wildlife->species = m_species;
  wildlife->home_x = params.position.x();
  wildlife->home_z = params.position.z();
  wildlife->target_x = params.position.x();
  wildlife->target_z = params.position.z();
  wildlife->behavior = m_species == Game::Wildlife::Species::Wolf
                           ? Game::Wildlife::Behavior::Roam
                           : Game::Wildlife::Behavior::Graze;
}

} // namespace Game::Units
