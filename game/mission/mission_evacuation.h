#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QVariantMap>
#include <QVector3D>

#include <vector>

#include "game/core/entity_id.h"
#include "game/map/mission_definition.h"
#include "game/systems/evacuation_query.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {
struct LevelSnapshot;
class MissionWaveQuery;
} // namespace Game::Systems

namespace Game::Mission {

// Keep the original gate's handle. Building another gate, even at the same
// spot, cannot undo a breach or create a second group of refugees.
class MissionEvacuation final : public Game::Systems::EvacuationQuery {
public:
  void bind(const EvacuationDefinition& definition,
            Engine::Core::World& world,
            const Game::Systems::LevelSnapshot& level,
            int owner_id,
            const Game::Systems::MissionWaveQuery& risings);
  void reset();

  [[nodiscard]] auto active() const -> bool { return m_gate != 0; }
  [[nodiscard]] auto gate_stands() const -> bool override;
  [[nodiscard]] auto civilian_count() const -> int override { return m_total; }
  [[nodiscard]] auto safe_count() const -> int override;
  [[nodiscard]] auto bonus() const -> int override;
  [[nodiscard]] auto advance(QStringList& announcements) -> bool;
  void publish(QVariantMap& status) const;
  [[nodiscard]] auto serialize() const -> QJsonObject;
  void restore(const QJsonObject& state);

private:
  void call_out_civilians();
  [[nodiscard]] auto alive(Engine::Core::EntityID civilian) const -> bool;

  Engine::Core::World* m_world = nullptr;
  const Game::Systems::MissionWaveQuery* m_risings = nullptr;
  Engine::Core::EntityID m_gate = 0;
  int m_owner = 0;
  QVector3D m_gate_position;
  QVector3D m_destination;
  float m_radius = 0.0F;
  int m_reward = 0;
  std::vector<QVector3D> m_shelters;
  std::vector<Engine::Core::EntityID> m_waiting;
  bool m_breached = false;
  bool m_failed = false;
  int m_total = 0;
  int m_safe = 0;
};

} // namespace Game::Mission
