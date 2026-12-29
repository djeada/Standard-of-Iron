#pragma once

#include <QVector3D>

#include <optional>

#include "game/core/commander_climb.h"
#include "game/core/commander_ride.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

namespace Game::Commander::Riding {

using Ride = Engine::Core::CommanderRideComponent;
using Engine::Core::Mount;
using Engine::Core::MountBuild;

// The nearest animal he can get on from where he stands: a horse nobody rides or an
// elephant of his own. A boat counts as one of them.
[[nodiscard]] auto
animal_in_reach(Engine::Core::World& world,
                const Engine::Core::Entity& commander) -> std::optional<Mount>;

// Where he can stand right beside it, on the flank he is nearer to if there is room.
[[nodiscard]] auto place_beside(Engine::Core::World& world,
                                const Engine::Core::Entity& commander,
                                const Mount& mount) -> std::optional<QVector3D>;

// Where he walks next on his way to a place beside it: round its nose or its croup if
// he comes from the other flank.
[[nodiscard]] auto way_round(const Mount& mount,
                             const QVector3D& from,
                             const QVector3D& place) -> QVector3D;

// Where the swing into the saddle or out of it has the feet of a man of this size.
[[nodiscard]] auto
in_the_swing(const Ride& ride, const Mount& mount, float man) -> QVector3D;

// Up its flank by hand, over the rail and down onto the floor behind it.
[[nodiscard]] auto up_the_flank(const Mount& mount, const QVector3D& feet)
    -> Engine::Core::CommanderClimbComponent;

// Whether one long step takes a man with his feet there to the helm of a boat.
[[nodiscard]] auto can_board(const Mount& boat, const QVector3D& feet) -> bool;

// Where he can step ashore from the helm of a boat, for preference the way he looks.
[[nodiscard]] auto landing_of(Engine::Core::World& world,
                              const Engine::Core::Entity& commander,
                              const Mount& boat) -> std::optional<QVector3D>;

// How an animal goes at a moment. Backing out of a place it is slower than nothing.
struct Gait {
  float yaw{0.0F};
  float speed{0.0F};
};

// Where the rider wants to go and how fast. Nowhere is a halt.
struct Reins {
  QVector3D way;
  float pace{0.0F};
  // How much harder than it likes to he has it push off.
  float spurs{1.0F};
  float dt{0.0F};
};

// What it makes of that: it turns as tightly as its pace lets it and slows down for a
// sharp bend.
[[nodiscard]] auto obey(const MountBuild& build, Gait gait, const Reins& reins) -> Gait;

// Whether that way lies behind it.
[[nodiscard]] auto is_behind(const Gait& gait, const QVector3D& way) -> bool;

// The animal goes where it has carried its rider, on its feet at this height. Returns
// how it stands there.
auto carry(Engine::Core::World& world,
           const Mount& mount,
           const QVector3D& rider,
           const Gait& gait,
           float feet) -> Mount;

// An elephant with a rider heeds nobody else.
void keep_in_hand(Engine::Core::World& world, const Mount& mount);

// Leaves it to itself. A horse runs on at the pace it had and slows down on its own.
void let_go(Engine::Core::World& world, Engine::Core::EntityID rider, float pace);

// Puts him on the ground beside whatever he is on.
void set_down(Engine::Core::World& world, Engine::Core::Entity& commander);

} // namespace Game::Commander::Riding
