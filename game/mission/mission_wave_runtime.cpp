#include "game/mission/mission_wave_runtime.h"

#include <algorithm>
#include <cstdint>
#include <span>

#include "game/audio/cue_ids.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/mission_companions.h"
#include "game/session/session_context.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/rockfall_system.h"
#include "game/systems/victory_service.h"
#include "game/util/asset_text.h"

namespace Game::Mission {

auto MissionWaveRuntime::owner_has_unspawned_waves(int owner_id) const -> bool {
  for (const auto& wave : m_waves) {
    if (wave.owner_id == owner_id && !wave.spawned) {
      return true;
    }
  }
  return false;
}

void MissionWaveRuntime::reset() {
  m_duel = {};
  m_elapsed = 0.0;
  m_waves.clear();
  m_events.clear();
  m_director.reset();
  m_convoy.reset();
  m_errands.reset();
  m_evacuation.reset();
  m_haunting.reset();
  m_watch = {};
}

auto MissionWaveRuntime::serialize() const -> QJsonObject {
  auto state = m_director.serialize();
  if (!m_duel.challengers.empty()) {
    state["duel_first_blood"] = m_duel.first_blood;
    state["duel_last_stand"] = m_duel.last_stand;
    state["duel_next_reaction"] = m_duel.next_reaction;
    state["duel_challengers_strength"] = m_duel.challengers_strength;
  }
  if (m_convoy.active()) {
    state.insert("convoy", m_convoy.serialize());
  }
  if (m_evacuation.active()) {
    state.insert("evacuation", m_evacuation.serialize());
  }
  if (m_errands.active()) {
    state.insert("errands", m_errands.serialize());
  }
  if (m_haunting.active()) {
    state.insert("haunting", m_haunting.serialize());
  }
  if (m_watch.active()) {
    state.insert("watch", m_watch.serialize());
  }
  return state;
}

void MissionWaveRuntime::bind_after_setup(
    const MissionWaveBinding& binding,
    std::vector<Game::Mission::PendingMissionWave> waves,
    std::vector<Game::Mission::PendingMissionEvent> events) {
  m_duel = {};
  m_watch = {};
  m_evacuation.reset();
  m_waves = std::move(waves);
  m_events = std::move(events);
  if (binding.campaign != nullptr && binding.level != nullptr &&
      binding.world != nullptr) {
    const auto& mission = binding.campaign->current_mission_definition();
    if (mission.has_value() && mission->convoy.has_value()) {
      m_convoy.bind(
          *mission->convoy, *binding.world, *binding.level, binding.local_owner_id);
      m_convoy.spawn_wagons();
      m_convoy.update_wave_checkpoints(m_waves);
    }
    if (mission.has_value()) {
      m_watch.bind(mission->id, *binding.level);
      if (mission->evacuation) {
        m_evacuation.bind(*mission->evacuation,
                          *binding.world,
                          *binding.level,
                          binding.local_owner_id,
                          m_director);
      }
      m_errands.bind(mission->errands,
                     mission->id,
                     *binding.world,
                     *binding.level,
                     binding.local_owner_id);
      m_errands.set_out();
      if (mission->haunting.has_value()) {
        m_haunting.bind(*mission->haunting, *binding.world, binding.local_owner_id);
      }
    }
  }
  m_director.bind(&m_waves, binding.world);
  m_director.set_elapsed(static_cast<float>(m_elapsed));
  offer_endless(binding);
  if (binding.victory_service != nullptr) {
    binding.victory_service->set_mission_wave_query(&m_director);
    binding.victory_service->set_evacuation_query(m_evacuation.active() ? &m_evacuation
                                                                        : nullptr);
    binding.victory_service->set_convoy_query(m_convoy.active() ? &m_convoy : nullptr);
  }
}

// Whoever has won here before may stay for as long as he can hold.
void MissionWaveRuntime::offer_endless(const MissionWaveBinding& binding) {
  if (m_director.is_bridge() && binding.campaign != nullptr &&
      binding.campaign->current_mission_completed()) {
    m_director.unlock_endless(binding.campaign->best_endless_run());
  }
}

void MissionWaveRuntime::restore(const MissionWaveBinding& binding,
                                 const QJsonObject& wave_state) {
  reset();
  const double saved_play_time =
      std::max(0.0, wave_state.value(QLatin1String(k_play_time_key)).toDouble(0.0));
  m_elapsed = saved_play_time;

  if (binding.world == nullptr || binding.campaign == nullptr ||
      binding.level == nullptr ||
      !binding.campaign->current_mission_definition().has_value()) {
    return;
  }

  const auto& mission = *binding.campaign->current_mission_definition();

  const QVector3D defense_reference =
      Game::Mission::resolve_defense_reference(*binding.world, binding.local_owner_id);

  m_waves = Game::Mission::build_pending_mission_waves(
      {.mission = mission,
       .mission_difficulty = binding.campaign->current_mission_context().difficulty,
       .level = *binding.level,
       .nations = Game::Session::session_for(*binding.world).nations(),
       .defense_reference_world_position = defense_reference,
       .local_owner_id = binding.local_owner_id});

  m_events = Game::Mission::build_pending_mission_events(mission);
  if (mission.convoy.has_value()) {
    m_convoy.bind(
        *mission.convoy, *binding.world, *binding.level, binding.local_owner_id);
    m_convoy.restore(wave_state.value("convoy").toObject());
    m_convoy.update_wave_checkpoints(m_waves);
  }
  if (mission.evacuation) {
    m_evacuation.bind(*mission.evacuation,
                      *binding.world,
                      *binding.level,
                      binding.local_owner_id,
                      m_director);
    m_evacuation.restore(wave_state.value("evacuation").toObject());
  }
  m_errands.bind(mission.errands,
                 mission.id,
                 *binding.world,
                 *binding.level,
                 binding.local_owner_id);
  m_errands.restore(wave_state.value("errands").toObject());
  if (mission.haunting.has_value()) {
    m_haunting.bind(*mission.haunting, *binding.world, binding.local_owner_id);
    m_haunting.restore(wave_state.value("haunting").toObject());
  }

  m_director.bind(&m_waves, binding.world);
  m_director.restore(wave_state);
  m_watch.bind(mission.id, *binding.level, wave_state.value("watch").toObject());
  for (const auto& wave : m_waves) {
    if (wave.trigger == WaveTriggerMode::Duel && wave.spawned && !wave.cleared &&
        !wave.spawned_entity_ids.empty()) {
      watch_duel(binding, wave.spawned_entity_ids);
      m_duel.first_blood = wave_state.value("duel_first_blood").toBool();
      m_duel.last_stand = wave_state.value("duel_last_stand").toBool();
      m_duel.next_reaction = wave_state.value("duel_next_reaction").toDouble();
      // Fallen fighters may already have left the world. The crowd still
      // measures the surviving challengers against the full opening lineup.
      m_duel.challengers_strength =
          std::max(m_duel.challengers_strength,
                   wave_state.value("duel_challengers_strength").toInt());
      break;
    }
  }
  m_elapsed = std::max(saved_play_time, static_cast<double>(m_director.elapsed()));
  m_director.set_elapsed(static_cast<float>(m_elapsed));
  for (auto& event : m_events) {
    event.fired = m_elapsed >= static_cast<double>(event.trigger_time);
  }

  offer_endless(binding);
  if (binding.victory_service != nullptr) {
    binding.victory_service->set_mission_wave_query(&m_director);
    binding.victory_service->set_evacuation_query(m_evacuation.active() ? &m_evacuation
                                                                        : nullptr);
    binding.victory_service->set_convoy_query(m_convoy.active() ? &m_convoy : nullptr);
  }
}

auto MissionWaveRuntime::fire_due_events(Engine::Core::World& world) -> QStringList {
  QStringList announcements;
  for (auto& event : m_events) {
    if (event.fired || m_elapsed < static_cast<double>(event.trigger_time)) {
      continue;
    }
    event.fired = true;
    if (!event.rockfall_trap.isEmpty()) {
      auto* rockfall = world.get_system<Game::Systems::RockfallSystem>();
      if (rockfall == nullptr || !rockfall->trigger(event.rockfall_trap)) {
        qWarning() << "Mission rockfall trap" << event.rockfall_trap
                   << "is unknown or not armed";
      }
    }
    if (event.text.isEmpty()) {
      continue;
    }
    announcements.append(
        Game::Util::tr_asset(Game::Util::k_missions_context, event.text));
  }
  return announcements;
}

namespace {

struct Strength {
  int left{0};
  int whole{0};
};

auto perfect_guards(const Engine::Core::World& world,
                    Engine::Core::EntityID player) -> std::uint32_t {
  const auto* health = world.try_get<Engine::Core::RpgHealthComponent>(player);
  return health ? health->taken(Engine::Core::RpgContactOutcome::PerfectGuard) : 0U;
}

[[nodiscard]] auto
strength_of(const Engine::Core::World& world,
            std::span<const Engine::Core::EntityID> fighters) -> Strength {
  Strength all;
  for (const auto id : fighters) {
    if (const auto* unit = world.try_get<Engine::Core::UnitComponent>(id)) {
      all.left += std::max(0, unit->health);
      all.whole += unit->max_health;
    }
  }
  return all;
}

} // namespace

void MissionWaveRuntime::watch_duel(
    const MissionWaveBinding& binding,
    std::span<const Engine::Core::EntityID> challengers) {
  using namespace Engine::Core;
  m_duel = {};
  const auto rivals = strength_of(*binding.world, challengers);
  if (rivals.left <= 0) {
    return;
  }
  // Take a fresh baseline on entry and on reload. Scipio can carry wounds
  // from an earlier bout, and a save may be partway through this one.
  for (auto [id, commander, unit] :
       binding.world->view<const CommanderComponent, const UnitComponent>()) {
    (void)commander;
    if (unit.owner_id == binding.local_owner_id && unit.health > 0) {
      m_duel = {.player = id,
                .challengers = {challengers.begin(), challengers.end()},
                .challengers_health = rivals.left,
                .challengers_strength = rivals.whole,
                .player_health = unit.health,
                .perfect_guards = perfect_guards(*binding.world, id)};
      return;
    }
  }
}

void MissionWaveRuntime::update_duel_crowd(Engine::Core::World& world,
                                           QStringList& audio_cues) {
  using namespace Engine::Core;
  if (m_duel.challengers.empty()) {
    return;
  }
  const auto* player = world.try_get<UnitComponent>(m_duel.player);
  const int rivals = strength_of(world, m_duel.challengers).left;
  if (!player || player->health <= 0 || rivals <= 0) {
    m_duel = {};
    return;
  }

  const auto in_danger = [](int now, int before, int whole) {
    return before > whole / 4 && now <= whole / 4;
  };
  // Give long bouts a response at 80%, 60% and 40%. Only react to the
  // crossing blow, never to an old hit after a lull or a saved game reload.
  const auto lost_ground = [](int now, int before, int whole) {
    for (int fifths : {4, 3, 2}) {
      const auto threshold = static_cast<std::int64_t>(whole) * fifths / 5;
      if (before > threshold && now <= threshold) {
        return true;
      }
    }
    return false;
  };
  const auto guards = perfect_guards(world, m_duel.player);
  const auto react = [&](const char* cue, double gap = 4.5) {
    audio_cues.append(QString::fromLatin1(cue));
    m_duel.next_reaction = m_elapsed + gap;
  };
  const bool ready = m_elapsed >= m_duel.next_reaction;
  if (!m_duel.last_stand &&
      (in_danger(player->health, m_duel.player_health, player->max_health) ||
       in_danger(rivals, m_duel.challengers_health, m_duel.challengers_strength))) {
    // A single heavy opening blow gets only the larger reaction.
    react(Game::Audio::Cue::k_arena_last_stand, 6.5);
    m_duel.last_stand = true;
    m_duel.first_blood = true;
  } else if (!m_duel.first_blood && (player->health < m_duel.player_health ||
                                     rivals < m_duel.challengers_health)) {
    if (ready) {
      react(Game::Audio::Cue::k_arena_first_blood);
    }
    m_duel.first_blood = true;
  } else if (ready && guards > m_duel.perfect_guards) {
    react(Game::Audio::Cue::k_arena_parry);
  } else if (ready && !m_duel.last_stand) {
    const bool hurt =
        lost_ground(player->health, m_duel.player_health, player->max_health);
    if (hurt ||
        lost_ground(rivals, m_duel.challengers_health, m_duel.challengers_strength)) {
      react(hurt ? Game::Audio::Cue::k_arena_gasp : Game::Audio::Cue::k_arena_cheer);
    }
  }
  m_duel.player_health = player->health;
  m_duel.challengers_health = rivals;
  m_duel.perfect_guards = guards;
}

auto MissionWaveRuntime::advance(const MissionWaveBinding& binding,
                                 float delta_seconds,
                                 bool hold_clock) -> MissionFrameEffects {
  MissionFrameEffects effects;
  if (delta_seconds <= 0.0F || binding.world == nullptr || binding.level == nullptr ||
      hold_clock) {
    return effects;
  }

  m_elapsed += static_cast<double>(delta_seconds);
  effects.announcements = fire_due_events(*binding.world);
  const int delivered = m_convoy.delivered_wagons();
  const auto convoy =
      m_convoy.advance(delta_seconds, static_cast<float>(m_elapsed), m_waves);
  effects.announcements.append(convoy.losses);
  if (!convoy.found_camp.isEmpty()) {
    effects.announcements.append(convoy.found_camp);
  }
  if (!convoy.departure.isEmpty()) {
    effects.announcements.append(convoy.departure);
    effects.audio_cues.append(
        QString::fromLatin1(Game::Audio::Cue::k_alert_objective_complete));
  }

  effects.wave_status_changed =
      !convoy.departure.isEmpty() || !convoy.found_camp.isEmpty() ||
      !convoy.losses.isEmpty() || delivered != m_convoy.delivered_wagons();
  effects.wave_status_changed |= m_evacuation.advance(effects.announcements);
  effects.errand = m_errands.advance(delta_seconds);
  if (!effects.errand.announcement.isEmpty()) {
    effects.announcements.append(effects.errand.announcement);
  }
  effects.haunting = m_haunting.advance(delta_seconds);
  if (!effects.haunting.announcement.isEmpty()) {
    effects.announcements.append(effects.haunting.announcement);
  }
  m_watch.advance(
      *binding.world, binding.local_owner_id, delta_seconds, effects.audio_cues);
  if (m_waves.empty()) {
    return effects;
  }

  m_director.set_elapsed(static_cast<float>(m_elapsed));
  const auto director_effects = m_director.advance(binding.terrain);
  update_duel_crowd(*binding.world, effects.audio_cues);
  if (director_effects.dress_wounds) {
    // One field dressing between bouts. A double knockout cannot revive anyone.
    for (auto [id, commander, unit] :
         binding.world->view<const Engine::Core::CommanderComponent,
                             Engine::Core::UnitComponent>()) {
      (void)id;
      (void)commander;
      if (unit.owner_id == binding.local_owner_id && unit.health > 0) {
        unit.health = std::min(unit.max_health, unit.health + unit.max_health / 2);
        effects.audio_cues.append(
            QString::fromLatin1(Game::Audio::Cue::k_arena_bout_won));
        break;
      }
    }
  }

  bool spawned_any = false;
  for (const auto index : director_effects.waves_to_spawn) {
    auto& wave = m_waves[index];
    if (wave.trigger == WaveTriggerMode::Duel) {
      wave.defense_reference_world_position =
          resolve_defense_reference(*binding.world, binding.local_owner_id);
    }
    const auto spawn_effects = m_spawner.spawn(
        {*binding.world, *binding.level, static_cast<float>(m_elapsed)}, wave);
    if (wave.reinforcement && !spawn_effects.spawned_entity_ids.empty()) {
      for (const auto id : spawn_effects.spawned_entity_ids) {
        if (wave.joins_commander) {
          Game::Mission::join_commander(*binding.world, id, wave.owner_id);
        } else {
          m_convoy.assign_escort(id);
        }
      }
      effects.audio_cues.append(
          QString::fromLatin1(Game::Audio::Cue::k_alert_reinforcements));
    }
    for (const auto& announcement : spawn_effects.mission_announcements) {
      effects.announcements.append(announcement);
    }
    // A busy gate must never award a win without a fight.
    if (wave.trigger == WaveTriggerMode::Duel) {
      if (spawn_effects.spawned_entity_ids.empty()) {
        continue;
      }
      watch_duel(binding, spawn_effects.spawned_entity_ids);
      effects.audio_cues.append(
          QString::fromLatin1(Game::Audio::Cue::k_arena_entrance));
    }
    m_director.note_spawned(index, spawn_effects.spawned_entity_ids);
    spawned_any = true;
  }

  for (const auto& announcement : director_effects.announcements) {
    effects.announcements.append(announcement);
  }
  for (const auto& cue : director_effects.audio_cues) {
    effects.audio_cues.append(cue);
  }
  effects.incoming_waves = director_effects.incoming_waves;
  effects.cleared_waves = director_effects.cleared_waves;

  if (!director_effects.reward.empty()) {
    effects.reward = director_effects.reward;
    effects.reward_granted = true;
  }

  effects.wave_status_changed |= director_effects.status_changed || spawned_any;
  effects.owner_info_changed = spawned_any;
  return effects;
}

} // namespace Game::Mission
