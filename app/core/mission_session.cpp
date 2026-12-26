#include "app/core/mission_session.h"

#include <utility>

#include "app/mission/campaign_armoury.h"
#include "app/persistence/saved_match_state.h"
#include "game/map/map_context.h"
#include "game/mission/campaign_manager.h"
#include "game/session/map_session.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/victory_service.h"

namespace App::Core {

MissionSession::MissionSession(Bind bind,
                               Mission::MissionRuntime::Announce announce,
                               ViewModels::MissionViewModel* mission,
                               ViewModels::WaveViewModel* waves,
                               ViewModels::CommanderMessageViewModel* commander,
                               QObject* parent)
    : runtime(mission, waves, std::move(announce))
    , messages(commander)
    , tutorial(parent)
    , m_bind(std::move(bind)) {
}

void MissionSession::reset() {
  tutorial.end_match();
  runtime.reset();
  messages.clear();
}

auto MissionSession::commander_binding() const -> Mission::CommanderMessageBinding {
  const auto match = binding();
  return {.world = match.world,
          .session = match.session,
          .campaign = match.campaign,
          .level = match.level,
          .local_owner_id = match.local_owner_id};
}

auto MissionSession::current_definition() const
    -> const Game::Mission::MissionDefinition* {
  const auto* campaign = binding().campaign;
  if (campaign == nullptr) {
    return nullptr;
  }
  const auto& definition = campaign->current_mission_definition();
  return definition ? &*definition : nullptr;
}

auto MissionSession::authored_definition() const
    -> const Game::Mission::MissionDefinition* {
  const auto* campaign = binding().campaign;
  return campaign != nullptr && campaign->current_mission_context().has_mission()
             ? current_definition()
             : nullptr;
}

void MissionSession::configure_victory() {
  const auto match = binding();
  if (match.victory_service == nullptr) {
    return;
  }
  const bool spectator = match.level->is_spectator_mode;
  if (authored_definition() != nullptr) {
    match.campaign->configure_mission_victory_conditions(match.victory_service,
                                                         match.local_owner_id);
    match.victory_service->set_spectator_mode(spectator);
    return;
  }
  const auto map = Game::Map::MapContextStore::acquire(match.level->map_path);
  Game::Session::configure_map_victory(*match.session,
                                       *match.victory_service,
                                       map.valid() ? map.definition()->victory
                                                   : Game::Map::VictoryConfig{},
                                       match.local_owner_id,
                                       spectator);
}

void MissionSession::equip_commander(const Game::Systems::SaveLoadService* saves,
                                     const QJsonObject* replay_launch) {
  // Playback takes both weapons and training from the recording, regardless
  // of victories since then.
  namespace Armoury = Mission::CampaignArmoury;
  const auto match = binding();
  const auto& context = match.campaign->current_mission_context();
  Armoury::restore_training(
      *match.world, match.local_owner_id, context, saves, replay_launch);
  const auto origin = replay_launch != nullptr && replay_launch->contains("loot_origin")
                          ? replay_launch->value("loot_origin").toString()
                          : Armoury::origin_for(context);
  const auto carried = replay_launch != nullptr
                           ? replay_launch->value("armoury").toArray()
                           : Armoury::load(context, authored_definition(), saves);
  Armoury::bring(*match.world, match.local_owner_id, origin, carried);
}

void MissionSession::configure_stages() {
  runtime.configure_stages(binding());
  // Generic voice banks also apply in skirmishes with no mission definition.
  messages.configure(commander_binding());
}

void MissionSession::restore(const SavedMatchState& match) {
  // Stage state and the tutorial both depend on the restored wave director.
  runtime.restore_waves(binding(), match.waves);
  configure_stages();
  runtime.publish_wave_status(binding());
  runtime.restore_stages(binding(), match.stages);
  messages.restore(commander_binding(), match.messages);
  tutorial.restore(binding().campaign,
                   match.tutorial,
                   runtime.waves().director().cleared_wave_count());
}

void MissionSession::update_tutorial(float dt,
                                     const ViewModels::PlacementViewModel* placement,
                                     const QString& victory_state,
                                     int defeated,
                                     bool running) {
  const auto match = binding();
  tutorial.update(dt,
                  {.world = match.world,
                   .session = match.session,
                   .minimap = match.minimap,
                   .placement = placement,
                   .waves = &runtime.waves(),
                   .victory_state = victory_state,
                   .local_owner_id = match.local_owner_id,
                   .enemy_units_defeated = defeated,
                   .mission_running = running});
}

} // namespace App::Core
