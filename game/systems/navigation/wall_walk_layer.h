#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "core/wall_walk_way.h"
#include "wall_walk_network.h"
#include "wall_walk_orders.h"

namespace Game::Systems::WallWalk {

// Lays the ways of one company over the walls. It ends up with its middle at the place
// it is sent to, all of it on the walk if that is long enough.
class WayLayer {
public:
  using Index = WallWalkNetwork::Index;

  WayLayer(const WallWalkNetwork& walks, int owner_id, std::size_t men)
      : m_walks(walks)
      , m_owner_id(owner_id)
      , m_men(men) {}

  // Drawn up about a place.
  [[nodiscard]] auto at(Index place,
                        std::optional<PlanarPoint> target = std::nullopt) const -> Way;
  // From one place on a walk to another.
  [[nodiscard]] auto along(Index from, Index to) const -> Way;
  // Up from the ground towards the requested post. Once all are on the
  // boards the file can spread to both sides of the stair.
  [[nodiscard]] auto up(const WayUp& way_up, Index to) const -> Way;
  // From a place on the walk down to the ground.
  [[nodiscard]] auto down(Index from, const WayUp& way_up) const -> Way;

private:
  [[nodiscard]] auto lane_spot(Index at) const -> WaySpot;
  // Over the walk to the next of its places, up or down a step where the boards there
  // lie higher or lower.
  void go_on_to(Way& way, Index next) const;
  // Over all of these places, but for one that already lies behind.
  void follow(Way& way, const std::vector<Index>& places) const;
  // On from one place to the next ones, as straight as it goes.
  [[nodiscard]] auto
  onward(Index came_from, Index at, float metres) const -> std::vector<Index>;
  // Over the walk to a place, and on from there until all the men have room.
  void go_to(Way& way, Index from, Index to) const;

  const WallWalkNetwork& m_walks;
  int m_owner_id;
  std::size_t m_men;
};

} // namespace Game::Systems::WallWalk
