#include <QFileInfo>
#include <QJsonObject>

#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <optional>

#include "app/core/game_engine.h"
#include "app/core/mission_session.h"
#include "app/mission/campaign_armoury.h"
#include "app/session/replay_coordinator.h"
#include "app/session/replay_library.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/viewmodels/match_setup_view_model.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/mission_definition.h"
#include "game/save/replay_checkpoint.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/victory_service.h"
#include "utils/resource_utils.h"

void GameEngine::set_replay_record_path(const QString& path) {
  m_replay->set_record_path(path);
}

void GameEngine::set_replay_verify_exit(bool enabled) {
  m_replay->set_verify_exit(enabled);
}

auto GameEngine::replay_playing() const -> bool {
  return m_session != nullptr && m_session->replay_player() != nullptr;
}

auto GameEngine::replay_library() const -> QObject* {
  return m_replay_library.get();
}

auto GameEngine::replay_active() const -> bool {
  const std::lock_guard frame_lock(m_lifecycle.frame_mutex());
  return replay_playing();
}

auto GameEngine::replay_following_view() const -> bool {
  const std::lock_guard frame_lock(m_lifecycle.frame_mutex());
  return replay_playing() && m_replay->following_view();
}

auto GameEngine::replay_view_pointer() const
    -> std::optional<App::Session::ReplayViewPointer> {
  return m_replay->view_track().pointer();
}

void GameEngine::set_replay_following_view(bool following) {
  const auto frame_lock = lock_frame();
  if (!replay_playing()) {
    return;
  }
  m_replay->set_following_view(following, *m_session);
  set_active_camera(m_commander_view_model->active() ? m_commander_camera.get()
                                                     : m_rts_camera.get());
  emit replay_changed();
}

auto GameEngine::replay_status() const -> QVariantMap {
  const std::lock_guard frame_lock(m_lifecycle.frame_mutex());
  const auto* player = m_session->replay_player();
  if (player == nullptr) {
    return {};
  }
  const auto& file = player->file();
  const auto tick = m_session->clock().tick();
  const auto& mismatch = player->divergence();
  return {{QStringLiteral("tick"), static_cast<double>(tick)},
          {QStringLiteral("last_tick"), static_cast<double>(file.last_tick())},
          {QStringLiteral("tick_seconds"), file.header.tick_seconds},
          {QStringLiteral("finished"), tick >= file.last_tick()},
          {QStringLiteral("has_view"), m_replay->has_view()},
          {QStringLiteral("recovered"), file.recovered_tail},
          {QStringLiteral("error"),
           mismatch ? tr("Playback diverged at tick %1 (%2). Try a fresh copy from the "
                         "original build.")
                          .arg(mismatch->tick)
                          .arg(QString::fromLatin1(mismatch->subsystem))
                    : QString{}}};
}

auto GameEngine::watch_replay(const QString& path) -> bool {
  if (!m_replay_library->contains(path)) {
    set_error(tr("This replay is no longer in the library. Refresh the list or import "
                 "it again."));
    return false;
  }
  return start_replay(path);
}

auto GameEngine::seek_replay(double tick) -> bool {
  QString path;
  {
    const auto frame_lock = lock_frame();
    const auto* player = m_session->replay_player();
    if (player == nullptr || !std::isfinite(tick) || tick < 0 ||
        tick >= static_cast<double>(std::numeric_limits<std::uint64_t>::max()) ||
        tick > static_cast<double>(player->file().last_tick())) {
      return false;
    }
    path = m_replay->playback_path();
  }
  return start_replay_at(path, static_cast<std::uint64_t>(tick));
}

auto GameEngine::start_replay(const QString& path) -> bool {
  return start_replay_at(path, std::nullopt);
}

