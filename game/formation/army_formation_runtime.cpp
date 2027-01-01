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

// Whether everybody can stand at the goal in the place he marches in.
auto fits_at_the_goal(const ArmyFormation& formation) -> bool {
  ArmyFormationLayout shape;
  shape.slot_list = formation.slot_list;
  ArmyFormationRequest request;
  request.anchor = formation.goal();
  request.facing = formation.goal_facing;
  return ArmyFormationPlanner::fits(shape, request);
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
      // A yielding centre opens gaps on purpose. Pulling a wing into one
      // breaks the line before the order to wheel.
      if (gap.band == BattleBand::CrescentCentre &&
          slot.band == BattleBand::CrescentWing && !formation.manoeuvre.wheel_ordered) {
        continue;
      }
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
  bool const arriving = March::is_arriving(*formation);
  if (arriving) {
    plan.bend_to_ground();
  }
  // Once it is close the army stays on its way as long as that leads there.
  constexpr float k_same_goal_metres = 0.5F;
  bool const same_goal =
      (plan.anchor - formation->goal()).length() <= k_same_goal_metres;
  auto way = arriving && same_goal ? formation->route : std::vector<QVector3D>{};
  March::Frame const here{formation->anchor, formation->facing};
  auto const under_the_troops = March::assemble(
      plan, troops, formation->facing, formation->options.preserve_member_order);
  registry.apply_plan(id, plan);
  March::set_out(world, *formation, arriving ? here : under_the_troops, std::move(way));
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
    bool const arrived_before = March::is_arriving(formation);
    if (formation.has_vacancy() && !anyone_in_melee(*world, formation)) {
      reform(*world, id);
    }
    close_files(formation);
    Manoeuvre::update(*world, formation, delta_time);
    March::advance(*world, formation, delta_time);
    if (March::is_arriving(formation) && !arrived_before &&
        !fits_at_the_goal(formation)) {
      reform(*world, id);
    }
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
