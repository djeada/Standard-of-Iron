#include "app/audio/audio_coordinator.h"

#include <QMap>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "app/audio/audio_resource_loader.h"
#include "app/audio/city_soundscape.h"
#include "game/audio/audio_event_handler.h"
#include "game/audio/audio_system.h"
#include "game/map/map_context.h"
#include "game/map/mission_definition.h"
#include "game/systems/nation_registry.h"
#include "game/units/spawn_type.h"
#include "utils/resource_utils.h"

namespace {

auto nation_audio_tag(Game::Systems::NationID nation_id) -> QString {
  switch (nation_id) {
  case Game::Systems::NationID::RomanRepublic:
    return QStringLiteral("roman");
  case Game::Systems::NationID::Carthage:
  case Game::Systems::NationID::Gauls:
  case Game::Systems::NationID::Iberians:
    return QStringLiteral("carthage");
  case Game::Systems::NationID::IronSepulcher:
    return QStringLiteral("iron_sepulcher");
  }
  return QStringLiteral("roman");
}

auto ambient_state_tag(Engine::Core::AmbientState state) -> QString {
  switch (state) {
  case Engine::Core::AmbientState::PEACEFUL:
    return QStringLiteral("peaceful");
  case Engine::Core::AmbientState::TENSE:
    return QStringLiteral("tense");
  case Engine::Core::AmbientState::COMBAT:
    return QStringLiteral("combat");
  case Engine::Core::AmbientState::VICTORY:
    return QStringLiteral("victory");
  case Engine::Core::AmbientState::DEFEAT:
    return QStringLiteral("defeat");
  }
  return QStringLiteral("peaceful");
}

auto frontend_music_rotation() -> std::unordered_map<std::string, size_t>& {
  static std::unordered_map<std::string, size_t> rotation;
  return rotation;
}

void append_unique_track_ids(QStringList& target, const QStringList& source) {
  QSet<QString> seen;
  for (const QString& track_id : target) {
    seen.insert(track_id);
  }
  for (const QString& track_id : source) {
    if (!seen.contains(track_id)) {
      target.push_back(track_id);
      seen.insert(track_id);
    }
  }
}

auto collect_matching_resource_ids(AudioCategory category,
                                   const std::vector<QMap<QString, QString>>& queries,
                                   bool stop_after_first_non_empty = false)
    -> QStringList {
  QStringList track_ids;
  for (const auto& tags : queries) {
    const QStringList matches = AudioResourceLoader::find_resource_ids(category, tags);
    if (matches.isEmpty()) {
      continue;
    }
    append_unique_track_ids(track_ids, matches);
    if (stop_after_first_non_empty) {
      break;
    }
  }
  return track_ids;
}

auto choose_round_robin_track(const QStringList& track_ids,
                              const QString& key) -> QString {
  if (track_ids.isEmpty()) {
    return {};
  }
  auto& rotation = frontend_music_rotation();
  const std::string rotation_key = key.toStdString();
  size_t& next_index = rotation[rotation_key];
  const QString& track_id = track_ids.at(int(next_index % size_t(track_ids.size())));
  next_index = (next_index + 1U) % size_t(track_ids.size());
  return track_id;
}

auto choose_seeded_track(const QStringList& track_ids, const QString& seed) -> QString {
  if (track_ids.isEmpty()) {
    return {};
  }
  const uint index = qHash(seed) % uint(track_ids.size());
  return track_ids.at(int(index));
}

auto mission_terrain_to_ambience_biome(const QString& terrain_type) -> QString {
  const QString lowered = terrain_type.trimmed().toLower();
  if (lowered.isEmpty()) {
    return {};
  }
  if (lowered == QStringLiteral("city")) {
    return QStringLiteral("city");
  }
  if (lowered.contains(QStringLiteral("mountain")) ||
      lowered.contains(QStringLiteral("alpine")) ||
      lowered.contains(QStringLiteral("hill_fortress")) ||
      lowered.contains(QStringLiteral("winter"))) {
    return QStringLiteral("mountain");
  }
  if (lowered.contains(QStringLiteral("forest")) ||
      lowered.contains(QStringLiteral("wood")) ||
      lowered.contains(QStringLiteral("timber"))) {
    return QStringLiteral("forest");
  }
  if (lowered.contains(QStringLiteral("plain")) ||
      lowered.contains(QStringLiteral("meadow")) ||
      lowered.contains(QStringLiteral("hill")) ||
      lowered.contains(QStringLiteral("valley")) ||
      lowered == QStringLiteral("river")) {
    return QStringLiteral("plains");
  }
  return {};
}

auto biome_to_ambience_biome(const Game::Map::MapDefinition& map_def) -> QString {
  // Rivers and lakes are localized spatial features handled by CitySoundscape
  // only when the listener approaches actual water; never play rushing river
  // water across an entire dry map.
  switch (map_def.biome.ground_type) {
  case Game::Map::GroundType::AlpineMix:
    return QStringLiteral("mountain");
  case Game::Map::GroundType::GrassDry:
  case Game::Map::GroundType::SoilFertile:
  case Game::Map::GroundType::ArenaSand:
    return QStringLiteral("plains");
  case Game::Map::GroundType::SoilRocky:
    return QStringLiteral("battlefield");
  case Game::Map::GroundType::ForestMud:
  default:
    return QStringLiteral("forest");
  }
}

auto build_audio_context_text(const Game::Mission::MissionDefinition* mission,
                              const QString& map_path,
                              const Game::Map::MapDefinition* map_def) -> QString {
  QStringList parts;
  parts.push_back(map_path);
  if (map_def != nullptr) {
    parts.push_back(map_def->name);
  }
  if (mission != nullptr) {
    parts.push_back(mission->id);
    parts.push_back(mission->title);
    parts.push_back(mission->summary);
    if (mission->terrain_type.has_value()) {
      parts.push_back(*mission->terrain_type);
    }
  }
  return parts.join(QLatin1Char(' ')).toLower();
}

auto context_mentions_any(const QString& text,
                          std::initializer_list<const char*> needles) -> bool {
  for (const char* needle : needles) {
    if (text.contains(QString::fromLatin1(needle))) {
      return true;
    }
  }
  return false;
}

constexpr std::size_t k_city_house_count = 300;

auto map_is_a_city(const Game::Map::MapDefinition* map_def) -> bool {
  if (map_def == nullptr) {
    return false;
  }
  std::size_t houses = 0;
  for (const auto& structure : map_def->structures) {
    if (structure.type == Game::Units::SpawnType::Home &&
        ++houses >= k_city_house_count) {
      return true;
    }
  }
  return false;
}

auto map_is_haunted_night(const Game::Map::MapDefinition* map_def) -> bool {
  if (map_def == nullptr) {
    return false;
  }
  const QString profile = map_def->environment.lighting_profile.trimmed().toLower();
  if (profile == QStringLiteral("sepulcher_night")) {
    return true;
  }
  return !map_def->undead_zones.empty() &&
         Game::Map::time_of_day_for_hour(map_def->environment.start_time) ==
             Game::Map::TimeOfDay::Night;
}

void configure_arena(Game::Audio::AudioEventHandler& handler,
                     const QVariantMap& wave_status) {
  const auto track = [](const QString& slot) -> std::string {
    const auto id = AudioResourceLoader::find_first_resource_id(
        AudioCategory::MUSIC, {{QStringLiteral("arena_slot"), slot}});
    if (id.isEmpty() || !AudioResourceLoader::ensure_audio_resource_loaded(id)) {
      return {};
    }
    return id.toStdString();
  };
  Game::Audio::AudioEventHandler::ArenaScore score{
      .bouts = {track("bout_1"), track("bout_2"), track("bout_3"), track("bout_4")},
      .interval = track("interval"),
      .victory = track("victory"),
      .defeat = track("defeat")};
  // An incomplete installation can still use the normal battlefield score.
  if (std::ranges::any_of(score.bouts, &std::string::empty) || score.interval.empty() ||
      score.victory.empty() || score.defeat.empty()) {
    return;
  }
  const int phase = std::clamp(
      wave_status.value("current", 1).toInt(), 1, static_cast<int>(score.bouts.size()));
  const bool interval = phase > 1 && wave_status.value("state") == "lull";
  handler.set_arena_score(std::move(score), interval ? 0 : phase);
}

auto build_mission_ambience_queries(const Game::Mission::MissionDefinition* mission,
                                    const QString& map_path,
                                    const Game::Map::MapDefinition* map_def,
                                    const QString& faction_tag)
    -> std::vector<QMap<QString, QString>> {
  std::vector<QMap<QString, QString>> queries;
  const QString context_text = build_audio_context_text(mission, map_path, map_def);

  if (map_def != nullptr && map_def->arena_games) {
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("arena")}});
  }
  if (map_is_haunted_night(map_def)) {
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("mountain")},
                       {QStringLiteral("variant"), QStringLiteral("camp")}});
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("village")},
                       {QStringLiteral("variant"), QStringLiteral("aftermath")}});
  }

  if (map_is_a_city(map_def)) {
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("city")}});
  }
  if (context_mentions_any(context_text, {"harbor", "port"})) {
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("harbor")}});
  }
  if (context_mentions_any(context_text, {"city", "market"})) {
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("city")}});
  }
  if (context_mentions_any(context_text, {"village", "hamlet"})) {
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("village")}});
  }
  if (context_mentions_any(context_text, {"siege"})) {
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("camp")},
                       {QStringLiteral("context"), QStringLiteral("siege")}});
  }
  if (context_mentions_any(context_text, {"road", "crossroads"})) {
    if (faction_tag == QStringLiteral("roman")) {
      queries.push_back({{QStringLiteral("biome"), QStringLiteral("plains")},
                         {QStringLiteral("context"), QStringLiteral("road")},
                         {QStringLiteral("faction"), faction_tag}});
    }
  }
  if (context_mentions_any(context_text, {"desert", "zama"})) {
    queries.push_back({{QStringLiteral("biome"), QStringLiteral("plains")},
                       {QStringLiteral("faction"), QStringLiteral("carthage")}});
  }

  QString biome_tag;
  if (mission != nullptr && mission->terrain_type.has_value()) {
    biome_tag = mission_terrain_to_ambience_biome(*mission->terrain_type);
  }
  if (biome_tag.isEmpty() && map_def != nullptr) {
    biome_tag = biome_to_ambience_biome(*map_def);
  }

  if (!biome_tag.isEmpty() && !faction_tag.isEmpty() &&
      biome_tag == QStringLiteral("camp")) {
    queries.push_back({{QStringLiteral("biome"), biome_tag},
                       {QStringLiteral("faction"), faction_tag}});
  }
  if (!biome_tag.isEmpty()) {
    queries.push_back({{QStringLiteral("biome"), biome_tag}});
  }
  queries.push_back({{QStringLiteral("biome"), QStringLiteral("battlefield")}});
  return queries;
}

} // namespace

