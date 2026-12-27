#include "app/world/ambient_state_manager.h"

#include <QDebug>

#include <algorithm>
#include <mutex>
#include <vector>

#include "app/core/game_engine.h"
#include "game/core/component_combat.h"
#include "game/core/component_gameplay.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"

AmbientStateManager::AmbientStateManager() = default;

namespace {

constexpr float k_check_interval_seconds = 2.0F;

constexpr float k_combat_release_seconds = 20.0F;

constexpr float k_release_per_engagement_second = 0.25F;

constexpr float k_max_release_extension_seconds = 25.0F;

constexpr float k_reentry_window_seconds = 60.0F;

constexpr float k_reentry_settle_seconds = 6.0F;

constexpr float k_state_settle_seconds = 4.0F;

} // namespace

auto AmbientStateManager::settle_seconds(Engine::Core::AmbientState from,
                                         Engine::Core::AmbientState to) const -> float {

  if (to == Engine::Core::AmbientState::VICTORY ||
      to == Engine::Core::AmbientState::DEFEAT) {
    return 0.0F;
  }
  if (to == Engine::Core::AmbientState::COMBAT) {
    return m_seconds_since_combat_left < k_reentry_window_seconds
               ? k_reentry_settle_seconds
               : 0.0F;
  }
  if (from == Engine::Core::AmbientState::COMBAT) {
    return k_combat_release_seconds +
           std::min(k_max_release_extension_seconds,
                    m_engagement_seconds * k_release_per_engagement_second);
  }
  return k_state_settle_seconds;
}

void AmbientStateManager::note_sample(Engine::Core::AmbientState observed,
                                      float elapsed) {
  if (m_current_ambient_state != Engine::Core::AmbientState::COMBAT) {
    const bool skirmish_after_battle =
        observed == Engine::Core::AmbientState::COMBAT &&
        m_seconds_since_combat_left < k_reentry_window_seconds;
    m_seconds_since_combat_left =
        skirmish_after_battle ? 0.0F : m_seconds_since_combat_left + elapsed;
  }
  if (observed == Engine::Core::AmbientState::COMBAT &&
      m_current_ambient_state == Engine::Core::AmbientState::COMBAT) {
    m_engagement_seconds += elapsed;
  }
}

auto AmbientStateManager::is_threat_nearby(Engine::Core::World* world,
                                           int local_owner_id) const -> bool {
  if (world == nullptr) {
    return false;
  }

  constexpr float k_unit_threat_radius = 60.0F;
  constexpr float k_structure_threat_radius = 85.0F;
  constexpr float k_unit_threat_sq = k_unit_threat_radius * k_unit_threat_radius;
  constexpr float k_structure_threat_sq =
      k_structure_threat_radius * k_structure_threat_radius;

  const auto* session = Game::Session::SessionContext::for_world(*world);
  const auto is_enemy = [&](int owner_id) {
    if (owner_id == local_owner_id || Game::Core::is_neutral_owner(owner_id)) {
      return false;
    }
    return session == nullptr ||
           session->owners().are_enemies(local_owner_id, owner_id);
  };

  auto units = world->view<const Engine::Core::UnitComponent,
                           const Engine::Core::TransformComponent>();
  struct Point2D {
    float x;
    float z;
  };
  std::vector<Point2D> local_positions;
  for (auto [id, unit, transform] : units) {
    if (unit.health > 0 && unit.owner_id == local_owner_id) {
      local_positions.push_back({transform.position.x, transform.position.z});
    }
  }
  if (local_positions.empty()) {
    return false;
  }

  for (auto [id, unit, transform] : units) {
    if (unit.health <= 0 || !is_enemy(unit.owner_id)) {
      continue;
    }
    const float limit_sq = Game::Units::is_building_spawn(unit.spawn_type)
                               ? k_structure_threat_sq
                               : k_unit_threat_sq;
    for (const auto& pos : local_positions) {
      const float dx = transform.position.x - pos.x;
      const float dz = transform.position.z - pos.z;
      if ((dx * dx + dz * dz) <= limit_sq) {
        return true;
      }
    }
  }
  return false;
}

auto AmbientStateManager::observe_state(Engine::Core::World* world,
                                        int local_owner_id,
                                        const EntityCache& entity_cache,
                                        const QString& victory_state) const
    -> Engine::Core::AmbientState {
  if (!victory_state.isEmpty()) {
    if (victory_state == "victory") {
      return Engine::Core::AmbientState::VICTORY;
    }
    if (victory_state == "defeat") {
      return Engine::Core::AmbientState::DEFEAT;
    }
  }
  if (is_player_in_combat(world, local_owner_id) ||
      is_assault_on_the_field(world, local_owner_id)) {
    return Engine::Core::AmbientState::COMBAT;
  }
  if (is_threat_nearby(world, local_owner_id)) {
    return Engine::Core::AmbientState::TENSE;
  }
  if (world == nullptr && entity_cache.enemy_barracks_alive() &&
      entity_cache.player_barracks_alive()) {
    return Engine::Core::AmbientState::TENSE;
  }
  return Engine::Core::AmbientState::PEACEFUL;
}

