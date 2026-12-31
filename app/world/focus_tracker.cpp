#include "app/world/focus_tracker.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "app/viewmodels/activity_view_model.h"
#include "app/world/unit_queries.h"
#include "app/world/visibility_coordinator.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/alliance_board.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/defensive_unit_layout_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/unit_activity.h"
#include "game/units/spawn_type.h"

namespace App::World {

namespace {

// Troops of the building's owner close enough to fight for it: the garrison a
// player weighs before an assault. Reach is the footprint plus a short stride.
auto count_defenders(const Engine::Core::World& world,
                     Engine::Core::EntityID building_id,
                     int owner_id) -> int {
  constexpr float k_defender_reach = 8.0F;
  const auto* building = world.try_get<Engine::Core::TransformComponent>(building_id);
  const auto* building_unit = world.try_get<Engine::Core::UnitComponent>(building_id);
  if (building == nullptr || building_unit == nullptr) {
    return 0;
  }
  const auto footprint = Game::Systems::BuildingCollisionRegistry::get_building_size(
      building_unit->spawn_type);
  const float reach =
      (0.5F * std::max(footprint.width, footprint.depth)) + k_defender_reach;
  int defenders = 0;
  for (const auto id : world.entities_with<Engine::Core::UnitComponent>()) {
    if (id == building_id || world.has<Engine::Core::BuildingComponent>(id)) {
      continue;
    }
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
    if (unit == nullptr || transform == nullptr || unit->health <= 0 ||
        unit->owner_id != owner_id || !Game::Units::is_troop_spawn(unit->spawn_type)) {
      continue;
    }
    const float dx = transform->position.x - building->position.x;
    const float dz = transform->position.z - building->position.z;
    if ((dx * dx) + (dz * dz) <= reach * reach) {
      defenders += std::max(1, unit->squad_strength);
    }
  }
  return defenders;
}

} // namespace

auto FocusTracker::describe(const FocusInputs& inputs,
                            Engine::Core::EntityID id) -> App::Core::FocusTargetInfo {
  App::Core::FocusTargetInfo info;
  Engine::Core::World* world = inputs.world;
  if (world == nullptr || id == Engine::Core::NULL_ENTITY) {
    return info;
  }
  const auto* unit = world->try_get<Engine::Core::UnitComponent>(id);
  if (unit == nullptr || unit->health <= 0) {
    return info;
  }

  App::World::UnitDescription described;
  if (!App::World::describe_unit(world, id, described) || !described.alive) {
    return info;
  }
  QString name = described.name;
  if (described.is_building) {
    const QString pretty = App::Core::building_display_name(*unit);
    if (!pretty.isEmpty()) {
      name = pretty;
    }
  }

  const int local = inputs.local_owner_id;
  const auto* session = inputs.session;
  info.valid = true;
  info.id = id;
  info.name = name;
  info.nation = described.nation;
  (void)App::World::unit_type_key(world, id, info.type_key);
  info.owner_id = unit->owner_id;
  info.is_building = described.is_building;
  info.building_upgraded = unit->building_upgraded;
  info.is_own = unit->owner_id == local;
  info.is_enemy =
      !info.is_own &&
      (session != nullptr ? session->owners().are_enemies(local, unit->owner_id)
                          : true);
  info.is_ally = !info.is_own && session != nullptr &&
                 session->owners().are_allies(local, unit->owner_id);
  if (described.is_building && session != nullptr && !inputs.spectator_mode) {
    const auto kind = info.is_enemy ? Game::Systems::AllyCallKind::Attack
                                    : Game::Systems::AllyCallKind::Defend;
    if (Game::Systems::check_ally_call(*world, session->owners(), local, id, kind) ==
        Game::Systems::AllyCallProblem::None) {
      info.ally_call = QLatin1String(Game::Systems::ally_call_kind_key(kind));
    }
  }
  if (unit->spawn_type == Game::Units::SpawnType::Barracks && !info.is_own &&
      !info.is_ally) {
    const auto* capture = world->try_get<Engine::Core::CaptureComponent>(id);
    if (capture == nullptr) {
      info.capture_seconds =
          static_cast<double>(Engine::Core::Defaults::k_capture_required_time);
    } else if (!capture->capture_blocked) {
      info.capture_seconds = static_cast<double>(capture->required_time);
    }
  }
  info.health = described.health;
  info.max_health = described.max_health;
  info.soldiers = described.soldiers;
  info.max_soldiers = described.max_soldiers;
  info.health_ratio =
      described.max_health > 0
          ? static_cast<double>(std::clamp(described.health, 0, described.max_health)) /
                static_cast<double>(described.max_health)
          : 0.0;
  if (auto* entity = world->get_entity(id);
      entity != nullptr && !described.is_building) {
    using Guard = Game::Systems::DefensiveUnitLayoutService;
    auto percent = [](float value) {
      return static_cast<int>(std::lround(100.0F * value));
    };
    float const formation =
        Game::Formation::ArmyFormationRuntime::damage_taken_multiplier(*entity);
    auto guard_percent = [&](bool missile) {
      float const taken =
          Guard::frontal_damage_multiplier(*entity, missile) * formation;
      return std::clamp(percent(1.0F - taken), 0, 100);
    };
    info.melee_guard_percent = guard_percent(false);
    info.missile_guard_percent = guard_percent(true);
    info.guard_speed_percent = percent(Guard::move_speed_multiplier(*entity));
    info.guard_attack_percent = percent(Guard::attack_output_multiplier(*entity));
  }
  if (described.is_building) {
    info.defenders = count_defenders(*world, id, unit->owner_id);
  }
  const auto activity = App::World::unit_activity(world, id);
  info.activity =
      QString::fromUtf8(Game::Systems::activity_kind_id(activity.kind).data());
  info.activity_state =
      QString::fromUtf8(Game::Systems::activity_state_id(activity.state).data());

  std::vector<Engine::Core::EntityID> selection;
  const auto& selected =
      Game::Session::session_for(*world).selection().get_selected_units();
  selection.assign(selected.begin(), selected.end());
  info.attacked_by_selection =
      App::Core::count_selection_attacking(world, selection, id);
  info.attacked_by_local = App::Core::count_units_attacking(world, id, local);
  info.attackers_incoming = App::Core::count_enemies_attacking(world, id, local);
  return info;
}

void FocusTracker::sync_focus_targets(const FocusInputs& inputs) {
  QVariantMap inspect;
  QVariantMap target;
  Engine::Core::World* world = inputs.world;
  if (world != nullptr) {
    auto* selection_system = &Game::Session::session_for(*world).selection();
    if (selection_system != nullptr) {
      const auto& selection = selection_system->get_selected_units();
      const auto inspected = selection_system->inspected_entity();
      const auto focus = App::Core::resolve_focus_entity(
          world, selection, inspected, inputs.local_owner_id);
      if (inspected != Engine::Core::NULL_ENTITY && focus != inspected) {
        selection_system->clear_inspected_entity();
      }
      const auto inspect_info = describe(inputs, focus);
      if (inspect_info.valid) {
        inspect = App::Core::focus_target_to_variant(inspect_info);
      }
      const auto primary = App::Core::primary_attack_target(world, selection);
      const auto target_info = describe(inputs, primary);
      if (target_info.valid) {
        target = App::Core::focus_target_to_variant(target_info);
      }
    }
  }
  if (inspect == m_inspect_target && target == m_selection_target) {
    return;
  }
  m_inspect_target = std::move(inspect);
  m_selection_target = std::move(target);
  if (inputs.activity != nullptr) {
    inputs.activity->set_focus_targets(m_inspect_target, m_selection_target);
  }
}

void FocusTracker::sync_target_focus_markers(const FocusInputs& inputs) {
  m_markers.clear();
  Engine::Core::World* world = inputs.world;
  if (world == nullptr || inputs.spectator_mode) {
    return;
  }
  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return;
  }
  const auto snapshot =
      inputs.visibility != nullptr ? inputs.visibility->current_snapshot() : nullptr;
  Game::Systems::TargetFocusRequest request;
  request.world = world;
  request.local_owner_id = inputs.local_owner_id;
  request.selection = &selection_system->get_selected_units();
  request.inspected = selection_system->inspected_entity();
  request.max_locked_targets = Game::Systems::k_target_focus_max_locked;
  request.max_incoming_attackers = Game::Systems::k_target_focus_max_incoming;
  request.visibility =
      (snapshot != nullptr && snapshot->initialized) ? snapshot.get() : nullptr;
  request.owners = inputs.session != nullptr ? &inputs.session->owners() : nullptr;
  m_markers = Game::Systems::collect_target_focus_markers(request);
  if (inputs.led_commander != Engine::Core::NULL_ENTITY) {
    std::erase_if(m_markers, [](const Game::Systems::TargetFocusMarker& marker) {
      return marker.role == Game::Systems::TargetFocusRole::LockedTarget ||
             marker.role == Game::Systems::TargetFocusRole::IncomingAttacker;
    });
  }
}

void FocusTracker::sync_great_foe(const FocusInputs& inputs, float dt) {
  if (inputs.world == nullptr || inputs.activity == nullptr) {
    return;
  }
  auto const& selection = Game::Session::session_for(*inputs.world).selection();
  auto const& foe = m_foe_watch.look({.world = *inputs.world,
                                      .owner_id = inputs.local_owner_id,
                                      .led_commander = inputs.led_commander,
                                      .selection = selection.get_selected_units()},
                                     dt);
  inputs.activity->set_great_foe(foe ? to_variant(*foe) : QVariantMap{});
}

} // namespace App::World
