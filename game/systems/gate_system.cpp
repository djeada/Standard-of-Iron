#include "gate_system.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "../audio/cue_ids.h"
#include "../core/component_combat.h"
#include "../core/component_commander.h"
#include "../core/component_gameplay.h"
#include "../core/duellist.h"
#include "../core/entity.h"
#include "../core/event_manager.h"
#include "../core/wall_walk_geometry.h"
#include "../core/world.h"
#include "../units/spawn_type.h"
#include "core/ambient_session.h"
#include "duel/champions_gate.h"
#include "owner_registry.h"
#include "systems/navigation/arena_gates.h"
#include "systems/navigation/gate_service.h"

namespace Game::Systems {

namespace {

using Engine::Core::GateComponent;
using Engine::Core::PendingRemovalComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;

constexpr float k_occupancy_margin = 0.6F;

// The doors are barred when an enemy comes this close, and stay barred until he is
// clearly gone. Without the margin and the wait a raider pacing on the line swung them
// open and shut all day, and the men behind them never got out.
constexpr float k_barred_radius = 12.0F;
constexpr float k_unbarred_radius = 15.0F;
constexpr float k_barred_seconds = 3.0F;

// How long the doors wait for the next man of a column marching out past an enemy.
constexpr float k_sally_hold_seconds = 1.0F;

struct GateRecord {
  GateComponent* gate{nullptr};
  float center_x{0.0F};
  float center_z{0.0F};
  float rotation_y{0.0F};
  float occupancy_half_x{0.0F};
  float occupancy_half_z{0.0F};
  int owner_id{0};
  float enemy_radius{0.0F};
  bool wants_open{false};
  bool occupied{false};
  bool enemy_at_gate{false};
  // A company its player has sent through this gate is at the doors.
  bool ordered_through{false};
};

auto movement_intends_to_cross(const GateRecord& gate,
                               const TransformComponent& transform,
                               const Engine::Core::MovementComponent& movement)
    -> bool {
  if (!movement.get_has_target()) {
    return false;
  }

  auto const [target_x, target_z] = movement.get_destination();
  bool const spans_x = GateComponent::spans_x_axis(gate.rotation_y);
  float const from_across = spans_x ? transform.position.z - gate.center_z
                                    : transform.position.x - gate.center_x;
  float const to_across = spans_x ? target_z - gate.center_z : target_x - gate.center_x;
  if (from_across * to_across > 0.0F || std::abs(from_across - to_across) < 0.001F) {
    return false;
  }

  float const t = from_across / (from_across - to_across);
  float const crossing_along =
      spans_x ? transform.position.x + (target_x - transform.position.x) * t
              : transform.position.z + (target_z - transform.position.z) * t;
  float const gate_along = spans_x ? gate.center_x : gate.center_z;
  return std::abs(crossing_along - gate_along) <= WallWalk::k_gatehouse.passage_half;
}

auto route_leads_through(const GateRecord& gate,
                         const TransformComponent& transform,
                         const Engine::Core::MovementComponent& movement) -> bool {
  bool const spans_x = GateComponent::spans_x_axis(gate.rotation_y);
  float const gate_along = spans_x ? gate.center_x : gate.center_z;
  float const gate_across = spans_x ? gate.center_z : gate.center_x;
  float along = spans_x ? transform.position.x : transform.position.z;
  float across = (spans_x ? transform.position.z : transform.position.x) - gate_across;
  for (auto const& [at, distance] : movement.get_route().corners_ahead()) {
    float const next_along = spans_x ? at.x : at.z;
    float const next_across = (spans_x ? at.z : at.x) - gate_across;
    if (across * next_across < 0.0F) {
      float const t = across / (across - next_across);
      if (std::abs(along + (next_along - along) * t - gate_along) <=
          WallWalk::k_gatehouse.passage_half) {
        return true;
      }
    }
    along = next_along;
    across = next_across;
  }
  return false;
}

// Men who chase or stand guard on their own account do not open a barred gate. An order
// from the player does: he can see who is outside.
auto under_players_order(const Engine::Core::World& world,
                         const OwnerRegistry& owners,
                         Engine::Core::EntityID entity_id,
                         int owner_id) -> bool {
  if (!owners.is_player(owner_id)) {
    return false;
  }
  if (const auto* attack =
          world.try_get<Engine::Core::AttackTargetComponent>(entity_id)) {
    return attack->is_player_command;
  }
  const auto* order =
      world.try_get<Engine::Core::PlayerOrderIntentComponent>(entity_id);
  return order != nullptr && order->kind != Engine::Core::PlayerOrderIntentKind::None;
}

auto derive_state(const GateComponent& gate, bool opening) -> GateComponent::State {
  if (gate.open_amount >= 1.0F) {
    return GateComponent::State::Open;
  }
  if (gate.open_amount <= 0.0F) {
    return GateComponent::State::Closed;
  }
  return opening ? GateComponent::State::Opening : GateComponent::State::Closing;
}

} // namespace

void GateSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  auto gate_view =
      world
          ->entity_view<GateComponent, const TransformComponent, const UnitComponent>();
  if (gate_view.empty()) {
    GateService::clear_blockers();
    return;
  }

