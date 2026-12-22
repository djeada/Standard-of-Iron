#include "mercenary_behavior.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "../../nation_registry.h"
#include "../ai_doctrine_catalog.h"
#include "../ai_doctrine_rules.h"
#include "systems/ai_system/ai_types.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace Game::Systems::AI {

namespace {

constexpr float k_decision_interval = 2.0F;
constexpr int k_default_gold_floor = 60;
constexpr float k_solvency_minutes = 2.0F;
constexpr int k_troop_cap_margin = 12;

struct Treasury {
  int gold = 0;
  int food = 0;
  int income_per_minute = 0;
  int upkeep_per_minute = 0;
  int gold_floor = k_default_gold_floor;
};

auto planar(float ax, float az, float bx, float bz) -> float {
  return std::hypot(ax - bx, az - bz);
}

auto trade_income(const AISnapshot& snapshot, const Nation& nation) -> int {
  const auto& traits = nation.economy;
  if (traits.trade_income_per_minute <= 0) {
    return 0;
  }
  std::vector<const EntitySnapshot*> markets;
  std::vector<const EntitySnapshot*> farms;
  for (const auto& entity : snapshot.friendly_units) {
    if (!entity.is_building || entity.health <= 0) {
      continue;
    }
    if (entity.spawn_type == Game::Units::SpawnType::Marketplace) {
      markets.push_back(&entity);
    } else if (entity.spawn_type == Game::Units::SpawnType::Farm) {
      farms.push_back(&entity);
    }
  }
  std::sort(markets.begin(), markets.end(), [](const auto* a, const auto* b) {
    return a->id < b->id;
  });
  int income = 0;
  const int counted =
      std::min(static_cast<int>(markets.size()), traits.trade_income_max_buildings);
  for (int index = 0; index < counted; ++index) {
    const auto* market = markets[static_cast<std::size_t>(index)];
    income += traits.trade_income_per_minute;
    for (const auto* farm : farms) {
      if (planar(market->pos_x, market->pos_z, farm->pos_x, farm->pos_z) <=
          traits.trade_income_radius) {
        income += traits.trade_income_per_farm;
      }
    }
  }
  return income;
}

auto read_treasury(const AISnapshot& snapshot,
                   const AIContext& context,
                   const Nation& nation) -> Treasury {
  Treasury treasury;
  treasury.gold = snapshot.resources.get(ResourceType::Gold);
  treasury.food = snapshot.resources.get(ResourceType::Food);
  treasury.income_per_minute = trade_income(snapshot, nation);
  const auto* doctrine = context.strategy_config.doctrine;
  const int roof_gold =
      (context.barracks_under_threat || context.state == AIState::Defending)
          ? 0
          : context.saving_for_a_roof.get(ResourceType::Gold);
  treasury.gold_floor = std::max(k_default_gold_floor,
                                 doctrine != nullptr ? doctrine->settlement.gold_reserve
                                                     : k_default_gold_floor) +
                        roof_gold;

  for (const auto& entity : snapshot.friendly_units) {
    if (!entity.is_building && entity.health > 0) {
      treasury.upkeep_per_minute += entity.upkeep_per_minute;
    }
  }
  return treasury;
}

auto stays_solvent(const Treasury& treasury, int cost, int upkeep) -> bool {
  const float after =
      static_cast<float>(treasury.gold - cost) +
      k_solvency_minutes * static_cast<float>(treasury.income_per_minute -
                                              treasury.upkeep_per_minute - upkeep);
  return treasury.gold - cost >= treasury.gold_floor && after >= 0.0F;
}

auto idle_building(const AISnapshot& snapshot,
                   Game::Units::SpawnType type) -> const EntitySnapshot* {
  for (const auto& entity : snapshot.friendly_units) {
    if (entity.is_building && entity.health > 0 && entity.spawn_type == type &&
        entity.production.has_component && !entity.production.in_progress &&
        entity.production.queue_size == 0) {
      return &entity;
    }
  }
  return nullptr;
}

auto fighting_squads(const AISnapshot& snapshot, int& hired) -> int {
  int squads = 0;
  hired = 0;
  for (const auto& entity : snapshot.friendly_units) {
    if (entity.is_building || entity.health <= 0 || entity.is_commander ||
        !Game::Units::is_combatant_spawn(entity.spawn_type)) {
      continue;
    }
    ++squads;
    if (entity.upkeep_per_minute > 0) {
      ++hired;
    }
  }
  return squads;
}

auto squads_of(const AISnapshot& snapshot, Game::Units::SpawnType type) -> int {
  int count = 0;
  for (const auto& entity : snapshot.friendly_units) {
    if (entity.health > 0 && !entity.is_building && entity.spawn_type == type) {
      ++count;
    }
    if (entity.is_building && entity.production.has_component) {
      if (entity.production.in_progress &&
          Game::Units::spawn_typeFromTroopType(entity.production.product_type) ==
              type) {
        ++count;
      }
      for (const auto queued : entity.production.queued) {
        if (Game::Units::spawn_typeFromTroopType(queued) == type) {
          ++count;
        }
      }
    }
  }
  return count;
}

auto band_arm(const Nation& nation, const MercenaryBand& band) -> DoctrineArm {
  const auto spawn = Game::Units::spawn_typeFromTroopType(band.unit_type);
  if (Game::Units::is_cavalry(spawn)) {
    return DoctrineArm::Cavalry;
  }
  if (nation.is_ranged_unit(band.unit_type)) {
    return DoctrineArm::Missile;
  }
  return DoctrineArm::Infantry;
}

auto arm_deficit(const AIContext& context,
                 const DoctrineRecruitment* recruitment,
                 DoctrineArm arm) -> float {
  const float cavalry = recruitment != nullptr
                            ? std::clamp(recruitment->cavalry_share, 0.0F, 1.0F)
                            : 0.15F;
  const float siege =
      recruitment != nullptr ? std::clamp(recruitment->siege_share, 0.0F, 1.0F) : 0.0F;
  const float foot = std::max(0.0F, 1.0F - cavalry - siege);
  const float ranged_share =
      recruitment != nullptr ? std::clamp(recruitment->ranged_share, 0.0F, 1.0F) : 0.4F;
  const float missile = foot * ranged_share;
  const float infantry = foot - missile;

  const int total = std::max(1,
                             context.melee_count + context.ranged_count +
                                 context.cavalry_count + context.siege_count);
  switch (arm) {
  case DoctrineArm::Cavalry:
    return cavalry -
           static_cast<float>(context.cavalry_count) / static_cast<float>(total);
  case DoctrineArm::Missile:
    return missile -
           static_cast<float>(context.ranged_count) / static_cast<float>(total);
  case DoctrineArm::Infantry:
    return infantry -
           static_cast<float>(context.melee_count) / static_cast<float>(total);
  case DoctrineArm::Siege:
    return 0.0F;
  }
  return 0.0F;
}

auto choose_affordable_band(const Nation& nation,
                            const AIContext& context,
                            const DoctrineRecruitment* recruitment,
                            const Treasury& treasury,
                            int hire_turn) -> const MercenaryBand* {
  const MercenaryBand* best = nullptr;
  float best_score = -std::numeric_limits<float>::infinity();

  for (std::size_t idx = 0; idx < nation.mercenary_bands.size(); ++idx) {
    const auto& band = nation.mercenary_bands[idx];
    if (!stays_solvent(treasury, band.gold, band.upkeep_per_minute)) {
      continue;
    }

    const DoctrineArm arm = band_arm(nation, band);
    float score = arm_deficit(context, recruitment, arm) * 3.0F;

    // Strongly respect the commander's preferred troop order.
    if (recruitment != nullptr && !recruitment->preferred.empty()) {
      const auto name = Game::Units::troop_typeToString(band.unit_type);
      const auto it =
          std::find(recruitment->preferred.begin(), recruitment->preferred.end(), name);
      if (it != recruitment->preferred.end()) {
        const auto rank =
            static_cast<int>(std::distance(recruitment->preferred.begin(), it));
        score += 1.4F - 0.25F * static_cast<float>(std::min(rank, 4));
      }
    }

    // Small deterministic tie-breaker so equal-score bands rotate naturally.
    const std::size_t rotate_slot =
        (idx + static_cast<std::size_t>(hire_turn)) %
        std::max<std::size_t>(1U, nation.mercenary_bands.size());
    score += 0.02F * static_cast<float>(rotate_slot);

    if (score > best_score) {
      best_score = score;
      best = &band;
    }
  }
  return best;
}

void set_rally(const EntitySnapshot& building,
               const AIContext& context,
               std::vector<AICommand>& out) {
  const AIBase* main = nullptr;
  for (const auto& base : context.bases) {
    if (base.id == context.main_base_id) {
      main = &base;
    }
  }
  if (main == nullptr) {
    return;
  }
  const float x =
      context.station.source != StationSource::None ? context.station.x : main->rally_x;
  const float z =
      context.station.source != StationSource::None ? context.station.z : main->rally_z;
  if (building.production.rally_set &&
      planar(building.production.rally_x, building.production.rally_z, x, z) < 2.0F) {
    return;
  }
  AICommand rally;
  rally.type = AICommandType::SetRallyPoint;
  rally.building_id = building.id;
  rally.rally_x = x;
  rally.rally_z = z;
  out.push_back(std::move(rally));
}

void plan_elephant_stables(const AISnapshot& snapshot,
                           const AIContext& context,
                           const Nation& nation,
                           const DoctrineRecruitment* recruitment,
                           Treasury& treasury,
                           std::vector<AICommand>& out_commands) {
  const auto* stables =
      idle_building(snapshot, Game::Units::SpawnType::ElephantStables);
  if (stables == nullptr) {
    return;
  }
  set_rally(*stables, context, out_commands);

  const auto* elephant = nation.get_troop(Game::Units::TroopType::Elephant);
  if (elephant == nullptr) {
    return;
  }
  if (elephant->max_squads > 0 &&
      squads_of(snapshot, Game::Units::SpawnType::Elephant) >= elephant->max_squads) {
    return;
  }
  const bool wanted =
      recruitment != nullptr && std::find(recruitment->preferred.begin(),
                                          recruitment->preferred.end(),
                                          "elephant") != recruitment->preferred.end();
  constexpr int k_rich = 600;
  if (!wanted && treasury.gold < k_rich) {
    return;
  }

  for (const auto type : k_all_resource_types) {
    const int need = elephant->resource_costs.get(type);
    const int extra = type == ResourceType::Food ? 40 : 0;
    if (snapshot.resources.get(type) < need + extra) {
      return;
    }
  }
  const int gold_cost = elephant->resource_costs.get(ResourceType::Gold);
  if (!stays_solvent(treasury, gold_cost, 0)) {
    return;
  }

  AICommand hire;
  hire.type = AICommandType::StartProduction;
  hire.building_id = stables->id;
  hire.product_type = Game::Units::TroopType::Elephant;
  out_commands.push_back(std::move(hire));
  treasury.gold -= gold_cost;
}

} // namespace

