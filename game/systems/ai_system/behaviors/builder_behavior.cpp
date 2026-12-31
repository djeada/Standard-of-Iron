#include "builder_behavior.h"

#include <QVector2D>

#include <utility>

#include "../../economy/construction_cost_catalog.h"
#include "../../nation_registry.h"
#include "../ai_base_manager.h"
#include "../ai_doctrine_catalog.h"
#include "../ai_doctrine_rules.h"
#include "../ai_settlement_frame.h"
#include "builder_affordability.h"
#include "builder_catalog.h"
#include "builder_orders.h"
#include "builder_site_geometry.h"
#include "builder_site_planner.h"
#include "builder_town_plan.h"
#include "units/spawn_type.h"

namespace Game::Systems::AI {

namespace {

constexpr int k_smallest_useful_work_party = 4;
constexpr float k_unsited_retry_seconds = 60.0F;
constexpr float k_cut_off_slot_embargo_seconds = 90.0F;
constexpr float k_obstructed_slot_embargo_seconds = 30.0F;

auto desired_work_parties(const AIContext& context) -> int {
  return std::clamp(context.macro_targets.builder_count, 3, 6);
}

auto parallel_wall_crews_for(const AIContext& context) -> int {
  if (const auto* doctrine = context.strategy_config.doctrine; doctrine != nullptr) {
    return std::clamp(doctrine->settlement.parallel_wall_crews, 1, 4);
  }
  return context.strategy_config.strategy == AIStrategy::Defensive ? 3 : 2;
}

} // namespace

void BuilderBehavior::divide_work_parties(const AISnapshot& snapshot,
                                          const AIContext& context,
                                          std::vector<AICommand>& out_commands) const {
  const int wanted = desired_work_parties(context);
  if (context.builder_count >= wanted) {
    return;
  }

  const EntitySnapshot* biggest = nullptr;
  for (const auto& entity : snapshot.friendly_units) {
    if (entity.spawn_type != Game::Units::SpawnType::Builder) {
      continue;
    }

    if (entity.squad_strength < k_smallest_useful_work_party * 2) {
      continue;
    }
    if (biggest == nullptr || entity.squad_strength > biggest->squad_strength) {
      biggest = &entity;
    }
  }
  if (biggest == nullptr) {
    return;
  }

  AICommand command;
  command.type = AICommandType::DivideSquads;
  command.units.push_back(biggest->id);
  out_commands.push_back(std::move(command));
}

void BuilderBehavior::note_abandoned_sites(const AISnapshot& snapshot) {
  for (const auto& entity : snapshot.friendly_units) {
    const auto& work = entity.builder_production;
    if (work.has_component && work.gave_up_site_unreachable) {
      m_ledger.note_unreachable_site(
          work.construction_site_x, work.construction_site_z, snapshot.game_time);
    }
  }
}

auto BuilderBehavior::resolve_site(const AISnapshot& snapshot,
                                   const AIContext& context,
                                   const ConstructionIntent* chosen) -> PendingSite {
  PendingSite site;
  site.building = chosen != nullptr ? chosen->type : nullptr;
  site.x = context.base_pos_x;
  site.z = context.base_pos_z;
  if (chosen == nullptr) {
    return site;
  }
  site.rotation_y = chosen->rotation_y;
  site.plan_slot = chosen->plan_slot;
  site.expansion = chosen->expansion;

  if (chosen->site_known) {
    site.x = chosen->x;
    site.z = chosen->z;
    site.resolved = true;

    float reach_x = site.x;
    float reach_z = site.z;
    clamp_to_map_bounds(snapshot, reach_x, reach_z);
    if (!site_is_workable(snapshot, m_ledger, site.building, reach_x, reach_z)) {
      m_ledger.embargo_plan_slot(site.plan_slot,
                                 snapshot.game_time + k_cut_off_slot_embargo_seconds);
      site.building = nullptr;
      site.resolved = false;
    }
    return site;
  }
  if (!context.has_base_anchor) {
    site.resolved = true;
    return site;
  }

  const ResolvedSite found = find_free_site(
      snapshot, context, m_ledger, site.building, m_construction_counter);
  if (found.resolved) {
    site.x = found.x;
    site.z = found.z;
    site.resolved = true;
    return site;
  }

  m_ledger.defer(site.building, snapshot.game_time + k_unsited_retry_seconds);
  site.building = nullptr;
  return site;
}

auto BuilderBehavior::issue_construction(const AISnapshot& snapshot,
                                         AIContext& context,
                                         BuilderPool& pool,
                                         const PendingSite& site,
                                         std::vector<AICommand>& out_commands) -> bool {
  float construction_x = site.x;
  float construction_z = site.z;
  clamp_to_map_bounds(snapshot, construction_x, construction_z);

  if (!order_construction(snapshot,
                          context,
                          pool,
                          site.building,
                          construction_x,
                          construction_z,
                          site.rotation_y,
                          out_commands)) {
    return false;
  }

  if (site.expansion) {
    AIBaseManager::note_expansion_order(
        context, snapshot.game_time, construction_x, construction_z);
  }
  if (site.plan_slot >= 0 && !context.settlement_facing_locked) {
    const QVector2D facing = settlement_facing(context, snapshot);
    context.settlement_facing_x = facing.x();
    context.settlement_facing_z = facing.y();
    context.settlement_facing_locked = true;
  }
  m_ledger.note_order(site.building,
                      static_cast<int>(context.buildings.size()),
                      snapshot.game_time,
                      site.plan_slot);
  m_ledger.note_site_order(construction_x,
                           construction_z,
                           site.plan_slot,
                           snapshot.game_time,
                           is_fortification(site.building));
  m_construction_counter++;
  return true;
}

auto BuilderBehavior::run_construction_cycle(const AISnapshot& snapshot,
                                             AIContext& context,
                                             BuilderPool& pool,
                                             std::vector<AICommand>& out_commands)
    -> bool {
  const SettlementAssessment town = assess_settlement(snapshot, context);
  auto intents =
      gather_construction_intents(snapshot,
                                  context,
                                  town,
                                  m_ledger.blocked_plan_slots_at(snapshot.game_time),
                                  m_construction_counter);
  IntentChoice choice =
      choose_construction_intent(snapshot, context, intents, m_ledger);

  if (choice.missing_resource != ResourceType::Count) {
    order_harvest(snapshot,
                  context,
                  choice.missing_resource,
                  m_stalls.sour_nodes(),
                  pool,
                  out_commands);
  }

  PendingSite site = resolve_site(snapshot, context, choice.chosen);

  constexpr int k_unsited_fallbacks = 4;
  for (int fallback = 0; fallback < k_unsited_fallbacks && choice.chosen != nullptr &&
                         site.building == nullptr;
       ++fallback) {
    intents.erase(intents.begin() + (choice.chosen - intents.data()));
    choice = choose_construction_intent(snapshot, context, intents, m_ledger);
    site = resolve_site(snapshot, context, choice.chosen);
  }

  bool wanted_a_builder = false;
  if (site.building != nullptr && site.resolved && site.plan_slot >= 0) {
    const ClearingOutcome outcome = clear_node_in_the_way(snapshot,
                                                          m_stalls.sour_nodes(),
                                                          pool,
                                                          site.building,
                                                          site.x,
                                                          site.z,
                                                          out_commands);
    if (outcome != ClearingOutcome::Unobstructed) {
      wanted_a_builder = outcome == ClearingOutcome::NoBuilder;
      if (outcome == ClearingOutcome::NoBuilder) {
        // Nobody free to cut the tree: set the step aside a while and let the
        // plan go on with the links beyond it rather than stall the whole wall.
        m_ledger.embargo_plan_slot(
            site.plan_slot, snapshot.game_time + k_obstructed_slot_embargo_seconds);
      }
      site.building = nullptr;
    }
  }

  // A tree on a gate's ground is cut before the idle builders go to the fields:
  // handed out the other way round, the fields took every free man, the gate
  // waited for an axe that never came, and so did every wall behind it.
  order_field_work(
      snapshot, context, pool, starved_of_food(snapshot) ? 0 : 1, out_commands);
  order_repairs(snapshot, pool, 1, out_commands);

  if (site.building != nullptr && site.resolved) {
    const bool issued = issue_construction(snapshot, context, pool, site, out_commands);
    wanted_a_builder = !issued;

    // Dispatch parallel wall crews along the growing curtain when we have free
    // builders and wood so fortresses (like Fabius's double castrum) rise
    // briskly on both arms instead of crawling at 1 link every 3 seconds.
    const int max_crews = parallel_wall_crews_for(context);
    if (issued && site.plan_slot >= 0 && is_fortification(site.building) &&
        max_crews > 1 && context.has_base_anchor && town.town_plan != nullptr) {
      ResourceAmounts remaining_stock = snapshot.resources;
      const auto first_cost = construction_cost_info(site.building).resource_costs;
      for (const auto type : k_all_resource_types) {
        remaining_stock.set(type, remaining_stock.get(type) - first_cost.get(type));
      }
      auto blocked = m_ledger.blocked_plan_slots_at(snapshot.game_time);
      blocked.push_back(site.plan_slot);

      const auto can_pay_extra = [&snapshot, &remaining_stock](const char* building) {
        if (!snapshot.has_resource_snapshot) {
          return true;
        }
        const auto cost = construction_cost_info(building).resource_costs;
        for (const auto type : k_all_resource_types) {
          if (remaining_stock.get(type) < cost.get(type)) {
            return false;
          }
        }
        return true;
      };

      for (int crew = 1; crew < max_crews; ++crew) {
        PlanStepChoice next_link;
        if (!authored_fortification_step(
                context, snapshot, town, blocked, can_pay_extra, next_link)) {
          break;
        }
        if (!is_fortification(next_link.building)) {
          blocked.push_back(next_link.slot);
          continue;
        }
        PendingSite extra;
        extra.building = next_link.building;
        extra.x = context.base_pos_x + next_link.offset.x();
        extra.z = context.base_pos_z + next_link.offset.z();
        extra.rotation_y = next_link.rotation_y;
        extra.plan_slot = next_link.slot;
        extra.resolved = true;
        float reach_x = extra.x;
        float reach_z = extra.z;
        clamp_to_map_bounds(snapshot, reach_x, reach_z);
        if (!site_is_workable(snapshot, m_ledger, extra.building, reach_x, reach_z)) {
          blocked.push_back(extra.plan_slot);
          continue;
        }
        if (!issue_construction(snapshot, context, pool, extra, out_commands)) {
          break;
        }
        blocked.push_back(extra.plan_slot);
        const auto cost = construction_cost_info(extra.building).resource_costs;
        for (const auto type : k_all_resource_types) {
          remaining_stock.set(type, remaining_stock.get(type) - cost.get(type));
        }
      }
    }
  }
  return wanted_a_builder;
}

void BuilderBehavior::execute(const AISnapshot& snapshot,
                              AIContext& context,
                              float delta_time,
                              std::vector<AICommand>& out_commands) {
  if (is_no_economy_nation(context)) {
    return;
  }

  note_abandoned_sites(snapshot);

  m_construction_timer += delta_time;
  if (m_construction_timer < 3.0F) {
    return;
  }
  m_construction_timer = 0.0F;

  m_stalls.review(snapshot, snapshot.game_time);
  BuilderPool pool = BuilderPool::gather(snapshot, m_stalls);

  const bool wanted_a_builder =
      run_construction_cycle(snapshot, context, pool, out_commands);

  divide_work_parties(snapshot, context, out_commands);
  m_gather.manage(snapshot, context, wanted_a_builder, pool, out_commands);
}

auto BuilderBehavior::should_execute(const AISnapshot& snapshot,
                                     const AIContext& context) const -> bool {
  (void)snapshot;
  if (is_no_economy_nation(context)) {
    return false;
  }

  return context.builder_count > 0;
}

} // namespace Game::Systems::AI
