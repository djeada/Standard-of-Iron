#pragma once

#include <QString>

#include <cstdint>
#include <optional>

namespace Engine::Core {
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace App::Core {

// The one enemy on this ground worth naming: a rival commander, a foe who came
// for him, a war elephant, a priest of the grave.
struct ChampionFoe {
  Engine::Core::EntityID id{0};
  QString name;
  QString epithet;
  QString nation;
  int health{0};
  int max_health{0};
  // How much of his balance is left before he staggers. Negative without one.
  float poise{-1.0F};
  float distance{0.0F};
  bool staggered{false};
  bool guard_broken{false};
};

[[nodiscard]] auto is_champion(const Engine::Core::World& world,
                               Engine::Core::EntityID id) -> bool;

// The champion `commander_id` is up against: the one he has locked, else the one
// he struck last, else the nearest in view. A champion who has just fallen is
// still reported, at no health, for as long as he lies there.
[[nodiscard]] auto
find_champion_foe(const Engine::Core::World& world,
                  Engine::Core::EntityID commander_id) -> std::optional<ChampionFoe>;

} // namespace App::Core
