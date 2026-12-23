#include "target_rules.h"

#include "../../core/ambient_session.h"
#include "../../core/component_combat.h"
#include "../../core/component_core.h"
#include "../../core/component_economy.h"
#include "../../core/component_gameplay.h"
#include "../../core/component_structures.h"
#include "../../core/entity.h"
#include "../../core/world.h"
#include "../../units/spawn_type.h"
#include "../owner_registry.h"

namespace Game::Systems::Combat {

auto is_building(const Engine::Core::Entity* entity) -> bool {
  return entity != nullptr && entity->has_component<Engine::Core::BuildingComponent>();
}

auto attacks_structures_only(const Engine::Core::UnitComponent& attacker) -> bool {
  return attacker.attacks_structures_only();
}

auto query_for(const Engine::Core::UnitComponent* attacker,
               TargetQuery query) -> TargetQuery {
  if (attacker != nullptr && attacks_structures_only(*attacker)) {
    query.allow_troops = false;
  }
  return query;
}

auto is_passive_wildlife_target(Engine::Core::Entity* target) -> bool {
  if (target == nullptr) {
    return false;
  }
  const auto* wildlife = target->get_component<Engine::Core::WildlifeComponent>();
  return (wildlife != nullptr) && !wildlife->is_hostile();
}

// A flock is somebody's living. No soldier butchers it for brushing past him.
auto is_livestock(Engine::Core::Entity* target) -> bool {
  const auto* wildlife = target->get_component<Engine::Core::WildlifeComponent>();
  return wildlife != nullptr && wildlife->species == Game::Wildlife::Species::Sheep;
}

auto owners_are_hostile(const OwnerRegistry& owners, int owner_a, int owner_b) -> bool {
  return owner_a != owner_b && !owners.are_allies(owner_a, owner_b);
}

auto evaluate_target(Engine::Core::Entity* target,
                     bool owners_are_hostile,
                     TargetQuery query) -> TargetRefusal {
  if (target == nullptr) {
    return TargetRefusal::NoTarget;
  }
  if (target->has_component<Engine::Core::PendingRemovalComponent>()) {
    return TargetRefusal::NoTarget;
  }

  const auto* unit = target->get_component<Engine::Core::UnitComponent>();
  if ((unit == nullptr) || (unit->health <= 0)) {
    return TargetRefusal::NoTarget;
  }

  if (!owners_are_hostile) {
    return TargetRefusal::SelfOrAllied;
  }

  if (!query.allow_buildings && is_building(target)) {
    return TargetRefusal::Structure;
  }
  if (!query.allow_troops && !is_building(target)) {
    return TargetRefusal::NotAStructure;
  }

  if (query.intent == EngagementIntent::AutoAcquired &&
      is_passive_wildlife_target(target) && (!query.in_reach || is_livestock(target))) {
    return TargetRefusal::Passive;
  }

  if (is_warded_structure(target)) {
    return TargetRefusal::Warded;
  }

  return TargetRefusal::None;
}

auto is_warded_structure(Engine::Core::Entity* target) -> bool {
  if (!is_building(target)) {
    return false;
  }
  const auto* capture = target->get_component<Engine::Core::CaptureComponent>();
  return capture != nullptr && capture->capture_blocked;
}

auto evaluate_target(const OwnerRegistry& owners,
                     int attacker_owner_id,
                     Engine::Core::Entity* target,
                     TargetQuery query) -> TargetRefusal {
  const auto* unit = target != nullptr
                         ? target->get_component<Engine::Core::UnitComponent>()
                         : nullptr;
  const bool hostile =
      unit != nullptr && owners_are_hostile(owners, attacker_owner_id, unit->owner_id);
  const TargetRefusal refusal = evaluate_target(target, hostile, query);
  if (refusal == TargetRefusal::None && concealed_from(target, attacker_owner_id)) {
    return TargetRefusal::Concealed;
  }
  return refusal;
}

auto concealed_from(const Engine::Core::Entity* target, int viewer_owner_id) -> bool {
  const auto* cover = target != nullptr
                          ? target->get_component<Engine::Core::ForestCoverComponent>()
                          : nullptr;
  return cover != nullptr && cover->hidden_from(viewer_owner_id);
}

auto evaluate_target(int attacker_owner_id,
                     Engine::Core::Entity* target,
                     TargetQuery query) -> TargetRefusal {
  return evaluate_target(OwnerRegistry::instance(), attacker_owner_id, target, query);
}

auto may_attack(const OwnerRegistry& owners,
                int attacker_owner_id,
                Engine::Core::Entity* target,
                TargetQuery query) -> bool {
  return evaluate_target(owners, attacker_owner_id, target, query) ==
         TargetRefusal::None;
}

auto may_attack(int attacker_owner_id,
                Engine::Core::Entity* target,
                TargetQuery query) -> bool {
  return evaluate_target(attacker_owner_id, target, query) == TargetRefusal::None;
}

auto may_attack(const Engine::Core::UnitComponent* attacker,
                Engine::Core::Entity* target,
                TargetQuery query) -> bool {
  return attacker != nullptr &&
         may_attack(attacker->owner_id, target, query_for(attacker, query));
}

auto collect_hostile_contacts(const Engine::Core::World& world,
                              int owner_id) -> std::vector<Engine::Core::Entity*> {
  const auto& owners = *Game::Session::services_for(world).owners;
  std::vector<Engine::Core::Entity*> result;
  result.reserve(world.entity_count());
  world.for_each_entity([&](Engine::Core::Entity& entity) {
    if (evaluate_target(owners,
                        owner_id,
                        &entity,
                        {.intent = EngagementIntent::AutoAcquired,
                         .allow_buildings = true}) == TargetRefusal::None) {
      result.push_back(&entity);
    }
  });
  return result;
}

auto target_refusal_key(TargetRefusal refusal) -> std::string_view {
  switch (refusal) {
  case TargetRefusal::None:
    return "valid";
  case TargetRefusal::NoTarget:
    return "no_target";
  case TargetRefusal::SelfOrAllied:
    return "self_or_allied";
  case TargetRefusal::Passive:
    return "passive";
  case TargetRefusal::Structure:
    return "structure";
  case TargetRefusal::Warded:
    return "warded";
  case TargetRefusal::NotAStructure:
    return "not_a_structure";
  case TargetRefusal::Concealed:
    return "concealed";
  }
  return "no_target";
}

} // namespace Game::Systems::Combat
