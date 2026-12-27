#include <QDebug>
#include <QJsonObject>

#include "app/core/game_engine.h"
#include "app/persistence/game_state_restorer.h"
#include "app/session/multiplayer_coordinator.h"
#include "app/viewmodels/commander_view_model.h"
#include "app/viewmodels/match_setup_view_model.h"
#include "app/viewmodels/multiplayer_view_model.h"
#include "game/core/world.h"
#include "game/net/lobby_builder.h"
#include "game/save/replay_checkpoint.h"
#include "game/session/session_context.h"
#include "utils/resource_utils.h"

auto GameEngine::networked_match() const -> bool {
  return m_multiplayer_view_model->match().in_match();
}

void GameEngine::launch_multiplayer_match(const Game::Net::MatchStart& start) {
  const QString map = Utils::Resources::resolve_resource_path(start.lobby.map);
  if (Game::Net::portable_map_path(start.lobby.map) != start.lobby.map ||
      Game::Net::hash_map_file(map) != start.lobby.map_hash) {
    drop_multiplayer_match();
    set_error(tr("Your copy of this battlefield differs from the host's."));
    return;
  }
  if (!m_player_id_before_multiplayer.has_value()) {
    m_player_id_before_multiplayer = m_selected_player_id;
  }
  set_selected_player_id_for_match(start.owner_id);
  m_session->set_rng_seed(start.seed);
  m_runtime.paused = false;
  m_client.networked = networked_match();
  if (m_commander_view_model->active()) {
    m_commander_view_model->leave_commander_mode();
  }

  m_match_setup_view_model->set_current_launch(std::nullopt);
  m_launching_multiplayer = true;
  launch_match({.kind = QStringLiteral("skirmish"),
                .reference = map,
                .map_path = map,
                .player_configs = start.lobby.player_configs(),
                .starting_gold = start.lobby.starting_gold});
  m_launching_multiplayer = false;
  if (!m_loading_overlay.loading_world()) {
    drop_multiplayer_match();
  }
}

void GameEngine::drop_multiplayer_match() {
  m_multiplayer_view_model->release();
  if (m_player_id_before_multiplayer.has_value()) {
    set_selected_player_id_for_match(*m_player_id_before_multiplayer);
    m_player_id_before_multiplayer.reset();
    m_session->set_rng_seed(Game::Session::SessionContext::Config{}.rng_seed);
  }
  m_client.networked = networked_match();
}

void GameEngine::end_dropped_multiplayer_match() {
  const WorldFreeze world_freeze(*this);
  if (!world_freeze.acquired()) {
    set_error(world_freeze_refused_message());
    return;
  }
  reset_preload_interaction_state();
  end_match_after_failed_load();
}

auto GameEngine::attach_multiplayer_match() -> bool {
  auto& match = m_multiplayer_view_model->match();
  const bool attached = match.attach(
      *m_session,
      [this] {
        return Game::Save::capture_replay_checkpoint(
            *m_session, {{"outcome", m_runtime.victory_state}});
      },
      [this](const QJsonObject& runtime) {
        m_runtime.victory_state = runtime.value("outcome").toString();
      });
  if (!attached) {
    return false;
  }
  // A returning player has just had the whole battle replaced under them.
  m_world->ensure_render_snapshot();
  GameStateRestorer::rebuild_entity_cache(
      m_world, m_entity_cache, m_client.local_owner_id);
  m_multiplayer_view_model->match_attached();
  return true;
}