AudioCoordinator::AudioCoordinator(Game::Audio::AudioEventHandler* event_handler,
                                   Game::Systems::NationRegistry& nations)
    : m_event_handler(event_handler)
    , m_nations(nations) {
}

auto AudioCoordinator::apply_frontend_music_context(const QString& context)
    -> FrontendMusic {
  if (context.isEmpty() || context == QStringLiteral("battle")) {
    AudioSystem::get_instance().stop_music();
    return {};
  }

  AudioResourceLoader::load_audio_resources(AudioLoadPolicy::Screen);

  const QStringList track_ids = collect_matching_resource_ids(
      AudioCategory::MUSIC, {{{QStringLiteral("screen_context"), context}}}, false);
  const QString track_id =
      choose_round_robin_track(track_ids, QStringLiteral("frontend.") + context);
  if (track_id.isEmpty()) {
    return {};
  }

  AudioResourceLoader::ensure_audio_resource_loaded(track_id);
  AudioSystem::get_instance().play_music(
      track_id.toStdString(), 1.0F, Game::Audio::MusicTransition::Crossfade);
  return {.track_id = track_id, .playlist_size = static_cast<int>(track_ids.size())};
}

void AudioCoordinator::configure_audio_manifest_mappings(int local_owner_id) {
  configure_audio_voice_mappings();
  configure_audio_ambient_mappings(local_owner_id);
}

