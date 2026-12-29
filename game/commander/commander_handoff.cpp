#include "game/commander/commander_handoff.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_riding.h"
#include "game/core/ambient_session.h"
#include "game/core/commander_climb.h"
#include "game/core/component.h"
#include "game/core/height_over_ground.h"
#include "game/core/world.h"
#include "game/systems/movement/order_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/navigation_service.h"
#include "game/systems/navigation/wall_walk_layer.h"

namespace Game::Commander {
namespace {

constexpr int k_rpg_pool_base = 120;
constexpr int k_rpg_pool_min = 130;
constexpr int k_rpg_pool_max = 220;
constexpr int k_rpg_pool_health_divisor = 60;

auto rpg_pool_for_commander(const Engine::Core::UnitComponent* unit) -> int {
  if (unit == nullptr) {
    return 150;
  }
  const int scaled = k_rpg_pool_base + (unit->max_health / k_rpg_pool_health_divisor);
  return std::clamp(scaled, k_rpg_pool_min, k_rpg_pool_max);
}

void settle_body_on_handoff(const Engine::Core::Entity& commander,
                            Engine::Core::CommanderComponent& data) {
  data.break_combo();
  data.jump_active = false;
  // Hand a roof back to the ground motor at its real height. Once the
  // footprint is clear the commander system will let the body fall.
  if (data.jump_height_offset <= Game::Systems::LedGround::k_step_height) {
    auto const* at = commander.get_component<Engine::Core::TransformComponent>();
    data.jump_height_offset =
        at != nullptr ? Game::Systems::LedGround::building_elevation(
                            at->position.x, at->position.z, data.jump_height_offset)
                      : 0.0F;
  }
  data.airborne_velocity = 0.0F;
  data.air_clearance = 0.0F;
  data.landing_left = 0.0F;
  data.dive_attack_active = false;
  data.dodge_active = false;
  data.tumbling = false;
  data.dodge_phase = 0.0F;
}

// From here on he goes where he is led, from as high up as he stands.
void leave_the_way(Engine::Core::Entity& commander,
                   Engine::Core::CommanderComponent& data) {
  if (auto const* walker =
          commander.get_component<Engine::Core::WallWalkerComponent>()) {
    data.jump_height_offset = walker->elevation;
    commander.remove_component<Engine::Core::WallWalkerComponent>();
  }
}

// Set free on a wall walk, he waits there for orders.
void wait_on_the_walk(Engine::Core::World& world,
                      const Engine::Core::Entity& commander,
                      Engine::Core::CommanderComponent& data) {
  constexpr float k_beside_the_lane = 1.3F;
  constexpr float k_level = 0.4F;
  auto const& at =
      commander.get_component<Engine::Core::TransformComponent>()->position;
  float const feet =
      Game::Systems::LedGround::surface_height(at.x, at.z) + data.jump_height_offset;
  auto const& walks = Game::Session::services_for(world).navigation->wall_walks();
  auto const place =
      walks.near({.x = at.x, .z = at.z}, k_beside_the_lane, [&](const auto& candidate) {
        return std::abs(candidate.deck() - feet) < k_level;
      });
  if (!place) {
    return;
  }
  int const owner_id = commander.get_component<Engine::Core::UnitComponent>()->owner_id;
  auto* walker = world.emplace<Engine::Core::WallWalkerComponent>(commander.get_id());
  walker->way = Game::Systems::WallWalk::WayLayer(walks, owner_id, 1U).at(*place);
  walker->elevation = std::exchange(data.jump_height_offset, 0.0F);
}

void clear_target_state(Engine::Core::RpgCommanderTargetComponent& targets) {
  targets = {};
}

} // namespace

auto find_commander(Engine::Core::World& world, int owner) -> Engine::Core::Entity* {
  Engine::Core::EntityID found = 0;
  for (auto [id, unit, commander, transform] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::CommanderComponent,
                  const Engine::Core::TransformComponent>()) {
    if (unit.owner_id == owner && unit.health > 0 && (found == 0 || id < found)) {
      found = id;
    }
  }
  return world.get_entity(found);
}

auto stands_on_the_ground(const Engine::Core::World& world,
                          Engine::Core::EntityID commander_id) -> bool {
  auto const* data =
      world.try_get<const Engine::Core::CommanderComponent>(commander_id);
  return data != nullptr && !data->jump_active &&
         Engine::Core::height_over_ground(world.registry(), commander_id) <=
             Game::Systems::LedGround::k_step_height &&
         !world.has<Engine::Core::CommanderRideComponent>(commander_id);
}

void begin_control(Engine::Core::Entity& commander) {
  auto const* existing_action =
      commander.get_component<Engine::Core::RpgCommanderActionComponent>();
  bool const preserve_advanced_action =
      existing_action != nullptr && existing_action->action_running;

  if (auto* commander_data =
          commander.get_component<Engine::Core::CommanderComponent>()) {
    commander_data->rally_requested = false;
    commander_data->rally_requires_manual_trigger = true;
    bool const resuming = commander_data->fpv_controlled;
    commander_data->fpv_controlled = true;
    if (!preserve_advanced_action && !resuming) {
      settle_body_on_handoff(commander, *commander_data);
    }
    leave_the_way(commander, *commander_data);
  }

  if (auto* stamina =
          Engine::Core::get_or_add_component<Engine::Core::StaminaComponent>(
              &commander)) {
    constexpr float k_commander_stamina = 180.0F;
    constexpr float k_commander_stamina_regen = 30.0F;

    if (stamina->max_stamina < k_commander_stamina) {
      stamina->max_stamina = k_commander_stamina;
    }
    stamina->regen_rate = std::max(stamina->regen_rate, k_commander_stamina_regen);
  }

  if (auto* rpg = Engine::Core::get_or_add_component<Engine::Core::RpgHealthComponent>(
          &commander)) {
    auto* unit = commander.get_component<Engine::Core::UnitComponent>();
    if (!rpg->active) {

      int const pool = std::max(1, rpg_pool_for_commander(unit));
      int const own_health = unit != nullptr ? std::max(1, unit->max_health) : pool;
      rpg->incoming_damage_scale =
          std::min(1.0F, static_cast<float>(own_health) / static_cast<float>(pool));
    }
    rpg->active = true;
  }

  if (auto* rpg_targets =
          Engine::Core::get_or_add_component<Engine::Core::RpgCommanderTargetComponent>(
              &commander)) {
    clear_target_state(*rpg_targets);
  }
  if (auto* rpg_action =
          Engine::Core::get_or_add_component<Engine::Core::RpgCommanderActionComponent>(
              &commander);
      rpg_action != nullptr && !preserve_advanced_action) {
    *rpg_action = {};
  }
}

void resume_control(Engine::Core::Entity& commander) {
  if (auto* data = commander.get_component<Engine::Core::CommanderComponent>();
      data != nullptr && !data->flag_rally_in_progress) {
    data->fpv_controlled = true;
  }
}

void end_control(Engine::Core::World* world,
                 Engine::Core::EntityID controlled_commander_id) {
  if (world == nullptr || controlled_commander_id == 0) {
    return;
  }

  auto* commander = world->get_entity(controlled_commander_id);
  if (commander == nullptr) {
    return;
  }

  world->remove<Engine::Core::CommanderClimbComponent>(controlled_commander_id);
  Riding::set_down(*world, *commander);
  cancel_held_bow_draw(*commander);
  auto const* existing_action =
      commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  bool const preserve_advanced_action =
      existing_action != nullptr && existing_action->action_running;

  if (auto* commander_data =
          commander->get_component<Engine::Core::CommanderComponent>()) {
    commander_data->rally_requested = false;
    commander_data->rally_requires_manual_trigger = true;
    commander_data->fpv_controlled = false;
    if (!preserve_advanced_action) {
      settle_body_on_handoff(*commander, *commander_data);
    }
    wait_on_the_walk(*world, *commander, *commander_data);
  }
  if (auto* guard = commander->get_component<Engine::Core::CommanderGuardComponent>()) {

    guard->active = false;
    guard->perfect_guard_remaining = 0.0F;
    guard->rearm_requires_release = false;
  }
  if (auto* rpg = commander->get_component<Engine::Core::RpgHealthComponent>()) {
    rpg->active = false;
    rpg->dodge_grace_remaining = 0.0F;
  }
  if (auto* rpg_targets =
          commander->get_component<Engine::Core::RpgCommanderTargetComponent>()) {
    clear_target_state(*rpg_targets);
  }

  world->remove<Engine::Core::CommanderPresentationSampleComponent>(
      controlled_commander_id);
  if (auto* rpg_action =
          commander->get_component<Engine::Core::RpgCommanderActionComponent>();
      rpg_action != nullptr && !preserve_advanced_action) {
    *rpg_action = {};
  }
  Game::Systems::OrderService::reset_movement(commander);
}

} // namespace Game::Commander
