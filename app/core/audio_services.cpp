#include "app/core/audio_services.h"

#include <QDebug>
#include <QTimer>

#include "app/audio/audio_coordinator.h"
#include "app/audio/audio_resource_loader.h"
#include "app/audio/audio_system_proxy.h"
#include "game/audio/audio_event_handler.h"
#include "game/audio/audio_system.h"
#include "game/audio/cue_trace.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "scene/camera.h"

namespace App::Core {

AudioServices::AudioServices() = default;

AudioServices::~AudioServices() = default;

namespace {
constexpr int k_playlist_poll_ms = 500;

constexpr float k_playlist_lead_seconds = 0.25F;
} // namespace

void AudioServices::initialize_audio_system(QObject* proxy_parent) {
  AudioResourceLoader::load_audio_cues();
  if (AudioSystem::get_instance().initialize()) {
    AudioResourceLoader::load_audio_resources();
  } else {
    qWarning() << "Failed to initialize AudioSystem";
  }

  m_proxy = std::make_unique<App::Models::AudioSystemProxy>(proxy_parent);
}

void AudioServices::create_event_handling(Engine::Core::World* world,
                                          Game::Systems::NationRegistry& nations) {
  m_event_handler = std::make_unique<Game::Audio::AudioEventHandler>(world);
  m_coordinator = std::make_unique<AudioCoordinator>(m_event_handler.get(), nations);
}

void AudioServices::initialize_event_handler(int local_owner_id) {
  if (m_event_handler->initialize()) {
    if (AudioSystem::get_instance().is_initialized()) {
      AudioResourceLoader::load_audio_resources(AudioLoadPolicy::Screen);
      m_coordinator->configure_audio_manifest_mappings(local_owner_id);
    }

    qInfo() << "Audio mappings configured";
  } else {
    qWarning() << "Failed to initialize AudioEventHandler";
  }
}

auto AudioServices::proxy() -> QObject* {
  return m_proxy.get();
}

void AudioServices::set_frontend_context(const QString& context) {
  const QString normalized = context.trimmed().toLower();
  if (m_frontend_context == normalized) {
    return;
  }

  m_frontend_context = normalized;
  const auto music = m_coordinator->apply_frontend_music_context(normalized);
  start_frontend_playlist(music.track_id, music.playlist_size);
}

void AudioServices::start_frontend_playlist(const QString& track_id,
                                            int playlist_size) {
  m_playlist_track = track_id;
  m_playlist_clock.start();
  if (track_id.isEmpty() || playlist_size < 2) {
    if (m_playlist_timer) {
      m_playlist_timer->stop();
    }
    return;
  }
  if (!m_playlist_timer) {
    m_playlist_timer = std::make_unique<QTimer>();
    m_playlist_timer->setInterval(k_playlist_poll_ms);
    QObject::connect(m_playlist_timer.get(), &QTimer::timeout, [this]() {
      check_frontend_playlist();
    });
  }
  m_playlist_timer->start();
}

void AudioServices::check_frontend_playlist() {
  if (m_playlist_track.isEmpty()) {
    return;
  }
  const float length =
      AudioSystem::get_instance().music_length_seconds(m_playlist_track.toStdString());
  if (length <= 0.0F) {
    m_playlist_clock.restart();
    return;
  }
  const float played = static_cast<float>(m_playlist_clock.elapsed()) / 1000.0F;
  if (played + k_playlist_lead_seconds < length) {
    return;
  }
  const auto music = m_coordinator->apply_frontend_music_context(m_frontend_context);
  start_frontend_playlist(music.track_id, music.playlist_size);
}

void AudioServices::place_listener(const Render::GL::Camera& camera,
                                   Engine::Core::World* world,
                                   std::optional<std::uint64_t> commander) {
  // A commander with no live transform still hears from the camera's eye.
  auto position = commander ? camera.get_position() : camera.get_target();
  const auto* transform =
      world != nullptr && commander.value_or(0) != 0
          ? world->try_get<Engine::Core::TransformComponent>(*commander)
          : nullptr;
  if (transform != nullptr) {
    const auto& p = transform->position;
    position = QVector3D(p.x, p.y + 1.65F, p.z);
  }
  Game::Audio::CueTrace::instance().set_listener(
      {.x = position.x(),
       .y = position.y(),
       .z = position.z(),
       .mode = commander ? "commander" : "rts"});
  const auto right = camera.get_right_vector();
  AudioSystem::get_instance().set_listener(
      {.position = {position.x(), position.y(), position.z()},
       .right_x = right.x(),
       .right_z = right.z(),
       .valid = true});
}

void AudioServices::end_match(const std::string& map_path) {
  m_coordinator->stop_mission_ambience();
  AudioSystem::get_instance().stop_music();
  AudioResourceLoader::unload_audio_resources(AudioLoadPolicy::Mission);
  AudioResourceLoader::unload_audio_resources(AudioLoadPolicy::Lazy);
  Game::Audio::CueTrace::instance().write_requested_summary(map_path);
  Game::Audio::CueTrace::instance().reset();
}

void AudioServices::shutdown(const std::string& map_path) {
  if (m_event_handler) {
    m_event_handler->shutdown();
  }
  Game::Audio::CueTrace::instance().write_requested_summary(map_path);
  AudioSystem::get_instance().shutdown();
  qInfo() << "AudioSystem shut down";
}

} // namespace App::Core
