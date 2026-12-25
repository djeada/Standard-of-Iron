#include "wall_garrison.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

#include "../core/ambient_session.h"
#include "../core/component_combat.h"
#include "../core/component_core.h"
#include "../core/component_gameplay.h"
#include "../core/world.h"
#include "../units/spawn_type.h"
#include "../util/planar_math.h"
#include "combat_system/combat_types.h"
#include "movement/command_service.h"
#include "navigation/navigation_service.h"
#include "navigation/wall_walk_network.h"
#include "navigation/wall_walk_orders.h"
#include "owner_registry.h"

namespace Game::Systems {

namespace {

using Engine::Core::EntityID;
using Engine::Core::World;
using Index = WallWalkNetwork::Index;

constexpr float k_nowhere_near = std::numeric_limits<float>::max();

struct Archers {
  EntityID id{0};
  int owner_id{0};
  PlanarPoint at;
  float range{0.0F};
  bool on_a_wall{false};
};

auto idle_archers(const World& world) -> std::vector<Archers> {
  std::vector<Archers> idle;
  for (auto [id, controlled, unit, transform, movement, attack] :
       world.view<const Engine::Core::AIControlledComponent,
                  const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent,
                  const Engine::Core::MovementComponent,
                  const Engine::Core::AttackComponent>()) {
    auto const* target = world.try_get<Engine::Core::AttackTargetComponent>(id);
    bool const busy =
        movement.is_under_way() || (target != nullptr && target->target_id != 0);
    if (unit.health > 0 && unit.spawn_type == Game::Units::SpawnType::Archer && !busy &&
        !world.has<Engine::Core::PendingRemovalComponent>(id)) {
      idle.push_back({.id = id,
                      .owner_id = unit.owner_id,
                      .at = {.x = transform.position.x, .z = transform.position.z},
                      .range = attack.range,
                      .on_a_wall = world.has<Engine::Core::WallWalkerComponent>(id)});
    }
  }
  return idle;
}

// The troops at war with one owner, and how near to his walls they come from outside.
class Assault {
public:
  Assault(const World& world, int owner_id, const WallWalkNetwork& walks)
      : m_nearest(walks.places().size(), k_nowhere_near) {
    auto const* owners = Game::Session::services_for(world).owners;
    for (auto [id, unit, transform, movement] :
         world.view<const Engine::Core::UnitComponent,
                    const Engine::Core::TransformComponent,
                    const Engine::Core::MovementComponent>()) {
      bool const friendly =
          unit.owner_id == owner_id ||
          (owners != nullptr && owners->are_allies(unit.owner_id, owner_id));
      if (unit.health <= 0 || friendly ||
          !Game::Units::is_troop_spawn(unit.spawn_type)) {
        continue;
      }
      PlanarPoint const at{.x = transform.position.x, .z = transform.position.z};
      m_troops.push_back(at);
      comes_near(walks, owner_id, at);
    }
  }

  [[nodiscard]] auto nearest_to(Index place) const -> float { return m_nearest[place]; }
  [[nodiscard]] auto threatens_a_wall() const -> bool {
    return std::ranges::any_of(m_nearest,
                               [](float off) { return off < k_nowhere_near; });
  }
  [[nodiscard]] auto is_within(PlanarPoint of, float reach) const -> bool {
    return std::ranges::any_of(m_troops, [&](PlanarPoint troop) {
      return planar_length(troop - of) <= reach;
    });
  }

private:
  void comes_near(const WallWalkNetwork& walks, int owner_id, PlanarPoint at) {
    constexpr float k_reach = 30.0F;
    constexpr float k_outside = 0.6F;
    walks.for_each_near(at, k_reach, [&](Index index, float off) {
      auto const& place = walks[index];
      bool const outside =
          planar_dot(at - place.middle, place.piece.inward.way()) < -k_outside;
      if (place.owner_id == owner_id && outside) {
        m_nearest[index] = std::min(m_nearest[index], off);
      }
    });
  }

  std::vector<PlanarPoint> m_troops;
  std::vector<float> m_nearest;
};

// The posts of one owner that are still free.
class Posts {
public:
  Posts(const World& world, const WallWalkNetwork& walks, const Assault& assault)
      : m_walks(walks)
      , m_assault(assault)
      , m_held(WallWalk::companies_on_walls(world, {})) {}

