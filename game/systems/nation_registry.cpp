#include "nation_registry.h"

#include <QDebug>

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "../core/ambient_session.h"
#include "systems/nation_loader.h"
#include "systems/troop_profile_service.h"
#include "units/combat_role.h"
#include "units/troop_catalog.h"
#include "units/troop_type.h"

namespace Game::Systems {

auto TroopType::base_resource_costs() const -> ResourceAmounts {
  if (!resource_costs.empty()) {
    return resource_costs;
  }
  return Game::Units::TroopCatalog::instance()
      .get_class_or_fallback(unit_type)
      .production.resource_costs;
}

auto NationRegistry::instance() -> NationRegistry& {
  return *Game::Session::ambient_services().nations;
}
namespace {

auto is_ranged_troop(const TroopType& troop) -> bool {
  const auto spawn = Game::Units::spawn_typeFromTroopType(troop.unit_type);
  return !troop.is_melee &&
         Game::Units::combat_role(spawn) != Game::Units::CombatRole::Noncombatant;
}

auto choose_default_nation_id(const std::vector<Nation>& nations) -> NationID {
  const auto roman =
      std::find_if(nations.begin(), nations.end(), [](const Nation& nation) {
        return nation.id == NationID::RomanRepublic;
      });
  if (roman != nations.end()) {
    return roman->id;
  }

  const auto selectable =
      std::find_if(nations.begin(), nations.end(), [](const Nation& nation) {
        return nation.playable && nation.selectable_in_skirmish;
      });
  if (selectable != nations.end()) {
    return selectable->id;
  }

  return nations.front().id;
}

} // namespace

auto Nation::get_melee_troops() const -> std::vector<const TroopType*> {
  std::vector<const TroopType*> result;
  for (const auto& troop : available_troops) {
    if (troop.is_melee) {
      result.push_back(&troop);
    }
  }
  return result;
}

auto Nation::get_ranged_troops() const -> std::vector<const TroopType*> {
  std::vector<const TroopType*> result;
  for (const auto& troop : available_troops) {
    if (is_ranged_troop(troop)) {
      result.push_back(&troop);
    }
  }
  return result;
}

auto Nation::get_troop(Game::Units::TroopType unit_type) const -> const TroopType* {
  for (const auto& troop : available_troops) {
    if (troop.unit_type == unit_type) {
      return &troop;
    }
  }
  return nullptr;
}

auto Nation::find_band(Game::Units::TroopType unit_type,
                       NationID band_nation) const -> const MercenaryBand* {
  for (const auto& band : mercenary_bands) {
    if (band.unit_type == unit_type && band.nation == band_nation) {
      return &band;
    }
  }
  return nullptr;
}

auto Nation::find_band(const std::string& band_id) const -> const MercenaryBand* {
  for (const auto& band : mercenary_bands) {
    if (band.id == band_id) {
      return &band;
    }
  }
  return nullptr;
}

auto Nation::recruiting_building(Game::Units::TroopType unit_type) const
    -> Game::Units::SpawnType {
  if (const auto* troop = get_troop(unit_type);
      troop != nullptr && troop->recruited_at.has_value()) {
    return *troop->recruited_at;
  }
  return recruiting_building_for(unit_type);
}

auto Nation::get_best_melee_troop() const -> const TroopType* {
  auto melee = get_melee_troops();
  if (melee.empty()) {
    return nullptr;
  }

  auto it = std::max_element(
      melee.begin(), melee.end(), [](const TroopType* a, const TroopType* b) {
        return a->priority < b->priority;
      });

  return *it;
}

auto Nation::get_best_ranged_troop() const -> const TroopType* {
  auto ranged = get_ranged_troops();
  if (ranged.empty()) {
    return nullptr;
  }

  auto it = std::max_element(
      ranged.begin(), ranged.end(), [](const TroopType* a, const TroopType* b) {
        return a->priority < b->priority;
      });

  return *it;
}

auto Nation::is_melee_unit(Game::Units::TroopType unit_type) const -> bool {
  const auto* troop = get_troop(unit_type);
  return troop != nullptr && troop->is_melee;
}

auto Nation::is_ranged_unit(Game::Units::TroopType unit_type) const -> bool {
  const auto* troop = get_troop(unit_type);
  return troop != nullptr && is_ranged_troop(*troop);
}

void NationRegistry::register_nation(Nation nation) {

  auto it = m_nation_index.find(nation.id);
  if (it != m_nation_index.end()) {

    m_nations[it->second] = std::move(nation);
    return;
  }

  size_t const index = m_nations.size();
  m_nations.push_back(std::move(nation));
  m_nation_index[m_nations.back().id] = index;
}

auto NationRegistry::get_nation(NationID nation_id) const -> const Nation* {
  auto it = m_nation_index.find(nation_id);
  if (it == m_nation_index.end()) {
    return nullptr;
  }
  return &m_nations[it->second];
}

auto NationRegistry::get_nation_for_player(int player_id) const -> const Nation* {

  auto it = m_player_nations.find(player_id);
  if (it != m_player_nations.end()) {
    const auto* nation = get_nation(it->second);
    return nation;
  }

  const auto* nation = get_nation(m_default_nation);
  if (nation == nullptr) {
  }
  return nation;
}

void NationRegistry::set_player_nation(int player_id, NationID nation_id) {
  m_player_nations[player_id] = nation_id;
}

auto NationRegistry::player_nation_assignments() const
    -> std::vector<std::pair<int, NationID>> {
  std::vector<std::pair<int, NationID>> assignments;
  assignments.reserve(m_player_nations.size());
  for (const auto& [player_id, nation_id] : m_player_nations) {
    assignments.emplace_back(player_id, nation_id);
  }
  std::sort(assignments.begin(), assignments.end());
  return assignments;
}

void NationRegistry::restore_player_nations(
    const std::vector<std::pair<int, NationID>>& assignments) {
  m_player_nations.clear();
  for (const auto& [player_id, nation_id] : assignments) {
    m_player_nations[player_id] = nation_id;
  }
}

void NationRegistry::register_default_nations() {
  if (m_initialized) {
    return;
  }

  clear();

  auto nations = NationLoader::load_default_nations();
  if (nations.empty()) {
    Nation roman;
    roman.id = NationID::RomanRepublic;
    roman.display_name = QT_TRANSLATE_NOOP("Nations", "Roman Republic");
    roman.primary_building = Game::Units::BuildingType::Barracks;
    roman.doctrine = "rome";

    auto append_troop = [&roman](Game::Units::TroopType type) {
      TroopType troop_entry;
      troop_entry.unit_type = type;

      const auto& troop_class =
          Game::Units::TroopCatalog::instance().get_class_or_fallback(type);
      troop_entry.display_name = troop_class.display_name;
      troop_entry.is_melee = troop_class.production.is_melee;
      troop_entry.cost = troop_class.production.cost;
      troop_entry.build_time = troop_class.production.build_time;
      troop_entry.priority = troop_class.production.priority;

      roman.available_troops.push_back(std::move(troop_entry));
    };

    append_troop(Game::Units::TroopType::Archer);
    append_troop(Game::Units::TroopType::Swordsman);
    append_troop(Game::Units::TroopType::Spearman);
    append_troop(Game::Units::TroopType::MountedSwordsman);

    register_nation(std::move(roman));
    m_default_nation = NationID::RomanRepublic;
  } else {
    NationID const fallback_default = choose_default_nation_id(nations);
    for (auto& nation : nations) {
      register_nation(std::move(nation));
    }
    m_default_nation = fallback_default;
  }

  TroopProfileService::instance().clear();
  TroopProfileService::instance().prime();
  m_initialized = true;
}

void NationRegistry::clear() {
  m_nations.clear();
  m_nation_index.clear();
  m_player_nations.clear();
  m_initialized = false;
}

void NationRegistry::clear_player_assignments() {
  m_player_nations.clear();
}

} // namespace Game::Systems