  std::vector<GateRecord> gates;
  gates.reserve(gate_view.candidate_count());

  for (auto [gate_entity, gate_component, transform_component, unit_component] :
       gate_view) {
    Engine::Core::Entity* entity = &gate_entity;
    auto* gate = &gate_component;
    const auto* transform = &transform_component;
    const auto* unit = &unit_component;
    if (entity->has_component<PendingRemovalComponent>() || unit->health <= 0) {
      continue;
    }

    const auto passage = GateService::passage_extent(transform->rotation.y);
    const bool spans_x = GateComponent::spans_x_axis(transform->rotation.y);
    const float along_margin = spans_x ? k_occupancy_margin : 0.0F;
    const float across_margin = spans_x ? 0.0F : k_occupancy_margin;
    gates.push_back(GateRecord{
        .gate = gate,
        .center_x = transform->position.x,
        .center_z = transform->position.z,
        .rotation_y = transform->rotation.y,
        .occupancy_half_x = passage.half_x + along_margin,
        .occupancy_half_z = passage.half_z + across_margin,
        .owner_id = unit->owner_id,
        .enemy_radius = gate->bar_timer > 0.0F ? k_unbarred_radius : k_barred_radius});
  }

  if (gates.empty()) {
    GateService::clear_blockers();
    return;
  }

  const auto& owners = *Game::Session::services_for(*world).owners;
  // Whoever has got out over the stands is let in again by any gate.
  auto const sand = ArenaGates::middle_of_the_sand(*world);
  for (auto [entity_id, unit_component, transform_component] :
       world->view<const UnitComponent, const TransformComponent>()) {
    if (world->has<PendingRemovalComponent>(entity_id)) {
      continue;
    }

    const auto* unit = &unit_component;
    const auto* transform = &transform_component;
    const bool wagon = unit->spawn_type == Game::Units::SpawnType::SupplyWagon;
    if (unit->health <= 0 ||
        (!wagon && !Game::Units::is_troop_spawn(unit->spawn_type))) {
      continue;
    }

    auto const* movement = world->try_get<Engine::Core::MovementComponent>(entity_id);

    bool const goes_over_a_wall =
        world->has<Engine::Core::WallWalkerComponent>(entity_id);
    PlanarPoint const at{.x = transform->position.x, .z = transform->position.z};
    auto const mark = Duel::mark_of(world->registry(), entity_id);

    for (auto& record : gates) {
      if (record.ordered_through && record.occupied && record.enemy_at_gate) {
        continue;
      }

      const float dx = transform->position.x - record.center_x;
      const float dz = transform->position.z - record.center_z;
      // The arena opens a gate to whoever comes in by it to fight, whoever holds it,
      // and to nobody who would leave.
      PlanarPoint const doors{.x = record.center_x, .z = record.center_z};
      const bool makes_his_entrance =
          (mark && Duel::has_still_to_pass(*mark, at, doors)) ||
          (sand && planar_dot(at - doors, doors - *sand) > 0.0F);
      const bool served =
          makes_his_entrance ||
          GateService::serves_owner(*world, record.owner_id, unit->owner_id);
      if (wagon) {
        // The convoy follows a fixed road. Its transform is the cart axle,
        // several metres behind the horse. Reserve the passage for the
        // whole team so the doors cannot swing through it during a pursuit.
        if (served) {
          const bool spans_x = GateComponent::spans_x_axis(record.rotation_y);
          const float along = std::abs(spans_x ? dx : dz);
          const float across = std::abs(spans_x ? dz : dx);
          if (along <= WallWalk::k_gatehouse.passage_half &&
              across <= record.gate->trigger_radius) {
            record.occupied = true;
          }
        }
        continue;
      }
      if (!served) {
        if (!record.enemy_at_gate && unit->owner_id > 0 &&
            !Game::Units::is_siege_engine_spawn(unit->spawn_type) &&
            owners.are_enemies(record.owner_id, unit->owner_id) &&
            (dx * dx) + (dz * dz) <= record.enemy_radius * record.enemy_radius) {
          record.enemy_at_gate = true;
        }
        continue;
      }
      if (goes_over_a_wall) {
        continue;
      }

      auto const* commander =
          world->try_get<Engine::Core::CommanderComponent>(entity_id);
      const bool player_walking = commander != nullptr && commander->fpv_controlled &&
                                  commander->fpv_motion_requested;
      const bool loitering = !player_walking && !makes_his_entrance &&
                             movement != nullptr && !movement->is_under_way();
      const float radius = record.gate->trigger_radius;
      if (!loitering && (dx * dx) + (dz * dz) <= radius * radius) {
        record.wants_open = true;
        if (!record.ordered_through && movement != nullptr &&
            under_players_order(*world, owners, entity_id, unit->owner_id) &&
            (movement_intends_to_cross(record, *transform, *movement) ||
             route_leads_through(record, *transform, *movement))) {
          record.ordered_through = true;
        }
      }

      if (!record.wants_open && movement != nullptr &&
          movement_intends_to_cross(record, *transform, *movement)) {
        record.wants_open = true;
      }

      if (std::abs(dx) <= record.occupancy_half_x &&
          std::abs(dz) <= record.occupancy_half_z) {
        record.occupied = true;
      }
    }
  }