void MercenaryBehavior::execute(const AISnapshot& snapshot,
                                AIContext& context,
                                float delta_time,
                                std::vector<AICommand>& out_commands) {
  m_timer += delta_time;
  if (m_timer < k_decision_interval) {
    return;
  }
  m_timer = 0.0F;
  const auto* nation = context.nation;
  if (nation == nullptr || !snapshot.has_resource_snapshot) {
    return;
  }
  if (snapshot.troop_count >= 0 && snapshot.max_troops_per_player > 0 &&
      snapshot.troop_count + k_troop_cap_margin > snapshot.max_troops_per_player) {
    return;
  }

  Treasury treasury = read_treasury(snapshot, context, *nation);
  const auto* doctrine = context.strategy_config.doctrine;
  const DoctrineRecruitment* recruitment =
      doctrine != nullptr ? &doctrine->recruitment : nullptr;

  plan_elephant_stables(
      snapshot, context, *nation, recruitment, treasury, out_commands);

  const auto* camp = idle_building(snapshot, Game::Units::SpawnType::MercenaryCamp);
  if (camp == nullptr || nation->mercenary_bands.empty()) {
    return;
  }
  set_rally(*camp, context, out_commands);

  const MercenaryBand* band =
      choose_affordable_band(*nation, context, recruitment, treasury, m_hires);
  if (band == nullptr) {
    return;
  }

  int hired = 0;
  const int squads = fighting_squads(snapshot, hired);
  const float share = recruitment != nullptr ? recruitment->mercenary_share : 0.3F;
  constexpr int k_too_small_to_shape = 4;
  const bool under_share =
      squads < k_too_small_to_shape ||
      static_cast<float>(hired) < share * static_cast<float>(squads + 1);
  const bool burst = context.wave.assembling || context.barracks_under_threat ||
                     context.state == AIState::Defending ||
                     treasury.gold >= 3 * band->gold + treasury.gold_floor;
  if (!under_share && !burst) {
    return;
  }

  AICommand hire;
  hire.type = AICommandType::StartProduction;
  hire.building_id = camp->id;
  hire.product_type = band->unit_type;
  hire.band_nation = band->nation;
  out_commands.push_back(std::move(hire));
  ++m_hires;
}

auto MercenaryBehavior::should_execute(const AISnapshot& snapshot,
                                       const AIContext& context) const -> bool {
  (void)snapshot;
  if (is_no_economy_nation(context) || context.nation == nullptr) {
    return false;
  }
  return !context.nation->mercenary_bands.empty() ||
         std::find(context.nation->unique_buildings.begin(),
                   context.nation->unique_buildings.end(),
                   "elephant_stables") != context.nation->unique_buildings.end();
}

} // namespace Game::Systems::AI
