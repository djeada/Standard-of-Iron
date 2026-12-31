#pragma once

#include <QString>
#include <QVariantMap>

namespace Engine::Core {
class World;
}

namespace Game::Audio {
class AudioEventHandler;
}

namespace Game::Mission {
struct MissionDefinition;
}

namespace Game::Systems {
class NationRegistry;
}

class AudioCoordinator {
public:
  AudioCoordinator(Game::Audio::AudioEventHandler* event_handler,
                   Game::Systems::NationRegistry& nations);

  struct FrontendMusic {
    QString track_id;
    int playlist_size = 0;
  };

  auto apply_frontend_music_context(const QString& context) -> FrontendMusic;
  void configure_audio_manifest_mappings(int local_owner_id);
  void configure_audio_voice_mappings();
  void configure_audio_ambient_mappings(int local_owner_id);
  void ensure_result_audio_ready(const QString& state, int local_owner_id);
  void apply_mission_ambience(const Game::Mission::MissionDefinition* mission,
                              const QString& map_path,
                              int local_owner_id,
                              const QVariantMap& wave_status = {});
  void update_mission_ambience(float dt,
                               const Engine::Core::World* world,
                               float darkness_amount,
                               bool paused = false);
  void update_bridge_music(const QVariantMap& bridge);
  void stop_mission_ambience();

private:
  Game::Audio::AudioEventHandler* m_event_handler = nullptr;
  Game::Systems::NationRegistry& m_nations;
  QString m_current_ambient_sound_id;
};
