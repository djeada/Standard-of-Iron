#pragma once

#include <QVector3D>

#include <optional>
#include <vector>

#include "army_formation_types.h"
#include "march_geometry.h"

namespace Engine::Core {
class World;
}

namespace Game::Formation {
struct ArmyFormationMember;
struct ArmyFormationPlan;
} // namespace Game::Formation

namespace Game::Formation::March {

// Gives every place of the plan to the troop of its kind that has the least way
// to go, and returns where the shape lies over the troops as they stand now.
// `facing_now` is the way they already face, when they come from a formation.
[[nodiscard]] auto assemble(ArmyFormationPlan& plan,
                            const std::vector<ArmyFormationMember>& troops,
                            std::optional<float> facing_now,
                            bool keep_order) -> Frame;

// Near enough for the ground at the goal to matter. Until then an army marches in
// the shape it was drawn in.
[[nodiscard]] auto is_arriving(const ArmyFormation& formation) -> bool;

// Sends the formation from `start` to the place and facing it is planned at,
// by way of `via`.
void set_out(Engine::Core::World& world,
             ArmyFormation& formation,
             const Frame& start,
             std::vector<QVector3D> via = {});

void advance(Engine::Core::World& world, ArmyFormation& formation, float delta_time);

struct Step {
  EntityID troop{0};
  QVector3D target;
  float facing{0.0F};
  float pace{0.0F};
  float distance{0.0F};
};

// Where every troop that is free to follow should be walking this moment.
[[nodiscard]] auto steps(Engine::Core::World& world,
                         const ArmyFormation& formation) -> std::vector<Step>;

} // namespace Game::Formation::March
