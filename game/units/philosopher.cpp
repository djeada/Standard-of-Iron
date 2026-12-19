#include "philosopher.h"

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

Philosopher::Philosopher(Engine::Core::World& world)
    : Unit(world, TroopType::Philosopher) {
}

auto Philosopher::Create(Engine::Core::World& world,
                         const SpawnParams& params) -> std::unique_ptr<Philosopher> {
  if (!Game::Core::is_neutral_owner(params.player_id) &&
      Game::Systems::squads_fielded_or_training(
          world, params.player_id, TroopType::Philosopher) >=
          Game::Systems::k_philosopher_limit) {
    return nullptr;
  }
  auto unit = std::unique_ptr<Philosopher>(new Philosopher(world));
  unit->init(params);
  return unit;
}

void Philosopher::init(const SpawnParams& params) {
  auto& world = *m_world;
  m_id = world.create_entity()->get_id();

  const auto nation_id = resolve_nation_id(params);
  const auto& profile = Game::Systems::TroopProfileService::instance().get_profile_ref(
      nation_id, TroopType::Philosopher);

  m_t = world.emplace<Engine::Core::TransformComponent>(m_id);
  m_t->position = {params.position.x(), params.position.y(), params.position.z()};
  m_t->rotation.y = params.rotation_y;
  float const scale = profile.visuals.render_scale;
  m_t->scale = {scale, scale, scale};

  m_r = world.emplace<Engine::Core::RenderableComponent>(m_id);
  m_r->visible = true;
  m_r->renderer_id = profile.visuals.renderer_id;

  m_u = world.emplace<Engine::Core::UnitComponent>(m_id);
  m_u->uses_nation_formation_profile = true;
  m_u->spawn_type = SpawnType::Philosopher;
  m_u->health = profile.combat.health;
  m_u->max_health = profile.combat.max_health;
  m_u->speed = profile.combat.speed;
  m_u->owner_id = params.player_id;
  m_u->vision_range = profile.combat.vision_range;
  m_u->nation_id = nation_id;

  if (params.ai_controlled) {
    world.emplace<Engine::Core::AIControlledComponent>(m_id);
  }

  m_mv = world.emplace<Engine::Core::MovementComponent>(m_id);
  if (m_mv != nullptr) {
    m_mv->set_rest_position(params.position.x(), params.position.z());
  }

  Engine::Core::EventManager::instance().publish(Engine::Core::UnitSpawnedEvent(
      m_id, m_u->owner_id, m_u->spawn_type, params.is_initial_spawn));
}

} // namespace Game::Units