void AudioCoordinator::configure_audio_voice_mappings() {
  if (m_event_handler == nullptr) {
    return;
  }

  static constexpr const char* k_common_units[] = {
      "archer",
      "swordsman",
      "spearman",
      "horse_archer",
      "horse_spearman",
      "horse_swordsman",
      "healer",
      "catapult",
      "ballista",
      "builder",
      "civilian",
      "elephant",
  };

  static constexpr std::pair<Game::Systems::NationID, const char*> k_factions[] = {
      {Game::Systems::NationID::RomanRepublic, "roman"},
      {Game::Systems::NationID::Carthage, "carthage"},
  };

  for (const auto& [nation_id, faction_name] : k_factions) {
    const QString faction_tag = nation_audio_tag(nation_id);
    for (const char* unit_name : k_common_units) {
      QMap<QString, QString> tags;
      tags.insert(QStringLiteral("faction"), faction_tag);
      tags.insert(QStringLiteral("unit"), QString::fromLatin1(unit_name));

      const QString track_id =
          AudioResourceLoader::find_first_resource_id(AudioCategory::VOICE, tags);
      if (!track_id.isEmpty()) {
        AudioResourceLoader::ensure_audio_resource_loaded(track_id);
        const std::string key =
            std::string(faction_name) + "." + std::string(unit_name);
        m_event_handler->load_unit_voice_mapping(key, track_id.toStdString());
      }
    }
  }

  for (const char* unit_name : k_common_units) {
    const QString shared_id =
        QStringLiteral("voice.common.") + QString::fromLatin1(unit_name);
    if (AudioResourceLoader::has_manifest_entry(shared_id)) {
      AudioResourceLoader::ensure_audio_resource_loaded(shared_id);
      m_event_handler->load_unit_voice_mapping(unit_name, shared_id.toStdString());
    }
  }

  static constexpr const char* k_commander_units[] = {
      "roman_legion_organizer",
      "roman_veteran_consul",
      "roman_field_commander",
      "carthage_spear_commander",
      "carthage_bow_commander",
      "carthage_sword_commander",
  };

  for (const char* unit_name : k_commander_units) {
    QMap<QString, QString> tags;
    tags.insert(QStringLiteral("unit_def"), QString::fromLatin1(unit_name));
    const QString track_id =
        AudioResourceLoader::find_first_resource_id(AudioCategory::VOICE, tags);
    if (!track_id.isEmpty()) {
      AudioResourceLoader::ensure_audio_resource_loaded(track_id);
      m_event_handler->load_unit_voice_mapping(unit_name, track_id.toStdString());
    }
  }
}

