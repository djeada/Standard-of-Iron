#include "production_behavior.h"

#include <QDebug>

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../../../core/ownership_constants.h"
#include "../../economy/civilian_delivery_system.h"
#include "../../economy/production_service.h"
#include "../../nation_registry.h"
#include "../../troop_profile_service.h"
#include "../ai_base_manager.h"
#include "../ai_doctrine_catalog.h"
#include "../ai_doctrine_rules.h"
#include "../ai_utils.h"
#include "systems/ai_system/ai_types.h"
#include "units/commander_catalog.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace Game::Systems::AI {

namespace {
constexpr float k_rally_tolerance_sq = 4.0F;

[[nodiscard]] auto is_recruitable_from(const Game::Systems::Nation& nation,
                                       const Game::Systems::TroopType& troop,
                                       Game::Units::SpawnType building) -> bool {
  if (Game::Units::is_commander_troop(troop.unit_type) || !troop.recruitable) {
    return false;
  }

  return nation.recruiting_building(troop.unit_type) == building;
}

[[nodiscard]] auto roster_allows(const Game::Systems::TroopType& troop,
                                 const AISnapshot& snapshot) -> bool {
  if (troop.requires_building.has_value()) {
    const bool standing =
        std::any_of(snapshot.friendly_units.begin(),
                    snapshot.friendly_units.end(),
                    [&troop](const EntitySnapshot& entity) {
                      return entity.is_building && entity.health > 0 &&
                             entity.spawn_type == *troop.requires_building;
                    });
    if (!standing) {
      return false;
    }
  }
  const int limit =
      Game::Systems::recruit_squad_limit(troop.unit_type, troop.max_squads);
  if (limit > 0) {
    const auto spawn = Game::Units::spawn_typeFromTroopType(troop.unit_type);
    int squads = 0;
    for (const auto& entity : snapshot.friendly_units) {
      if (!entity.is_building && entity.spawn_type == spawn) {
        ++squads;
      }
      if (entity.is_building && entity.production.has_component) {
        squads += (entity.production.in_progress &&
                   entity.production.product_type == troop.unit_type)
                      ? 1
                      : 0;
        squads += static_cast<int>(std::count(entity.production.queued.begin(),
                                              entity.production.queued.end(),
                                              troop.unit_type));
      }
    }
    if (squads >= limit) {
      return false;
    }
  }
  return true;
}

[[nodiscard]] auto
standing_in_the_order_of_battle(const std::vector<std::string>& preferred,
                                const Game::Systems::TroopType& troop) -> int {
  const auto name = Game::Units::troop_typeToString(troop.unit_type);
  const auto it = std::find(preferred.begin(), preferred.end(), name);
  if (it == preferred.end()) {
    return static_cast<int>(preferred.size());
  }
  return static_cast<int>(std::distance(preferred.begin(), it));
}

[[nodiscard]] auto is_worker_recruit(Game::Units::TroopType type) -> bool {
  return type == Game::Units::TroopType::Builder ||
         type == Game::Units::TroopType::Civilian;
}

[[nodiscard]] auto recruitable_candidates(const Game::Systems::Nation& nation,
                                          const Game::Systems::TroopType* preferred,
                                          const DoctrineRecruitment& recruitment,
                                          Game::Units::SpawnType building,
                                          const AISnapshot& snapshot)
    -> std::vector<const Game::Systems::TroopType*> {
  std::vector<const Game::Systems::TroopType*> candidates;
  candidates.reserve(nation.available_troops.size());
  if (preferred != nullptr && is_recruitable_from(nation, *preferred, building) &&
      roster_allows(*preferred, snapshot)) {
    candidates.push_back(preferred);
  }

  for (const auto& troop : nation.available_troops) {
    if (!is_recruitable_from(nation, troop, building) || &troop == preferred ||
        !roster_allows(troop, snapshot)) {
      continue;
    }
    candidates.push_back(&troop);
  }

  std::stable_sort(candidates.begin() + (candidates.empty() ? 0 : 1),
                   candidates.end(),
                   [&recruitment](const Game::Systems::TroopType* a,
                                  const Game::Systems::TroopType* b) {
                     const int rank_a =
                         standing_in_the_order_of_battle(recruitment.preferred, *a);
                     const int rank_b =
                         standing_in_the_order_of_battle(recruitment.preferred, *b);
                     if (rank_a != rank_b) {
                       return rank_a < rank_b;
                     }
                     return a->priority > b->priority;
                   });
  return candidates;
}

[[nodiscard]] auto cheapest_fighting_cost(const Game::Systems::Nation& nation) -> int {
  int cheapest = std::numeric_limits<int>::max();
  for (const auto& troop : nation.available_troops) {
    if (!is_foot_line_recruit(troop.unit_type) ||
        !is_recruitable_from(nation, troop, Game::Units::SpawnType::Barracks)) {
      continue;
    }
    cheapest = std::min(cheapest, troop.cost);
  }
  return cheapest == std::numeric_limits<int>::max() ? 0 : cheapest;
}

[[nodiscard]] auto
worth_waiting_for(const Game::Systems::TroopType& wanted,
                  const ProductionSnapshot& production,
                  const Game::Systems::ResourceAmounts& stock) -> bool {

  constexpr float k_close_enough = 0.6F;

  for (const auto type : Game::Systems::k_all_resource_types) {
    if (stock.get(type) < wanted.resource_costs.get(type)) {
      return false;
    }
  }
  if (wanted.cost <= 0) {
    return false;
  }
  return static_cast<float>(production.manpower_available) >=
         static_cast<float>(wanted.cost) * k_close_enough;
}

[[nodiscard]] auto affordable(const Game::Systems::TroopType& troop,
                              const ProductionSnapshot& production,
                              const Game::Systems::ResourceAmounts& stock) -> bool {
  if (production.manpower_available < troop.cost) {
    return false;
  }
  for (const auto type : Game::Systems::k_all_resource_types) {
    if (stock.get(type) < troop.resource_costs.get(type)) {
      return false;
    }
  }
  return true;
}

[[nodiscard]] auto arm_of(const Game::Systems::Nation& nation,
                          const Game::Systems::TroopType& troop) -> DoctrineArm {
  const auto spawn = Game::Units::spawn_typeFromTroopType(troop.unit_type);
  if (Game::Units::is_cavalry(spawn)) {
    return DoctrineArm::Cavalry;
  }
  if (spawn == Game::Units::SpawnType::Catapult ||
      spawn == Game::Units::SpawnType::Ballista) {
    return DoctrineArm::Siege;
  }
  return nation.is_ranged_unit(troop.unit_type) ? DoctrineArm::Missile
                                                : DoctrineArm::Infantry;
}

[[nodiscard]] auto share_of(const DoctrineRecruitment& recruitment,
                            DoctrineArm arm) -> float {
  const float cavalry = std::clamp(recruitment.cavalry_share, 0.0F, 1.0F);
  const float siege = std::clamp(recruitment.siege_share, 0.0F, 1.0F);
  const float foot = std::max(0.0F, 1.0F - cavalry - siege);
  const float missile = foot * std::clamp(recruitment.ranged_share, 0.0F, 1.0F);
  switch (arm) {
  case DoctrineArm::Cavalry:
    return cavalry;
  case DoctrineArm::Siege:
    return siege;
  case DoctrineArm::Missile:
    return missile;
  case DoctrineArm::Infantry:
    break;
  }
  return foot - missile;
}

[[nodiscard]] auto
default_recruitment(const AIContext& context) -> DoctrineRecruitment {
  DoctrineRecruitment recruitment;
  recruitment.ranged_share =
      std::clamp(0.5F + (context.strategy_config.defense_modifier -
                         context.strategy_config.aggression_modifier) *
                            0.1F,
                 0.25F,
                 0.75F);
  return recruitment;
}

[[nodiscard]] auto prefers(const DoctrineRecruitment& recruitment,
                           const Game::Systems::TroopType& troop) -> bool {
  const auto name = Game::Units::troop_typeToString(troop.unit_type);
  return std::find(recruitment.preferred.begin(), recruitment.preferred.end(), name) !=
         recruitment.preferred.end();
}

struct ArmStrength {
  int infantry = 0;
  int missile = 0;
  int cavalry = 0;
  int siege = 0;