  // For archers on the ground, the nearest threatened stretch they can get up to.
  [[nodiscard]] auto
  for_those_below(const Archers& archers) const -> std::optional<Index> {
    constexpr float k_not_too_far = 40.0F;
    return best(archers, k_not_too_far, k_not_too_far, [&](Index place, float off) {
      bool const wanted = m_assault.nearest_to(place) < k_nowhere_near &&
                          m_walks.has_access(m_walks[place]);
      return wanted ? off : k_nowhere_near;
    });
  }

  // For archers on a wall, where on the same straight stretch enemies come nearer.
  [[nodiscard]] auto
  for_those_above(const Archers& archers) const -> std::optional<Index> {
    constexpr float k_not_too_far = 20.0F;
    constexpr float k_worth_the_way = 4.0F;
    constexpr float k_in_line = 0.5F;
    auto const here = m_walks.near(archers.at, WallWalk::k_piece_half_length);
    if (!here || m_assault.is_within(
                     archers.at,
                     archers.range * Combat::Constants::k_range_multiplier_wall_walk)) {
      return std::nullopt;
    }
    auto const& stretch = m_walks[*here];
    return best(archers,
                k_not_too_far,
                m_assault.nearest_to(*here) - k_worth_the_way,
                [&](Index index, float) {
                  auto const& place = m_walks[index];
                  bool const same_stretch =
                      place.walk == stretch.walk &&
                      place.piece.inward == stretch.piece.inward &&
                      std::abs(planar_dot(place.middle - stretch.middle,
                                          stretch.piece.inward.way())) < k_in_line;
                  return same_stretch ? m_assault.nearest_to(index) : k_nowhere_near;
                });
  }

  void take(PlanarPoint post) { m_held.push_back(post); }

private:
  // The free post round about with the least of a measure, if it is less than `limit`.
  template <typename Measure>
  [[nodiscard]] auto best(const Archers& archers,
                          float reach,
                          float limit,
                          Measure&& measure) const -> std::optional<Index> {
    std::optional<Index> least;
    m_walks.for_each_near(archers.at, reach, [&](Index index, float off) {
      float const measured = m_walks[index].owner_id == archers.owner_id
                                 ? measure(index, off)
                                 : k_nowhere_near;
      if (measured < limit && is_free(m_walks[index].lane(), archers)) {
        limit = measured;
        least = index;
      }
    });
    return least;
  }

  [[nodiscard]] auto is_free(PlanarPoint post, const Archers& archers) const -> bool {
    constexpr float k_apart = 5.0F;
    constexpr float k_their_own = 0.5F;
    return std::ranges::none_of(m_held, [&](PlanarPoint other) {
      return planar_length(other - post) < k_apart &&
             planar_length(other - archers.at) > k_their_own;
    });
  }

  const WallWalkNetwork& m_walks;
  const Assault& m_assault;
  std::vector<PlanarPoint> m_held;
};

} // namespace

void man_threatened_walls(World& world) {
  auto const& walks = Game::Session::services_for(world).navigation->wall_walks();
  auto idle = idle_archers(world);
  std::ranges::stable_sort(idle, {}, &Archers::owner_id);
  while (!idle.empty()) {
    int const owner_id = idle.back().owner_id;
    auto const first = std::ranges::lower_bound(idle, owner_id, {}, &Archers::owner_id);
    std::vector<Archers> const garrison(first, idle.end());
    idle.erase(first, idle.end());

    Assault const assault(world, owner_id, walks);
    if (!assault.threatens_a_wall()) {
      continue;
    }
    Posts posts(world, walks, assault);
    for (auto const& archers : garrison) {
      auto const place = archers.on_a_wall ? posts.for_those_above(archers)
                                           : posts.for_those_below(archers);
      if (place) {
        auto const lane = walks[*place].lane();
        posts.take(lane);
        CommandService::move_unit(world, archers.id, QVector3D(lane.x, 0.0F, lane.z));
      }
    }
  }
}

} // namespace Game::Systems