void AudioCoordinator::configure_audio_ambient_mappings(int local_owner_id) {
  if (m_event_handler == nullptr) {
    return;
  }

  m_event_handler->set_local_owner_id(local_owner_id);

  QString faction_tag = QStringLiteral("roman");
  if (local_owner_id != 0) {
    if (const auto* nation = m_nations.get_nation_for_player(local_owner_id);
        nation != nullptr) {
      faction_tag = nation_audio_tag(nation->id);
    }
  }

  const auto resolve_music = [&](Engine::Core::AmbientState state) {
    std::vector<QMap<QString, QString>> queries;
    QMap<QString, QString> tags;
    tags.insert(QStringLiteral("ambient_state"), ambient_state_tag(state));
    if (!faction_tag.isEmpty() && (state == Engine::Core::AmbientState::COMBAT ||
                                   state == Engine::Core::AmbientState::VICTORY ||
                                   state == Engine::Core::AmbientState::DEFEAT)) {
      QMap<QString, QString> faction_tags = tags;
      faction_tags.insert(QStringLiteral("faction"), faction_tag);
      queries.push_back(std::move(faction_tags));
    }
    queries.push_back(std::move(tags));
    return collect_matching_resource_ids(AudioCategory::MUSIC, queries, false);
  };

  const auto resolve_state_sfx = [&](Engine::Core::AmbientState state) {
    std::vector<QMap<QString, QString>> queries;
    QMap<QString, QString> tags;
    tags.insert(QStringLiteral("state"), ambient_state_tag(state));
    if (!faction_tag.isEmpty()) {
      QMap<QString, QString> faction_tags = tags;
      faction_tags.insert(QStringLiteral("faction"), faction_tag);
      queries.push_back(std::move(faction_tags));
    }
    queries.push_back(std::move(tags));
    return collect_matching_resource_ids(AudioCategory::SFX, queries, false);
  };

  {
    std::vector<QMap<QString, QString>> queries;
    QMap<QString, QString> tags;
    tags.insert(QStringLiteral("ambient_state"),
                ambient_state_tag(Engine::Core::AmbientState::COMBAT));
    tags.insert(QStringLiteral("intensity"), QStringLiteral("final_assault"));
    if (!faction_tag.isEmpty()) {
      QMap<QString, QString> faction_tags = tags;
      faction_tags.insert(QStringLiteral("faction"), faction_tag);
      queries.push_back(std::move(faction_tags));
    }
    queries.push_back(std::move(tags));
    std::vector<std::string> music_ids;
    for (const QString& track_id :
         collect_matching_resource_ids(AudioCategory::MUSIC, queries, true)) {
      AudioResourceLoader::ensure_audio_resource_loaded(track_id);
      music_ids.push_back(track_id.toStdString());
    }
    m_event_handler->load_final_assault_music(music_ids);
  }

  static constexpr Engine::Core::AmbientState k_states[] = {
      Engine::Core::AmbientState::PEACEFUL,
      Engine::Core::AmbientState::TENSE,
      Engine::Core::AmbientState::COMBAT,
      Engine::Core::AmbientState::VICTORY,
      Engine::Core::AmbientState::DEFEAT,
  };

  for (Engine::Core::AmbientState const state : k_states) {
    const QStringList track_ids = resolve_music(state);
    if (!track_ids.isEmpty()) {
      std::vector<std::string> music_ids;
      music_ids.reserve(track_ids.size());
      for (const QString& track_id : track_ids) {
        AudioResourceLoader::ensure_audio_resource_loaded(track_id);
        music_ids.push_back(track_id.toStdString());
      }
      m_event_handler->load_ambient_music(state, music_ids);
    } else {
      m_event_handler->load_ambient_music(state, std::vector<std::string>{});
    }

    const QStringList sfx_ids = resolve_state_sfx(state);
    if (!sfx_ids.isEmpty()) {
      std::vector<std::string> sound_ids;
      sound_ids.reserve(sfx_ids.size());
      for (const QString& sound_id : sfx_ids) {
        AudioResourceLoader::ensure_audio_resource_loaded(sound_id);
        sound_ids.push_back(sound_id.toStdString());
      }
      m_event_handler->load_ambient_state_sfx(state, sound_ids);
    } else {
      m_event_handler->load_ambient_state_sfx(state, std::vector<std::string>{});
    }
  }
}