auto GameEngine::start_replay_at(const QString& path,
                                 std::optional<std::uint64_t> tick) -> bool {
  if (is_loading() || renderer_has_failed()) {
    return false;
  }
  clear_error();
  auto* setup = m_match_setup_view_model.get();
  const auto result = m_replay->begin_playback(
      path,
      {.campaign_mission =
           [setup](const QString& reference, const QString& difficulty) {
             setup->start_campaign_mission(reference, difficulty, false);
           },
       .mission_file =
           [setup](const QString& reference, const QString& difficulty) {
             setup->start_mission_file(
                 Utils::Resources::resolve_resource_path(reference), difficulty, false);
           },
       .skirmish =
           [this, setup](const QString& reference,
                         const QVariantList& player_configs,
                         bool economy_only) {
             const auto map = Utils::Resources::resolve_resource_path(reference);
             if (!QFileInfo(map).isFile()) {
               set_error(
                   tr("The replay needs the battlefield %1. Restore it and try again.")
                       .arg(QFileInfo(reference).fileName()));
               return;
             }
             setup->start_skirmish(
                 map, player_configs, {{"economy_only", economy_only}});
           }},
      tick);
  switch (result.failure) {
  case App::Session::ReplayPlaybackResult::Failure::None:
    if (m_loading_overlay.loading_world()) {
      return true;
    }
    m_replay->cancel_pending_playback();
    if (last_error().isEmpty()) {
      set_error(tr("The replay could not start."));
    }
    return false;
  case App::Session::ReplayPlaybackResult::Failure::LoadFailed:
    set_error(tr("Cannot play replay: %1").arg(result.detail));
    return false;
  case App::Session::ReplayPlaybackResult::Failure::UnknownKind:
    set_error(tr("Cannot play replay: unknown launch kind '%1'").arg(result.detail));
    return false;
  }
  return false;
}

void GameEngine::arm_match_recording() {
  if (replay_playing()) {
    return;
  }
  if (m_replay->record_match_requested()) {
    const auto path = m_replay_library->new_recording_path();
    if (path.isEmpty()) {
      set_error(tr("Could not create the replay folder. Check available storage."));
      return;
    }
    m_replay->set_match_record_path(path, m_replay->record_view_requested());
  }
  const auto* mission = m_mission->authored_definition();
  const auto* nation =
      m_session->nations().get_nation_for_player(m_client.local_owner_id);
  const auto& config = Game::GameConfig::instance();
  auto* loot = m_world->get_system<Game::Systems::CommanderLootSystem>();
  const QJsonObject metadata{
      {"armoury",
       App::Mission::CampaignArmoury::describe(*m_world, m_client.local_owner_id)},
      {"training",
       App::Mission::CampaignArmoury::describe_training(*m_world,
                                                        m_client.local_owner_id)},
      {"loot_origin",
       loot != nullptr ? QString::fromStdString(loot->origin()) : QString{}},
      {"title", mission != nullptr ? mission->title : m_level.map_name},
      {"faction",
       nation != nullptr ? QString::fromStdString(nation->display_name) : QString{}},
      {"starting_gold",
       config.has_chosen_starting_gold() ? config.get_starting_gold() : -1},
      {"local_owner_id", m_client.local_owner_id}};
  const auto error = m_replay->arm_for_started_match(
      m_session.get(),
      [this] {
        return Game::Save::capture_replay_checkpoint(
            *m_session,
            {{"waves", m_mission->runtime.waves().serialize()},
             {"stages", m_mission->runtime.serialize_stages()},
             {"outcome", m_runtime.victory_state}});
      },
      metadata);
  if (!error.isEmpty()) {
    set_error(error);
  }
}

auto GameEngine::seek_loaded_replay() -> bool {
  const auto tick = m_replay->seek_tick();
  m_replay->clear_seek_tick();
  if (!tick) {
    return true;
  }
  const auto reached = Game::Save::seek_replay(
      *m_session,
      *tick,
      [this](float dt) {
        advance_match_tick(dt);
        m_victory_service->update(*m_world, dt);
      },
      [this](const QJsonObject& runtime) {
        m_mission->runtime.restore_waves(m_mission->binding(),
                                         runtime.value("waves").toObject());
        m_mission->runtime.restore_stages(m_mission->binding(),
                                          runtime.value("stages").toObject());
        m_runtime.victory_state = runtime.value("outcome").toString();
      });
  if (reached) {
    m_world->ensure_render_snapshot();
  }
  return reached.has_value();
}

auto GameEngine::free_replay_camera() const -> bool {
  return replay_playing() && !m_replay->following_view();
}
