#include "home.h"

#include <memory>

#include "../core/component_economy.h"
#include "../core/event_manager.h"
#include "../core/ownership_constants.h"
#include "../core/world.h"
#include "../systems/building_collision_registry.h"
#include "../systems/recruitment_rules.h"
#include "../systems/troop_profile_service.h"
#include "building_spawn_setup.h"
#include "units/troop_type.h"
#include "units/unit.h"

namespace Game::Units {

namespace {

constexpr int k_max_home_civilians = Game::Systems::k_home_lifetime_civilians;
constexpr float k_home_scale_factor = 1.5F;
constexpr float k_home_rally_offset_x = 2.0F * k_home_scale_factor;
constexpr float k_home_rally_offset_z = 1.0F * k_home_scale_factor;

} // namespace

Home::Home(Engine::Core::World& world)
    : Unit(world, "home") {
}

auto Home::Create(Engine::Core::World& world,
                  const SpawnParams& params) -> std::unique_ptr<Home> {
  auto unit = std::unique_ptr<Home>(new Home(world));
  unit->init(params);
  return unit;
}

void Home::init(const SpawnParams& params) {
  auto* e = m_world->create_entity();
  m_id = e->get_id();

  const auto nation_id = resolve_nation_id(params);

  m_t = e->add_component<Engine::Core::TransformComponent>();
  m_t->position = {params.position.x(), params.position.y(), params.position.z()};
  m_t->rotation = {0.0F, params.rotation_y, 0.0F};
  const QVector3D scale = building_transform_scale("home");
  m_t->scale = {scale.x(), scale.y(), scale.z()};

  m_u = e->add_component<Engine::Core::UnitComponent>();
  m_u->spawn_type = params.spawn_type;
  m_u->health = 1000;
  m_u->max_health = 1000;
  m_u->speed = 0.0F;
  m_u->owner_id = params.player_id;
  m_u->vision_range = 15.0F;
  m_u->nation_id = nation_id;

  if (params.ai_controlled) {
    e->add_component<Engine::Core::AIControlledComponent>();
  }

  m_r = add_building_renderable(*e, nation_id, m_type_string, params.visual_style);

  auto* home_comp = e->add_component<Engine::Core::HomeComponent>();
  if (home_comp != nullptr) {
    home_comp->population_contribution = 18;
    home_comp->update_cooldown = 0.0F;
    home_comp->family_generation_interval = 12.0F;
    home_comp->family_generation_cooldown = home_comp->family_generation_interval;
    home_comp->family_manpower_value = 8;
  }

  if (!Game::Core::is_neutral_owner(m_u->owner_id)) {
    if (auto* prod = e->add_component<Engine::Core::ProductionComponent>()) {
      prod->product_type = TroopType::Civilian;
      prod->in_progress = false;
      prod->time_remaining = 0.0F;
      prod->produced_count = 0;
      prod->rally_x = m_t->position.x + k_home_rally_offset_x;
      prod->rally_z = m_t->position.z + k_home_rally_offset_z;
      prod->rally_set = true;

      const auto profile = Game::Systems::TroopProfileService::instance().get_profile(
          nation_id, prod->product_type);
      prod->build_time = profile.production.build_time;
      prod->villager_cost = profile.production.cost;
      prod->max_units = k_max_home_civilians;
      prod->manpower_available = profile.production.cost * k_max_home_civilians;
    }
  }

  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      m_id,
      m_type_string,
      m_t->position.x,
      m_t->position.z,
      m_u->owner_id,
      m_t->rotation.y,
      m_world->try_get<Engine::Core::BuildingComponent>(m_id));

  Engine::Core::EventManager::instance().publish(Engine::Core::UnitSpawnedEvent(
      m_id, m_u->owner_id, m_u->spawn_type, params.is_initial_spawn));
}

} // namespace Game::Units
