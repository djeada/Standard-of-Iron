#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QVariantMap>
#include <QVector3D>

#include <array>
#include <set>
#include <vector>

#include "game/mission/mission_setup_coordinator.h"

namespace Game::Mission {

// Bound only for Iron Sepulcher Watch. The director already saves each rescue's
// entity ids, and the undead system owns the state of each rising.
class SepulcherWatch {
public:
  void bind(const QString& mission_id,
            const Game::Systems::LevelSnapshot& level,
            const QJsonObject& saved = {});
  void advance(Engine::Core::World& world,
               int owner,
               float dt,
               QStringList& audio);
  [[nodiscard]] auto active() const -> bool { return m_active; }
  [[nodiscard]] auto status(Engine::Core::World& world,
                            int owner,
                            const std::vector<PendingMissionWave>& waves) const
      -> QVariantMap;
  [[nodiscard]] auto serialize() const -> QJsonObject;

private:
  bool m_active = false;
  float m_elapsed = 0.0F;
  std::array<QVector3D, 2> m_stones{};
  std::array<float, 2> m_work{};
  QVector3D m_muster;
  unsigned m_silenced = 0;
  bool m_mustered = false;
  std::set<Engine::Core::EntityID> m_arrived;
  QVariantMap m_status;
};

} // namespace Game::Mission
