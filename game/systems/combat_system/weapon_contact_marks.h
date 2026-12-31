#pragma once

#include <QVector3D>

#include "../../core/component_combat.h"
#include "../../core/entity.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

// Where a weapon met somebody, for the eye. None of it changes what the blow did.
struct WeaponContact {
  // Null when nobody knows. It is shown on his chest then.
  QVector3D point{0.0F, 0.0F, 0.0F};
  // Which way the weapon was going, as a unit vector. Null when nobody knows.
  QVector3D travel{0.0F, 0.0F, 0.0F};
  Engine::Core::RpgContactOutcome outcome{Engine::Core::RpgContactOutcome::Damage};
  float intensity{1.0F};
  // A commander's own blow at a man, or one that he takes from another. It knocks
  // the paint off where it lands.
  bool personal{false};
};

void show_weapon_contact(Engine::Core::World& world,
                         Engine::Core::Entity& struck,
                         const WeaponContact& contact);

} // namespace Game::Systems::Combat
