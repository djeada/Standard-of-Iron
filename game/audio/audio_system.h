#pragma once

#include <queue>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "audio_constants.h"
#include "gameplay_mix.h"
#include "music_transition.h"
#include "spatial.h"

class Sound;

namespace Game::Audio {
class MusicPlayer;
}

enum class AudioEventType {
  PLAY_SOUND,
  PLAY_MUSIC,
  STOP_SOUND,
  STOP_ALL_SOUNDS,
  SET_SOUND_LEVEL,
  REFRESH_VOLUMES,
  STOP_MUSIC,
  SHUTDOWN,
  UNLOAD_RESOURCE
};

enum class AudioCategory {
  SFX,
  VOICE,
  AMBIENCE,
  MUSIC
};

struct AudioResourceConfig {
  AudioCategory category = AudioCategory::SFX;
  float volume = AudioConstants::DEFAULT_VOLUME;
  int priority = AudioConstants::DEFAULT_PRIORITY;
  int cooldown_ms = 0;
  size_t max_instances = 0;
};

struct AudioEvent {
  AudioEventType type;
  std::string resource_id;
  float volume = AudioConstants::DEFAULT_VOLUME;
  bool loop = false;
  int priority = AudioConstants::DEFAULT_PRIORITY;
  AudioCategory category = AudioCategory::SFX;
  bool crossfade = false;
  std::string cue_id;
  std::string cue_source;
  Game::Audio::WorldPoint position;
  bool positioned = false;
  std::uint64_t load_serial = 0;

  AudioEvent(AudioEventType t,
             std::string id = "",
             float vol = AudioConstants::DEFAULT_VOLUME,
             bool l = false,
             int p = AudioConstants::DEFAULT_PRIORITY,
             AudioCategory cat = AudioCategory::SFX,
             bool cf = false,
             std::string cue = {},
             std::string source = {})
      : type(t)
      , resource_id(std::move(id))
      , volume(vol)
      , loop(l)
      , priority(p)
      , category(cat)
      , crossfade(cf)
      , cue_id(std::move(cue))
      , cue_source(std::move(source)) {}
};

class AudioSystem {
public:
  static auto get_instance() -> AudioSystem&;

  auto initialize() -> bool;
  [[nodiscard]] auto is_initialized() const -> bool {
    return is_running.load(std::memory_order_acquire);
  }
  void shutdown();

  void play_sound(const std::string& sound_id,
                  float volume = AudioConstants::DEFAULT_VOLUME,
                  bool loop = false,
                  int priority = AudioConstants::DEFAULT_PRIORITY,
                  AudioCategory category = AudioCategory::SFX,
                  std::string cue_id = {},
                  std::string cue_source = {},
                  const Game::Audio::WorldPoint* position = nullptr);
  void play_music(const std::string& music_id,
                  float volume = AudioConstants::DEFAULT_VOLUME,
                  Game::Audio::MusicTransition transition =
                      Game::Audio::MusicTransition::Crossfade);
  void stop_sound(const std::string& sound_id);
  void stop_all_sounds();

  void set_playing_sound_volume(const std::string& sound_id, float volume);

  [[nodiscard]] auto is_sound_playing(const std::string& sound_id) const -> bool;
  void stop_music();
  [[nodiscard]] auto music_length_seconds(const std::string& music_id) const -> float;
  void set_listening_preset(int preset);
  auto get_listening_preset() const -> int { return listening_preset.load(); }
  void set_master_volume(float volume);
  void set_sound_volume(float volume);
  void set_music_volume(float volume);
  void set_voice_volume(float volume);
  void set_ambience_volume(float volume);

  void apply_offline_reference_mix(bool record_music = true);
  auto load_sound(const std::string& sound_id,
                  const std::string& file_path,
                  const AudioResourceConfig& config = {}) -> bool;
  auto load_music(const std::string& music_id,
                  const std::string& file_path,
                  const AudioResourceConfig& config = {}) -> bool;
  void register_alias(const std::string& alias_id, const std::string& resource_id);
  auto has_resource(const std::string& resource_id) const -> bool;
  [[nodiscard]] auto is_resource_ready(const std::string& resource_id) const -> bool;
  [[nodiscard]] auto has_awaited_decodes() const -> bool;
  [[nodiscard]] auto resource_cooldown_ms(const std::string& resource_id) const -> int;
  void reset_playback_throttles();
  void unload_sound(const std::string& sound_id);
  void unload_music(const std::string& music_id);
  void set_listener(const Game::Audio::AudioListener& listener);
  [[nodiscard]] auto listener() const -> Game::Audio::AudioListener;

