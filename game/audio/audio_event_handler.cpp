#include "audio_event_handler.h"

#include <QDebug>
#include <QString>

#include <algorithm>
#include <chrono>
#include <random>
#include <string>
#include <string_view>
#include <utility>

#include "../core/component_commander.h"
#include "../core/component_core.h"
#include "../core/component_gameplay.h"
#include "../core/entity.h"
#include "../core/struck_matter.h"
#include "../core/world.h"
#include "audio_clock.h"
#include "audio_cues.h"
#include "audio_system.h"
#include "core/event_manager.h"
#include "units/iron_dragon_geometry.h"
#include "units/spawn_type.h"

namespace Game::Audio {

namespace {

thread_local std::mt19937 g_audio_rng(std::random_device{}());

auto get_volume_variation() -> float {
  std::uniform_real_distribution<float> dist(0.85F, 1.0F);
  return dist(g_audio_rng);
}

auto shares_the_clash_clock(std::string_view cue) -> bool {
  return cue == Cue::k_combat_hit_sword || cue == Cue::k_combat_hit_spear ||
         cue == Cue::k_combat_hit_generic || cue == Cue::k_combat_hit_cavalry ||
         cue == Cue::k_combat_hit_structure;
}

auto next_clash_gap() -> std::chrono::milliseconds {
  std::uniform_int_distribution<int> dist(
      static_cast<int>(AudioEventHandler::k_clash_gap_min.count()),
      static_cast<int>(AudioEventHandler::k_clash_gap_max.count()));
  return std::chrono::milliseconds{dist(g_audio_rng)};
}

auto nation_voice_prefix(Game::Systems::NationID nation_id) -> std::string {
  switch (nation_id) {
  case Game::Systems::NationID::RomanRepublic:
    return "roman";
  case Game::Systems::NationID::Carthage:
  case Game::Systems::NationID::Gauls:
  case Game::Systems::NationID::Iberians:
    return "carthage";
  case Game::Systems::NationID::IronSepulcher:
    return {};
  }
  return {};
}

auto make_voice_key(Game::Systems::NationID nation_id,
                    const std::string& unit_type) -> std::string {
  const std::string faction = nation_voice_prefix(nation_id);
  if (faction.empty()) {
    return unit_type;
  }
  return faction + "." + unit_type;
}

auto make_manifest_voice_id(Game::Systems::NationID nation_id,
                            const std::string& unit_type) -> std::string {
  const std::string faction = nation_voice_prefix(nation_id);
  if (faction.empty()) {
    return {};
  }
  return "voice." + faction + "." + unit_type;
}

auto resolve_voice_id(const Engine::Core::UnitComponent& unit_component,
                      const std::string& unit_type,
                      const std::unordered_map<std::string, std::string>& voice_map)
    -> std::string {
  const std::string faction_key = make_voice_key(unit_component.nation_id, unit_type);
  if (auto faction_it = voice_map.find(faction_key); faction_it != voice_map.end()) {
    return faction_it->second;
  }

  if (auto generic_it = voice_map.find(unit_type); generic_it != voice_map.end()) {
    return generic_it->second;
  }

  const std::string manifest_voice_id =
      make_manifest_voice_id(unit_component.nation_id, unit_type);
  if (!manifest_voice_id.empty() &&
      AudioSystem::get_instance().has_resource(manifest_voice_id)) {
    return manifest_voice_id;
  }

  const std::string legacy_alias = unit_type + "_voice";
  if (AudioSystem::get_instance().has_resource(legacy_alias)) {
    return legacy_alias;
  }

  return {};
}

auto choose_loaded_variant(const std::vector<std::string>& candidates,
                           const std::string& last_id = {}) -> std::string {
  std::vector<std::string> available_ids;
  available_ids.reserve(candidates.size());
  for (const auto& candidate : candidates) {
    if (AudioSystem::get_instance().has_resource(candidate)) {
      available_ids.push_back(candidate);
    }
  }

  if (available_ids.empty()) {
    return {};
  }

  std::uniform_int_distribution<size_t> dist(0, available_ids.size() - 1U);
  const size_t start_index = dist(g_audio_rng);
  for (size_t offset = 0; offset < available_ids.size(); ++offset) {
    const std::string& candidate =
        available_ids[(start_index + offset) % available_ids.size()];
    if (available_ids.size() == 1U || candidate != last_id) {
      return candidate;
    }
  }

  return available_ids.front();
}

auto ambient_music_group_key(Engine::Core::AmbientState state) -> std::string {
  switch (state) {
  case Engine::Core::AmbientState::PEACEFUL:
    return "ambient.music.peaceful";
  case Engine::Core::AmbientState::TENSE:
    return "ambient.music.tense";
  case Engine::Core::AmbientState::COMBAT:
    return "ambient.music.combat";
  case Engine::Core::AmbientState::VICTORY:
    return "ambient.music.victory";
  case Engine::Core::AmbientState::DEFEAT:
    return "ambient.music.defeat";
  }
  return "ambient.music.peaceful";
}

auto ambient_sfx_group_key(Engine::Core::AmbientState state) -> std::string {
  switch (state) {
  case Engine::Core::AmbientState::PEACEFUL:
    return "ambient.sfx.peaceful";
  case Engine::Core::AmbientState::TENSE:
    return "ambient.sfx.tense";
  case Engine::Core::AmbientState::COMBAT:
    return "ambient.sfx.combat";
  case Engine::Core::AmbientState::VICTORY:
    return "ambient.sfx.victory";
  case Engine::Core::AmbientState::DEFEAT:
    return "ambient.sfx.defeat";
  }
  return "ambient.sfx.peaceful";
}

constexpr const char* k_spawn_voice_group = "voice.unit_spawned";

auto is_siege_engine(Game::Units::SpawnType type) -> bool {
  return Game::Units::is_siege_engine_spawn(type);
}

// The weapon that struck: what a commander holds, otherwise what his kind of
// soldier fights with in the mode he is in.
auto striking_family(const Engine::Core::World* world,
                     Engine::Core::EntityID attacker_id,
                     Game::Units::SpawnType attacker_type)
    -> Engine::Core::CombatAttackFamily {
  using Mode = Engine::Core::AttackComponent::CombatMode;
  auto* live = world != nullptr && attacker_id != 0
                   ? const_cast<Engine::Core::World*>(world)
                   : nullptr;
  auto const* attacker = live != nullptr ? live->get_entity(attacker_id) : nullptr;
  auto const* attack = live != nullptr
                           ? live->try_get<Engine::Core::AttackComponent>(attacker_id)
                           : nullptr;
  bool const ranged_kind =
      Engine::Core::resolve_combat_attack_family(attacker_type, Mode::Ranged) !=
      Engine::Core::CombatAttackFamily::None;
  Mode const mode = attack != nullptr ? attack->current_mode
                                      : (ranged_kind ? Mode::Ranged : Mode::Melee);
  auto const* weapon =
      mode == Mode::Melee ? Engine::Core::melee_weapon_effect(attacker) : nullptr;
  return weapon != nullptr && weapon->family != Engine::Core::CombatAttackFamily::None
             ? weapon->family
             : Engine::Core::resolve_combat_attack_family(attacker_type, mode);
}

auto is_led_in_person(const Engine::Core::World* world,
                      Engine::Core::EntityID id) -> bool {
  auto const* commander =
      world != nullptr ? world->try_get<Engine::Core::CommanderComponent>(id) : nullptr;
  return commander != nullptr && commander->fpv_controlled;
}

// A blow that got through never rings and one that was stopped always does.
auto own_blow_cue(const Engine::Core::World* world,
                  const Engine::Core::CombatHitEvent& event) -> const char* {
  using Engine::Core::CombatAttackFamily;
  using Engine::Core::StruckMatter;
  if (event.target_is_structure) {
    return Cue::k_combat_strike_structure;
  }
  if (event.on_shield) {
    return Engine::Core::guards_with_a_blade(world->registry(), event.target_id)
               ? Cue::k_combat_strike_blade
               : Cue::k_combat_strike_shield;
  }
  auto const family = striking_family(world, event.attacker_id, event.attacker_type);
  if (family == CombatAttackFamily::Bow) {
    return Cue::k_combat_strike_arrow;
  }
  switch (Engine::Core::matter_of(world->registry(), event.target_id)) {
  case StruckMatter::Bone:
    return Cue::k_combat_strike_bone;
  case StruckMatter::Iron:
    return Cue::k_combat_strike_iron;
  case StruckMatter::Scenery:
    return Cue::k_combat_strike_structure;
  case StruckMatter::Flesh:
    break;
  }
  return family == CombatAttackFamily::Spear ? Cue::k_combat_strike_spear
                                             : Cue::k_combat_strike_sword;
}

// One answer to "what did that blow sound like": whose it was, then the thing
// it met, then the kind of attacker, then the weapon.
auto impact_cue_for(const Engine::Core::World* world,
                    const Engine::Core::CombatHitEvent& event) -> const char* {
  if (event.trampled) {
    return Cue::k_combat_trample;
  }
  if (is_led_in_person(world, event.attacker_id)) {
    return own_blow_cue(world, event);
  }
  if (is_led_in_person(world, event.target_id)) {
    // What his own shield takes, his guard has already sounded.
    return event.on_shield ? nullptr : Cue::k_combat_struck;
  }
  if (event.attacker_type == Game::Units::SpawnType::IronDragon) {
    // The fireball has one impact cue, even when it hits a whole formation.
    return nullptr;
  }
  if (event.target_is_structure && !is_siege_engine(event.attacker_type)) {
    return Cue::k_combat_hit_structure;
  }
  if (is_siege_engine(event.attacker_type)) {
    return Cue::k_combat_hit_siege;
  }
  if (event.on_shield || event.layout_impact == Engine::Core::LayoutImpact::Shielded) {
    return Cue::k_combat_hit_shield;
  }
  switch (event.attacker_type) {
  case Game::Units::SpawnType::MountedSwordsman:
    return Cue::k_combat_hit_cavalry;
  case Game::Units::SpawnType::Elephant:
    return Cue::k_combat_hit_elephant;
  default:
    break;
  }
  switch (striking_family(world, event.attacker_id, event.attacker_type)) {
  case Engine::Core::CombatAttackFamily::Sword:
    return Cue::k_combat_hit_sword;
  case Engine::Core::CombatAttackFamily::Spear:
    return Cue::k_combat_hit_spear;
  case Engine::Core::CombatAttackFamily::Bow:
    return Cue::k_combat_hit_arrow;
  case Engine::Core::CombatAttackFamily::None:
    break;
  }
  return Cue::k_combat_hit_generic;
}

auto entity_point(const Engine::Core::World* world,
                  Engine::Core::EntityID id,
                  WorldPoint& out) -> bool {
  if (world == nullptr || id == 0) {
    return false;
  }
  const auto* transform = const_cast<Engine::Core::World*>(world)
                              ->try_get<Engine::Core::TransformComponent>(id);
  if (transform == nullptr) {
    return false;
  }
  out = {transform->position.x, transform->position.y, transform->position.z};
  return true;
}

} // namespace

AudioEventHandler::AudioEventHandler(Engine::Core::World* world)
    : m_world(world) {
}

AudioEventHandler::~AudioEventHandler() {
  shutdown();
}

auto AudioEventHandler::initialize() -> bool {
  if (m_initialized) {
    return true;
  }

  m_unit_selected_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::UnitSelectedEvent>(
          [this](const Engine::Core::UnitSelectedEvent& event) {
            on_unit_selected(event);
          });

  m_ambient_changed_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::AmbientStateChangedEvent>(
          [this](const Engine::Core::AmbientStateChangedEvent& event) {
            on_ambient_state_changed(event);
          });

  m_audio_trigger_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::AudioTriggerEvent>(
          [this](const Engine::Core::AudioTriggerEvent& event) {
            on_audio_trigger(event);
          });

  m_audio_cue_sub = Engine::Core::ScopedEventSubscription<Engine::Core::AudioCueEvent>(
      [this](const Engine::Core::AudioCueEvent& event) { on_audio_cue(event); });

  m_music_trigger_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::MusicTriggerEvent>(
          [this](const Engine::Core::MusicTriggerEvent& event) {
            if (event.owner_id == Engine::Core::k_owner_everyone ||
                m_audience.is_local(event.owner_id)) {
              on_music_trigger(event);
            }
          });

  m_music_stop_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::MusicStopEvent>(
          [this](const Engine::Core::MusicStopEvent& event) {
            if (event.owner_id == Engine::Core::k_owner_everyone ||
                m_audience.is_local(event.owner_id)) {
              on_music_stop(event);
            }
          });

  m_combat_hit_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent>(
          [this](const Engine::Core::CombatHitEvent& event) { on_combat_hit(event); });

  m_unit_spawned_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::UnitSpawnedEvent>(
          [this](const Engine::Core::UnitSpawnedEvent& event) {
            on_unit_spawned(event);
          });

  m_unit_died_sub = Engine::Core::ScopedEventSubscription<Engine::Core::UnitDiedEvent>(
      [this](const Engine::Core::UnitDiedEvent& event) { on_unit_died(event); });

  m_building_attacked_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::BuildingAttackedEvent>(
          [this](const Engine::Core::BuildingAttackedEvent& event) {
            on_building_attacked(event);
          });

  m_barrack_captured_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::BarrackCapturedEvent>(
          [this](const Engine::Core::BarrackCapturedEvent& event) {
            on_barrack_captured(event);
          });

  m_wave_incoming_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::MissionWaveIncomingEvent>(
          [this](const Engine::Core::MissionWaveIncomingEvent& event) {
            on_wave_incoming(event);
          });

  m_wave_cleared_sub =
      Engine::Core::ScopedEventSubscription<Engine::Core::MissionWaveClearedEvent>(
          [this](const Engine::Core::MissionWaveClearedEvent& event) {
            on_wave_cleared(event);
          });

  m_initialized = true;
  return true;
}

void AudioEventHandler::shutdown() {
  if (!m_initialized) {
    return;
  }

  m_unit_selected_sub.unsubscribe();
  m_ambient_changed_sub.unsubscribe();
  m_audio_trigger_sub.unsubscribe();
  m_audio_cue_sub.unsubscribe();
  m_music_stop_sub.unsubscribe();
  m_music_trigger_sub.unsubscribe();
  m_combat_hit_sub.unsubscribe();
  m_unit_spawned_sub.unsubscribe();
  m_unit_died_sub.unsubscribe();
  m_building_attacked_sub.unsubscribe();
  m_barrack_captured_sub.unsubscribe();
  m_wave_incoming_sub.unsubscribe();
  m_wave_cleared_sub.unsubscribe();

  m_unit_voice_map.clear();
  m_ambient_music_map.clear();
  m_ambient_state_sfx_map.clear();
  m_last_sound_group_time.clear();
  m_last_sound_group_id.clear();
  m_current_music_id.clear();
  m_current_music_group.clear();
  m_music_state_left_at.clear();
  m_final_assault_music.clear();
  m_final_assault = false;
  m_wave_music.reset();
  m_arena_score.reset();
  m_arena_finished = false;

  m_initialized = false;
}

void AudioEventHandler::load_unit_voice_mapping(const std::string& unit_type,
                                                const std::string& sound_id) {
  m_unit_voice_map[unit_type] = sound_id;
}

void AudioEventHandler::load_ambient_music(Engine::Core::AmbientState state,
                                           const std::string& music_id) {
  if (music_id.empty()) {
    m_ambient_music_map.erase(state);
    return;
  }
  m_ambient_music_map[state] = {music_id};
}

void AudioEventHandler::load_ambient_music(Engine::Core::AmbientState state,
                                           const std::vector<std::string>& music_ids) {
  std::vector<std::string> filtered_ids;
  filtered_ids.reserve(music_ids.size());
  for (const auto& music_id : music_ids) {
    if (!music_id.empty()) {
      filtered_ids.push_back(music_id);
    }
  }

  if (filtered_ids.empty()) {
    m_ambient_music_map.erase(state);
    return;
  }

  m_ambient_music_map[state] = std::move(filtered_ids);
}

void AudioEventHandler::load_ambient_state_sfx(
    Engine::Core::AmbientState state, const std::vector<std::string>& sound_ids) {
  std::vector<std::string> filtered_ids;
  filtered_ids.reserve(sound_ids.size());
  for (const auto& sound_id : sound_ids) {
    if (!sound_id.empty()) {
      filtered_ids.push_back(sound_id);
    }
  }

  if (filtered_ids.empty()) {
    m_ambient_state_sfx_map.erase(state);
    return;
  }

  m_ambient_state_sfx_map[state] = std::move(filtered_ids);
}

void AudioEventHandler::set_voice_sound_category(bool use_voice_category) {
  m_use_voice_category = use_voice_category;
}

void AudioEventHandler::set_local_owner_id(int owner_id) {
  m_audience.set_local_owner_id(owner_id);
}

void AudioEventHandler::on_unit_selected(const Engine::Core::UnitSelectedEvent& event) {
  if (m_world == nullptr) {
    return;
  }

  auto* entity = m_world->get_entity(event.unit_id);
  if (entity == nullptr) {
    return;
  }

  auto* unit_component = entity->get_component<Engine::Core::UnitComponent>();
  if (unit_component == nullptr || !m_audience.includes(unit_component->owner_id)) {
    return;
  }

  std::string const unit_type_str =
      Game::Units::spawn_typeToString(unit_component->spawn_type);
  const std::string sound_id =
      resolve_voice_id(*unit_component, unit_type_str, m_unit_voice_map);
  if (!sound_id.empty()) {
    auto now = Game::Audio::Clock::now();
    auto time_since_last_sound = std::chrono::duration_cast<std::chrono::milliseconds>(
                                     now - m_last_selection_sound_time)
                                     .count();

    bool const repeats_last_line = sound_id == m_last_selection_sound_id;
    bool const should_play =
        time_since_last_sound >=
        (repeats_last_line ? SELECTION_SOUND_COOLDOWN_MS : SELECTION_VOICE_FLOOR_MS);

    if (should_play) {
      AudioCategory const category =
          m_use_voice_category ? AudioCategory::VOICE : AudioCategory::SFX;
      AudioSystem::get_instance().play_sound(
          sound_id, UNIT_SELECTION_VOLUME, false, UNIT_SELECTION_PRIORITY, category);
      m_last_selection_sound_time = now;
      m_last_selection_sound_id = sound_id;
    }
  }
}

void AudioEventHandler::on_unit_spawned(const Engine::Core::UnitSpawnedEvent& event) {
  if (m_world == nullptr || event.is_initial_spawn ||
      !Game::Units::is_troop_spawn(event.spawn_type)) {
    return;
  }

  // A nearby enemy should hear a dragon rise too. Keep this spatial so a
  // distant shrine does not announce itself as a global recruitment alert.
  if (event.spawn_type == Game::Units::SpawnType::IronDragon) {
    WorldPoint where;
    if (entity_point(m_world, event.unit_id, where)) {
      where.y += Game::Units::IronDragonGeometry::k_flight_height;
      play_cue_at(Cue::k_combat_dragon_rouse, where);
    }
    return;
  }

  if (!m_audience.includes(event.owner_id)) {
    return;
  }

  auto* entity = m_world->get_entity(event.unit_id);
  auto* unit_component = entity != nullptr
                             ? entity->get_component<Engine::Core::UnitComponent>()
                             : nullptr;
  if (unit_component == nullptr) {
    return;
  }

  const std::string unit_type_str = Game::Units::spawn_typeToString(event.spawn_type);
  const std::string sound_id =
      resolve_voice_id(*unit_component, unit_type_str, m_unit_voice_map);
  if (sound_id.empty()) {
    return;
  }

  if (!should_play_sound_group(k_spawn_voice_group, SPAWN_VOICE_COOLDOWN_MS)) {
    return;
  }

  AudioCategory const category =
      m_use_voice_category ? AudioCategory::VOICE : AudioCategory::SFX;
  AudioSystem::get_instance().play_sound(sound_id, 0.85F, false, 4, category);
  mark_sound_group_played(k_spawn_voice_group);
}

void AudioEventHandler::on_unit_died(const Engine::Core::UnitDiedEvent& event) {
  if (!m_audience.involves(event.owner_id, event.killer_owner_id)) {
    return;
  }

  WorldPoint where;
  const bool located = entity_point(m_world, event.unit_id, where);

  if (Game::Units::is_building_spawn(event.spawn_type)) {
    if (m_world != nullptr &&
        m_world->has<Engine::Core::DismantleSiteComponent>(event.unit_id)) {
      return;
    }
    if (located) {
      play_cue_at(Cue::k_build_building_destroyed, where);
    } else {
      play_cue(Cue::k_build_building_destroyed);
    }
    return;
  }

  if (!Game::Units::is_troop_spawn(event.spawn_type)) {
    return;
  }

  auto const* death = event.spawn_type == Game::Units::SpawnType::IronDragon
                          ? Cue::k_combat_dragon_fall
                          : Cue::k_combat_death;
  if (located) {
    play_cue_at(death, where, get_volume_variation());
  } else {
    play_cue(death, get_volume_variation());
  }

  if (m_audience.is_local(event.owner_id)) {
    play_cue(Cue::k_alert_unit_lost);
  }
}

void AudioEventHandler::load_final_assault_music(
    const std::vector<std::string>& music_ids) {
  m_final_assault_music.clear();
  for (const auto& music_id : music_ids) {
    if (!music_id.empty()) {
      m_final_assault_music.push_back(music_id);
    }
  }
  m_final_assault = false;
}

auto AudioEventHandler::play_final_assault_music() -> bool {
  if (std::find(m_final_assault_music.begin(),
                m_final_assault_music.end(),
                m_current_music_id) != m_final_assault_music.end()) {
    return true;
  }
  const std::string group_key =
      ambient_music_group_key(Engine::Core::AmbientState::COMBAT);
  const std::string music_id = choose_loaded_variant(m_final_assault_music);
  if (music_id.empty()) {
    return false;
  }
  if (!m_current_music_group.empty() && m_current_music_group != group_key) {
    m_music_state_left_at[m_current_music_group] = Game::Audio::Clock::now();
  }
  AudioSystem::get_instance().play_music(music_id);
  m_last_sound_group_id[group_key] = music_id;
  m_current_music_id = music_id;
  m_current_music_group = group_key;
  qInfo().noquote() << QStringLiteral("Ambient music: %1 (final assault)")
                           .arg(QString::fromStdString(music_id));
  return true;
}

void AudioEventHandler::set_arena_score(std::optional<ArenaScore> score,
                                        int current_bout) {
  if (!score && !m_arena_score) {
    return;
  }
  m_arena_score = std::move(score);
  m_arena_finished = false;
  m_current_music_id.clear();
  m_current_music_group.clear();
  if (m_arena_score) {
    play_arena_bout(current_bout);
  } else {
    AudioSystem::get_instance().stop_music();
  }
}

void AudioEventHandler::play_arena_bout(int phase) {
  // Phase zero is the short interval between the applause and the next call.
  if (m_arena_finished || phase < 0 ||
      static_cast<std::size_t>(phase) > m_arena_score->bouts.size()) {
    return;
  }
  const auto& id = phase == 0
                       ? m_arena_score->interval
                       : m_arena_score->bouts[static_cast<std::size_t>(phase - 1)];
  if (id == m_current_music_id) {
    return;
  }
  AudioSystem::get_instance().play_music(id, phase == 0 ? 0.8F : 1.0F);
  m_current_music_id = id;
  qInfo().noquote() << "Arena music:" << QString::fromStdString(id);
}

void AudioEventHandler::on_wave_incoming(
    const Engine::Core::MissionWaveIncomingEvent& event) {
  if (m_audience.is_local(event.owner_id)) {
    return;
  }
  if (m_arena_score) {
    play_arena_bout(event.phase_index);
    return;
  }
  if (!event.final_wave) {
    return;
  }
  m_final_assault = true;
  play_final_assault_music();
}

void AudioEventHandler::on_wave_cleared(
    const Engine::Core::MissionWaveClearedEvent& event) {
  if (m_arena_score) {
    if (!event.final_wave && !m_audience.is_local(event.owner_id)) {
      play_arena_bout(0);
    }
    return;
  }
  if (event.final_wave) {
    m_final_assault = false;
  }
}

void AudioEventHandler::set_wave_music(std::optional<Engine::Core::AmbientState> state,
                                       bool final_assault) {
  if (m_wave_music == state && (!state || final_assault == m_final_assault)) {
    return;
  }
  m_wave_music = state;
  m_final_assault = final_assault;
  if (state) {
    rotate_ambient_music(*state);
  }
}

auto AudioEventHandler::rotate_ambient_music(Engine::Core::AmbientState state) -> bool {
  const bool decided = state == Engine::Core::AmbientState::VICTORY ||
                       state == Engine::Core::AmbientState::DEFEAT;
  if (m_arena_score) {
    // The match result and the ambient state can arrive in either order. Hold
    // the score through combat lulls and play the closing cue exactly once.
    if (!decided || m_arena_finished) {
      return false;
    }
    m_arena_finished = true;
    const bool won = state == Engine::Core::AmbientState::VICTORY;
    m_current_music_id = won ? m_arena_score->victory : m_arena_score->defeat;
    AudioSystem::get_instance().play_music(
        m_current_music_id, won ? 1.55F : 1.18F, MusicTransition::Crossfade, false);
    play_cue(won ? Cue::k_arena_bout_won : Cue::k_arena_defeat, won ? 0.8F : 1.0F);
    return true;
  }
  if (decided) {
    m_wave_music.reset();
    m_final_assault = false;
  } else if (m_final_assault && play_final_assault_music()) {
    return false;
  } else if (m_wave_music) {
    // Nearby skirmishes should not swap out the wave's music on every hit.
    state = *m_wave_music;
    if (m_current_music_group == ambient_music_group_key(state)) {
      return false;
    }
  }

  auto it = m_ambient_music_map.find(state);
  if (it == m_ambient_music_map.end() || it->second.empty()) {
    return false;
  }

  const std::string group_key = ambient_music_group_key(state);

  const auto now = Game::Audio::Clock::now();
  const std::string& previous_for_state = m_last_sound_group_id[group_key];
  const auto left_at = m_music_state_left_at.find(group_key);
  const bool returning = !previous_for_state.empty() &&
                         left_at != m_music_state_left_at.end() &&
                         now - left_at->second < k_music_return_window &&
                         AudioSystem::get_instance().has_resource(previous_for_state);
  if (!m_current_music_group.empty() && m_current_music_group != group_key) {
    m_music_state_left_at[m_current_music_group] = now;
  }
  const std::string last_id =
      m_current_music_id.empty() ? previous_for_state : m_current_music_id;
  const std::string music_id =
      returning ? previous_for_state : choose_loaded_variant(it->second, last_id);
  if (music_id.empty() || music_id == m_current_music_id) {
    return false;
  }

  AudioSystem::get_instance().play_music(music_id);
  m_last_sound_group_id[group_key] = music_id;
  m_current_music_id = music_id;
  m_current_music_group = group_key;
  qInfo().noquote() << QStringLiteral("Ambient music: %1 (%2)")
                           .arg(QString::fromStdString(music_id),
                                QString::fromStdString(group_key));
  return true;
}

void AudioEventHandler::on_ambient_state_changed(
    const Engine::Core::AmbientStateChangedEvent& event) {
  rotate_ambient_music(event.new_state);
  if (m_arena_score || m_final_assault) {
    return;
  }

  if (event.new_state == Engine::Core::AmbientState::VICTORY) {
    play_cue(Cue::k_state_victory);
    return;
  }
  if (event.new_state == Engine::Core::AmbientState::DEFEAT) {
    play_cue(Cue::k_state_defeat);
    return;
  }

  auto sfx_it = m_ambient_state_sfx_map.find(event.new_state);
  if (sfx_it != m_ambient_state_sfx_map.end() && !sfx_it->second.empty()) {
    play_sound_group(ambient_sfx_group_key(event.new_state),
                     sfx_it->second,
                     0.48F,
                     6,
                     AudioCategory::SFX,
                     STATE_STINGER_COOLDOWN_MS);
  }
}

auto AudioEventHandler::should_play_sound_group(const std::string& group_id,
                                                int cooldown_ms) -> bool {
  auto now = Game::Audio::Clock::now();
  auto it = m_last_sound_group_time.find(group_id);
  if (it != m_last_sound_group_time.end()) {
    auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(now - it->second);
    if (elapsed.count() < cooldown_ms) {
      return false;
    }
  }
  return true;
}

void AudioEventHandler::mark_sound_group_played(const std::string& group_id) {
  m_last_sound_group_time[group_id] = Game::Audio::Clock::now();
}

void AudioEventHandler::play_sound_group(const std::string& group_id,
                                         const std::vector<std::string>& sound_ids,
                                         float volume,
                                         int priority,
                                         AudioCategory category,
                                         int cooldown_ms) {
  if (sound_ids.empty() || !should_play_sound_group(group_id, cooldown_ms)) {
    return;
  }

  const std::string sound_id =
      choose_loaded_variant(sound_ids, m_last_sound_group_id[group_id]);
  if (sound_id.empty()) {
    return;
  }

  AudioSystem::get_instance().play_sound(sound_id, volume, false, priority, category);
  mark_sound_group_played(group_id);
  m_last_sound_group_id[group_id] = sound_id;
}

void AudioEventHandler::on_building_attacked(
    const Engine::Core::BuildingAttackedEvent& event) {
  if (!m_audience.is_local(event.owner_id)) {
    return;
  }
  play_cue(Cue::k_alert_base_under_attack);
}

void AudioEventHandler::note_distant_impact(const Game::Audio::WorldPoint& where) {
  const auto listener = AudioSystem::get_instance().listener();
  if (!listener.valid) {
    return;
  }
  if (Game::Audio::spatialize(listener, where).volume_scale > 0.0F) {
    m_distant_impacts.clear();
    return;
  }

  const auto now = Game::Audio::Clock::now();
  const auto cutoff = now - k_distant_battle_window;
  m_distant_impacts.erase(
      std::remove_if(m_distant_impacts.begin(),
                     m_distant_impacts.end(),
                     [cutoff](const auto& stamp) { return stamp < cutoff; }),
      m_distant_impacts.end());
  m_distant_impacts.push_back(now);

  if (m_distant_impacts.size() <
      static_cast<std::size_t>(k_distant_impacts_for_a_battle)) {
    return;
  }

  m_distant_impacts.clear();
  play_cue(Cue::k_combat_distant_battle);
}

void AudioEventHandler::on_barrack_captured(
    const Engine::Core::BarrackCapturedEvent& event) {
  if (event.gold_vein) {
    return;
  }
  if (m_audience.is_spectating() || event.new_owner_id == m_audience.local_owner_id()) {
    play_cue(Cue::k_alert_reinforcements);
    return;
  }

  if (event.previous_owner_id == m_audience.local_owner_id()) {
    play_cue(Cue::k_alert_enemy_reinforcements);
  }
}

void AudioEventHandler::on_audio_trigger(const Engine::Core::AudioTriggerEvent& event) {
  if (!m_audience.includes(event.owner_id)) {
    return;
  }
  AudioSystem::get_instance().play_sound(
      event.sound_id, event.volume, event.loop, event.priority);
}

void AudioEventHandler::on_audio_cue(const Engine::Core::AudioCueEvent& event) {
  std::string source = cue_source(event.source_file, event.source_line);
  if (!m_audience.includes(event.owner_id)) {
    CueTrace::instance().record(event.cue_id, {}, CueOutcome::AudienceFiltered, source);
    return;
  }
  if (event.positioned) {
    const WorldPoint position{event.x, event.y, event.z};
    play_cue_from(event.cue_id, event.volume_scale, std::move(source), &position);
    return;
  }
  play_cue_from(event.cue_id, event.volume_scale, std::move(source));
}

void AudioEventHandler::on_music_stop(const Engine::Core::MusicStopEvent&) {
  AudioSystem::get_instance().stop_music();
}

void AudioEventHandler::on_music_trigger(const Engine::Core::MusicTriggerEvent& event) {
  AudioSystem::get_instance().play_music(event.music_id,
                                         event.volume,
                                         event.crossfade
                                             ? Game::Audio::MusicTransition::Crossfade
                                             : Game::Audio::MusicTransition::Immediate);
}

void AudioEventHandler::on_combat_hit(const Engine::Core::CombatHitEvent& event) {
  if (event.over_time ||
      !m_audience.involves(event.attacker_owner_id, event.target_owner_id)) {
    return;
  }

  float const volume = get_volume_variation();
  const char* const impact = impact_cue_for(m_world, event);
  if (impact == nullptr) {
    return;
  }

  WorldPoint where;
  const bool located = entity_point(m_world, event.target_id, where);
  if (located) {
    note_distant_impact(where);
  }

  const bool clash = shares_the_clash_clock(impact);
  const auto now = Game::Audio::Clock::now();
  if (clash && now < m_next_clash_at &&
      (!located ||
       spatialize(AudioSystem::get_instance().listener(), where).volume_scale > 0.0F)) {
    CueTrace::instance().record(impact, {}, CueOutcome::CueCooldown, cue_source_of());
    return;
  }

  const bool played =
      located ? play_cue_at(impact, where, volume) : play_cue(impact, volume);
  if (clash && played) {
    m_next_clash_at = now + next_clash_gap();
  }
}

} // namespace Game::Audio
