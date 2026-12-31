#include "game/mission/mission_wave_director.h"

#include <QCoreApplication>
#include <QDebug>
#include <QJsonArray>
#include <QVariantList>

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <set>
#include <utility>

#include "game/audio/cue_ids.h"
#include "game/core/component_combat.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/mission/mission_waves.h"
#include "game/systems/combat_system/iron_dragon_breath.h"
#include "game/systems/economy/nation_collapse_service.h"
#include "game/systems/undead_awakening_system.h"

namespace Game::Mission {

namespace {

constexpr float k_wave_survivor_clear_fraction = 0.1F;
constexpr float k_capture_site_radius = 6.0F;

auto is_entity_alive(Engine::Core::World& world,
                     Engine::Core::EntityID entity_id) -> bool {
  auto* entity = world.get_entity(entity_id);
  if (entity == nullptr) {
    return false;
  }
  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  return unit != nullptr && unit->health > 0;
}

// One warning for the whole pack when its first survivor steps onto the bridge.
// Dead runners are never replaced, even if a priest raises their company.
auto sound_bridge_rush(Engine::Core::World& world,
                       const PendingMissionWave& wave,
                       const Game::Map::TerrainService& terrain) -> bool {
  using namespace Engine::Core;
  const auto ready = [&](EntityID id) {
    return is_entity_alive(world, id) && !world.has<PortalArrivalComponent>(id) &&
           !world.has<PendingRemovalComponent>(id);
  };
  const auto on_bridge = [&](EntityID id) {
    auto const* undead = world.try_get<UndeadComponent>(id);
    if (!undead || !undead->bridge_rush.waiting || !ready(id)) {
      return false;
    }
    auto const* at = world.try_get<TransformComponent>(id);
    return at && terrain.is_on_bridge(at->position.x, at->position.z);
  };
  if (!std::ranges::any_of(wave.spawned_entity_ids, on_bridge)) {
    return false;
  }
  for (const auto id : wave.spawned_entity_ids) {
    auto* undead = world.try_get<UndeadComponent>(id);
    if (!undead || !undead->bridge_rush.waiting) {
      continue;
    }
    if (ready(id)) {
      undead->bridge_rush.start();
    } else {
      undead->bridge_rush.waiting = false;
    }
  }
  return true;
}

auto beat_of(const PendingMissionWave& wave) -> WaveBeat {
  return {.owner_id = wave.owner_id,
          .phase_index = wave.phase_index,
          .phase_count = wave.phase_count,
          .final_wave = wave.final_wave};
}

} // namespace

void MissionWaveDirector::bind(std::vector<PendingMissionWave>* waves,
                               Engine::Core::World* world) {
  m_endless_unlocked = false;
  m_best_run = 0;
  m_endless = false;
  m_previous_risings = 0;
  m_waves = waves;
  m_world = world;
  m_settled_phases.clear();
  m_commanded_owners.clear();
  m_last_status.clear();
  refresh_ready_times();
}

void MissionWaveDirector::reset() {
  m_endless_unlocked = false;
  m_best_run = 0;
  m_endless = false;
  m_previous_risings = 0;
  m_waves = nullptr;
  m_world = nullptr;
  m_elapsed = 0.0F;
  m_settled_phases.clear();
  m_commanded_owners.clear();
  m_last_status.clear();
}

auto MissionWaveDirector::is_bridge() const -> bool {
  return m_waves != nullptr && m_waves->size() == 4 &&
         m_waves->front().ai_id == QStringLiteral("the_risen_barrows");
}

auto MissionWaveDirector::preparing_bridge() const -> bool {
  return is_bridge() && m_previous_risings == 0 && !m_waves->front().spawned &&
         m_elapsed < m_waves->front().ready_at;
}

bool MissionWaveDirector::start_bridge_assault(bool endless) {
  if (!preparing_bridge() || (endless && !m_endless_unlocked)) {
    return false;
  }
  if (endless) {
    begin_endless();
  }
  m_waves->front().trigger_time = m_elapsed;
  refresh_ready_times();
  return true;
}

void MissionWaveDirector::begin_endless() {
  m_endless = true;
  for (auto& wave : *m_waves) {
    wave.phase_count = PendingMissionWave::k_no_last_phase;
  }
}

// Reuse the four authored waves so the save and the list of dead units stay
// bounded. Phase numbers keep climbing, even across a mid-cycle save.
void MissionWaveDirector::next_rising_cycle() {
  m_previous_risings += static_cast<int>(m_waves->size());
  m_settled_phases.clear();
  for (auto& wave : *m_waves) {
    wave.phase_index += static_cast<int>(m_waves->size());
    wave.spawned = wave.warned = wave.cleared = false;
    wave.cleared_at = -1.0F;
    wave.spawned_entity_ids.clear();
    for (auto& group : wave.composition) {
      if (!group.elite && group.type == QStringLiteral("skeleton_swordsman")) {
        group.count += std::clamp(36 - group.count, 0, 4);
      } else if (group.type == QStringLiteral("skeleton_archer")) {
        group.count += std::clamp(10 - group.count, 0, 1);
      }
    }
  }
  m_waves->front().trigger_time = m_elapsed + 30.0F;
  refresh_ready_times();
}

void MissionWaveDirector::stand_down_leaderless_waves() {
  // Each challenger leads his own bout. Losing the previous fighter cannot
  // disband the next one.
  std::set<int> checked;
  for (auto& wave : *m_waves) {
    if (wave.reinforcement || wave.spawned || wave.trigger == WaveTriggerMode::Duel ||
        !checked.insert(wave.owner_id).second) {
      continue;
    }
    if (Game::Systems::NationCollapse::has_living_commander(*m_world, wave.owner_id)) {
      m_commanded_owners.insert(wave.owner_id);
    }
  }
  for (auto& wave : *m_waves) {
    if (wave.reinforcement || wave.spawned || wave.trigger == WaveTriggerMode::Duel ||
        !m_commanded_owners.contains(wave.owner_id) ||
        Game::Systems::NationCollapse::has_living_commander(*m_world, wave.owner_id)) {
      continue;
    }
    wave.spawned = true;
    wave.warned = true;
    wave.spawned_entity_ids.clear();
  }
}

auto MissionWaveDirector::wave_is_cleared(const PendingMissionWave& wave) const
    -> bool {
  if (!wave.spawned || m_world == nullptr) {
    return false;
  }
  if (wave.spawned_entity_ids.empty()) {
    return true;
  }

  const auto total = static_cast<int>(wave.spawned_entity_ids.size());
  int alive = 0;
  int holding = 0;
  for (const auto entity_id : wave.spawned_entity_ids) {
    auto const* unit = m_world->try_get<Engine::Core::UnitComponent>(entity_id);
    if (!unit || unit->health <= 0) {
      continue;
    }
    // A few stragglers can be ignored. The Warden is a victory objective,
    // even when it is the only one left over the bridge.
    if (wave.trigger == WaveTriggerMode::Duel ||
        (wave.final_wave && unit->spawn_type == Game::Units::SpawnType::IronDragon)) {
      return false;
    }
    ++alive;
    auto const* morale = m_world->try_get<Engine::Core::MoraleComponent>(entity_id);
    if (!morale || !morale->routing) {
      ++holding;
    }
  }

  if (holding == 0) {
    return true;
  }

  const int survivor_ceiling = static_cast<int>(
      std::floor(static_cast<float>(total) * k_wave_survivor_clear_fraction));
  return alive <= survivor_ceiling;
}

auto MissionWaveDirector::phase_indices() const -> std::vector<int> {
  std::vector<int> phases;
  if (m_waves == nullptr) {
    return phases;
  }
  std::set<int> unique;
  for (const auto& wave : *m_waves) {
    if (!wave.reinforcement) {
      unique.insert(wave.phase_index);
    }
  }
  phases.assign(unique.begin(), unique.end());
  return phases;
}

auto MissionWaveDirector::is_phase_cleared(int phase_index) const -> bool {
  if (m_waves == nullptr) {
    return false;
  }
  bool any = false;
  for (const auto& wave : *m_waves) {
    if (wave.reinforcement || wave.phase_index != phase_index) {
      continue;
    }
    any = true;
    if (!wave.cleared) {
      return false;
    }
  }
  return any;
}

auto MissionWaveDirector::is_phase_spawned(int phase_index) const -> bool {
  if (m_waves == nullptr) {
    return false;
  }
  bool any = false;
  for (const auto& wave : *m_waves) {
    if (wave.reinforcement || wave.phase_index != phase_index) {
      continue;
    }
    any = true;
    if (!wave.spawned) {
      return false;
    }
  }
  return any;
}

auto MissionWaveDirector::live_units_in_phase(int phase_index) const -> int {
  if (m_waves == nullptr || m_world == nullptr) {
    return 0;
  }
  int live = 0;
  for (const auto& wave : *m_waves) {
    if (wave.reinforcement || wave.phase_index != phase_index || !wave.spawned) {
      continue;
    }
    for (const auto entity_id : wave.spawned_entity_ids) {
      if (is_entity_alive(*m_world, entity_id)) {
        live++;
      }
    }
  }
  return live;
}

auto MissionWaveDirector::deed_is_done(const PendingMissionWave& wave) const -> bool {
  if (m_world == nullptr) {
    return false;
  }
  if (!wave.cleared_zone.isEmpty()) {
    const auto* undead = m_world->get_system<Game::Systems::UndeadAwakeningSystem>();
    return undead != nullptr && undead->is_zone_cleared(wave.cleared_zone);
  }
  for (auto [id, building, unit, transform] :
       m_world->view<const Engine::Core::BuildingComponent,
                     const Engine::Core::UnitComponent,
                     const Engine::Core::TransformComponent>()) {
    (void)id;
    (void)building;
    const float dx = transform.position.x - wave.capture_site->x();
    const float dz = transform.position.z - wave.capture_site->z();
    if (unit.owner_id == wave.owner_id && unit.health > 0 &&
        dx * dx + dz * dz <= k_capture_site_radius * k_capture_site_radius) {
      return true;
    }
  }
  return false;
}

auto MissionWaveDirector::ready_time_for(std::size_t index) const -> float {
  const auto& wave = (*m_waves)[index];
  if (wave.capture_site.has_value() || !wave.cleared_zone.isEmpty()) {
    return wave.spawned || deed_is_done(wave) ? 0.0F : -1.0F;
  }
  if (!wave.convoy_checkpoint.isEmpty()) {
    const float sprung_at =
        wave.camp_found_at >= 0.0F ? wave.camp_found_at : wave.checkpoint_reached_at;
    return sprung_at >= 0.0F ? sprung_at + wave.trigger_time : -1.0F;
  }
  if (wave.trigger == Game::Mission::WaveTriggerMode::Time) {
    return wave.trigger_time;
  }

  float predecessor_cleared_at = 0.0F;
  bool has_predecessor = false;
  for (std::size_t i = index; i-- > 0;) {
    const auto& candidate = (*m_waves)[i];
    if (candidate.ai_id != wave.ai_id) {
      continue;
    }
    has_predecessor = true;
    if (!candidate.cleared) {
      return -1.0F;
    }
    predecessor_cleared_at = candidate.cleared_at;
    break;
  }

  if (!has_predecessor) {
    return wave.trigger_time;
  }
  return predecessor_cleared_at + wave.grace_seconds;
}

void MissionWaveDirector::refresh_ready_times() {
  if (m_waves == nullptr) {
    return;
  }
  for (std::size_t i = 0; i < m_waves->size(); ++i) {
    (*m_waves)[i].ready_at = ready_time_for(i);
  }
}

auto MissionWaveDirector::advance(const Game::Map::TerrainService* terrain) -> Effects {
  Effects effects;
  if (m_waves == nullptr || m_world == nullptr || m_waves->empty()) {
    return effects;
  }

  stand_down_leaderless_waves();

  for (auto& wave : *m_waves) {
    if (wave.reinforcement || wave.cleared || !wave.spawned) {
      continue;
    }
    if (is_bridge()) {
      if (terrain && sound_bridge_rush(*m_world, wave, *terrain)) {
        effects.audio_cues.append(
            QString::fromLatin1(Game::Audio::Cue::k_alert_undead_awakening));
      }
      raise_fallen_undead(*m_world, wave, m_elapsed);
    }
    if (wave_is_cleared(wave)) {
      wave.cleared = true;
      wave.cleared_at = m_elapsed;
    }
  }

  refresh_ready_times();

  for (std::size_t i = 0; i < m_waves->size(); ++i) {
    auto& wave = (*m_waves)[i];
    if (wave.spawned || wave.ready_at < 0.0F) {
      continue;
    }
    if (!wave.reinforcement && !wave.warned &&
        m_elapsed >= wave.ready_at - wave.warning_seconds) {
      wave.warned = true;
      if (is_bridge() && wave.final_wave) {
        effects.audio_cues.append(
            QString::fromLatin1(Game::Audio::Cue::k_move_dragon_wing));
      }
      effects.announcements.append(wave_incoming_announcement(wave));
      effects.incoming_waves.push_back(beat_of(wave));
      effects.audio_cues.append(
          QString::fromLatin1(wave.trigger == WaveTriggerMode::Duel
                                  ? Game::Audio::Cue::k_arena_challenge
                                  : Game::Audio::Cue::k_alert_enemy_reinforcements));
    }
    if (m_elapsed >= wave.ready_at) {
      effects.waves_to_spawn.push_back(i);
    }
  }

  settle_cleared_phases(effects);

  QVariantMap next_status = status();
  effects.status_changed = next_status != m_last_status;
  m_last_status = std::move(next_status);

  return effects;
}

void MissionWaveDirector::settle_cleared_phases(Effects& effects) {
  const auto phases = phase_indices();
  const PendingMissionWave* settled = nullptr;
  const PendingMissionWave* beaten = nullptr;
  for (const int phase : phases) {
    if (!is_phase_cleared(phase) || !m_settled_phases.insert(phase).second) {
      continue;
    }
    for (const auto& wave : *m_waves) {
      if (wave.reinforcement || wave.phase_index != phase) {
        continue;
      }
      settled = &wave;
      if (!wave.spawned_entity_ids.empty()) {
        beaten = &wave;
        if (wave.trigger == WaveTriggerMode::Duel && !wave.final_wave) {
          effects.dress_wounds = true;
        }
      }
      for (const auto type : Game::Systems::k_all_resource_types) {
        effects.reward.add(type, wave.clear_reward.get(type));
      }
    }
    effects.cleared_waves.push_back(beat_of(*settled));
  }

  // The convoy announces its own departure. A party left behind can fall long after
  // the column has reached a different ambush.
  if (settled == nullptr || !settled->convoy_checkpoint.isEmpty()) {
    return;
  }

  // One line per beat, and none for a column that died in its camp without marching.
  if (m_endless && m_settled_phases.size() == phases.size()) {
    effects.announcements.append(QCoreApplication::translate(
        "MissionWaveDirector", "The Warden falls. More dead are rising."));
    next_rising_cycle();
  } else if (m_settled_phases.size() == phases.size()) {
    effects.announcements.append(all_waves_cleared_announcement(*settled));
  } else if (beaten != nullptr) {
    effects.announcements.append(wave_cleared_announcement(*beaten));
  } else {
    return;
  }
  // Duel applause depends on the player surviving. The final bout has its
  // own victory or defeat sound when the result is declared.
  if (settled->trigger != WaveTriggerMode::Duel) {
    effects.audio_cues.append(
        QString::fromLatin1(Game::Audio::Cue::k_alert_objective_complete));
  }
}

void MissionWaveDirector::note_spawned(
    std::size_t index, std::vector<Engine::Core::EntityID> spawned_entity_ids) {
  if (m_waves == nullptr || index >= m_waves->size()) {
    return;
  }
  auto& wave = (*m_waves)[index];
  wave.spawned = true;
  wave.warned = true;
  wave.spawned_entity_ids = std::move(spawned_entity_ids);
}

void MissionWaveDirector::publish_warden(QVariantMap& status) const {
  if (m_world == nullptr) {
    return;
  }
  for (const auto id : m_waves->back().spawned_entity_ids) {
    const auto* unit = m_world->try_get<Engine::Core::UnitComponent>(id);
    if (!unit || unit->spawn_type != Game::Units::SpawnType::IronDragon ||
        unit->health <= 0) {
      continue;
    }
    const auto* undead = m_world->try_get<Engine::Core::UndeadComponent>(id);
    status["warden_health"] = unit->health;
    status["warden_max"] = unit->max_health;
    status["warden_phase"] = undead ? std::max(1, undead->warden_phase) : 1;
    const auto* action =
        m_world->try_get<Engine::Core::RpgCommanderActionComponent>(id);
    const float warning =
        action ? Game::Systems::Combat::dragon_warning_seconds(*action) : 0.0F;
    status["breath_tenths"] = static_cast<int>(std::ceil(warning * 10.0F));
    return;
  }
}

auto MissionWaveDirector::status() const -> QVariantMap {
  QVariantMap map;
  const auto phases = phase_indices();
  map["active"] = !phases.empty();
  map["total"] = m_previous_risings + static_cast<int>(phases.size());
  if (is_bridge()) {
    map["bridge"] = true;
    map["preparing"] = preparing_bridge();
    map["endless"] = m_endless;
    map["endless_unlocked"] = m_endless_unlocked;
    map["best_run"] = m_best_run;
    publish_warden(map);
  }

  if (phases.empty() || m_waves == nullptr) {
    map["cleared"] = 0;
    map["current"] = 0;
    map["seconds_until_next"] = -1.0;
    map["warning"] = false;
    map["live_enemies"] = 0;
    map["state"] = QStringLiteral("idle");
    map["alerts"] = QVariantList{};
    return map;
  }

  const int cleared = cleared_wave_count();
  map["cleared"] = cleared;

  int engaged_phase = 0;
  for (const int phase : phases) {
    if (is_phase_spawned(phase) && !is_phase_cleared(phase)) {
      engaged_phase = phase;
      break;
    }
  }

  float seconds_until_next = -1.0F;
  int pending_phase = 0;
  QVariantList alerts;
  for (const auto& wave : *m_waves) {
    if (wave.reinforcement || wave.spawned) {
      continue;
    }
    if (wave.ready_at < 0.0F) {
      if (pending_phase == 0) {
        pending_phase = wave.phase_index;
      }
      continue;
    }
    const float remaining = std::max(0.0F, wave.ready_at - m_elapsed);
    if (seconds_until_next < 0.0F || remaining < seconds_until_next) {
      seconds_until_next = remaining;
      pending_phase = wave.phase_index;
    }
    if (wave.warned) {
      for (const auto& entry : wave.entry_positions()) {
        QVariantMap alert;
        alert["x"] = entry.x();
        alert["z"] = entry.z();
        alert["phase"] = wave.phase_index;
        alerts.append(alert);
      }
    }
  }

  const bool warning =
      seconds_until_next >= 0.0F &&
      std::any_of(m_waves->begin(), m_waves->end(), [](const PendingMissionWave& wave) {
        return !wave.reinforcement && wave.warned && !wave.spawned;
      });

  const int current_phase = engaged_phase > 0
                                ? engaged_phase
                                : (pending_phase > 0 ? pending_phase : phases.back());

  QString state;
  if (all_broken()) {
    state = QStringLiteral("complete");
  } else if (engaged_phase > 0) {
    state = QStringLiteral("engaged");
  } else if (warning) {
    state = QStringLiteral("incoming");
  } else {
    state = QStringLiteral("lull");
  }

  map["current"] = current_phase;
  for (const auto& wave : *m_waves) {
    if (wave.trigger == WaveTriggerMode::Duel && wave.phase_index == current_phase) {
      map["challenger"] = wave_display_name(wave);
    }
  }
  map["seconds_until_next"] = seconds_until_next < 0.0F
                                  ? -1.0
                                  : static_cast<double>(std::ceil(seconds_until_next));
  map["warning"] = warning;
  map["live_enemies"] = engaged_phase > 0 ? live_units_in_phase(engaged_phase) : 0;
  map["state"] = state;
  map["alerts"] = alerts;
  return map;
}

auto MissionWaveDirector::serialize() const -> QJsonObject {
  QJsonObject root;
  root["elapsed"] = static_cast<double>(m_elapsed);
  if (is_bridge()) {
    root["endless"] = m_endless;
    root["previous_risings"] = m_previous_risings;
  }

  QJsonArray waves;
  if (m_waves != nullptr) {
    for (const auto& wave : *m_waves) {
      QJsonObject entry;
      entry["ai_id"] = wave.ai_id;
      entry["phase_index"] = wave.phase_index;
      entry["trigger_time"] = static_cast<double>(wave.trigger_time);
      entry["spawned"] = wave.spawned;
      entry["warned"] = wave.warned;
      entry["cleared"] = wave.cleared;
      entry["cleared_at"] = static_cast<double>(wave.cleared_at);
      entry["camp_found_at"] = static_cast<double>(wave.camp_found_at);
      QJsonArray ids;
      for (const auto entity_id : wave.spawned_entity_ids) {
        ids.append(static_cast<double>(entity_id));
      }
      entry["spawned_entity_ids"] = ids;

      QJsonArray composition;
      for (std::size_t index = 0; index < wave.composition.size(); ++index) {
        const auto& comp = wave.composition[index];
        QJsonObject slot;
        slot["type"] = comp.mod_troop_id.isEmpty() ? comp.type : comp.mod_troop_id;
        slot["count"] = comp.count;
        slot["elite"] = comp.elite;
        if (index < wave.baseline_composition.size()) {
          slot["baseline_count"] = wave.baseline_composition[index].count;
        }
        composition.append(slot);
      }
      entry["composition"] = composition;

      waves.append(entry);
    }
  }
  root["waves"] = waves;
  QJsonArray commanded;
  for (const int owner_id : m_commanded_owners) {
    commanded.append(owner_id);
  }
  root["commanded_owners"] = commanded;
  return root;
}

void MissionWaveDirector::restore(const QJsonObject& state) {
  m_elapsed = static_cast<float>(state.value("elapsed").toDouble(0.0));
  m_commanded_owners.clear();
  for (const auto owner_value : state.value("commanded_owners").toArray()) {
    m_commanded_owners.insert(owner_value.toInt());
  }

  if (m_waves == nullptr) {
    return;
  }

  const QJsonArray waves = state.value("waves").toArray();
  if (is_bridge() && waves.size() == 4) {
    if (state.value("endless").toBool()) {
      begin_endless();
    }
    const int previous = state.value("previous_risings").toInt();
    if (m_endless && previous > 0 && previous % 4 == 0 &&
        previous <= std::numeric_limits<int>::max() - 8) {
      m_previous_risings = previous;
      int phase = previous;
      for (auto& wave : *m_waves) {
        wave.phase_index = ++phase;
      }
    }
    auto& first = m_waves->front();
    first.trigger_time =
        static_cast<float>(waves.first()
                               .toObject()
                               .value("trigger_time")
                               .toDouble(static_cast<double>(first.trigger_time)));
  }
  const auto count = std::min(static_cast<std::size_t>(waves.size()), m_waves->size());
  for (std::size_t i = 0; i < count; ++i) {
    const QJsonObject entry = waves[static_cast<qsizetype>(i)].toObject();
    auto& wave = (*m_waves)[i];
    if (entry.value("ai_id").toString() != wave.ai_id) {
      qWarning() << "Mission wave restore: saved wave layout no longer matches the "
                    "mission definition; waves reset to their authored schedule";
      return;
    }
    wave.spawned = entry.value("spawned").toBool(false);
    wave.warned = entry.value("warned").toBool(false);
    wave.cleared = entry.value("cleared").toBool(false);
    wave.cleared_at = static_cast<float>(entry.value("cleared_at").toDouble(-1.0));
    wave.camp_found_at =
        static_cast<float>(entry.value("camp_found_at").toDouble(-1.0));
    wave.spawned_entity_ids.clear();
    for (const auto id_value : entry.value("spawned_entity_ids").toArray()) {
      wave.spawned_entity_ids.push_back(
          static_cast<Engine::Core::EntityID>(id_value.toDouble(0.0)));
    }

    if (entry.contains("composition")) {

      const QJsonArray composition = entry.value("composition").toArray();
      const auto shared_slots = std::min(static_cast<std::size_t>(composition.size()),
                                         wave.composition.size());
      bool layout_matches =
          static_cast<std::size_t>(composition.size()) == wave.composition.size();
      for (std::size_t slot = 0; slot < shared_slots; ++slot) {
        const QJsonObject saved = composition[static_cast<qsizetype>(slot)].toObject();
        auto& comp = wave.composition[slot];
        const auto& type = comp.mod_troop_id.isEmpty() ? comp.type : comp.mod_troop_id;
        if (saved.value("type").toString() != type) {
          layout_matches = false;
          continue;
        }
        comp.count = saved.value("count").toInt(comp.count);
        comp.elite = saved.value("elite").toBool(comp.elite);
        if (slot < wave.baseline_composition.size()) {
          wave.baseline_composition[slot].count =
              saved.value("baseline_count")
                  .toInt(wave.baseline_composition[slot].count);
        }
      }
      if (!layout_matches) {
        qWarning() << "Mission wave restore: the saved composition of wave"
                   << wave.phase_index << "of" << wave.ai_id
                   << "no longer matches the mission definition; the parts that "
                      "still line up keep their saved counts";
      }
    }
  }

  m_settled_phases.clear();
  for (const int phase : phase_indices()) {
    if (is_phase_cleared(phase)) {
      m_settled_phases.insert(phase);
    }
  }
  refresh_ready_times();
}

auto MissionWaveDirector::total_wave_count() const -> int {
  return m_previous_risings + static_cast<int>(phase_indices().size());
}

auto MissionWaveDirector::cleared_wave_count() const -> int {
  int cleared = m_previous_risings;
  for (const int phase : phase_indices()) {
    if (is_phase_cleared(phase)) {
      cleared++;
    }
  }
  return cleared;
}

} // namespace Game::Mission