void AudioCoordinator::ensure_result_audio_ready(const QString& state,
                                                 int local_owner_id) {
  if (state != QStringLiteral("victory") && state != QStringLiteral("defeat")) {
    return;
  }

  if (m_event_handler && m_event_handler->arena_score_active()) {
    using Engine::Core::AmbientState;
    m_event_handler->rotate_ambient_music(state == QStringLiteral("victory")
                                              ? AmbientState::VICTORY
                                              : AmbientState::DEFEAT);
    return;
  }
  configure_audio_ambient_mappings(local_owner_id);
}

void AudioCoordinator::update_bridge_music(const QVariantMap& bridge) {
  if (!m_event_handler) {
    return;
  }
  if (bridge.isEmpty() || bridge.value("state") == QStringLiteral("complete")) {
    m_event_handler->set_wave_music(std::nullopt);
    return;
  }
  using Engine::Core::AmbientState;
  const bool fighting = bridge.value("state") == QStringLiteral("engaged");
  const bool warning = bridge.value("warning").toBool();
  const bool warden = bridge.value("warden").toBool() ||
                      (warning && bridge.value("current") == bridge.value("total"));
  const bool exposed = bridge.value("gate_breached").toBool();
  auto state = AmbientState::PEACEFUL;
  if (warden || fighting) {
    state = AmbientState::COMBAT;
  } else if (exposed || warning) {
    state = AmbientState::TENSE;
  }
  m_event_handler->set_wave_music(state, warden);
}