  [[nodiscard]] auto total() const -> int {
    return infantry + missile + cavalry + siege;
  }
  [[nodiscard]] auto of(DoctrineArm arm) const -> int {
    switch (arm) {
    case DoctrineArm::Infantry:
      return infantry;
    case DoctrineArm::Missile:
      return missile;
    case DoctrineArm::Cavalry:
      return cavalry;
    case DoctrineArm::Siege:
      return siege;
    }
    return 0;
  }
  void add(DoctrineArm arm) {
    switch (arm) {
    case DoctrineArm::Infantry:
      ++infantry;
      break;
    case DoctrineArm::Missile:
      ++missile;
      break;
    case DoctrineArm::Cavalry:
      ++cavalry;
      break;
    case DoctrineArm::Siege:
      ++siege;
      break;
    }
  }
};

[[nodiscard]] auto strength_in_training(const Game::Systems::Nation& nation,
                                        const AIContext& context,
                                        const AISnapshot& snapshot) -> ArmStrength {
  ArmStrength strength{context.melee_count,
                       context.ranged_count,
                       context.cavalry_count,
                       context.siege_count};
  auto count = [&](Game::Units::TroopType type) {
    if (is_worker_recruit(type)) {
      return;
    }
    if (const auto* troop = nation.get_troop(type)) {
      strength.add(arm_of(nation, *troop));
    }
  };
  for (const auto& entity : snapshot.friendly_units) {
    if (!entity.is_building || entity.spawn_type != Game::Units::SpawnType::Barracks ||
        !entity.production.has_component) {
      continue;
    }
    if (entity.production.in_progress) {
      count(entity.production.product_type);
    }
    for (const auto type : entity.production.queued) {
      count(type);
    }
  }
  return strength;
}

[[nodiscard]] auto arm_is_at_establishment(const ArmStrength& strength,
                                           const DoctrineRecruitment& recruitment,
                                           DoctrineArm arm) -> bool {
  const float target = share_of(recruitment, arm);
  if (target <= 0.0F) {

    return true;
  }
  const int total = strength.total();

  constexpr int k_too_small_to_shape = 4;
  if (total < k_too_small_to_shape) {
    return false;
  }
  return static_cast<float>(strength.of(arm)) / static_cast<float>(total) >= target;
}

[[nodiscard]] auto neediest_arm(const DoctrineRecruitment& recruitment,
                                const ArmStrength& strength) -> DoctrineArm {
  const int total = strength.total();
  DoctrineArm wanted = DoctrineArm::Infantry;
  float worst_gap = -1.0F;
  for (const auto arm : {DoctrineArm::Infantry,
                         DoctrineArm::Missile,
                         DoctrineArm::Cavalry,
                         DoctrineArm::Siege}) {
    const float target = share_of(recruitment, arm);
    if (target <= 0.0F || arm == DoctrineArm::Siege) {
      continue;
    }
    const float have =
        total > 0 ? static_cast<float>(strength.of(arm)) / static_cast<float>(total)
                  : 0.0F;
    const float gap = target - have;
    if (gap > worst_gap) {
      worst_gap = gap;
      wanted = arm;
    }
  }
  return wanted;
}

[[nodiscard]] auto in_no_position_to_be_choosy(const AIContext& context) -> bool {
  if (context.barracks_under_threat || context.state == AIState::Defending ||
      !context.buildings_under_attack.empty()) {
    return true;
  }

  constexpr int k_bare_garrison = 3;
  const int fighting = context.melee_count + context.ranged_count +
                       context.cavalry_count + context.siege_count;
  return fighting < k_bare_garrison;
}

[[nodiscard]] auto spendable_on_recruits(const AIContext& context,
                                         const Game::Systems::ResourceAmounts& stock)
    -> Game::Systems::ResourceAmounts {
  if (in_no_position_to_be_choosy(context)) {
    return stock;
  }
  Game::Systems::ResourceAmounts spendable = stock;
  for (const auto type : Game::Systems::k_all_resource_types) {
    spendable.set(type, stock.get(type) - context.saving_for_a_roof.get(type));
  }

  constexpr int k_iron_short = 40;
  constexpr int k_gold_kept_for_iron = 100;
  if (context.marketplace_count > 0 &&
      stock.get(Game::Systems::ResourceType::Iron) < k_iron_short) {
    spendable.set(Game::Systems::ResourceType::Gold,
                  spendable.get(Game::Systems::ResourceType::Gold) -
                      k_gold_kept_for_iron);
  }
  return spendable;
}

[[nodiscard]] auto order_of_battle(const AIContext& context) -> DoctrineRecruitment {
  const auto* doctrine = context.strategy_config.doctrine;
  return doctrine != nullptr ? doctrine->recruitment : default_recruitment(context);
}

[[nodiscard]] auto
choose_recruit(const Game::Systems::Nation& nation,
               const AIContext& context,
               const ArmStrength& strength,
               const AISnapshot& snapshot) -> const Game::Systems::TroopType* {
  const DoctrineRecruitment recruitment = order_of_battle(context);
  DoctrineArm wanted = neediest_arm(recruitment, strength);

  if (context.barracks_under_threat || context.state == AIState::Defending) {

    wanted = strength.infantry > strength.missile ? DoctrineArm::Missile
                                                  : DoctrineArm::Infantry;
  }

  const Game::Systems::TroopType* best = nullptr;
  const Game::Systems::TroopType* fallback = nullptr;
  for (const auto& troop : nation.available_troops) {
    if (!is_recruitable_from(nation, troop, Game::Units::SpawnType::Barracks) ||
        is_worker_recruit(troop.unit_type) || !roster_allows(troop, snapshot)) {
      continue;
    }
    if (fallback == nullptr || troop.priority > fallback->priority) {
      fallback = &troop;
    }
    if (arm_of(nation, troop) != wanted) {
      continue;
    }
    if (best == nullptr || prefers(recruitment, troop) ||
        (!prefers(recruitment, *best) && troop.priority > best->priority)) {
      best = &troop;
    }
  }
  return best != nullptr ? best : fallback;
}

} // namespace

