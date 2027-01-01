#include "route_follow_system_gate.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "body_profile.h"
#include "game/core/arena_entrant.h"
#include "game/core/component_structures.h"
#include "game/core/duellist.h"
#include "game/core/ford_rules.h"
#include "game/core/own_feet.h"
#include "systems/builder_product_types.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_rules.h"
#include "systems/defensive_unit_layout_service.h"
#include "systems/duel_spacing.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/navigation/standing_room.h"
#include "systems/navigation/walkability.h"
#include "units/spawn_type.h"

namespace Game::Systems {

constexpr float k_work_anchor_reach = 1.75F;
constexpr float k_worked_field_margin = 1.5F;

namespace {

auto inside_worked_field(const QVector3D& pos,
                         const Engine::Core::Entity& entity,
                         const Engine::Core::BuilderProductionComponent& builder)
    -> bool {
  if (builder.product_type != k_builder_product_harvest_grain ||
      builder.structure_task_entity_id == 0 || entity.registry() == nullptr) {
    return false;
  }
  auto const* farm = entity.registry()->try_get<Engine::Core::TransformComponent>(
      builder.structure_task_entity_id);
  if (farm == nullptr) {
    return false;
  }
  auto const size = BuildingCollisionRegistry::get_building_size("farm");
  float const margin =
      BuildingCollisionRegistry::get_grid_padding() + k_worked_field_margin;
  float const yaw = farm->rotation.y * std::numbers::pi_v<float> / 180.0F;
  float const cosine = std::cos(yaw);
  float const sine = std::sin(yaw);
  float const half_width = size.width * 0.5F;
  float const half_depth = size.depth * 0.5F;
  return std::fabs(pos.x() - farm->position.x) <= (half_width * std::fabs(cosine)) +
                                                      (half_depth * std::fabs(sine)) +
                                                      margin &&
         std::fabs(pos.z() - farm->position.z) <=
             (half_width * std::fabs(sine)) + (half_depth * std::fabs(cosine)) + margin;
}

} // namespace

auto is_movement_point_allowed(const QVector3D& pos,
                               const Engine::Core::Entity& entity) -> bool {

  auto const* ground = NavGrid::get_pathfinder();
  Point const ground_cell = NavGrid::world_to_grid(pos.x(), pos.z());
  auto const* registry = entity.registry();
  auto const* unit =
      registry != nullptr
          ? registry->try_get<Engine::Core::UnitComponent>(entity.get_id())
          : nullptr;
  if (unit != nullptr && Game::Units::is_flying(unit->spawn_type)) {
    return ground == nullptr ||
           (ground_cell.x >= 0 && ground_cell.x < ground->grid_width() &&
            ground_cell.y >= 0 && ground_cell.y < ground->grid_height());
  }
  bool const on_terrain =
      ground == nullptr || ground->is_terrain_walkable(ground_cell.x, ground_cell.y);
  if (auto const* builder_prod =
          entity.get_component<Engine::Core::BuilderProductionComponent>();
      builder_prod != nullptr &&
      (builder_prod->has_construction_site || builder_prod->in_progress) &&
      is_gather_builder_product(builder_prod->product_type)) {
    // A work order can open a padded resource cell, never a building in it.
    float const radius = body_profile_for(entity).radius;
    if (StandingRoom::depth_in_houses(pos.x(), pos.z(), radius) > 0.0F) {
      return false;
    }
    auto const stands_at = [&pos](float x, float z) {
      float const dx = pos.x() - x;
      float const dz = pos.z() - z;
      return (dx * dx) + (dz * dz) <= k_work_anchor_reach * k_work_anchor_reach;
    };
    if (on_terrain &&
        stands_at(builder_prod->task_target_x, builder_prod->task_target_z)) {
      return true;
    }

    if (on_terrain && builder_prod->has_construction_site &&
        stands_at(builder_prod->construction_site_x,
                  builder_prod->construction_site_z)) {
      return true;
    }

    if (on_terrain && inside_worked_field(pos, entity, *builder_prod)) {
      return true;
    }

    auto const* movement = entity.get_component<Engine::Core::MovementComponent>();
    auto const* pathfinder = NavGrid::get_pathfinder();
    if (builder_prod->has_construction_site && movement != nullptr &&
        pathfinder != nullptr && builder_prod->structure_task_entity_id != 0 &&
        is_harvest_builder_product(builder_prod->product_type)) {
      float const reach = gather_bypass_reach(movement->get_navigation_clearance());
      float const dx = pos.x() - builder_prod->task_target_x;
      float const dz = pos.z() - builder_prod->task_target_z;
      Point const target_cell = NavGrid::world_to_grid(builder_prod->task_target_x,
                                                       builder_prod->task_target_z);
      auto const value = pathfinder->cell_value(ground_cell.x, ground_cell.y);
      bool const resource_cell =
          (builder_prod->product_type == k_builder_product_cut_tree &&
           value == Pathfinding::CellValue::Tree) ||
          (builder_prod->product_type == k_builder_product_collect_stone &&
           value == Pathfinding::CellValue::Boulder) ||
          (builder_prod->product_type == k_builder_product_collect_iron_ore &&
           value == Pathfinding::CellValue::IronOre);
      if (!on_terrain && ground_cell.x == target_cell.x &&
          ground_cell.y == target_cell.y && resource_cell &&
          (dx * dx) + (dz * dz) <= reach * reach) {
        return true;
      }
    }
  }

  return Walkability::can_stand(pos, motor_profile_for(entity));
}

auto bypass_line_is_clear(const Engine::Core::Entity& entity,
                          const QVector3D& from,
                          const QVector3D& to) -> bool {
  constexpr float k_sample_spacing = 0.25F;
  auto const* ground = NavGrid::get_pathfinder();
  auto const* builder_prod =
      entity.get_component<Engine::Core::BuilderProductionComponent>();
  bool const is_gather_work_approach =
      builder_prod != nullptr && builder_prod->has_construction_site &&
      builder_prod->structure_task_entity_id != 0 &&
      is_gather_builder_product(builder_prod->product_type) &&
      std::hypot(to.x() - builder_prod->task_target_x,
                 to.z() - builder_prod->task_target_z) <= k_work_anchor_reach;
  if (ground != nullptr && !is_gather_work_approach &&
      !ground->is_terrain_segment_walkable(from, to)) {
    return false;
  }
  if (!Walkability::clears_buildings(from, to, body_profile_for(entity))) {
    return false;
  }
  QVector3D const span = to - from;
  int const samples =
      std::max(1, static_cast<int>(std::ceil(span.length() / k_sample_spacing)));
  for (int sample = 1; sample <= samples; ++sample) {
    float const t = static_cast<float>(sample) / static_cast<float>(samples);
    if (!is_movement_point_allowed(from + span * t, entity)) {
      return false;
    }
  }
  return true;
}

auto max_navigation_speed(const Engine::Core::UnitComponent& unit,
                          const Engine::Core::StaminaComponent* stamina) -> float {
  float speed = std::max(0.1F, unit.speed);
  if (stamina != nullptr && stamina->is_running) {
    speed *= Engine::Core::StaminaComponent::k_run_speed_multiplier;
  }
  return speed;
}

auto formation_navigation_speed(const Engine::Core::Entity& entity,
                                const Engine::Core::UnitComponent& unit,
                                const Engine::Core::StaminaComponent* stamina)
    -> float {

  float const layout_speed = DefensiveUnitLayoutService::move_speed_multiplier(entity);
  float speed = max_navigation_speed(unit, nullptr) * layout_speed;
  const auto* movement = entity.get_component<Engine::Core::MovementComponent>();
  if (movement != nullptr && movement->get_declared_group_pace() > 0.0F) {
    speed = std::min(speed, movement->get_declared_group_pace());
  }
  if (!std::isfinite(speed) || speed <= 0.0F) {
    speed = max_navigation_speed(unit, nullptr);
  }
  auto const* registry = entity.registry();

  if (const auto* elephant =
          registry != nullptr
              ? registry->try_get<Engine::Core::ElephantComponent>(entity.get_id())
              : nullptr;
      elephant != nullptr &&
      (elephant->lane_running || elephant->lane_run_out_seconds > 0.0F)) {
    speed *= elephant->charge_speed_multiplier;
  }
  auto const* wading =
      registry != nullptr
          ? registry->try_get<Engine::Core::WadingComponent>(entity.get_id())
          : nullptr;
  speed *= FordRules::speed_multiplier(wading);
  if (registry && unit.spawn_type == Game::Units::SpawnType::SkeletonSwordsman) {
    auto const* undead =
        registry->try_get<Engine::Core::UndeadComponent>(entity.get_id());
    if (undead && undead->bridge_rush.sprinting() && FordRules::can_run(wading)) {
      return speed * Engine::Core::BridgeRush::k_speed_multiplier;
    }
  }
  if (layout_speed >= 1.0F && stamina != nullptr && stamina->is_running &&
      FordRules::can_run(wading)) {
    speed *= Engine::Core::StaminaComponent::k_run_speed_multiplier;
  }
  return speed;
}

namespace {

auto needs_ground_recovery(const Engine::Core::Entity& entity) -> bool {
  auto const* transform = entity.get_component<Engine::Core::TransformComponent>();
  auto const* movement = entity.get_component<Engine::Core::MovementComponent>();
  if (transform == nullptr || movement == nullptr ||
      entity.has_component<Engine::Core::BuildingComponent>()) {
    return false;
  }
  QVector3D const here(transform->position.x, 0.0F, transform->position.z);
  if (is_movement_point_allowed(here, entity)) {
    return false;
  }
  // A planned escape may cross a building footprint, never a lost bridge.
  auto const* grid = NavGrid::get_pathfinder();
  auto const cell = NavGrid::world_to_grid(here.x(), here.z());
  return !movement->get_route().is_breaking_out() || grid == nullptr ||
         !grid->is_terrain_walkable(cell.x, cell.y);
}

// A lone man in the middle of a blow a player can see is drawn throwing it,
// with the clip the blow is traced from. If he walked through it the blow
// would land from a man drawn walking.
[[nodiscard]] auto
throws_a_blow_seen_from_the_ground(const Engine::Core::Entity& entity) -> bool {
  auto const* action =
      entity.get_component<Engine::Core::RpgCommanderActionComponent>();
  auto const* registry = entity.registry();
  if (action == nullptr || !action->action_running || registry == nullptr ||
      !DuelSpacing::is_duel_body(entity)) {
    return false;
  }
  return CombatRules::blow_is_seen_from_the_ground(
      entity.get_component<Engine::Core::CommanderComponent>(),
      registry->try_get<Engine::Core::CommanderComponent>(action->active_target_id));
}

} // namespace

auto classify_movement_gate(const Engine::Core::Entity& entity) -> MovementGate {
  auto const* unit = entity.get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr || unit->health <= 0 ||
      entity.has_component<Engine::Core::PendingRemovalComponent>()) {
    return MovementGate::Dead;
  }

