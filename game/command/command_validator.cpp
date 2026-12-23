#include "command_validator.h"

#include <algorithm>
#include <unordered_set>

#include "../core/component_commander.h"
#include "../core/world.h"
#include "../session/session_context.h"
#include "../systems/combat_system/combat_utils.h"
#include "../systems/combat_system/target_rules.h"
#include "../systems/economy/marketplace_system.h"
#include "../systems/economy/nation_economy_system.h"
#include "../systems/economy/nation_recruitment.h"
#include "../systems/economy/production_system_shared_site.h"
#include "../systems/owner_registry.h"
#include "../systems/recruitment_rules.h"
#include "../units/spawn_type.h"

namespace Game::Command {

namespace {

auto owners_for(Engine::Core::World& world) -> Game::Systems::OwnerRegistry& {
  return Game::Session::session_for(world).owners();
}

auto is_commandable(Engine::Core::World& world,
                    Engine::Core::EntityID id,
                    int owner_id) -> bool {
  auto* entity = world.get_entity(id);
  if (entity == nullptr) {
    return false;
  }
  const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  return unit != nullptr && unit->health > 0 && unit->owner_id == owner_id;
}

auto filter_subjects(Engine::Core::World& world,
                     int owner_id,
                     std::vector<Engine::Core::EntityID>& units) -> bool {
  units.erase(std::remove_if(units.begin(),
                             units.end(),
                             [&](Engine::Core::EntityID id) {
                               return !is_commandable(world, id, owner_id);
                             }),
              units.end());
  return !units.empty();
}

auto validate_construction(Engine::Core::World& world,
                           int owner_id,
                           StartConstruction& order) -> Rejection {
  using namespace Game::Systems::ProductionTasks;
  const int required = siege_crew_required(order.construction_type);
  if (required == 0) {
    return filter_subjects(world, owner_id, order.units) ? Rejection::None
                                                         : Rejection::NoSubjects;
  }
  int available = 0;
  std::unordered_set<Engine::Core::EntityID> seen;
  std::erase_if(order.units, [&](Engine::Core::EntityID id) {
    if (!seen.insert(id).second) {
      return true;
    }
    const int men = available_siege_builders(world, id, owner_id);
    available += men;
    return men == 0;
  });
  return available < required ? Rejection::InsufficientSiegeCrew : Rejection::None;
}

auto building_owner(Engine::Core::World& world,
                    Engine::Core::EntityID id) -> const Engine::Core::UnitComponent* {
  return world.try_get<Engine::Core::UnitComponent>(id);
}

auto is_committed_skirmisher_move(Engine::Core::Entity* entity, Source source) -> bool {
  if (source != Source::AI || entity == nullptr) {
    return false;
  }
  auto const* unit = entity->get_component<Engine::Core::UnitComponent>();
  return unit != nullptr && Game::Units::is_skirmisher_spawn(unit->spawn_type) &&
         Game::Systems::Combat::suppresses_opportunistic_combat(entity);
}

auto validate_move(Engine::Core::World& world,
                   int owner_id,
                   Source source,
                   Move& payload) -> Rejection {
  bool const one_spot = payload.targets.size() == 1U;
  if (!one_spot && payload.targets.size() != payload.units.size()) {
    return Rejection::MalformedPayload;
  }

  std::vector<Engine::Core::EntityID> kept_units;
  std::vector<QVector3D> kept_targets;
  std::vector<float> kept_facings;
  kept_units.reserve(payload.units.size());
  kept_targets.reserve(payload.units.size());
  kept_facings.reserve(payload.facing_angles.size());
  for (std::size_t i = 0; i < payload.units.size(); ++i) {
    auto const id = payload.units[i];
    if (!is_commandable(world, id, owner_id) ||
        world.has<Engine::Core::BuildingComponent>(id) ||
        is_committed_skirmisher_move(world.get_entity(id), source)) {
      continue;
    }
    kept_units.push_back(id);
    if (!one_spot) {
      kept_targets.push_back(payload.targets[i]);
    }
    if (i < payload.facing_angles.size()) {
      kept_facings.push_back(payload.facing_angles[i]);
    }
  }
  if (kept_units.empty()) {
    return Rejection::NoSubjects;
  }
  payload.units = std::move(kept_units);
  if (!one_spot) {
    payload.targets = std::move(kept_targets);
  }
  payload.facing_angles = std::move(kept_facings);
  return Rejection::None;
}

auto intent_for(Source source) -> Game::Systems::Combat::EngagementIntent {
  return source == Source::AI ? Game::Systems::Combat::EngagementIntent::AutoAcquired
                              : Game::Systems::Combat::EngagementIntent::Ordered;
}

auto validate_attack(Engine::Core::World& world,
                     int owner_id,
                     Source source,
                     AttackTarget& payload) -> Rejection {
  using Game::Systems::Combat::TargetRefusal;

  if (payload.sally && source != Source::AI) {
    return Rejection::NotPermittedForSource;
  }

  const auto ruling = Game::Systems::Combat::evaluate_target(
      owners_for(world),
      owner_id,
      world.get_entity(payload.target),
      {.intent = intent_for(source), .allow_buildings = true});

  switch (ruling) {
  case TargetRefusal::None:
    break;
  case TargetRefusal::NoTarget:
  case TargetRefusal::Concealed:
    return Rejection::DeadTarget;
  case TargetRefusal::SelfOrAllied:
    return Rejection::FriendlyTarget;
  case TargetRefusal::Passive:
  case TargetRefusal::Structure:
  case TargetRefusal::Warded:
  case TargetRefusal::NotAStructure:
    return Rejection::ProtectedTarget;
  }

  auto& units = payload.units;
  units.erase(
      std::remove_if(units.begin(),
                     units.end(),
                     [&](Engine::Core::EntityID id) {
                       auto* entity = world.get_entity(id);
                       const auto* unit =
                           entity != nullptr
                               ? entity->get_component<Engine::Core::UnitComponent>()
                               : nullptr;
                       return unit == nullptr ||
                              !Game::Units::can_use_attack_mode(unit->spawn_type) ||
                              is_committed_skirmisher_move(entity, source);
                     }),
      units.end());

  return filter_subjects(world, owner_id, units) ? Rejection::None
                                                 : Rejection::NoSubjects;
}

auto validate_building_order(Engine::Core::World& world,
                             int owner_id,
                             Engine::Core::EntityID building) -> Rejection {
  const auto* unit = building_owner(world, building);
  if (unit == nullptr || unit->health <= 0) {
    return Rejection::MissingBuilding;
  }
  if (unit->owner_id != owner_id) {
    return Rejection::NotOwnedBuilding;
  }
  return Rejection::None;
}

} // namespace

auto rejection_name(Rejection rejection) -> const char* {
  switch (rejection) {
  case Rejection::None:
    return "accepted";
  case Rejection::NoOwner:
    return "no-owner";
  case Rejection::NoSubjects:
    return "no-subjects";
  case Rejection::DeadTarget:
    return "dead-target";
  case Rejection::FriendlyTarget:
    return "friendly-target";
  case Rejection::MissingBuilding:
    return "missing-building";
  case Rejection::NotOwnedBuilding:
    return "not-owned-building";
  case Rejection::ProtectedTarget:
    return "protected-target";
  case Rejection::NotPermittedForSource:
    return "not-permitted-for-source";
  case Rejection::MalformedPayload:
    return "malformed-payload";
  case Rejection::InsufficientSiegeCrew:
    return "insufficient-siege-crew";
  }
  return "unknown";
}

auto validate(Engine::Core::World& world, const Command& command) -> Validation {
  Validation result;
  result.command = command;

  if (command.owner_id <= 0) {
    result.rejection = Rejection::NoOwner;
    return result;
  }

  const int owner_id = command.owner_id;

  if (command.source == Source::AI &&
      std::holds_alternative<DismantleStructure>(command.payload)) {
    result.rejection = Rejection::NotPermittedForSource;
    return result;
  }

  result.rejection = std::visit(
      [&](auto& payload) -> Rejection {
        using T = std::decay_t<decltype(payload)>;

        if constexpr (std::is_same_v<T, Move>) {
          return validate_move(world, owner_id, command.source, payload);
        } else if constexpr (std::is_same_v<T, AttackTarget>) {
          if (Game::Session::session_for(world).rules().economy_only()) {
            return Rejection::ProtectedTarget;
          }
          return validate_attack(world, owner_id, command.source, payload);
        } else if constexpr (std::is_same_v<T, Produce>) {
          if (!Game::Session::session_for(world).rules().allows(payload.product)) {
            return Rejection::NotPermittedForSource;
          }
          if (payload.cancel &&
              (!Game::Systems::is_temple_recruit(payload.product) ||
               payload.count != 1 || payload.toggle_repeat || payload.band_nation)) {
            return Rejection::MalformedPayload;
          }
          return validate_building_order(world, owner_id, payload.building);
        } else if constexpr (std::is_same_v<T, Research>) {
          const auto* economy = world.get_system<Game::Systems::NationEconomySystem>();
          return economy != nullptr &&
                         economy->research().can_start(
                             world, owner_id, payload.philosopher, payload.topic)
                     ? Rejection::None
                     : Rejection::NoSubjects;
        } else if constexpr (std::is_same_v<T, SetRallyPoint>) {
          return validate_building_order(world, owner_id, payload.building);
        } else if constexpr (std::is_same_v<T, DeliverCivilians>) {
          if (const auto ruling =
                  validate_building_order(world, owner_id, payload.barracks);
              ruling != Rejection::None) {
            return ruling;
          }
          return filter_subjects(world, owner_id, payload.units)
                     ? Rejection::None
                     : Rejection::NoSubjects;
        } else if constexpr (std::is_same_v<T, RepairStructure> ||
                             std::is_same_v<T, DismantleStructure>) {
          if (const auto ruling =
                  validate_building_order(world, owner_id, payload.structure);
              ruling != Rejection::None) {
            return ruling;
          }
          return filter_subjects(world, owner_id, payload.units)
                     ? Rejection::None
                     : Rejection::NoSubjects;
        } else if constexpr (std::is_same_v<T, StartConstruction>) {
          if (!Game::Systems::nation_may_build(
                  world, owner_id, payload.construction_type)) {
            return Rejection::NotPermittedForSource;
          }
          return validate_construction(world, owner_id, payload);
        } else if constexpr (std::is_same_v<T, PlaceBuilding>) {
          return Game::Systems::nation_may_build(world, owner_id, payload.building_type)
                     ? Rejection::None
                     : Rejection::NotPermittedForSource;
        } else if constexpr (std::is_same_v<T, Trade>) {

          return Rejection::None;
        } else if constexpr (std::is_same_v<T, AllyTribute>) {
          const auto& owners = Game::Session::session_for(world).owners();
          if (payload.amount <= 0 || payload.ally_owner == owner_id ||
              !owners.are_allies(owner_id, payload.ally_owner) ||
              (!(command.source == Source::AI && payload.request) &&
               !Game::Systems::MarketplaceSystem::owner_has_marketplace(world,
                                                                        owner_id))) {
            return Rejection::NoSubjects;
          }
          return Rejection::None;
        } else if constexpr (std::is_same_v<T, AllyCall>) {
          switch (Game::Systems::check_ally_call(
              world, owners_for(world), owner_id, payload.target, payload.kind)) {
          case Game::Systems::AllyCallProblem::None:
            return Rejection::None;
          case Game::Systems::AllyCallProblem::NoTarget:
            return Rejection::DeadTarget;
          case Game::Systems::AllyCallProblem::WrongSide:
            return payload.kind == Game::Systems::AllyCallKind::Attack
                       ? Rejection::FriendlyTarget
                       : Rejection::ProtectedTarget;
          case Game::Systems::AllyCallProblem::NotAStructure:
          case Game::Systems::AllyCallProblem::NoAiAllies:
            break;
          }
          return Rejection::NoSubjects;
        } else if constexpr (std::is_same_v<T, AllyAppealAnswer>) {
          const auto* appeal = Game::Session::session_for(world).alliance().open_appeal(
              payload.appeal_id);
          if (appeal == nullptr || appeal->to_owner != owner_id) {
            return Rejection::NoSubjects;
          }
          if (payload.accept &&
              appeal->kind == Game::Systems::AllyAppealKind::Resources &&
              !Game::Systems::MarketplaceSystem::owner_has_marketplace(world,
                                                                       owner_id)) {
            return Rejection::MissingBuilding;
          }
          return Rejection::None;
        } else if constexpr (std::is_same_v<T, Game::Systems::AllyTributeAnswer> ||
                             std::is_same_v<T, AIAllyCall> ||
                             std::is_same_v<T, Game::Systems::AllyCallAnswer> ||
                             std::is_same_v<T, Game::Systems::AllyAppeal> ||
                             std::is_same_v<T, AIAllyAppealReply> ||
                             std::is_same_v<T, SetGarrisonLeash>) {
          if (command.source != Source::AI || !owners_for(world).is_ai(owner_id)) {
            return Rejection::NotPermittedForSource;
          }
          if constexpr (std::is_same_v<T, Game::Systems::AllyTributeAnswer>) {
            return payload.giver == owner_id ? Rejection::None
                                             : Rejection::MalformedPayload;
          } else if constexpr (std::is_same_v<T, Game::Systems::AllyCallAnswer>) {
            return payload.ally == owner_id ? Rejection::None
                                            : Rejection::MalformedPayload;
          } else if constexpr (std::is_same_v<T, Game::Systems::AllyAppeal>) {
            return payload.from_ally == owner_id ? Rejection::None
                                                 : Rejection::MalformedPayload;
          } else if constexpr (std::is_same_v<T, AIAllyAppealReply>) {
            return payload.reply.from_ally == owner_id ? Rejection::None
                                                       : Rejection::MalformedPayload;
          }
          return Rejection::None;
        } else if constexpr (std::is_same_v<T, UseCommanderAbility>) {
          if (!is_commandable(world, payload.commander, owner_id)) {
            return Rejection::NoSubjects;
          }
          auto* entity = world.get_entity(payload.commander);
          return entity->template get_component<Engine::Core::CommanderComponent>() !=
                         nullptr
                     ? Rejection::None
                     : Rejection::NoSubjects;
        } else {
          if constexpr (std::is_same_v<T, PlaceWallPlan>) {
            if (payload.tower &&
                !Game::Systems::nation_may_build(world, owner_id, "defense_tower")) {
              return Rejection::NotPermittedForSource;
            }
          }
          return filter_subjects(world, owner_id, payload.units)
                     ? Rejection::None
                     : Rejection::NoSubjects;
        }
      },
      result.command.payload);

  return result;
}

} // namespace Game::Command