void ProductionBehavior::execute(const AISnapshot& snapshot,
                                 AIContext& context,
                                 float delta_time,
                                 std::vector<AICommand>& out_commands) {
  m_production_timer += delta_time;

  const float effective_production_rate =
      context.strategy_config.production_rate_modifier *
      context.strategy_config.difficulty.production_rate_multiplier;
  float const production_interval = 1.5F / std::max(0.1F, effective_production_rate);

  if (m_production_timer < production_interval) {
    return;
  }
  m_production_timer = 0.0F;

  const auto* nation = context.nation;

  if (nation == nullptr) {
    return;
  }
  if (nation->id == Game::Systems::NationID::IronSepulcher) {
    if (!snapshot.sepulcher_expansion_enabled) {
      return;
    }
    std::vector<const EntitySnapshot*> shrines;
    int sword_count = 0;
    int archer_count = 0;
    int priest_count = 0;
    int projected_individuals = std::max(0, snapshot.troop_count);

    auto count_troop = [&](Game::Units::TroopType t, bool add_individuals) {
      if (t == Game::Units::TroopType::SkeletonSwordsman) {
        ++sword_count;
      } else if (t == Game::Units::TroopType::SkeletonArcher) {
        ++archer_count;
      } else if (t == Game::Units::TroopType::GravePriest) {
        ++priest_count;
      }
      if (add_individuals) {
        const auto& prof =
            Game::Systems::TroopProfileService::instance().get_profile_ref(nation->id,
                                                                           t);
        projected_individuals += std::max(1, prof.individuals_per_unit);
      }
    };

    for (const auto& entity : snapshot.friendly_units) {
      if (!entity.is_building) {
        if (auto const t = Game::Units::spawn_typeToTroopType(entity.spawn_type)) {
          count_troop(*t, false);
        }
        continue;
      }
      if (entity.spawn_type == Game::Units::SpawnType::Barracks &&
          !Game::Core::is_neutral_owner(entity.owner_id) &&
          entity.production.has_component) {
        shrines.push_back(&entity);
        if (entity.production.in_progress) {
          count_troop(entity.production.product_type, true);
        }
        for (const auto queued : entity.production.queued) {
          count_troop(queued, true);
        }
      }
    }

    std::sort(
        shrines.begin(),
        shrines.end(),
        [](const EntitySnapshot* a, const EntitySnapshot* b) { return a->id < b->id; });

    constexpr int k_shrine_target_queue_depth = 2;
    for (const auto* shrine : shrines) {
      const auto& prod = shrine->production;
      const int in_queue = (prod.in_progress ? 1 : 0) + prod.queue_size;
      if (in_queue >= k_shrine_target_queue_depth) {
        continue;
      }

      const int total = std::max(1, sword_count + archer_count + priest_count);
      const float sword_deficit =
          0.55F - (static_cast<float>(sword_count) / static_cast<float>(total));
      const float archer_deficit =
          0.30F - (static_cast<float>(archer_count) / static_cast<float>(total));
      const float priest_deficit =
          0.15F - (static_cast<float>(priest_count) / static_cast<float>(total));

      std::array<std::pair<float, Game::Units::TroopType>, 3> ranked{{
          {sword_deficit, Game::Units::TroopType::SkeletonSwordsman},
          {archer_deficit, Game::Units::TroopType::SkeletonArcher},
          {priest_deficit, Game::Units::TroopType::GravePriest},
      }};
      std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        return a.first > b.first;
      });

      for (const auto& [deficit, candidate_type] : ranked) {
        (void)deficit;
        const auto* troop_def = nation->get_troop(candidate_type);
        if (troop_def == nullptr || !troop_def->recruitable ||
            !roster_allows(*troop_def, snapshot)) {
          continue;
        }
        const int indiv = std::max(1,
                                   Game::Systems::TroopProfileService::instance()
                                       .get_profile_ref(nation->id, candidate_type)
                                       .individuals_per_unit);
        if (snapshot.max_troops_per_player > 0 &&
            projected_individuals + indiv > snapshot.max_troops_per_player) {
          continue;
        }

        AICommand command;
        command.type = AICommandType::StartProduction;
        command.building_id = shrine->id;
        command.product_type = candidate_type;
        out_commands.push_back(std::move(command));
        count_troop(candidate_type, false);
        projected_individuals += indiv;
        ++m_production_counter;
        break;
      }
    }
    return;
  }
  if (is_no_economy_nation(context)) {
    return;
  }

  constexpr int BUILDER_PRODUCTION_INTERVAL = 3;

  constexpr int k_besieged_builders = 2;
  const bool besieged = context.barracks_under_threat ||
                        context.any_base_under_threat ||
                        !context.buildings_under_attack.empty();
  const int builder_target =
      besieged ? std::min(context.macro_targets.builder_count, k_besieged_builders)
               : context.macro_targets.builder_count;
  const int minimum_builders = std::max(1, builder_target - 1);
  const int desired_builders = std::max(minimum_builders, builder_target);

  bool should_produce_builder = false;

  if (context.builder_count < minimum_builders) {
    should_produce_builder = true;
  }

  else if (context.builder_count < desired_builders &&
           (m_production_counter % BUILDER_PRODUCTION_INTERVAL == 0)) {
    should_produce_builder = true;
  }

  if (should_produce_builder && context.builder_count >= minimum_builders) {
    const auto* builder_troop = nation->get_troop(Game::Units::TroopType::Builder);
    const int soldier_cost = cheapest_fighting_cost(*nation);
    if (builder_troop != nullptr && soldier_cost > 0 &&
        context.recruitment_manpower_available - builder_troop->cost < soldier_cost) {
      should_produce_builder = false;
    }
  }

  const Game::Systems::TroopType* troop_type = nullptr;

  if (should_produce_builder) {

    troop_type = nation->get_troop(Game::Units::TroopType::Builder);
  }

  const ArmStrength strength = strength_in_training(*nation, context, snapshot);
  const ArmStrength fielded{context.melee_count,
                            context.ranged_count,
                            context.cavalry_count,
                            context.siege_count};
  if (troop_type == nullptr) {
    troop_type = choose_recruit(*nation, context, strength, snapshot);
  }

  constexpr int k_troop_cap_margin = 12;
  if (troop_type != nullptr && snapshot.troop_count >= 0 &&
      snapshot.max_troops_per_player > 0 &&
      snapshot.troop_count + k_troop_cap_margin > snapshot.max_troops_per_player) {
    troop_type = nullptr;
  }

  if (troop_type == nullptr) {
    queue_civilians_at_homes(snapshot, context, out_commands);
    deliver_idle_civilians(snapshot, out_commands);
    return;
  }

  std::unordered_map<int, int> queued_by_base;
  queued_by_base.reserve(context.bases.size());
  for (const auto& base : context.bases) {
    queued_by_base[base.id] = base.queued_production;
  }

  std::unordered_map<Engine::Core::EntityID, const AIBase*> base_by_building;
  for (const auto& base : context.bases) {
    for (const auto building_id : base.buildings) {
      base_by_building[building_id] = &base;
    }
  }

  auto base_for = [&base_by_building](Engine::Core::EntityID building_id) {
    const auto it = base_by_building.find(building_id);
    return (it != base_by_building.end()) ? it->second : nullptr;
  };

  auto base_rank = [](const AIBase* base) {
    if (base == nullptr) {
      return 4;
    }
    if (base->under_threat) {
      return 0;
    }
    switch (base->role) {
    case BaseRole::Main:
      return 1;
    case BaseRole::Production:
      return 2;
    case BaseRole::Forward:
      return 3;
    case BaseRole::Defensive:
      return 4;
    }
    return 4;
  };

  std::vector<const EntitySnapshot*> barracks;
  barracks.reserve(snapshot.friendly_units.size());
  for (const auto& entity : snapshot.friendly_units) {
    if (!entity.is_building || entity.spawn_type != Game::Units::SpawnType::Barracks) {
      continue;
    }
    if (Game::Core::is_neutral_owner(entity.owner_id)) {
      continue;
    }
    if (!entity.production.has_component) {
      continue;
    }
    barracks.push_back(&entity);
  }

  std::stable_sort(barracks.begin(),
                   barracks.end(),
                   [&](const EntitySnapshot* a, const EntitySnapshot* b) {
                     const int rank_a = base_rank(base_for(a->id));
                     const int rank_b = base_rank(base_for(b->id));
                     if (rank_a != rank_b) {
                       return rank_a < rank_b;
                     }
                     return a->id < b->id;
                   });

  const DoctrineRecruitment recruitment = order_of_battle(context);
  const auto spendable = spendable_on_recruits(context, snapshot.resources);
  const auto candidates = recruitable_candidates(
      *nation, troop_type, recruitment, Game::Units::SpawnType::Barracks, snapshot);

  for (const auto* entity : barracks) {
    const auto& prod = entity->production;

    const int max_queue_size = 5;
    int const total_in_queue = (prod.in_progress ? 1 : 0) + prod.queue_size;
    if (total_in_queue >= max_queue_size) {
      continue;
    }

    const auto* base = base_for(entity->id);
    if (base != nullptr) {
      auto& queued = queued_by_base[base->id];
      if (queued >= AIBaseManager::k_production_queue_per_base) {
        continue;
      }
      queued++;

      const bool sends_to_the_muster = context.station.source != StationSource::None &&
                                       base->id == context.main_base_id;
      const float rally_x = sends_to_the_muster ? context.station.x : base->rally_x;
      const float rally_z = sends_to_the_muster ? context.station.z : base->rally_z;

      if (!prod.rally_set ||
          distance_squared(prod.rally_x, 0.0F, prod.rally_z, rally_x, 0.0F, rally_z) >
              k_rally_tolerance_sq) {
        AICommand rally_command;
        rally_command.type = AICommandType::SetRallyPoint;
        rally_command.building_id = entity->id;
        rally_command.rally_x = rally_x;
        rally_command.rally_z = rally_z;
        out_commands.push_back(std::move(rally_command));
      }
    }

    auto const asked_for_worker =
        [troop_type](const Game::Systems::TroopType* candidate) {
          return candidate == troop_type && is_worker_recruit(candidate->unit_type);
        };
    auto const stand_in_worker =
        [troop_type](const Game::Systems::TroopType* candidate) {
          return candidate != troop_type && is_worker_recruit(candidate->unit_type);
        };

    const Game::Systems::TroopType* buying = nullptr;
    for (const auto* candidate : candidates) {
      if ((besieged && stand_in_worker(candidate)) ||
          (!asked_for_worker(candidate) &&
           arm_is_at_establishment(
               fielded, recruitment, arm_of(*nation, *candidate)))) {
        continue;
      }
      if (affordable(*candidate, prod, spendable)) {
        buying = candidate;
        break;
      }
    }

    if (buying == nullptr && in_no_position_to_be_choosy(context)) {

      for (const auto* candidate : candidates) {
        if (besieged && stand_in_worker(candidate)) {
          continue;
        }
        if (affordable(*candidate, prod, spendable)) {
          buying = candidate;
          break;
        }
      }
    }

    if (buying == nullptr) {
      continue;
    }

    if (troop_type != nullptr && buying != troop_type &&
        !affordable(*troop_type, prod, spendable) &&
        worth_waiting_for(*troop_type, prod, spendable)) {
      continue;
    }

    AICommand command;
    command.type = AICommandType::StartProduction;
    command.building_id = entity->id;
    command.product_type = buying->unit_type;
    out_commands.push_back(std::move(command));

    m_production_counter++;
  }

  queue_civilians_at_homes(snapshot, context, out_commands);
  deliver_idle_civilians(snapshot, out_commands);
}

