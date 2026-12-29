#include "global_stats_registry.h"

#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <optional>
#include <unordered_map>

#include "../core/ambient_session.h"
#include "../core/component_commander.h"
#include "../core/component_core.h"
#include "../core/gold_vein_query.h"
#include "../core/ownership_constants.h"
#include "../core/world.h"
#include "../session/simulation_clock.h"
#include "core/event_manager.h"
#include "nation_registry.h"
#include "owner_registry.h"
#include "troop_count_registry.h"
#include "units/combat_role.h"
#include "units/spawn_type.h"

namespace Game::Systems {
namespace {

auto vein_anchor(Engine::Core::EntityID id) -> bool {
  auto* world = Game::Session::ambient_services().world;
  return world != nullptr && is_gold_vein_anchor(*world, id);
}

auto location(Engine::Core::EntityID id) -> const Engine::Core::TransformComponent* {
  const auto* world = Game::Session::ambient_services().world;
  return world != nullptr ? world->try_get<Engine::Core::TransformComponent>(id)
                          : nullptr;
}

auto counts_as_troop(Game::Units::SpawnType spawn_type) -> bool {
  return Game::Units::is_troop_spawn(spawn_type);
}

auto is_soldier(Game::Units::SpawnType spawn_type) -> bool {
  return counts_as_troop(spawn_type) &&
         Game::Units::combat_role(spawn_type) != Game::Units::CombatRole::Noncombatant;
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

// The troop class of the entity that struck a killing blow, while it still
// stands in the world; towers, traps and vanished killers have none.
auto killer_troop_class(Engine::Core::EntityID killer_id) -> std::optional<TroopClass> {
  if (killer_id == 0) {
    return std::nullopt;
  }
  const auto* world = Game::Session::ambient_services().world;
  const auto* killer = world != nullptr
                           ? world->try_get<Engine::Core::UnitComponent>(killer_id)
                           : nullptr;
  if (killer == nullptr || Game::Units::is_building_spawn(killer->spawn_type)) {
    return std::nullopt;
  }
  return troop_class_of(killer->spawn_type);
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

auto troop_class_of(Game::Units::SpawnType spawn_type) -> TroopClass {
  using Game::Units::SpawnType;
  switch (spawn_type) {
  case SpawnType::Archer:
  case SpawnType::SkeletonArcher:
  case SpawnType::IronDragon:
  case SpawnType::Slinger:
  case SpawnType::Velites:
    return TroopClass::Ranged;
  case SpawnType::MountedSwordsman:
  case SpawnType::HorseArcher:
  case SpawnType::HorseSpearman:
    return TroopClass::Cavalry;
  case SpawnType::Elephant:
    return TroopClass::Elephants;
  case SpawnType::Catapult:
  case SpawnType::Ballista:
  case SpawnType::Ram:
  case SpawnType::SiegeTower:
    return TroopClass::Siege;
  case SpawnType::Healer:
  case SpawnType::Philosopher:
  case SpawnType::GravePriest:
    return TroopClass::Support;
  case SpawnType::RomanLegionOrganizer:
  case SpawnType::RomanVeteranConsul:
  case SpawnType::RomanFieldCommander:
  case SpawnType::CarthageSpearCommander:
  case SpawnType::CarthageBowCommander:
  case SpawnType::CarthageSwordCommander:
    return TroopClass::Commanders;
  case SpawnType::Builder:
  case SpawnType::Civilian:
  case SpawnType::SupplyWagon:
    return TroopClass::Workers;
  default:
    return TroopClass::Infantry;
  }
}

auto troop_class_key(TroopClass troop_class) -> std::string_view {
  switch (troop_class) {
  case TroopClass::Infantry:
    return "infantry";
  case TroopClass::Ranged:
    return "ranged";
  case TroopClass::Cavalry:
    return "cavalry";
  case TroopClass::Elephants:
    return "elephants";
  case TroopClass::Siege:
    return "siege";
  case TroopClass::Support:
    return "support";
  case TroopClass::Commanders:
    return "commanders";
  case TroopClass::Workers:
    return "workers";
  }
  return "infantry";
}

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

  m_combat_hit_subscription =
      Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent>(
          [this](const Engine::Core::CombatHitEvent& e) { on_combat_hit(e); });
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
    QJsonObject by_class;
    for (std::size_t i = 0; i < k_troop_class_count; ++i) {
      if (stats.losses_by_class[i] != 0) {
        by_class[QString::fromLatin1(
            troop_class_key(static_cast<TroopClass>(i)).data())] =
            stats.losses_by_class[i];
      }
    }
    if (!by_class.isEmpty()) {
      entry["losses_by_class"] = by_class;
    }
    QJsonObject kills_by_class;
    for (std::size_t i = 0; i < k_troop_class_count; ++i) {
      if (stats.kills_by_class[i] != 0) {
        kills_by_class[QString::fromLatin1(
            troop_class_key(static_cast<TroopClass>(i)).data())] =
            stats.kills_by_class[i];
      }
    }
    if (!kills_by_class.isEmpty()) {
      entry["kills_by_class"] = kills_by_class;
    }
    if (stats.commander_damage != 0 || stats.commander_structure_damage != 0) {
      entry["commander_damage"] = stats.commander_damage;
      entry["commander_men_felled"] = stats.commander_men_felled;
      entry["commander_structure_damage"] = stats.commander_structure_damage;
    }
    QJsonArray cells;
    for (const auto& [cell, losses] : stats.battlefield_losses) {
      cells.append(QJsonArray{cell.first, cell.second, losses});
    }
    entry["battlefield_losses"] = cells;
    entry["captures"] = stats.captures;
    entry["all_commander_damage"] = stats.all_commander_damage;
    entry["all_commander_structure_damage"] = stats.all_commander_structure_damage;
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
    const QJsonObject by_class = entry.value("losses_by_class").toObject();
    const QJsonObject kills_by_class = entry.value("kills_by_class").toObject();
    for (std::size_t i = 0; i < k_troop_class_count; ++i) {
      const QString key =
          QString::fromLatin1(troop_class_key(static_cast<TroopClass>(i)).data());
      stats.losses_by_class[i] = by_class.value(key).toInt();
      stats.kills_by_class[i] = kills_by_class.value(key).toInt();
    }
    stats.commander_damage = entry.value("commander_damage").toInt();
    stats.commander_men_felled = entry.value("commander_men_felled").toInt();
    stats.commander_structure_damage =
        entry.value("commander_structure_damage").toInt();
    stats.all_commander_damage =
        entry.value("all_commander_damage").toInt(stats.commander_damage);
    stats.all_commander_structure_damage = entry.value("all_commander_structure_damage")
                                               .toInt(stats.commander_structure_damage);
    stats.captures = entry.value("captures").toArray();
    stats.battlefield_losses.clear();
    for (const QJsonValue value : entry.value("battlefield_losses").toArray()) {
      const auto cell = value.toArray();
      if (cell.size() == 3) {
        stats.battlefield_losses[{cell.at(0).toInt(), cell.at(1).toInt()}] =
            cell.at(2).toInt();
      }
    }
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
  stats.game_ended = false;
  stats.play_time_sec = 0.0F;
}

void GlobalStatsRegistry::mark_game_end(int owner_id) {
  auto it = m_player_stats.find(owner_id);
  if (it != m_player_stats.end() && !it->second.game_ended) {
    it->second.game_ended = true;
    // A match starts at zero on this clock, and a save brings the clock back.
    it->second.play_time_sec =
        static_cast<float>(Game::Session::ambient_services().clock->now_seconds());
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

  if (event.spawn_type == Game::Units::SpawnType::Barracks &&
      !Game::Core::is_neutral_owner(event.owner_id) && !vein_anchor(event.unit_id)) {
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
        if (const auto* t = men > 0 ? location(event.unit_id) : nullptr) {
          const int x = static_cast<int>(std::floor(t->position.x / 12.0F)) * 12 + 6;
          const int z = static_cast<int>(std::floor(t->position.z / 12.0F)) * 12 + 6;
          it->second.battlefield_losses[{x, z}] += men;
        }
        it->second.losses_by_class[static_cast<std::size_t>(
            troop_class_of(event.spawn_type))] += men;
        if (men > 0 && !killer_is_contender(event.killer_owner_id)) {
          it->second.losses_to_wild += men;
        }
      }
      if (event.spawn_type == Game::Units::SpawnType::Barracks &&
          !vein_anchor(event.unit_id)) {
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
    auto& killer_stats = m_player_stats[event.killer_owner_id];
    killer_stats.enemies_killed += men;
    if (const auto killer_class = killer_troop_class(event.killer_id)) {
      killer_stats.kills_by_class[static_cast<std::size_t>(*killer_class)] += men;
    }
  }
}

void GlobalStatsRegistry::on_barrack_captured(
    const Engine::Core::BarrackCapturedEvent& event) {

  const bool vein = vein_anchor(event.barrack_id);
  if (!is_frozen(event.new_owner_id) &&
      !Game::Core::is_neutral_owner(event.new_owner_id)) {
    if (const auto* t = location(event.barrack_id)) {
      auto& claims = m_player_stats[event.new_owner_id].captures;
      if (claims.size() >= 256) {
        claims.removeFirst();
      }
      claims.append(
          QJsonObject{{"x", t->position.x},
                      {"z", t->position.z},
                      {"from", event.previous_owner_id},
                      {"vein", vein},
                      {"at", Game::Session::ambient_services().clock->now_seconds()}});
    }
  }
  if (vein) {
    return;
  }
  if (!is_frozen(event.previous_owner_id)) {
    auto prev_it = m_player_stats.find(event.previous_owner_id);
    if (prev_it != m_player_stats.end() && event.previous_owner_id != -1) {
      prev_it->second.barracks_owned--;
      if (prev_it->second.barracks_owned < 0) {
        prev_it->second.barracks_owned = 0;
      }
    }
  }

  if (is_frozen(event.new_owner_id) ||
      Game::Core::is_neutral_owner(event.new_owner_id)) {
    return;
  }
  auto& new_stats = m_player_stats[event.new_owner_id];
  new_stats.barracks_owned++;
}

void GlobalStatsRegistry::on_combat_hit(const Engine::Core::CombatHitEvent& event) {
  if (event.attacker_id == 0 || event.damage <= 0 ||
      event.attacker_owner_id == event.target_owner_id ||
      is_frozen(event.attacker_owner_id)) {
    return;
  }
  const auto* world = Game::Session::ambient_services().world;
  const auto* commander =
      world != nullptr
          ? world->try_get<Engine::Core::CommanderComponent>(event.attacker_id)
          : nullptr;
  if (commander == nullptr) {
    return;
  }
  auto& stats = m_player_stats[event.attacker_owner_id];
  if (event.target_is_structure) {
    stats.all_commander_structure_damage += event.damage;
  } else {
    stats.all_commander_damage += event.damage;
  }
  if (!commander->fpv_controlled) {
    return;
  }
  if (event.target_is_structure) {
    stats.commander_structure_damage += event.damage;
    return;
  }
  stats.commander_damage += event.damage;
  stats.commander_men_felled += event.men_felled;
}

void GlobalStatsRegistry::rebuild_from_world(Engine::Core::World& world) {
  // Counters are kept; only what the world itself says (barracks held, the
  // game-end freeze) is recounted.
  std::unordered_map<int, PlayerStats> kept;
  for (auto& [owner_id, stats] : m_player_stats) {
    PlayerStats counters;
    counters.troops_recruited = stats.troops_recruited;
    counters.enemies_killed = stats.enemies_killed;
    counters.losses = stats.losses;
    counters.losses_to_wild = stats.losses_to_wild;
    counters.losses_by_class = stats.losses_by_class;
    counters.kills_by_class = stats.kills_by_class;
    counters.commander_damage = stats.commander_damage;
    counters.commander_men_felled = stats.commander_men_felled;
    counters.commander_structure_damage = stats.commander_structure_damage;
    counters.all_commander_damage = stats.all_commander_damage;
    counters.all_commander_structure_damage = stats.all_commander_structure_damage;
    counters.battlefield_losses = std::move(stats.battlefield_losses);
    counters.captures = stats.captures;
    kept.emplace(owner_id, std::move(counters));
  }

  m_player_stats = std::move(kept);

  for (auto [entity_id, unit] : world.view<Engine::Core::UnitComponent>()) {
    (void)entity_id;
    if (unit.health <= 0) {
      continue;
    }

    auto& stats = m_player_stats[unit.owner_id];

    if (unit.spawn_type == Game::Units::SpawnType::Barracks &&
        !Game::Core::is_neutral_owner(unit.owner_id) &&
        !is_gold_vein_anchor(world, entity_id)) {
      stats.barracks_owned++;
    }
  }
}

} // namespace Game::Systems
