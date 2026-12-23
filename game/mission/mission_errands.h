#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVector3D>

#include <cstddef>
#include <string>
#include <vector>

#include "game/core/entity_id.h"
#include "game/map/mission_definition.h"
#include "game/mission/mission_setup_coordinator.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Mission {

// Small jobs a city offers a commander on foot: a letter to run across town, a
// weapon left on a roof, a thief to catch. They pay, and that is all they do.
// Nothing here is read by the victory service, and none of them can be failed:
// one that runs out of time is simply on offer again.
class MissionErrands {
public:
  struct Update {
    QString announcement;
    int gold = 0;
  };

  void bind(const std::vector<ErrandDefinition>& definitions,
            const QString& mission_id,
            Engine::Core::World& world,
            const Game::Systems::LevelSnapshot& level,
            int owner_id);
  void reset();
  // Puts the thieves in the street and the hidden weapons on their roofs.
  void set_out();

  [[nodiscard]] auto advance(float dt) -> Update;
  [[nodiscard]] auto active() const -> bool { return !m_errands.empty(); }
  [[nodiscard]] auto status() const -> QVariantList;
  [[nodiscard]] auto serialize() const -> QJsonObject;
  void restore(const QJsonObject& state);

private:
  enum class State {
    Open,
    Running,
    Closed
  };

  struct Errand {
    ErrandDefinition definition;
    std::vector<QVector3D> route;
    State state = State::Open;
    float remaining = 0.0F;
    Engine::Core::EntityID thief = 0;
    std::size_t thief_corner = 0;
  };

  [[nodiscard]] auto goal(const Errand& errand) const -> QVector3D;
  [[nodiscard]] auto thief_at_large(const Errand& errand) const -> bool;
  [[nodiscard]] auto reached(const Errand& errand) const -> bool;
  // The key its weapon goes by in the loot ledger.
  [[nodiscard]] auto prize_key(const Errand& errand) const -> std::string;
  void set_out_thief(Errand& errand) const;
  void run_thief(Errand& errand) const;
  [[nodiscard]] auto pay(Errand& errand) const -> Update;

  Engine::Core::World* m_world = nullptr;
  QString m_mission_id;
  int m_owner_id = 1;
  std::vector<Errand> m_errands;
};

} // namespace Game::Mission