void ProductionBehavior::deliver_idle_civilians(
    const AISnapshot& snapshot, std::vector<AICommand>& out_commands) const {
  struct Recipient {
    Engine::Core::EntityID id = 0;
    float x = 0.0F;
    float z = 0.0F;
    int room = 0;
  };

  std::vector<Recipient> recipients;
  for (const auto& entity : snapshot.friendly_units) {
    if (!entity.is_building || entity.spawn_type != Game::Units::SpawnType::Barracks ||
        !entity.production.has_component) {
      continue;
    }
    const int room = entity.production.max_units - entity.production.manpower_available;
    if (room < Game::Systems::k_civilian_delivery_reserve_grant) {
      continue;
    }
    Recipient recipient;
    recipient.id = entity.id;
    recipient.x = entity.pos_x;
    recipient.z = entity.pos_z;
    recipient.room = room / Game::Systems::k_civilian_delivery_reserve_grant;
    recipients.push_back(recipient);
  }
  if (recipients.empty()) {
    return;
  }

  for (const auto& entity : snapshot.friendly_units) {
    if (entity.is_building || entity.spawn_type != Game::Units::SpawnType::Civilian) {
      continue;
    }

    if (entity.has_delivery_order) {
      continue;
    }

    Recipient* nearest = nullptr;
    float best = std::numeric_limits<float>::max();
    for (auto& recipient : recipients) {
      if (recipient.room <= 0) {
        continue;
      }
      const float distance = distance_squared(
          entity.pos_x, 0.0F, entity.pos_z, recipient.x, 0.0F, recipient.z);
      if (distance < best) {
        best = distance;
        nearest = &recipient;
      }
    }
    if (nearest == nullptr) {
      return;
    }

    AICommand command;
    command.type = AICommandType::DeliverCivilians;
    command.building_id = nearest->id;
    command.units.push_back(entity.id);
    out_commands.push_back(std::move(command));
    --nearest->room;
  }
}

