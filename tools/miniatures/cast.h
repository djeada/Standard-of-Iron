#pragma once

#include <QJsonArray>
#include <QString>
#include <QVector3D>

#include <memory>
#include <vector>

#include "game/systems/nation_id.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace Game::Units {
class Unit;
} // namespace Game::Units

namespace Miniatures {

inline constexpr int k_owner = 1;

// What the people of a nation wear on the wall, whatever colour they fight in.
[[nodiscard]] auto dye_of(Game::Systems::NationID nation) -> QVector3D;

// The people and buildings of one picture. No system of the game runs on them: each
// stands exactly as the list says.
class Cast {
public:
  Cast();
  ~Cast();

  Cast(const Cast&) = delete;
  auto operator=(const Cast&) -> Cast& = delete;
  Cast(Cast&&) = delete;
  auto operator=(Cast&&) -> Cast& = delete;

  // False when the list names a unit or a pose the game does not have.
  auto assemble(const QJsonArray& members, Game::Systems::NationID nation) -> bool;

  [[nodiscard]] auto world() const -> Engine::Core::World* { return m_world.get(); }

private:
  std::unique_ptr<Engine::Core::World> m_world;
  std::vector<std::unique_ptr<Game::Units::Unit>> m_units;
};

} // namespace Miniatures