void AmbientStateManager::update(float dt,
                                 Engine::Core::World* world,
                                 int local_owner_id,
                                 const EntityCache& entity_cache,
                                 const QString& victory_state) {
  m_ambient_check_timer += dt;

  if (m_ambient_check_timer < k_check_interval_seconds) {
    return;
  }
  const float elapsed = m_ambient_check_timer;
  m_ambient_check_timer = 0.0F;

  const Engine::Core::AmbientState observed =
      observe_state(world, local_owner_id, entity_cache, victory_state);
  note_sample(observed, elapsed);

  if (observed == m_current_ambient_state) {
    m_candidate_state = observed;
    m_candidate_seconds = 0.0F;
    return;
  }

  if (observed != m_candidate_state) {
    m_candidate_state = observed;
    m_candidate_seconds = 0.0F;
  }
  m_candidate_seconds += elapsed;

  if (m_candidate_seconds < settle_seconds(m_current_ambient_state, observed)) {
    return;
  }

  Engine::Core::AmbientState const previous_state = m_current_ambient_state;
  m_current_ambient_state = observed;
  m_candidate_seconds = 0.0F;
  if (observed == Engine::Core::AmbientState::COMBAT) {
    if (m_seconds_since_combat_left >= k_reentry_window_seconds) {
      m_engagement_seconds = 0.0F;
    }
  } else if (previous_state == Engine::Core::AmbientState::COMBAT) {
    m_seconds_since_combat_left = 0.0F;
  }

  Engine::Core::EventManager::instance().publish(
      Engine::Core::AmbientStateChangedEvent(observed, previous_state));

  qInfo() << "Ambient state changed from" << static_cast<int>(previous_state) << "to"
          << static_cast<int>(observed);
}

auto AmbientStateManager::is_player_in_combat(Engine::Core::World* world,
                                              int local_owner_id) const -> bool {
  if (!world) {
    return false;
  }

  const float combat_check_radius = 15.0F;
  const float combat_check_radius_sq = combat_check_radius * combat_check_radius;

  const auto* session = Game::Session::SessionContext::for_world(*world);
  const auto is_enemy = [&](int owner_id) {
    if (owner_id == local_owner_id || Game::Core::is_neutral_owner(owner_id)) {
      return false;
    }
    return session == nullptr ||
           session->owners().are_enemies(local_owner_id, owner_id);
  };

  // A city holds thousands of the player's own buildings. Testing each of them
  // against every unit in the world was millions of pair tests per sample, so
  // the enemy troops are gathered once and only those are measured against.
  auto units = world->view<const Engine::Core::UnitComponent>();
  struct Point2D {
    float x;
    float z;
  };
  std::vector<Point2D> enemy_troops;
  for (auto [id, unit] : units) {
    if (unit.health <= 0 || !is_enemy(unit.owner_id) ||
        !Game::Units::is_troop_spawn(unit.spawn_type)) {
      continue;
    }
    if (const auto* transform = world->try_get<Engine::Core::TransformComponent>(id)) {
      enemy_troops.push_back({transform->position.x, transform->position.z});
    }
  }

  for (auto [id, unit] : units) {
    if (unit.owner_id != local_owner_id || unit.health <= 0) {
      continue;
    }

    if (world->has<Engine::Core::AttackTargetComponent>(id)) {
      return true;
    }

    const auto* transform = world->try_get<Engine::Core::TransformComponent>(id);
    if (transform == nullptr) {
      continue;
    }

    for (const auto& enemy : enemy_troops) {
      float const dx = transform->position.x - enemy.x;
      float const dz = transform->position.z - enemy.z;
      if (dx * dx + dz * dz < combat_check_radius_sq) {
        return true;
      }
    }
  }

  return false;
}

auto AmbientStateManager::is_assault_on_the_field(Engine::Core::World* world,
                                                  int local_owner_id) const -> bool {
  if (!world) {
    return false;
  }
  const auto* session = Game::Session::SessionContext::for_world(*world);
  const std::lock_guard<std::recursive_mutex> lock(world->get_entity_mutex());
  for (auto [entity_id, assault, unit] :
       world->view<const Engine::Core::AssaultWaveComponent,
                   const Engine::Core::UnitComponent>()) {
    (void)entity_id;
    if (!assault.active || unit.health <= 0 || unit.owner_id == local_owner_id ||
        Game::Core::is_neutral_owner(unit.owner_id)) {
      continue;
    }
    if (session == nullptr ||
        session->owners().are_enemies(local_owner_id, unit.owner_id)) {
      return true;
    }
  }
  return false;
}
