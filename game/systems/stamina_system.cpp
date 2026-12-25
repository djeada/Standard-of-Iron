#include "stamina_system.h"

#include <algorithm>

#include "../core/component_gameplay.h"
#include "../core/system_context.h"
#include "../core/world.h"
#include "../core/world_spatial_index.h"
#include "../units/spawn_type.h"
#include "../units/troop_type.h"
#include "combat_system/target_rules.h"
#include "defensive_unit_layout_service.h"
#include "rpg_combat_system/body_wounds.h"
#include "troop_profile_service.h"

namespace Game::Systems {

namespace {

// As far as a commander led in person can lock on to an enemy.
constexpr float k_foe_near = 20.0F;

[[nodiscard]] auto foe_near(Engine::Core::SystemContext& context,
                            const Engine::Core::Entity& fighter,
                            int owner_id) -> bool {
  auto const* stands = fighter.get_component<Engine::Core::TransformComponent>();
  if (stands == nullptr) {
    return false;
  }
  using Index = Engine::Core::WorldSpatialIndex;
  auto& index = context.spatial_index();
  index.refresh(context.world());
  bool found = false;
  index.for_each_in_radius(
      stands->position.x,
      stands->position.z,
      k_foe_near,
      [&](const Index::Entry& other) {
        found = found ||
                (other.is(Index::k_alive) && !other.is(Index::k_building) &&
                 Combat::may_attack(owner_id,
                                    context.world().get_entity(other.id),
                                    {.intent = Combat::EngagementIntent::AutoAcquired,
                                     .allow_buildings = false}));
      });
  return found;
}

// Running costs a soldier his breath. A commander led in person only pays for it
// where he may have to fight, so that he can cross a city in one go.
[[nodiscard]] auto running_costs_breath(Engine::Core::SystemContext& context,
                                        const Engine::Core::Entity& runner,
                                        int owner_id) -> bool {
  auto const* commander = runner.get_component<Engine::Core::CommanderComponent>();
  return commander == nullptr || !commander->fpv_controlled ||
         foe_near(context, runner, owner_id);
}

[[nodiscard]] auto has_locomotion_intent(
    const Engine::Core::MotionPresentationComponent* motion,
    const Engine::Core::MovementComponent* movement) noexcept -> bool {
  if (motion != nullptr && motion->initialized) {
    return motion->has_locomotion();
  }
  if (motion != nullptr && motion->has_locomotion()) {
    return true;
  }
  return movement != nullptr && ((movement->get_vx() * movement->get_vx() +
                                  movement->get_vz() * movement->get_vz()) > 1.0e-5F ||
                                 movement->get_has_target());
}
// A torso wound starves the breath a fighter gets back.
void regenerate_stamina(const Engine::Core::Entity& fighter,
                        Engine::Core::StaminaComponent& stamina,
                        float delta_time) {
  stamina.refund(stamina.regen_rate * delta_time *
                 Game::Systems::RpgCombat::wound_penalty(
                     fighter, Engine::Core::BodyRegion::Torso));
}

} // namespace

void StaminaSystem::run(Engine::Core::SystemContext& context) {
  const float delta_time = context.delta_time();

  for (auto [entity, stamina_ref, unit_ref] :
       context.entity_view<Engine::Core::StaminaComponent,
                           const Engine::Core::UnitComponent>()) {
    auto* stamina = &stamina_ref;
    const auto* unit = &unit_ref;

    if (unit->health <= 0) {
      stamina->is_running = false;
      continue;
    }

    if (!Game::Units::can_use_run_mode(unit->spawn_type)) {
      stamina->is_running = false;
      stamina->run_requested = false;
      continue;
    }

    if (stamina->regen_delay_remaining > 0.0F) {
      stamina->regen_delay_remaining =
          std::max(0.0F, stamina->regen_delay_remaining - delta_time);
    }

    const auto* motion =
        entity.get_component<Engine::Core::MotionPresentationComponent>();
    const auto* movement = entity.get_component<Engine::Core::MovementComponent>();
    const bool is_moving = has_locomotion_intent(motion, movement);

    bool const wants_run = stamina->run_requested && is_moving &&
                           !DefensiveUnitLayoutService::is_active(entity);
    stamina->is_running =
        wants_run && (stamina->is_running || stamina->can_start_running());
    if (stamina->is_running && running_costs_breath(context, entity, unit->owner_id)) {
      stamina->drain(stamina->depletion_rate * delta_time);
      stamina->is_running = stamina->has_stamina();
    } else if (stamina->regen_delay_remaining <= 0.0F) {
      regenerate_stamina(entity, *stamina, delta_time);
    }
  }
}

auto StaminaSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<UnitComponent,
                                     TransformComponent,
                                     CommanderComponent,
                                     BuildingComponent,
                                     PendingRemovalComponent,
                                     MotionPresentationComponent,
                                     MovementComponent,
                                     UnitLayoutStateComponent>{},
                               Writes<StaminaComponent>{});
}

} // namespace Game::Systems
