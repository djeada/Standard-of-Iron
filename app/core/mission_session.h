#pragma once

#include <functional>

#include "app/mission/commander_message_runtime.h"
#include "app/mission/mission_runtime.h"
#include "app/mission/tutorial_runtime.h"

namespace Game::Systems {
class SaveLoadService;
}

namespace App::Core {

struct SavedMatchState;

// These three runtimes belong to one match. Read their binding at the point
// of use, since a load can change the local player and the campaign context.
class MissionSession {
public:
  using Bind = std::function<Mission::MissionBinding()>;

  MissionSession(Bind bind,
                 Mission::MissionRuntime::Announce announce,
                 ViewModels::MissionViewModel* mission,
                 ViewModels::WaveViewModel* waves,
                 ViewModels::CommanderMessageViewModel* commander,
                 QObject* parent);

  Mission::MissionRuntime runtime;
  Mission::CommanderMessageRuntime messages;
  Mission::TutorialRuntime tutorial;

  void reset();
  [[nodiscard]] auto current_definition() const
      -> const Game::Mission::MissionDefinition*;
  [[nodiscard]] auto authored_definition() const
      -> const Game::Mission::MissionDefinition*;
  void configure_victory();
  void equip_commander(const Game::Systems::SaveLoadService* saves,
                       const QJsonObject* replay_launch);
  void configure_stages();
  void restore(const SavedMatchState& match);
  void update_tutorial(float dt,
                       const ViewModels::PlacementViewModel* placement,
                       const QString& victory_state,
                       int defeated,
                       bool running);
  [[nodiscard]] auto commander_binding() const -> Mission::CommanderMessageBinding;
  [[nodiscard]] auto binding() const -> Mission::MissionBinding { return m_bind(); }

private:
  Bind m_bind;
};

} // namespace App::Core