  for (auto& record : gates) {
    auto& gate = *record.gate;

    bool target_open = false;
    switch (gate.manual_mode) {
    case GateComponent::ManualMode::ForcedOpen:
      target_open = true;
      break;
    case GateComponent::ManualMode::ForcedClosed:

      target_open = record.occupied;
      break;
    case GateComponent::ManualMode::Automatic: {
      const bool was_barred = gate.bar_timer > 0.0F;
      gate.bar_timer = record.enemy_at_gate
                           ? k_barred_seconds
                           : std::max(0.0F, gate.bar_timer - delta_time);
      const bool barred = gate.bar_timer > 0.0F;
      if (barred) {
        record.wants_open = record.ordered_through;
        if (!was_barred) {
          gate.hold_timer = 0.0F;
        }
      }
      if (record.wants_open || (record.occupied && !barred)) {
        gate.hold_timer = barred ? k_sally_hold_seconds : gate.hold_open_seconds;
      } else {
        gate.hold_timer = std::max(0.0F, gate.hold_timer - delta_time);
      }
      target_open = record.wants_open || record.occupied || gate.hold_timer > 0.0F;
      break;
    }
    }

    if (gate.manual_mode != GateComponent::ManualMode::Automatic) {
      gate.hold_timer = 0.0F;
      gate.bar_timer = 0.0F;
    }

    const float speed = target_open ? gate.open_speed : gate.close_speed;
    const float step = std::max(speed, 0.01F) * delta_time;
    const float previous = gate.open_amount;
    gate.open_amount = target_open ? std::min(1.0F, gate.open_amount + step)
                                   : std::max(0.0F, gate.open_amount - step);
    const GateComponent::State previous_state = gate.state;
    gate.state = derive_state(gate, gate.open_amount >= previous);

    if (gate.state != previous_state) {
      const char* cue_id = nullptr;
      if (gate.state == GateComponent::State::Opening) {
        cue_id = sand ? Audio::Cue::k_arena_gate_open : Audio::Cue::k_build_gate_open;
      } else if (gate.state == GateComponent::State::Closing) {
        cue_id = sand ? Audio::Cue::k_arena_gate_close : Audio::Cue::k_build_gate_close;
      }
      if (cue_id != nullptr) {
        auto cue = Engine::Core::AudioCueEvent::for_owner(record.owner_id, cue_id);
        cue.at(record.center_x, 0.0F, record.center_z);
        Engine::Core::EventManager::instance().publish(cue);
      }
    }
  }

  GateService::refresh_blockers(*world);
}

auto GateSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<TransformComponent,
                                     UnitComponent,
                                     CommanderComponent,
                                     MovementComponent,
                                     PlayerOrderIntentComponent,
                                     AttackTargetComponent,
                                     WallWalkerComponent,
                                     DuellistComponent,
                                     PendingRemovalComponent>{},
                               Writes<GateComponent>{});
}

} // namespace Game::Systems
