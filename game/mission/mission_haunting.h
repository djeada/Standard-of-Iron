#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVector3D>

#include <cstddef>
#include <optional>
#include <unordered_map>
#include <vector>

#include "game/core/entity_id.h"
#include "game/map/mission_definition.h"
#include "game/mission/led_commander.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Mission {

// The dead officer of a haunted mission: his visits to the commander, and the
// names he calls between them. Nothing here is read by the victory service.
class MissionHaunting {
public:
  struct Update {
    QString announcement;
    int gold = 0;
  };

  void
  bind(const HauntingDefinition& definition, Engine::Core::World& world, int owner_id);
  void reset();

  [[nodiscard]] auto advance(float dt) -> Update;
  [[nodiscard]] auto active() const -> bool { return m_world != nullptr; }
  // Rows for the errand tracker and the compass.
  [[nodiscard]] auto status() const -> QVariantList;
  [[nodiscard]] auto serialize() const -> QJsonObject;
  void restore(const QJsonObject& state);

private:
  enum class Caller {
    Away,
    Hunting,
    AtRest
  };

  enum class Kit {
    None,
    Legionary,
    Light
  };
  struct Grave {
    QVector3D place;
    Kit kit = Kit::None;
  };
  struct Company {
    int men = 0;
    Grave grave;
  };

  void remember_the_fallen();
  void bury(const Grave& grave);
  [[nodiscard]] auto raise_fallen(const Grave& grave) const -> bool;
  [[nodiscard]] auto advance_caller(float dt, const LedCommander& commander) -> Update;
  [[nodiscard]] auto advance_roll(float dt, const LedCommander& commander) -> Update;
  [[nodiscard]] auto arrive(const LedCommander& commander) -> bool;
  void hunt(const LedCommander& commander) const;
  void vanish(const QVector3D& place);
  [[nodiscard]] auto spawn(const QString& type,
                           const QVector3D& place) const -> Engine::Core::EntityID;
  [[nodiscard]] auto
  place_of(Engine::Core::EntityID id) const -> std::optional<QVector3D>;
  [[nodiscard]] auto health_share() const -> float;

  Engine::Core::World* m_world = nullptr;
  HauntingDefinition m_definition;
  int m_owner_id = 1;

  Caller m_caller = Caller::Away;
  Engine::Core::EntityID m_caller_id = 0;
  // How often he has been driven off, and the health he will come back with.
  std::size_t m_visits = 0;
  int m_health = 0;
  float m_visit_in = 0.0F;

  std::unordered_map<Engine::Core::EntityID, Company> m_companies;
  std::vector<Grave> m_fallen;
  std::optional<Grave> m_called;
  // Negative before the dragon rises, positive while calling, zero once
  // completed or interrupted. At most one recall in the whole battle.
  float m_recall_clock = -1.0F;
  // Until the next name while none is called, and until he answers while one is.
  float m_roll_clock = 0.0F;
};

} // namespace Game::Mission