  auto get_active_channel_count() const -> size_t;
  void render_offline(float* interleaved_stereo, unsigned frames);

  auto get_master_volume() const -> float { return master_volume; }
  auto get_sound_volume() const -> float { return sound_volume; }
  auto get_music_volume() const -> float { return music_volume; }
  auto get_voice_volume() const -> float { return voice_volume; }
  auto get_ambience_volume() const -> float { return ambience_volume; }

  // Returns once the audio thread has handled everything queued before the
  // call. Playback requests are only accepted or refused there.
  void wait_until_idle() const;

private:
  AudioSystem();
  ~AudioSystem();

  AudioSystem(const AudioSystem&) = delete;
  auto operator=(const AudioSystem&) -> AudioSystem& = delete;

  void audio_thread_func();
  void process_event(const AudioEvent& event);
  void enqueue(AudioEvent&& event);
  void cleanup_inactive_sounds_locked();
  void enqueue_unload(const std::string& resource_id);
  void cancel_pending_unload_locked(const std::string& resource_id);
  auto
  current_load_serial_locked(const std::string& resource_id) const -> std::uint64_t;
  auto resolve_resource_id_locked(const std::string& resource_id) const -> std::string;
  auto should_accept_sound_locked(int priority) -> bool;
  auto get_active_instance_count_locked(const std::string& resource_id) const -> size_t;
  auto
  is_sound_on_cooldown_locked(const std::string& resource_id,
                              int cooldown_ms,
                              std::chrono::steady_clock::time_point now) const -> bool;
  void mark_sound_played_locked(const std::string& resource_id,
                                std::chrono::steady_clock::time_point now);
  auto get_resource_config_locked(const std::string& resource_id) const
      -> AudioResourceConfig;
  void evict_lowest_priority_sound_locked();
  [[nodiscard]] static auto category_channel_cap(AudioCategory category) -> size_t;
  auto make_room_in_category_locked(AudioCategory category, int priority) -> bool;
  auto get_effective_volume(AudioCategory category, float event_volume) const -> float;
  void load_persisted_volumes();

  std::unordered_map<std::string, std::unique_ptr<Sound>> sounds;
  std::unordered_map<std::string, AudioResourceConfig> resource_configs;
  std::unordered_map<std::string, std::uint64_t> resource_load_serials;
  std::unordered_set<std::string> pending_unloads;
  std::unordered_map<std::string, std::string> resource_aliases;
  std::unordered_map<std::string, std::chrono::steady_clock::time_point>
      resource_last_played_at;
  std::unordered_set<std::string> active_resources;
  mutable std::mutex resource_mutex;

  Game::Audio::MusicPlayer* m_music_player{nullptr};

  std::thread audio_thread;
  std::queue<AudioEvent> event_queue;
  bool m_handling_event{false};
  mutable std::mutex queue_mutex;
  std::condition_variable queue_condition;
  std::atomic<bool> is_running;
  std::atomic<bool> m_audio_thread_done{true};

  std::atomic<int> listening_preset{1};
  std::atomic<float> master_volume;
  std::atomic<float> sound_volume;
  std::atomic<float> music_volume;
  std::atomic<float> voice_volume;
  std::atomic<float> ambience_volume;

  std::string m_current_music_id;
  std::atomic<float> m_current_music_requested_volume{AudioConstants::DEFAULT_VOLUME};

  static constexpr size_t max_channels = AudioConstants::DEFAULT_MAX_CHANNELS;

  Game::Audio::AudioListener m_listener;
  mutable std::mutex listener_mutex;

  static constexpr std::chrono::milliseconds k_loop_start_grace{500};

  struct ActiveSound {
    std::string id;
    int priority;
    bool loop;
    AudioCategory category;
    std::chrono::steady_clock::time_point start_time;
    float requested_volume{AudioConstants::DEFAULT_VOLUME};
    float spatial_scale{1.0F};
  };
  std::vector<ActiveSound> active_sounds;
  mutable std::mutex active_sounds_mutex;
};
