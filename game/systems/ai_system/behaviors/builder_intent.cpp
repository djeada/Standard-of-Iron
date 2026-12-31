#include <cstdlib>
#include "builder_intent.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string_view>
#include <utility>

#include "../../economy/construction_cost_catalog.h"
#include "../../nation_registry.h"
#include "../../resource_types.h"
#include "../ai_base_manager.h"
#include "../ai_doctrine_catalog.h"
#include "builder_affordability.h"
#include "builder_catalog.h"
#include "builder_site_geometry.h"
#include "builder_site_planner.h"

namespace Game::Systems::AI {

namespace {

constexpr int k_treasury_worth_a_market = 120;
constexpr int k_roofs_before_the_frame = 2;
constexpr int k_fields_before_the_frame = 2;
constexpr int k_roofs_before_the_castle = 4;

struct BuildCandidate {
  const char* type = nullptr;
  int current = 0;
  int target = 0;
};

auto unmet_candidates(std::initializer_list<BuildCandidate> candidates)
    -> std::vector<const char*> {
  std::vector<std::pair<float, const char*>> wanted;
  for (const auto& candidate : candidates) {
    if (candidate.type == nullptr || candidate.target <= candidate.current) {
      continue;
    }

    const float completion = static_cast<float>(candidate.current) /
                             static_cast<float>(std::max(1, candidate.target));
    wanted.emplace_back(completion, candidate.type);
  }
  std::stable_sort(wanted.begin(), wanted.end(), [](const auto& a, const auto& b) {
    return a.first < b.first;
  });

  std::vector<const char*> order;
  order.reserve(wanted.size());
  for (const auto& entry : wanted) {
    order.push_back(entry.second);
  }
  return order;
}

auto needs_outpost_construction(const AIContext& context) -> bool {
  if (!context.has_expansion_site) {
    return false;
  }

  if (context.outpost_barracks_count <
      context.strategy_config.desired_outpost_barracks_count) {
    return true;
  }

  return context.outpost_barracks_count >=
             context.strategy_config.desired_outpost_barracks_count &&
         context.outpost_home_count < context.strategy_config.outpost_home_target;
}

auto recent_outpost_order(const AISnapshot& snapshot,
                          const AIContext& context) -> bool {
  return (snapshot.game_time - context.last_expansion_order_time) < 4.0F;
}

auto exposed_secondary_base(const AIContext& context) -> const AIBase* {
  for (const auto& base : context.bases) {
    if (base.role == BaseRole::Main || base.defense_tower_count > 0) {
      continue;
    }
    if (base.under_threat) {
      return &base;
    }
  }
  return nullptr;
}

struct PlanStepState {
  bool present = false;
  PlanStepChoice choice;
  bool silhouette = false;
  bool fortification = false;
};

void add_outpost_intent(const AISnapshot& snapshot,
                        const AIContext& context,
                        std::vector<ConstructionIntent>& intents) {
  if (!(context.state == AIState::Expanding && needs_outpost_construction(context) &&
        !context.expansion_construction_pending &&
        !recent_outpost_order(snapshot, context))) {
    return;
  }
  ConstructionIntent outpost;
  outpost.expansion = true;
  outpost.site_known = true;
  if (context.outpost_barracks_count <
      context.strategy_config.desired_outpost_barracks_count) {
    outpost.type = BUILDING_TYPE_BARRACKS;
    outpost.x = context.expansion_site_x;
    outpost.z = context.expansion_site_z;
  } else {
    outpost.type = BUILDING_TYPE_HOME;
    const float dx = context.expansion_site_x - context.base_pos_x;
    const float dz = context.expansion_site_z - context.base_pos_z;
    const float dist = std::sqrt(std::max(0.0F, dx * dx + dz * dz));
    const float offset_scale = (dist > 0.1F) ? (8.0F / dist) : 0.0F;
    outpost.x = context.expansion_site_x - dz * offset_scale;
    outpost.z = context.expansion_site_z + dx * offset_scale;
  }
  intents.push_back(outpost);
}

void add_relief_tower_intent(const AISnapshot& snapshot,
                             const AIContext& context,
                             int construction_counter,
                             std::vector<ConstructionIntent>& intents) {
  const AIBase* exposed = exposed_secondary_base(context);
  if (exposed == nullptr) {
    return;
  }
  constexpr int k_outpost_site_attempts = 12;
  for (int attempt = 0; attempt < k_outpost_site_attempts; ++attempt) {
    const QVector3D offset =
        expanding_ring_offset(context, construction_counter + attempt, 6, 9.0F, 4.0F);
    const float candidate_x = exposed->center_x + offset.x();
    const float candidate_z = exposed->center_z + offset.z();
    if (!site_is_free(
            snapshot, BUILDING_TYPE_DEFENSE_TOWER, candidate_x, candidate_z) ||
        plan_reserves_ground(
            context, snapshot, BUILDING_TYPE_DEFENSE_TOWER, candidate_x, candidate_z)) {
      continue;
    }
    ConstructionIntent relief;
    relief.type = BUILDING_TYPE_DEFENSE_TOWER;
    relief.x = candidate_x;
    relief.z = candidate_z;
    relief.site_known = true;
    intents.push_back(relief);
    break;
  }
}

void wish(std::vector<ConstructionIntent>& intents, const char* type) {
  if (type == nullptr) {
    return;
  }
  // Avoid queuing duplicate non-planned wishes for the same building type.
  const std::string_view type_view(type);
  const bool already_wished = std::any_of(
      intents.begin(), intents.end(), [type_view](const ConstructionIntent& existing) {
        return !existing.site_known && existing.type != nullptr &&
               std::string_view(existing.type) == type_view;
      });
  if (already_wished) {
    return;
  }
  ConstructionIntent intent;
  intent.type = type;
  intents.push_back(intent);
}

auto settlement_pacing(const AIContext& context) -> SettlementPacing {
  if (const auto* doctrine = context.strategy_config.doctrine; doctrine != nullptr) {
    return doctrine->settlement.pacing;
  }
  switch (context.strategy_config.strategy) {
  case AIStrategy::Defensive:
    return SettlementPacing::FortifyEarly;
  case AIStrategy::Rusher:
    return SettlementPacing::BarracksFirst;
  case AIStrategy::Economic:
    return SettlementPacing::EconomyFirst;
  case AIStrategy::Harasser:
    return SettlementPacing::RaiderCamp;
  default:
    return SettlementPacing::BalancedBastion;
  }
}

void wish_for_basics(const AISnapshot& snapshot,
                     const AIContext& context,
                     const SettlementAssessment& town,
                     SettlementPacing pacing,
                     bool field_before_plan,
                     std::vector<ConstructionIntent>& intents) {
  const auto& standing = town.standing;
  if (standing.barracks == 0) {
    wish(intents, BUILDING_TYPE_BARRACKS);
  }
  const int early_homes =
      pacing == SettlementPacing::EconomyFirst ? 3 : k_roofs_before_the_frame;
  if (standing.homes < early_homes) {
    wish(intents, BUILDING_TYPE_HOME);
  }
  if (field_before_plan) {
    wish(intents, BUILDING_TYPE_FARM);
  }
  // Barracks-first rushers (Marcellus) raise their second barracks ahead of a
  // marketplace, then secure a third home so both barracks stay fed with
  // manpower.
  if (pacing == SettlementPacing::BarracksFirst &&
      standing.homes >= k_roofs_before_the_frame) {
    if (standing.barracks < 2 && town.targets.barracks >= 2) {
      wish(intents, BUILDING_TYPE_BARRACKS);
    } else if (standing.barracks >= 2 && standing.homes < 3 &&
               town.targets.homes >= 3) {
      wish(intents, BUILDING_TYPE_HOME);
    }
  }
  const bool market_early =
      context.strategy_config.doctrine == nullptr ||
      context.strategy_config.doctrine->settlement.build_marketplace_early;
  const int market_gold_floor =
      pacing == SettlementPacing::EconomyFirst ? 60 : k_treasury_worth_a_market;
  if (standing.markets < 1 && town.targets.markets > 0 &&
      (market_early || standing.barracks >= 2) && snapshot.has_resource_snapshot &&
      snapshot.resources.get(ResourceType::Gold) >= market_gold_floor) {
    wish(intents, BUILDING_TYPE_MARKETPLACE);
  }
}

auto nation_building_count(const AISnapshot& snapshot,
                           Game::Units::SpawnType type) -> int {
  int count = 0;
  for (const auto& entity : snapshot.friendly_units) {
    if (entity.is_building && entity.health > 0 && entity.spawn_type == type) {
      ++count;
    }
    if (!entity.is_building && entity.builder_production.raising_a_building &&
        entity.builder_production.building_under_way == type) {
      ++count;
    }
  }
  return count;
}

auto nation_raises(const AIContext& context, std::string_view type) -> bool {
  if (context.nation == nullptr) {
    return false;
  }
  const auto& unique = context.nation->unique_buildings;
  return std::find(unique.begin(), unique.end(), type) != unique.end();
}

auto doctrine_prefers(const AIContext& context, std::string_view troop) -> bool {
  const auto* doctrine = context.strategy_config.doctrine;
  if (doctrine == nullptr) {
    return false;
  }
  const auto& preferred = doctrine->recruitment.preferred;
  return std::find(preferred.begin(), preferred.end(), troop) != preferred.end();
}

auto castra_site(const AISnapshot& snapshot,
                 const AIContext& context,
                 ConstructionIntent& intent) -> bool {
  float sum_x = 0.0F;
  float sum_z = 0.0F;
  int count = 0;
  for (const auto& objective : snapshot.strategic_objectives) {
    if (objective.health > 0 && objective.is_building) {
      sum_x += objective.pos_x;
      sum_z += objective.pos_z;
      ++count;
    }
  }
  if (count == 0 || !context.has_base_anchor) {
    return false;
  }
  const float dx = sum_x / static_cast<float>(count) - context.base_pos_x;
  const float dz = sum_z / static_cast<float>(count) - context.base_pos_z;
  const float length = std::sqrt(dx * dx + dz * dz);
  if (length < 30.0F) {
    return false;
  }
  const float out = std::clamp(length / 3.0F, 22.0F, 45.0F);
  intent.x = context.base_pos_x + dx / length * out;
  intent.z = context.base_pos_z + dz / length * out;
  intent.site_known = true;
  return true;
}

void wish_for_a_camp(const AISnapshot& snapshot,
                     const AIContext& context,
                     const SettlementAssessment& town,
                     std::vector<ConstructionIntent>& intents) {
  const auto& standing = town.standing;
  if (standing.barracks > 0 && standing.homes >= k_roofs_before_the_frame &&
      nation_raises(context, BUILDING_TYPE_MERCENARY_CAMP) &&
      nation_building_count(snapshot, Game::Units::SpawnType::MercenaryCamp) == 0) {
    wish(intents, BUILDING_TYPE_MERCENARY_CAMP);
  }
}

void wish_for_nation_buildings(const AISnapshot& snapshot,
                               const AIContext& context,
                               const SettlementAssessment& town,
                               SettlementPacing pacing,
                               std::vector<ConstructionIntent>& intents) {
  using Game::Units::SpawnType;
  const auto& standing = town.standing;
  const int required_homes =
      pacing == SettlementPacing::WarCamp ? 3 : k_roofs_before_the_castle;
  if (standing.barracks == 0 || standing.homes < required_homes ||
      standing.farms == 0) {
    return;
  }
  const int gold =
      snapshot.has_resource_snapshot ? snapshot.resources.get(ResourceType::Gold) : 0;
  constexpr int k_treasury_worth_stables = 220;
  if (nation_raises(context, BUILDING_TYPE_ELEPHANT_STABLES) &&
      nation_building_count(snapshot, SpawnType::MercenaryCamp) > 0 &&
      nation_building_count(snapshot, SpawnType::ElephantStables) == 0 &&
      (doctrine_prefers(context, "elephant") || gold >= k_treasury_worth_stables)) {
    wish(intents, BUILDING_TYPE_ELEPHANT_STABLES);
  }
  if (nation_raises(context, BUILDING_TYPE_FABRICA) &&
      nation_building_count(snapshot, SpawnType::Fabrica) == 0) {
    wish(intents, BUILDING_TYPE_FABRICA);
  }
  constexpr float k_camp_after_seconds = 240.0F;
  if (nation_raises(context, BUILDING_TYPE_CASTRA) &&
      snapshot.game_time >= k_camp_after_seconds &&
      nation_building_count(snapshot, SpawnType::Castra) == 0) {
    ConstructionIntent camp;
    camp.type = BUILDING_TYPE_CASTRA;
    if (castra_site(snapshot, context, camp)) {
      intents.push_back(camp);
    }
  }
}

void add_plan_step_intent(const AIContext& context,
                          const PlanStepState& plan,
                          std::vector<ConstructionIntent>& intents) {
  if (!plan.present) {
    return;
  }
  ConstructionIntent step;
  step.type = plan.choice.building;
  step.x = context.base_pos_x + plan.choice.offset.x();
  step.z = context.base_pos_z + plan.choice.offset.z();
  step.rotation_y = plan.choice.rotation_y;
  step.site_known = context.has_base_anchor;
  step.plan_slot = plan.choice.slot;
  intents.push_back(step);
}

void wish_for_shortfalls(const AIContext& context,
                         const SettlementAssessment& town,
                         const std::vector<int>& blocked_plan_slots,
                         const PlanStepState& plan,
                         std::vector<ConstructionIntent>& intents) {
  const auto& standing = town.standing;
  const auto& targets = town.targets;
  for (const char* candidate : unmet_candidates({
           {BUILDING_TYPE_FARM, standing.farms, targets.farms},
           {BUILDING_TYPE_BARRACKS, standing.barracks, targets.barracks},
           {BUILDING_TYPE_DEFENSE_TOWER, standing.towers, targets.towers},
           {BUILDING_TYPE_MARKETPLACE, standing.markets, targets.markets},
           {BUILDING_TYPE_WALL_SEGMENT, standing.walls, targets.walls},
           {BUILDING_TYPE_WALL_GATE, standing.gates, targets.gates},
           {BUILDING_TYPE_HOME, standing.homes, targets.homes},
           {town.siege_engine, town.siege_count, town.target_catapults},
       })) {
    // A gate or link belongs on the planned circuit. When every remaining
    // slot is temporarily blocked, building a spare wall inside the town
    // only consumes crews and closes off their approach.
    if (std::getenv("SOI_SITING") != nullptr && *std::getenv("SOI_SITING") == 'c' && town.town_plan != nullptr && is_fortification(candidate) &&
        town.town_plan->step_count(candidate) > 0) {
      continue;
    }
    const bool roof_the_plan_has_not_reached =
        std::string_view(candidate) == BUILDING_TYPE_HOME &&
        (plan.choice.building == nullptr ||
         std::string_view(plan.choice.building) != BUILDING_TYPE_HOME);
    if (plan.present && !roof_the_plan_has_not_reached &&
        plan_still_sites_this_itself(context, town, blocked_plan_slots, candidate)) {
      continue;
    }
    wish(intents, candidate);
  }
}

// While the plan's cursor waits on a roof, a market or an engine it cannot pay
// for yet, the next link, gate or tower of its curtain need not wait with it:
// a stocked town walls itself in while it grows, as a castle does. Only the
// stock beyond what the waiting step itself needs goes into the wall, so the
// curtain never delays the roof or the engine.
void add_curtain_intent(const AISnapshot& snapshot,
                        const AIContext& context,
                        const SettlementAssessment& town,
                        const std::vector<int>& blocked_plan_slots,
                        const PlanStepState& plan,
                        std::vector<ConstructionIntent>& intents) {
  const auto waiting = plan.present && plan.choice.building != nullptr
                           ? construction_cost_info(plan.choice.building).resource_costs
                           : ResourceAmounts{};
  const auto spare_stock_pays = [&snapshot, &waiting](const char* building) {
    if (!snapshot.has_resource_snapshot) {
      return true;
    }
    const auto own = construction_cost_info(building).resource_costs;
    for (const ResourceType type : k_all_resource_types) {
      if (own.get(type) > 0 &&
          snapshot.resources.get(type) < own.get(type) + waiting.get(type)) {
        return false;
      }
    }
    return true;
  };
  PlanStepState curtain;
  curtain.present = authored_fortification_step(
      context, snapshot, town, blocked_plan_slots, spare_stock_pays, curtain.choice);
  if (!curtain.present || curtain.choice.slot == plan.choice.slot) {
    return;
  }
  add_plan_step_intent(context, curtain, intents);
  intents.back().opportunistic = true;
}

} // namespace

auto gather_construction_intents(const AISnapshot& snapshot,
                                 const AIContext& context,
                                 const SettlementAssessment& town,
                                 const std::vector<int>& blocked_plan_slots,
                                 int construction_counter)
    -> std::vector<ConstructionIntent> {
  std::vector<ConstructionIntent> intents;
  const auto& standing = town.standing;
  const auto& macro = context.macro_targets;

  add_outpost_intent(snapshot, context, intents);
  add_relief_tower_intent(snapshot, context, construction_counter, intents);

  const bool needs_a_field = standing.farms < town.targets.farms;
  const bool starving = starved_of_food(snapshot);
  const char* preferred = nullptr;
  if (needs_a_field && starving) {
    preferred = BUILDING_TYPE_FARM;
  } else if (macro.raise_homes_first) {
    preferred = BUILDING_TYPE_HOME;
  }

  PlanStepState plan;
  plan.present =
      context.primary_barracks != 0 &&
      authored_plan_step(
          context, snapshot, town, preferred, blocked_plan_slots, plan.choice);

  const SettlementPacing pacing = settlement_pacing(context);
  const int early_fields =
      pacing == SettlementPacing::FortifyEarly ? 1 : k_fields_before_the_frame;
  const bool field_before_plan =
      needs_a_field && (starving || standing.farms < early_fields);
  wish_for_basics(snapshot, context, town, pacing, field_before_plan, intents);
  wish_for_a_camp(snapshot, context, town, intents);
  // Both camp doctrines need a third home to raid, even when the barracks
  // still have manpower. Secure it before spending the surplus on defences.
  if ((pacing == SettlementPacing::WarCamp || pacing == SettlementPacing::RaiderCamp) &&
      standing.homes < 3 && town.targets.homes >= 3 &&
      nation_building_count(snapshot, Game::Units::SpawnType::MercenaryCamp) > 0) {
    wish(intents, BUILDING_TYPE_HOME);
  }

  plan.silhouette = plan.present && town.town_plan != nullptr &&
                    town.town_plan->is_silhouette_step(plan.choice.slot);
  plan.fortification =
      plan.present && is_fortification(plan.choice.building) && !plan.silhouette;
  if (macro.raise_homes_first && standing.homes < MAX_HOMES &&
      (!plan.present || standing.homes < k_roofs_before_the_castle ||
       plan.fortification)) {
    wish(intents, BUILDING_TYPE_HOME);
  }

  const bool town_stands = standing.barracks > 0 &&
                           standing.homes >= k_roofs_before_the_frame &&
                           standing.farms > 0;
  // Each commander's settlement pacing decides how its castle rises:
  // - FortifyEarly (Fabius): raises front silhouette & curtain ahead of extras.
  // - BalancedBastion (Scipio): raises front silhouette first, then
  // fabrica/homes/siege,
  //   then closes the rear curtain.
  // - BarracksFirst (Marcellus): expands barracks first, then forward screen.
  // - EconomyFirst (Hanno): secures market/homes/farms before the stone ring.
  // - RaiderCamp (Hasdrubal): camp + barracks triangle + watchtowers, no wall.
  // - WarCamp (Hannibal): mercenary camp + elephant stables + hex curtain & wing
  // barracks.
  if (pacing == SettlementPacing::FortifyEarly) {
    const bool fortify_now = town_stands && plan.present &&
                             plan.choice.building != nullptr &&
                             is_fortification_or_tower(plan.choice.building);
    if (fortify_now) {
      add_plan_step_intent(context, plan, intents);
      intents.back().opportunistic = true;
    }
    wish_for_nation_buildings(snapshot, context, town, pacing, intents);
    if (town_stands && town.siege_count < town.target_catapults) {
      wish(intents, town.siege_engine);
    }
    if (!fortify_now) {
      add_plan_step_intent(context, plan, intents);
      if (town_stands) {
        add_curtain_intent(snapshot, context, town, blocked_plan_slots, plan, intents);
      }
    }
  } else {
    wish_for_nation_buildings(snapshot, context, town, pacing, intents);
    const bool silhouette_fortify = town_stands && plan.present && plan.silhouette &&
                                    plan.choice.building != nullptr &&
                                    is_fortification_or_tower(plan.choice.building);
    const bool late_fortify = town_stands && plan.present && !plan.silhouette &&
                              plan.choice.building != nullptr &&
                              is_fortification_or_tower(plan.choice.building) &&
                              (pacing != SettlementPacing::EconomyFirst ||
                               standing.homes >= k_roofs_before_the_castle);
    if (silhouette_fortify || late_fortify) {
      add_plan_step_intent(context, plan, intents);
      intents.back().opportunistic = true;
    }

    if (town_stands && town.siege_count < town.target_catapults) {
      wish(intents, town.siege_engine);
    }
    constexpr int k_homes_before_a_ram = 6;
    if (town_stands && standing.homes >= k_homes_before_a_ram && standing.farms >= 2 &&
        town.siege_count >= 1 && town.ram_count < town.target_rams) {
      wish(intents, BUILDING_TYPE_RAM);
    }

    if (!(silhouette_fortify || late_fortify)) {
      add_plan_step_intent(context, plan, intents);
      if (town_stands) {
        add_curtain_intent(snapshot, context, town, blocked_plan_slots, plan, intents);
      }
    }
  }

  if (context.barracks_under_threat && standing.towers < town.targets.towers &&
      !plan_still_sites_this_itself(
          context, town, blocked_plan_slots, BUILDING_TYPE_DEFENSE_TOWER)) {
    wish(intents, BUILDING_TYPE_DEFENSE_TOWER);
  }

  wish_for_shortfalls(context, town, blocked_plan_slots, plan, intents);
  return intents;
}

auto choose_construction_intent(const AISnapshot& snapshot,
                                AIContext& context,
                                const std::vector<ConstructionIntent>& intents,
                                const ConstructionLedger& ledger) -> IntentChoice {
  IntentChoice choice;
  ResourceType saving_for = ResourceType::Count;
  context.construction_need = ResourceAmounts{};
  context.saving_for_a_roof = ResourceAmounts{};
  bool need_noted = false;
  for (const auto& intent : intents) {
    if (ledger.is_deferred(intent.type, snapshot.game_time)) {
      continue;
    }
    if (saving_for != ResourceType::Count && snapshot.has_resource_snapshot &&
        construction_cost_info(intent.type).resource_costs.get(saving_for) > 0) {
      continue;
    }
    const auto verdict = affordability_of(snapshot, intent.type);
    if (verdict.blocked) {
      if (!need_noted && intent.type != nullptr) {
        context.construction_need = construction_cost_info(intent.type).resource_costs;
        need_noted = true;
      }
      continue;
    }
    if (verdict.missing != ResourceType::Count) {

      if (choice.missing_resource == ResourceType::Count) {
        choice.missing_resource = verdict.missing;
      }
      if (intent.type != nullptr &&
          std::string_view(intent.type) == BUILDING_TYPE_HOME &&
          context.home_count < k_roofs_before_the_castle &&
          context.saving_for_a_roof.empty()) {
        context.saving_for_a_roof = construction_cost_info(intent.type).resource_costs;
      }
      const bool worth_saving_for =
          (intent.plan_slot >= 0 && !intent.opportunistic && intent.type != nullptr &&
           (std::string_view(intent.type) == BUILDING_TYPE_WALL_GATE ||
            std::string_view(intent.type) == BUILDING_TYPE_DEFENSE_TOWER)) ||
          is_siege_engine_building(intent.type);
      if (worth_saving_for && saving_for == ResourceType::Count) {
        saving_for = verdict.missing;
      }
      continue;
    }
    choice.chosen = &intent;
    break;
  }
  return choice;
}

} // namespace Game::Systems::AI
