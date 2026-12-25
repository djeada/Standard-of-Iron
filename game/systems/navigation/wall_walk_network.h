#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/entity_id.h"
#include "core/wall_walk_geometry.h"
#include "core/wall_walk_way.h"
#include "util/box_field.h"
#include "util/planar_math.h"

namespace Game::Systems {

// All the walks on all the walls. Before every finished piece of wall that has one lies
// a place to stand, and a man steps from place to place wherever no stone is between
// them. The wall network lays it anew when a wall, a gate or a ladder comes or goes.
class WallWalkNetwork {
public:
  using Index = std::uint32_t;

  struct Place {
    Engine::Core::EntityID wall{0};
    int owner_id{0};
    // The middle of the piece of wall, and how high its foot stands.
    PlanarPoint middle;
    float foot{0.0F};
    WallWalk::WallPiece piece;
    // The ladder that leans here, or is still being built.
    Engine::Core::EntityID ladder{0};
    // The places a man steps on to from here, and the walk they are all part of.
    std::vector<Index> next;
    std::uint32_t walk{0};

    [[nodiscard]] auto lane() const -> PlanarPoint {
      return WallWalk::lane_point(middle, piece.inward);
    }
    [[nodiscard]] auto deck() const -> float { return foot + WallWalk::k_deck_height; }
    [[nodiscard]] auto is_straight() const -> bool { return !piece.inward.corner(); }
  };

  struct Ladder {
    Engine::Core::EntityID id{0};
    int owner_id{0};
    PlanarPoint at;
    bool standing{false};
  };

  // Finds out where stairs lead up, which wall each ladder leans on, and how the places
  // hang together. `stones` is everything on the ground that a man cannot step through.
  void lay(std::vector<Place> places,
           std::vector<TurnedBox> stones,
           const std::vector<Ladder>& ladders);

  // Counts how often it has been laid anew with another outcome.
  [[nodiscard]] auto revision() const -> std::uint64_t { return m_revision; }

  [[nodiscard]] auto places() const -> const std::vector<Place>& { return m_places; }
  [[nodiscard]] auto operator[](Index at) const -> const Place& { return m_places[at]; }

  // The place whose walk somebody means who points here, of those that `counts` holds
  // for.
  template <typename Counts>
  [[nodiscard]] auto pointed_at(PlanarPoint at,
                                Counts&& counts) const -> std::optional<Index> {
    return nearest_to(at, k_step_reach, [&](Index index) {
      auto const& place = m_places[index];
      return WallWalk::is_wall_walk_order(place.middle, place.piece.inward, at) &&
             counts(place);
    });
  }
  // All the places no further than `reach` from here, and how far each is.
  template <typename Visit>
  void for_each_near(PlanarPoint at, float reach, Visit&& visit) const {
    constexpr float k_lane_from_the_middle = 1.5F * WallWalk::k_deck_lane;
    float const about = reach + k_lane_from_the_middle;
    m_field.for_each_within(at, about, about, [&](Index index) {
      auto const& place = m_places[index];
      float const off =
          std::min(planar_length(place.lane() - at), planar_length(place.middle - at));
      if (off <= reach) {
        visit(index, off);
      }
    });
  }
  // The place nearest to somebody, no further than `reach` from him.
  template <typename Counts>
  [[nodiscard]] auto
  near(PlanarPoint at, float reach, Counts&& counts) const -> std::optional<Index> {
    return nearest_to(at, reach, [&](Index index) { return counts(m_places[index]); });
  }
  [[nodiscard]] auto near(PlanarPoint at, float reach) const -> std::optional<Index> {
    return near(at, reach, [](const Place&) { return true; });
  }

  // The place whose boards are under these feet.
  [[nodiscard]] auto
  under(const WallWalk::WaySpot& feet) const -> std::optional<Index> {
    constexpr float k_beside_the_lane = 1.2F;
    constexpr float k_level = 0.4F;
    PlanarPoint const at{.x = feet.x, .z = feet.z};
    return near(at, k_beside_the_lane, [&](const Place& place) {
      return std::abs(place.deck() - feet.y) < k_level &&
             planar_length(place.lane() - at) <= k_beside_the_lane;
    });
  }

  // How far it is over the walks from here to every place, or less than nothing where
  // they do not lead.
  [[nodiscard]] auto distances_from(Index from) const -> std::vector<float>;
  // The places on the way from one to another, both of them included. Empty where none
  // leads.
  [[nodiscard]] auto way_between(Index from, Index to) const -> std::vector<Index>;

  [[nodiscard]] auto has_access(const Place& place) const -> bool {
    return m_walk_has_access[place.walk];
  }
  // The stair or ladder over which it is shortest between a place on the ground and one
  // on a wall, and how far that is. One that others are on, whose foot is among those
  // taken, counts as further.
  struct Access {
    Index place{0};
    float effort{0.0F};
  };
  [[nodiscard]] auto
  access_between(PlanarPoint ground,
                 Index place,
                 std::span<const PlanarPoint> taken) const -> std::optional<Access>;
  // The stair or ladder up to this walk that begins nearest to somebody, no further
  // than `reach` from him.
  [[nodiscard]] auto access_before(PlanarPoint here,
                                   float reach,
                                   std::uint32_t walk) const -> std::optional<Index>;
  // The way up that stair or ladder: from the open ground before it to the edge of the
  // walk.
  [[nodiscard]] auto way_up(Index access) const -> std::vector<WallWalk::WaySpot>;

  // The piece of wall of this owner that a ladder set down here would lean on.
  struct Host {
    Index place{0};
    // How far from the middle of the wall, towards the town.
    float across{0.0F};
  };
  [[nodiscard]] auto ladder_host(int owner_id,
                                 PlanarPoint at) const -> std::optional<Host>;
  [[nodiscard]] auto beside_a_stair(Index place) const -> bool;

private:
  // From one place to the next, and a little more.
  static constexpr float k_step_reach = 2.4F;

  template <typename Counts>
  [[nodiscard]] auto nearest_to(PlanarPoint at,
                                float reach,
                                Counts&& counts) const -> std::optional<Index> {
    std::optional<Index> best;
    float nearest = reach;
    for_each_near(at, reach, [&](Index index, float off) {
      if (off <= nearest && counts(index)) {
        nearest = off;
        best = index;
      }
    });
    return best;
  }

  // The open ground before a stair or ladder, where its way up begins.
  [[nodiscard]] auto foot_of(Index access) const -> PlanarPoint;
  void join_places(const BoxField& stones);
  void number_walks();
  [[nodiscard]] auto
  fits_a_stair(Index place, int hand, const BoxField& stones) const -> bool;
  // The hand on which a stair fits there, or 0.
  [[nodiscard]] auto stair_hand(Index place,
                                const BoxField& stones) const -> std::int8_t;
  void build_stair(Index place, const BoxField& stones);
  void build_stairs(const BoxField& stones);
  void hang_ladders(const std::vector<Ladder>& ladders);

  std::vector<Place> m_places;
  // The middles of the pieces of wall, by where they are.
  BoxField m_field;
  std::vector<bool> m_walk_has_access;
  std::uint64_t m_revision{0};
};

} // namespace Game::Systems
