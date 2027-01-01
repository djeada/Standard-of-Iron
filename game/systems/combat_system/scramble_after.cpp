#include "scramble_after.h"

#include <QVector3D>

#include <cmath>

#include "../../core/component_combat.h"
#include "../../core/component_commander.h"
#include "../../core/component_core.h"
#include "../../core/component_gameplay.h"
#include "../../core/height_over_ground.h"
#include "../../core/scrambler.h"
#include "../../core/world.h"
#include "../formation_combat_geometry.h"
#include "../movement/body_profile.h"
#include "../navigation/arena_gates.h"
#include "../navigation/led_ground.h"
#include "combat_utils.h"

namespace Game::Systems::Combat {

namespace {

// One man and his two hands. A company cannot climb in its ranks.
[[nodiscard]] auto can_scramble(const Engine::Core::World& world,
                                const Engine::Core::Entity& man) -> bool {
  auto const id = man.get_id();
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  return unit != nullptr && unit->health > 0 && has_soft_body(*unit) &&
         !FormationCombat::has_formation_slots(man) &&
         !world.has<Engine::Core::WallWalkerComponent>(id) &&
         !world.has<Engine::Core::RaftRiderComponent>(id) &&
         !world.has<Engine::Core::PortalArrivalComponent>(id);
}

// In an arena the stands lie around the fight, and whoever goes over them and out has
// got away from everybody who only walks. Near his man a fighter needs no telling, and
// to a man on the sand there is a way by the gates.
[[nodiscard]] auto
has_got_away(const Engine::Core::World& world,
             const Engine::Core::TransformComponent& hunter,
             const Engine::Core::TransformComponent& quarry) -> bool {
  constexpr float k_near = 4.0F;
  if (!ArenaGates::middle_of_the_sand(world)) {
    return false;
  }
  auto const feet = [](const Engine::Core::TransformComponent& of) {
    return QVector3D(of.position.x,
                     LedGround::surface_height(of.position.x, of.position.z),
                     of.position.z);
  };
  auto const from = feet(hunter);
  auto const to = feet(quarry);
  return from.distanceToPoint(to) > k_near && !ArenaGates::is_on_the_sand(world, to) &&
         !LedGround::walks_across(from, to);
}

} // namespace

auto scrambles_after(Engine::Core::World& world,
                     Engine::Core::Entity& hunter,
                     const Engine::Core::Entity& quarry,
                     float close_enough) -> bool {
  constexpr float k_another_level = 0.6F;
  auto const id = hunter.get_id();
  auto const* prey = world.try_get<Engine::Core::CommanderComponent>(quarry.get_id());
  auto const* there = world.try_get<Engine::Core::TransformComponent>(quarry.get_id());
  auto const* here = world.try_get<Engine::Core::TransformComponent>(id);
  if (prey == nullptr || there == nullptr || here == nullptr || !prey->fpv_controlled) {
    return false;
  }
  auto* how = world.try_get<Engine::Core::ScramblerComponent>(id);
  auto const& registry = world.registry();
  float const height = Engine::Core::height_over_ground(registry, id);
  float const higher =
      Engine::Core::height_over_ground(registry, quarry.get_id()) - height;
  // A man who only jumps comes down again by himself.
  bool const is_up_there = !prey->jump_active && std::abs(higher) > k_another_level;
  bool const am_up_here = how != nullptr && height > k_another_level;
  // An archer shoots up at him from where he is, as long as there is a way to see him.
  bool const goes_after_him = am_up_here ||
                              (is_up_there && fights_hand_to_hand(&hunter)) ||
                              has_got_away(world, *here, *there);
  if (!goes_after_him || !can_scramble(world, hunter)) {
    return false;
  }
  if (how == nullptr) {
    how = world.emplace<Engine::Core::ScramblerComponent>(id);
    if (auto* legs = world.try_get<Engine::Core::MovementComponent>(id)) {
      legs->stop();
    }
  }
  how->send_to(there->position.x, there->position.z, close_enough);
  return true;
}

} // namespace Game::Systems::Combat