void AudioCoordinator::stop_mission_ambience() {
  update_bridge_music({});
  if (m_event_handler) {
    m_event_handler->set_arena_score(std::nullopt);
  }
  Game::Audio::CitySoundscape::instance().stop();
  if (!m_current_ambient_sound_id.isEmpty()) {
    AudioSystem::get_instance().stop_sound(m_current_ambient_sound_id.toStdString());
    m_current_ambient_sound_id.clear();
  }
}

void AudioCoordinator::update_mission_ambience(float dt,
                                               const Engine::Core::World* world,
                                               float darkness_amount,
                                               bool paused) {
  Game::Audio::CitySoundscape::instance().update(dt, world, darkness_amount, paused);
}

void AudioCoordinator::apply_mission_ambience(
    const Game::Mission::MissionDefinition* mission,
    const QString& map_path,
    int local_owner_id,
    const QVariantMap& wave_status) {
  stop_mission_ambience();

  QString faction_tag = QStringLiteral("roman");
  if (local_owner_id != 0) {
    if (const auto* nation = m_nations.get_nation_for_player(local_owner_id);
        nation != nullptr) {
      faction_tag = nation_audio_tag(nation->id);
    }
  }

  Game::Map::MapContext map_context;
  if (!map_path.isEmpty()) {
    map_context = Game::Map::MapContextStore::acquire(map_path);
  }

  if (m_event_handler && map_context.definition() &&
      map_context.definition()->arena_games) {
    configure_arena(*m_event_handler, wave_status);
  }

  if (m_event_handler != nullptr && map_is_haunted_night(map_context.definition())) {
    static constexpr const char* k_nocturnal_peaceful_tracks[] = {
        "music.base.ancient_peak_fires",
        "music.base.echoes_ancient_outpost",
        "music.base.uneasy_rest_punic_camp",
        "music.base.uneasy_rest_punic_camp_alt",
        "music.base.legion_at_dusk",
    };
    std::vector<std::string> nocturnal_ids;
    for (const char* raw_id : k_nocturnal_peaceful_tracks) {
      const QString track_id = QString::fromLatin1(raw_id);
      if (AudioResourceLoader::has_manifest_entry(track_id)) {
        AudioResourceLoader::ensure_audio_resource_loaded(track_id);
        nocturnal_ids.push_back(track_id.toStdString());
      }
    }
    if (!nocturnal_ids.empty()) {
      m_event_handler->load_ambient_music(Engine::Core::AmbientState::PEACEFUL,
                                          nocturnal_ids);
    }
  }

  const QStringList ambience_candidates = collect_matching_resource_ids(
      AudioCategory::AMBIENCE,
      build_mission_ambience_queries(
          mission, map_path, map_context.definition(), faction_tag),
      true);
  QString ambience_id = choose_seeded_track(
      ambience_candidates,
      map_path + QLatin1Char('|') + faction_tag +
          (mission != nullptr ? mission->id : QStringLiteral("skirmish")));
  if (ambience_id.isEmpty()) {
    ambience_id = QStringLiteral("ambient.battlefield_dry_wind_distant_march_01");
  }

  Game::Audio::CitySoundscape::instance().configure(
      map_context.definition(), ambience_id, faction_tag);
  const auto active = Game::Audio::CitySoundscape::instance().active_bed_ids();
  m_current_ambient_sound_id =
      active.empty() ? ambience_id : QString::fromStdString(active.front());
}
