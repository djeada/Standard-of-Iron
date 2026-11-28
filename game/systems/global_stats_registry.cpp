#include "global_stats_registry.h"

#include <QJsonObject>

#include <algorithm>
#include <unordered_map>

#include "../core/ambient_session.h"
#include "../core/component_core.h"
#include "../core/ownership_constants.h"
#include "../core/world.h"
#include "../session/simulation_clock.h"
#include "core/event_manager.h"
#include "nation_registry.h"
#include "owner_registry.h"
#include "troop_count_registry.h"
#include "units/spawn_type.h"

namespace Game::Systems {
namespace {

auto counts_as_troop(Game::Units::SpawnType spawn_type) -> bool {
  return Game::Units::is_troop_spawn(spawn_type);
}

auto is_soldier(Game::Units::SpawnType spawn_type) -> bool {
  return counts_as_troop(spawn_type) && spawn_type != Game::Units::SpawnType::Builder &&
         spawn_type != Game::Units::SpawnType::Civilian;
}

auto men_of(Engine::Core::EntityID unit_id, Game::Units::SpawnType spawn_type) -> int {
  const auto* world = Game::Session::ambient_services().world;
  if (world != nullptr) {
    if (const auto* unit = world->try_get<Engine::Core::UnitComponent>(unit_id)) {
      return std::max(1, squad_men(*unit));
    }
  }
  return std::max(1, troop_type_men(NationID::RomanRepublic, spawn_type));
}

auto killer_is_contender(int killer_owner_id) -> bool {
  if (killer_owner_id == 0) {
    return true;
  }
  if (Game::Core::is_neutral_owner(killer_owner_id)) {
    return false;
  }
  const auto* nations = Game::Session::ambient_services().nations;
  const auto* nation =
      nations != nullptr ? nations->get_nation_for_player(killer_owner_id) : nullptr;
  return nation == nullptr || nation->id != NationID::IronSepulcher;
}

} // namespace

auto GlobalStatsRegistry::instance() -> GlobalStatsRegistry& {
  return *Game::Session::ambient_services().stats;
}

void GlobalStatsRegistry::initialize() {
  m_unit_spawned_subscription =
      Engine::Core::ScopedEventSubscription<Engine::Core::UnitSpawnedEvent>(
          [this](const Engine::Core::UnitSpawnedEvent& e) { on_unit_spawned(e); });

  m_unit_recruited_subscription =
      Engine::Core::ScopedEventSubscription<Engine::Core::UnitRecruitedEvent>(
          [this](const Engine::Core::UnitRecruitedEvent& e) { on_unit_recruited(e); });

  m_unit_died_subscription =
      Engine::Core::ScopedEventSubscription<Engine::Core::UnitDiedEvent>(
          [this](const Engine::Core::UnitDiedEvent& e) { on_unit_died(e); });

  m_barrack_captured_subscription =
      Engine::Core::ScopedEventSubscription<Engine::Core::BarrackCapturedEvent>(
          [this](const Engine::Core::BarrackCapturedEvent& e) {
            on_barrack_captured(e);
          });
}

void GlobalStatsRegistry::clear() {
  m_player_stats.clear();
}

auto GlobalStatsRegistry::serialize_counters() const -> QJsonArray {
  QJsonArray counters;
  for (const auto& [owner_id, stats] : m_player_stats) {
    QJsonObject entry;
    entry["owner_id"] = owner_id;
    entry["troops_recruited"] = stats.troops_recruited;
    entry["enemies_killed"] = stats.enemies_killed;
    entry["losses"] = stats.losses;
    entry["losses_to_wild"] = stats.losses_to_wild;
    counters.append(entry);
  }
  return counters;
}

void GlobalStatsRegistry::restore_counters(const QJsonArray& counters) {
  for (const QJsonValue value : counters) {
    const QJsonObject entry = value.toObject();
    if (!entry.contains("owner_id")) {
      continue;
    }
    auto& stats = m_player_stats[entry.value("owner_id").toInt()];
    stats.troops_recruited = entry.value("troops_recruited").toInt();
    stats.enemies_killed = entry.value("enemies_killed").toInt();
    stats.losses = entry.value("losses").toInt();
    stats.losses_to_wild = entry.value("losses_to_wild").toInt();
  }
}

auto GlobalStatsRegistry::get_stats(int owner_id) const -> const PlayerStats* {
  auto it = m_player_stats.find(owner_id);
  if (it != m_player_stats.end()) {
    return &it->second;
  }
  return nullptr;
}

auto GlobalStatsRegistry::get_stats(int owner_id) -> PlayerStats* {
  auto it = m_player_stats.find(owner_id);
  if (it != m_player_stats.end()) {
    return &it->second;
  }
  return nullptr;
}

void GlobalStatsRegistry::mark_game_start(int owner_id) {
  auto& stats = m_player_stats[owner_id];
  stats.game_start_sim_sec = Game::Session::ambient_services().clock->now_seconds();
  stats.game_ended = false;
  stats.play_time_sec = 0.0F;
}

void GlobalStatsRegistry::mark_game_end(int owner_id) {
  auto it = m_player_stats.find(owner_id);
  if (it != m_player_stats.end() && !it->second.game_ended) {
    it->second.game_end_sim_sec =
        Game::Session::ambient_services().clock->now_seconds();
    it->second.game_ended = true;
    it->second.play_time_sec =
        static_cast<float>(it->second.game_end_sim_sec - it->second.game_start_sim_sec);
  }
}

auto GlobalStatsRegistry::is_frozen(int owner_id) const -> bool {
  const auto it = m_player_stats.find(owner_id);
  return it != m_player_stats.end() && it->second.game_ended;
}

void GlobalStatsRegistry::on_unit_spawned(const Engine::Core::UnitSpawnedEvent& event) {
  if (is_frozen(event.owner_id)) {
    return;
  }
  auto& stats = m_player_stats[event.owner_id];

  if (event.spawn_type == Game::Units::SpawnType::Barracks) {
    stats.barracks_owned++;
  }
}

void GlobalStatsRegistry::on_unit_recruited(
    const Engine::Core::UnitRecruitedEvent& event) {
  if (is_frozen(event.owner_id) || !is_soldier(event.spawn_type)) {
    return;
  }
  m_player_stats[event.owner_id].troops_recruited +=
      men_of(event.unit_id, event.spawn_type);
}

void GlobalStatsRegistry::on_unit_died(const Engine::Core::UnitDiedEvent& event) {

  const int men =
      counts_as_troop(event.spawn_type) ? men_of(event.unit_id, event.spawn_type) : 0;

  if (!is_frozen(event.owner_id)) {
    auto it = m_player_stats.find(event.owner_id);
    if (it != m_player_stats.end()) {
      if (!event.disbanded) {
        it->second.losses += men;
        if (men > 0 && !killer_is_contender(event.killer_owner_id)) {
          it->second.losses_to_wild += men;
        }
      }
      if (event.spawn_type == Game::Units::SpawnType::Barracks) {
        it->second.barracks_owned--;
        if (it->second.barracks_owned < 0) {
          it->second.barracks_owned = 0;
        }
      }
    }
  }

  if (event.disbanded || men <= 0 || event.killer_owner_id == 0 ||
      event.killer_owner_id == event.owner_id || is_frozen(event.killer_owner_id)) {
    return;
  }

  const bool wild_killer = Game::Core::is_neutral_owner(event.killer_owner_id);
  if (wild_killer ||
      OwnerRegistry::instance().are_enemies(event.killer_owner_id, event.owner_id)) {
    m_player_stats[event.killer_owner_id].enemies_killed += men;
  }
}

void GlobalStatsRegistry::on_barrack_captured(
    const Engine::Core::BarrackCapturedEvent& event) {

  if (!is_frozen(event.previous_owner_id)) {
    auto prev_it = m_player_stats.find(event.previous_owner_id);
    if (prev_it != m_player_stats.end() && event.previous_owner_id != -1) {
      prev_it->second.barracks_owned--;
      if (prev_it->second.barracks_owned < 0) {
        prev_it->second.barracks_owned = 0;
      }
    }
  }

  if (is_frozen(event.new_owner_id)) {
    return;
  }
  auto& new_stats = m_player_stats[event.new_owner_id];
  new_stats.barracks_owned++;
}

void GlobalStatsRegistry::rebuild_from_world(Engine::Core::World& world) {

  std::unordered_map<int, double> start_times;
  std::unordered_map<int, int> troops_recruited_values;
  std::unordered_map<int, int> enemies_killed_values;
  std::unordered_map<int, int> losses_values;
  std::unordered_map<int, int> wild_losses_values;
  for (auto& [owner_id, stats] : m_player_stats) {
    start_times[owner_id] = stats.game_start_sim_sec;
    troops_recruited_values[owner_id] = stats.troops_recruited;
    enemies_killed_values[owner_id] = stats.enemies_killed;
    losses_values[owner_id] = stats.losses;
    wild_losses_values[owner_id] = stats.losses_to_wild;
  }

  m_player_stats.clear();

  for (auto& [owner_id, start_time] : start_times) {
    m_player_stats[owner_id].game_start_sim_sec = start_time;
    m_player_stats[owner_id].troops_recruited = troops_recruited_values[owner_id];
    m_player_stats[owner_id].enemies_killed = enemies_killed_values[owner_id];
    m_player_stats[owner_id].losses = losses_values[owner_id];
    m_player_stats[owner_id].losses_to_wild = wild_losses_values[owner_id];
  }

  for (auto [entity_id, unit] : world.view<Engine::Core::UnitComponent>()) {
    (void)entity_id;
    if (unit.health <= 0) {
      continue;
    }

    auto& stats = m_player_stats[unit.owner_id];

    if (unit.spawn_type == Game::Units::SpawnType::Barracks) {
      stats.barracks_owned++;
    }
  }
}

} // namespace Game::Systems
