#pragma once

#include <QVector3D>

#include <optional>

#include "game/core/system.h"

namespace Game::Commander {

// The dead make no difference between a fighter and the public. Whoever of them is up
// on the stands of an arena strikes at the people there as well, and once nobody is
// left to fight they all go up.
class RampageSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;
};

// True as long as one of them is after the people.
[[nodiscard]] auto the_dead_run_amok(const Engine::Core::World& world) -> bool;

// Where one of them is among the people, or on his way to them.
struct RampageScene {
  QVector3D place;
  // From the sand up over the benches, level.
  QVector3D up_the_stands;
};

// The one nearest to `seen_from`, so that a lens stays with him. Whoever is up there
// already comes before all who are still on their way.
[[nodiscard]] auto
scene_of_the_rampage(const Engine::Core::World& world,
                     const QVector3D& seen_from) -> std::optional<RampageScene>;

} // namespace Game::Commander
