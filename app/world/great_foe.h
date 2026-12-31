#pragma once

#include <QString>
#include <QVariantMap>

#include <optional>
#include <span>
#include <vector>

#include "game/core/entity.h"

namespace Engine::Core {
class World;
}

namespace App::World {

// The one enemy worth naming: a rival commander, a foe who came for the player's man,
// the dragon, a barracks under attack. The tablet at the top of the screen shows him,
// and no other bar in the game stands for anybody's life.
struct GreatFoe {
  Engine::Core::EntityID id{Engine::Core::NULL_ENTITY};
  QString name;
  QString epithet;
  QString nation;
  // What he is, as in "barracks" or "elephant": his picture is found by it.
  QString kind;
  bool building{false};
  int health{0};
  int max_health{0};
  // How much of his balance is left before he staggers. Negative without one.
  float guard{-1.0F};
  bool guard_broken{false};
  bool staggered{false};
  // The shares of his life at which he changes, and the change he is in.
  std::vector<float> joints;
  int phase{0};
  // How long until he breathes fire, while he draws breath.
  float breath_in{0.0F};
};

// A rival commander, a foe who came for the player's man, a war elephant, the dragon or
// a priest of the grave.
[[nodiscard]] auto is_champion(const Engine::Core::World& world,
                               Engine::Core::EntityID id) -> bool;

[[nodiscard]] auto describe_foe(const Engine::Core::World& world,
                                Engine::Core::EntityID id) -> std::optional<GreatFoe>;

[[nodiscard]] auto to_variant(const GreatFoe& foe) -> QVariantMap;

struct FoeViewer {
  const Engine::Core::World& world;
  int owner_id{1};
  // The commander he leads in person. Without one he looks down on his army.
  Engine::Core::EntityID led_commander{Engine::Core::NULL_ENTITY};
  std::span<const Engine::Core::EntityID> selection;
};

// Whom he is up against at this moment, in the world as it stands.
[[nodiscard]] auto great_foe_of(const FoeViewer& viewer) -> std::optional<GreatFoe>;

// Whom the player is up against. He is not forgotten the moment the fight rests, and
// once fallen he is named for a little longer, at no health: the world itself forgets
// the dead within a second.
class GreatFoeWatch {
public:
  auto look(const FoeViewer& viewer, float dt) -> const std::optional<GreatFoe>&;

private:
  std::optional<GreatFoe> m_named;
  float m_rested{0.0F};
};

} // namespace App::World