  if (auto const* registry = entity.registry();
      registry != nullptr &&
      registry->has<Engine::Core::RaftRiderComponent>(entity.get_id())) {
    return MovementGate::OnRaft;
  }
  if (entity.has_component<Engine::Core::PortalArrivalComponent>()) {
    return MovementGate::InPortal;
  }

  auto const* commander = entity.get_component<Engine::Core::CommanderComponent>();
  bool const in_the_air = commander != nullptr && commander->jump_active;
  auto const* registry = entity.registry();
  if (in_the_air ||
      (registry != nullptr &&
       (Engine::Core::own_feet(*registry, entity.get_id()) ||
        registry->has<Engine::Core::ArenaEntrantComponent>(entity.get_id())))) {
    return MovementGate::DirectControl;
  }

  if (entity.has_component<Engine::Core::WallWalkerComponent>()) {
    return MovementGate::OnWall;
  }

  if (needs_ground_recovery(entity)) {
    return MovementGate::InvalidGround;
  }

  auto const* hold_mode = entity.get_component<Engine::Core::HoldModeComponent>();
  if (hold_mode != nullptr && (hold_mode->active || hold_mode->exit_cooldown > 0.0F)) {
    return MovementGate::HoldMode;
  }

  auto const* attack = entity.get_component<Engine::Core::AttackComponent>();
  if (attack != nullptr && attack->in_melee_lock &&
      CombatRules::participates_in_rts_melee_lock(&entity)) {
    return MovementGate::MeleeLock;
  }

  if (throws_a_blow_seen_from_the_ground(entity)) {
    return MovementGate::MidBlow;
  }

  if (registry && unit->spawn_type == Game::Units::SpawnType::SkeletonSwordsman) {
    auto const* undead =
        registry->try_get<Engine::Core::UndeadComponent>(entity.get_id());
    if (undead && undead->bridge_rush.winding_up()) {
      return MovementGate::RushWindup;
    }
  }

  auto const* builder_prod =
      entity.get_component<Engine::Core::BuilderProductionComponent>();
  if (builder_prod != nullptr && builder_prod->bypass_movement_active) {
    return MovementGate::BuilderBypass;
  }

  return MovementGate::RouteFollowing;
}

} // namespace Game::Systems
