#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "../core/event_manager.h"
#include "audio_system.h"
#include "spatial.h"

namespace Engine::Core {
class World;
}

namespace Game::Audio {

class AudioEventHandler {
public:
  static constexpr float UNIT_SELECTION_VOLUME = 0.85F;
  static constexpr int UNIT_SELECTION_PRIORITY = 5;
  static constexpr std::chrono::milliseconds k_clash_gap_min{140};
  static constexpr std::chrono::milliseconds k_clash_gap_max{420};

  AudioEventHandler(Engine::Core::World* world);
  ~AudioEventHandler();

  auto initialize() -> bool;
  void shutdown();

  void load_unit_voice_mapping(const std::string& unit_type,
                               const std::string& sound_id);
  void load_ambient_music(Engine::Core::AmbientState state,
                          const std::string& music_id);
  void load_ambient_music(Engine::Core::AmbientState state,
                          const std::vector<std::string>& music_ids);
  void load_ambient_state_sfx(Engine::Core::AmbientState state,
                              const std::vector<std::string>& sound_ids);
  void load_final_assault_music(const std::vector<std::string>& music_ids);

  struct ArenaScore {
    std::vector<std::string> bouts;
    std::string interval;
    std::string victory;
    std::string defeat;
  };
  void set_arena_score(std::optional<ArenaScore> score, int current_bout = 1);
  [[nodiscard]] auto arena_score_active() const -> bool {
    return m_arena_score.has_value();
  }

  void set_wave_music(std::optional<Engine::Core::AmbientState> state,
                      bool final_assault = false);
  auto rotate_ambient_music(Engine::Core::AmbientState state) -> bool;
  [[nodiscard]] auto current_music_id() const -> const std::string& {
    return m_current_music_id;
  }

  void set_voice_sound_category(bool use_voice_category);
  void set_local_owner_id(int owner_id);

private:
  void on_unit_selected(const Engine::Core::UnitSelectedEvent& event);
  void on_unit_spawned(const Engine::Core::UnitSpawnedEvent& event);
  void on_unit_died(const Engine::Core::UnitDiedEvent& event);
  void on_ambient_state_changed(const Engine::Core::AmbientStateChangedEvent& event);
  void on_building_attacked(const Engine::Core::BuildingAttackedEvent& event);
  void on_barrack_captured(const Engine::Core::BarrackCapturedEvent& event);
  void on_audio_trigger(const Engine::Core::AudioTriggerEvent& event);
  void on_audio_cue(const Engine::Core::AudioCueEvent& event);
  static void on_music_trigger(const Engine::Core::MusicTriggerEvent& event);
  static void on_music_stop(const Engine::Core::MusicStopEvent& event);
  void on_combat_hit(const Engine::Core::CombatHitEvent& event);
  void on_wave_incoming(const Engine::Core::MissionWaveIncomingEvent& event);
  void on_wave_cleared(const Engine::Core::MissionWaveClearedEvent& event);
  auto play_final_assault_music() -> bool;
  void play_arena_bout(int phase);

  void note_distant_impact(const Game::Audio::WorldPoint& where);

  auto should_play_sound_group(const std::string& group_id, int cooldown_ms) -> bool;
  void mark_sound_group_played(const std::string& group_id);
  void play_sound_group(const std::string& group_id,
                        const std::vector<std::string>& sound_ids,
                        float volume,
                        int priority,
                        AudioCategory category,
                        int cooldown_ms = 0);

  Engine::Core::World* m_world;
  Engine::Core::LocalAudience m_audience;
  std::unordered_map<std::string, std::string> m_unit_voice_map;
  std::unordered_map<Engine::Core::AmbientState, std::vector<std::string>>
      m_ambient_music_map;
  std::unordered_map<Engine::Core::AmbientState, std::vector<std::string>>
      m_ambient_state_sfx_map;
  std::unordered_map<std::string, std::chrono::steady_clock::time_point>
      m_last_sound_group_time;
  std::unordered_map<std::string, std::string> m_last_sound_group_id;
  std::vector<std::string> m_final_assault_music;
  bool m_final_assault{false};
  std::optional<Engine::Core::AmbientState> m_wave_music;
  std::optional<ArenaScore> m_arena_score;
  bool m_arena_finished{false};

  bool m_use_voice_category{true};

  static constexpr int k_distant_impacts_for_a_battle = 6;
  static constexpr std::chrono::seconds k_distant_battle_window{3};
  std::vector<std::chrono::steady_clock::time_point> m_distant_impacts;
  std::chrono::steady_clock::time_point m_next_clash_at;

  std::chrono::steady_clock::time_point m_last_selection_sound_time;
  std::string m_last_selection_sound_id;
  std::string m_current_music_id;
  std::string m_current_music_group;
  std::unordered_map<std::string, std::chrono::steady_clock::time_point>
      m_music_state_left_at;
  static constexpr std::chrono::seconds k_music_return_window{90};
  static constexpr int STATE_STINGER_COOLDOWN_MS = 60000;
  static constexpr int SELECTION_SOUND_COOLDOWN_MS = 750;

  static constexpr int SELECTION_VOICE_FLOOR_MS = 380;
  static constexpr int SPAWN_VOICE_COOLDOWN_MS = 4000;

  Engine::Core::ScopedEventSubscription<Engine::Core::UnitSelectedEvent>
      m_unit_selected_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::AmbientStateChangedEvent>
      m_ambient_changed_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::AudioTriggerEvent>
      m_audio_trigger_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::AudioCueEvent> m_audio_cue_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::MusicStopEvent> m_music_stop_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::MusicTriggerEvent>
      m_music_trigger_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent> m_combat_hit_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::UnitSpawnedEvent>
      m_unit_spawned_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::UnitDiedEvent> m_unit_died_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::BuildingAttackedEvent>
      m_building_attacked_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::BarrackCapturedEvent>
      m_barrack_captured_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::MissionWaveIncomingEvent>
      m_wave_incoming_sub;
  Engine::Core::ScopedEventSubscription<Engine::Core::MissionWaveClearedEvent>
      m_wave_cleared_sub;

  bool m_initialized{false};
};

} // namespace Game::Audio