void ProductionBehavior::queue_civilians_at_homes(
    const AISnapshot& snapshot,
    const AIContext& context,
    std::vector<AICommand>& out_commands) const {
  Game::Systems::ResourceAmounts civilian_cost{};
  int civilian_manpower = 1;
  if (context.nation != nullptr) {
    for (const auto& troop : context.nation->available_troops) {
      if (troop.unit_type == Game::Units::TroopType::Civilian) {
        civilian_cost = troop.resource_costs;
        civilian_manpower = troop.cost;
        break;
      }
    }
  }
  Game::Systems::ResourceAmounts budget = snapshot.resources;
  if (context.nation != nullptr) {
    for (const auto& command : out_commands) {
      if (command.type != AICommandType::StartProduction) {
        continue;
      }
      for (const auto& troop : context.nation->available_troops) {
        if (troop.unit_type != command.product_type) {
          continue;
        }
        for (const auto type : Game::Systems::k_all_resource_types) {
          budget.set(type, budget.get(type) - troop.resource_costs.get(type));
        }
        break;
      }
    }
  }
  for (const auto& entity : snapshot.friendly_units) {
    if (!entity.is_building || entity.spawn_type != Game::Units::SpawnType::Home) {
      continue;
    }
    if (!entity.production.has_component ||
        Game::Core::is_neutral_owner(entity.owner_id)) {
      continue;
    }

    const auto& prod = entity.production;
    constexpr int k_home_queue_size = 3;
    int const committed =
        prod.produced_count + (prod.in_progress ? 1 : 0) + prod.queue_size;
    if (committed >= prod.max_units) {
      continue;
    }
    if ((prod.in_progress ? 1 : 0) + prod.queue_size >= k_home_queue_size) {
      continue;
    }
    if (prod.manpower_available < civilian_manpower) {
      continue;
    }

    bool can_pay = true;
    for (const auto type : Game::Systems::k_all_resource_types) {
      if (budget.get(type) < civilian_cost.get(type)) {
        can_pay = false;
      }
    }
    if (!can_pay) {
      return;
    }
    for (const auto type : Game::Systems::k_all_resource_types) {
      budget.set(type, budget.get(type) - civilian_cost.get(type));
    }

    AICommand command;
    command.type = AICommandType::StartProduction;
    command.building_id = entity.id;
    command.product_type = Game::Units::TroopType::Civilian;
    out_commands.push_back(std::move(command));
  }
}

auto ProductionBehavior::should_execute(const AISnapshot& snapshot,
                                        const AIContext& context) const -> bool {
  if (context.nation != nullptr &&
      context.nation->id == Game::Systems::NationID::IronSepulcher) {
    return snapshot.sepulcher_expansion_enabled && context.barracks_count > 0 &&
           (snapshot.max_troops_per_player <= 0 ||
            snapshot.troop_count < snapshot.max_troops_per_player);
  }

  if (is_no_economy_nation(context)) {
    return false;
  }

  return context.population_headroom() > 0;
}

} // namespace Game::Systems::AI
