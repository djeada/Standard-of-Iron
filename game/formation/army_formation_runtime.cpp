#include <algorithm>
#include <utility>
#include <vector>

#include "../core/component_combat.h"
#include "../core/component_gameplay.h"
#include "../core/entity.h"
#include "../core/world.h"
#include "army_formation_ambient.h"
#include "army_formation_cohesion.h"
#include "army_formation_manoeuvre.h"
#include "army_formation_march.h"
#include "army_formation_planner.h"
#include "army_formation_registry.h"

namespace Game::Formation {

namespace {

auto formation_of(const Engine::Core::Entity& entity) -> const ArmyFormation* {
  const auto& registry = ambient_formation_registry();
  return registry.find(registry.group_of(entity.get_id()));
}

void dismiss_the_dead(Engine::Core::World& world, ArmyFormationRegistry& registry) {
  for (auto const id : registry.group_ids()) {
    for (auto const member : registry.members_of(id)) {
      const auto* unit = world.try_get<Engine::Core::UnitComponent>(member);
      if (unit == nullptr || unit->health <= 0) {
        registry.remove_member(member);
      }
    }
  }
}

auto anyone_in_melee(Engine::Core::World& world,
                     const ArmyFormation& formation) -> bool {
  return std::ranges::any_of(formation.members, [&](EntityID member) {
    const auto* attack = world.try_get<Engine::Core::AttackComponent>(member);
    return attack != nullptr && attack->in_melee_lock;
  });
}

// In the thick of it nobody re-forms, but the nearest man behind a gap steps up
// into it.
void close_files(ArmyFormation& formation) {
  for (auto& gap : formation.slot_list) {
    auto const steps_away = [&gap](const FormationSlot& slot) {
      return (slot.local_offset - gap.local_offset).lengthSquared();
    };
    FormationSlot* behind = nullptr;
    for (auto& slot : formation.slot_list) {
      if (slot.is_occupied() && slot.rank > gap.rank &&
          (behind == nullptr || steps_away(slot) < steps_away(*behind))) {
        behind = &slot;
      }
    }
    if (!gap.is_occupied() && behind != nullptr) {
      std::swap(gap.occupant, behind->occupant);
    }
  }
}

} // namespace

auto ArmyFormationRuntime::damage_taken_multiplier(const Engine::Core::Entity& entity)
    -> float {
  const auto* formation = formation_of(entity);
  return formation == nullptr ? 1.0F : Cohesion::damage_taken_multiplier(*formation);
}

auto ArmyFormationRuntime::give_ground_velocity(const Engine::Core::Entity& entity)
    -> QVector3D {
  const auto* formation = formation_of(entity);
  return formation == nullptr ? QVector3D()
                              : Manoeuvre::give_ground_velocity(*formation, entity);
}

auto ArmyFormationRuntime::holds_for_manoeuvre(const Engine::Core::Entity& entity)
    -> bool {
  const auto* formation = formation_of(entity);
  return formation != nullptr &&
         Manoeuvre::holds_for_manoeuvre(*formation, entity.get_id());
}

auto ArmyFormationRuntime::reform(Engine::Core::World& world,
                                  FormationGroupID id) -> bool {
  auto& registry = ArmyFormationRegistry::for_world(world);
  auto* formation = registry.find(id);
  if (formation == nullptr) {
    return false;
  }
  ArmyFormationRequest request;
  request.members = formation->members;
  request.anchor = formation->goal();
  request.facing = formation->goal_facing;
  request.frontage = formation->requested_frontage;
  request.spacing = formation->requested_spacing;
  request.intent = formation->intent;
  request.doctrine = formation->doctrine;
  request.options = formation->options;

  auto const troops = ArmyFormationPlanner::collect_members(world, formation->members);
  auto plan = ArmyFormationPlanner::plan(troops, request);
  if (!plan.valid) {
    std::erase_if(formation->slot_list, std::not_fn(&FormationSlot::is_occupied));
    return false;
  }
  auto const start = March::assemble(
      plan, troops, formation->facing, formation->options.preserve_member_order);
  registry.apply_plan(id, plan);
  March::set_out(world, *formation, start);
  return true;
}

void ArmyFormationRuntime::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }
  auto& registry = ArmyFormationRegistry::for_world(*world);
  dismiss_the_dead(*world, registry);
  for (auto const id : registry.group_ids()) {
    auto& formation = *registry.find(id);
    if (formation.has_vacancy() && !anyone_in_melee(*world, formation)) {
      reform(*world, id);
    }
    close_files(formation);
    Manoeuvre::update(*world, formation, delta_time);
    March::advance(*world, formation, delta_time);
    Cohesion::measure(*world, formation);
  }
}

auto ArmyFormationRuntime::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<UnitComponent,
                                     TransformComponent,
                                     MovementComponent,
                                     StaminaComponent,
                                     CommanderComponent,
                                     BuilderProductionComponent,
                                     AttackComponent,
                                     AttackTargetComponent,
                                     ElephantComponent,
                                     HoldModeComponent,
                                     GuardModeComponent>{},
                               Writes<>{});
}

} // namespace Game::Formation
