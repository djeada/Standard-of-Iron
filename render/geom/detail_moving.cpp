#include "render/geom/detail_moving.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <meshoptimizer.h>
#include <numeric>
#include <set>
#include <span>
#include <unordered_map>
#include <utility>

#include "render/geom/detail_surface.h"

namespace Render::GL {

using namespace InSpace;

namespace {

using Triangles = std::vector<std::uint32_t>;

// How the skin faces decides on the light. Where that is wrong, it may be wrong on this
// many errors from end to end if it faces square to the right way, and on more if less.
constexpr float k_other_light = 8.0F;
// A pattern may be off by this many errors.
constexpr float k_pattern_off = 10.0F;
// How much less the poses weigh than the resting shape. Corners at joints that are
// missed because of that are pinned.
constexpr float k_same_move = 0.35F;
// Two sides that face less than this apart, as a cosine, are taken for one.
constexpr float k_one_side = 0.97F;
// More poses than this tell nothing new.
constexpr std::size_t k_most_poses = 8;
// The library that leaves out triangles goes by the average around a corner. No corner
// may be missed by more than this many errors.
constexpr float k_farthest_off = 1.4F;
// So many times it is told which corners to leave alone. Then the piece stays whole.
constexpr int k_most_tries = 10;

// The places a set of triangles uses, numbered from zero.
class Places {
public:
  Places(const ModelCorners& corners, const Triangles& triangles) {
    m_indices.reserve(triangles.size());
    for (const std::uint32_t corner : triangles) {
      const std::uint32_t place = corners.place(corner);
      const auto [found, is_new] =
          m_number.try_emplace(place, static_cast<std::uint32_t>(m_places.size()));
      if (is_new) {
        m_places.push_back(place);
        m_corners.emplace_back();
      }
      auto& here = m_corners[found->second];
      if (std::find(here.begin(), here.end(), corner) == here.end()) {
        here.push_back(corner);
      }
      m_indices.push_back(found->second);
    }
  }

  [[nodiscard]] auto count() const -> std::size_t { return m_places.size(); }
  [[nodiscard]] auto indices() const -> const Triangles& { return m_indices; }
  [[nodiscard]] auto operator[](std::size_t number) const -> std::uint32_t {
    return m_places[number];
  }
  // One for each side that meets there.
  [[nodiscard]] auto corners_at(std::size_t number) const -> const Triangles& {
    return m_corners[number];
  }

private:
  std::unordered_map<std::uint32_t, std::uint32_t> m_number;
  Triangles m_places;
  std::vector<Triangles> m_corners;
  Triangles m_indices;
};

auto across(const ModelCorners& corners,
            std::uint32_t a,
            std::uint32_t b,
            std::uint32_t c) -> Triple {
  return cross(minus(corners.at(b), corners.at(a)),
               minus(corners.at(c), corners.at(a)));
}

// For every part and either axis of the pattern: how many metres it goes on for where
// its value changes by one.
auto pattern_lengths(const ModelCorners& corners, const Triangles& triangles)
    -> std::unordered_map<std::uint32_t, std::array<float, 2>> {
  struct Sum {
    double area{0.0};
    std::array<double, 2> steepness{};
  };
  std::unordered_map<std::uint32_t, Sum> sums;
  for (std::size_t i = 0; i + 2U < triangles.size(); i += 3U) {
    const std::array<std::uint32_t, 3> at{
        triangles[i], triangles[i + 1U], triangles[i + 2U]};
    const Triple normal = across(corners, at[0], at[1], at[2]);
    const float twice = length(normal);
    if (!(twice > 0.0F)) {
      continue;
    }
    Sum& sum = sums[corners.part(at[0])];
    sum.area += twice;
    for (std::size_t axis = 0; axis < 2U; ++axis) {
      Triple slope{};
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        const Triple edge = minus(corners.at(at[(corner + 2U) % 3U]),
                                  corners.at(at[(corner + 1U) % 3U]));
        slope =
            plus(slope, times(cross(normal, edge), corners.pattern(at[corner], axis)));
      }
      sum.steepness[axis] += length(slope) / twice;
    }
  }
  std::unordered_map<std::uint32_t, std::array<float, 2>> lengths;
  for (const auto& [part, sum] : sums) {
    for (std::size_t axis = 0; axis < 2U; ++axis) {
      const double steepness = sum.steepness[axis] / sum.area;
      lengths[part][axis] =
          steepness > 1.0e-3 ? static_cast<float>(1.0 / steepness) : 0.0F;
    }
  }
  return lengths;
}

// Where every place is, at rest and in each pose.
class Looks {
public:
  Looks(const ModelCorners& corners, const Places& places)
      : m_parts(places.count())
      , m_at(1U) {
    std::unordered_map<std::uint32_t, std::uint32_t> first_of;
    bool bends = false;
    for (std::size_t i = 0; i < places.count(); ++i) {
      m_parts[i] = corners.part(places[i]);
      m_at[0].push_back(corners.at(places[i]));
      const std::uint32_t first =
          first_of.try_emplace(m_parts[i], places[i]).first->second;
      bends = bends || !corners.hang_alike(first, places[i]);
    }
    // What hangs on one bone looks the same in every pose.
    const std::size_t poses =
        bends ? std::min(corners.pose_count(), k_most_poses) : std::size_t{0};
    for (std::size_t pose = 0; pose < poses; ++pose) {
      std::vector<Triple>& at = m_at.emplace_back();
      for (std::size_t i = 0; i < places.count(); ++i) {
        at.push_back(corners.posed(places[i], pose));
      }
    }
  }

  [[nodiscard]] auto part(std::size_t place) const -> std::uint32_t {
    return m_parts[place];
  }
  [[nodiscard]] auto resting() const -> const std::vector<Triple>& { return m_at[0]; }
  [[nodiscard]] auto poses() const -> std::span<const std::vector<Triple>> {
    return std::span(m_at).subspan(1U);
  }

  // The places the surface that is left does not pass by any more, in one pose at
  // least.
  [[nodiscard]] auto missed(const Triangles& left, float reach) const -> Triangles {
    std::vector<bool> gone(m_parts.size(), true);
    for (const std::uint32_t place : left) {
      gone[place] = false;
    }
    std::vector<bool> is_missed(m_parts.size(), false);
    for (const std::vector<Triple>& at : m_at) {
      std::vector<DetailSurface::Piece> pieces(left.size() / 3U);
      for (std::size_t i = 0; i < pieces.size(); ++i) {
        const std::uint32_t* const corner = &left[i * 3U];
        pieces[i] = {.at = {at[corner[0]], at[corner[1]], at[corner[2]]},
                     .part = m_parts[corner[0]]};
      }
      const DetailSurface surface(std::move(pieces), reach);
      for (std::size_t i = 0; i < m_parts.size(); ++i) {
        if (gone[i] && !is_missed[i] && !surface.passes_by(at[i], m_parts[i])) {
          is_missed[i] = true;
        }
      }
    }
    Triangles missed;
    for (std::uint32_t i = 0; i < is_missed.size(); ++i) {
      if (is_missed[i]) {
        missed.push_back(i);
      }
    }
    return missed;
  }

private:
  std::vector<std::uint32_t> m_parts;
  std::vector<std::vector<Triple>> m_at;
};

// How much of the surface there is to each corner that is left of a part.
auto room_around_corners(const Looks& looks, const Triangles& left)
    -> std::unordered_map<std::uint32_t, float> {
  struct Sum {
    float area{0.0F};
    std::set<std::uint32_t> places;
  };
  std::unordered_map<std::uint32_t, Sum> sums;
  const std::vector<Triple>& at = looks.resting();
  for (std::size_t i = 0; i + 2U < left.size(); i += 3U) {
    Sum& sum = sums[looks.part(left[i])];
    const Triple normal = cross(minus(at[left[i + 1U]], at[left[i]]),
                                minus(at[left[i + 2U]], at[left[i]]));
    sum.area += 0.5F * length(normal);
    sum.places.insert({left[i], left[i + 1U], left[i + 2U]});
  }
  std::unordered_map<std::uint32_t, float> rooms;
  for (const auto& [part, sum] : sums) {
    rooms[part] = sum.area / static_cast<float>(sum.places.size());
  }
  return rooms;
}

// What must not be missed of a piece besides its resting shape, as numbers per place:
// where it is in the poses, how it faces and which spot of the pattern it shows, all in
// metres that weigh as much as those of the resting shape.
struct Kept {
  std::size_t values{0};
  std::vector<float> rows;
};

auto what_to_keep(const ModelCorners& corners,
                  const Triangles& triangles,
                  const Places& places,
                  const Looks& looks,
                  const Triangles& left,
                  float error) -> Kept {
  auto lengths = pattern_lengths(corners, triangles);
  auto rooms = room_around_corners(looks, left);
  const auto poses = looks.poses();
  Kept kept{.values = (poses.size() * 3U) + 5U, .rows = {}};
  kept.rows.reserve(places.count() * kept.values);
  for (std::size_t i = 0; i < places.count(); ++i) {
    // The library weighs a number by the area it is wrong on, but a place by distance.
    const float weight =
        1.0F / std::sqrt(std::max(rooms[looks.part(i)], 0.01F * error * error));
    for (const std::vector<Triple>& at : poses) {
      for (const float value : at[i]) {
        kept.rows.push_back(value * weight * k_same_move);
      }
    }
    Triple facing{};
    std::array<float, 2> spot{};
    const auto& here = places.corners_at(i);
    for (const std::uint32_t corner : here) {
      facing = plus(facing, corners.facing(corner));
      for (std::size_t axis = 0; axis < 2U; ++axis) {
        spot[axis] += corners.pattern(corner, axis) / static_cast<float>(here.size());
      }
    }
    facing = times(unit(facing), 1.0F / k_other_light);
    kept.rows.insert(kept.rows.end(), facing.begin(), facing.end());
    const std::array<float, 2>& length = lengths[looks.part(i)];
    kept.rows.push_back(spot[0] * length[0] * weight / k_pattern_off);
    kept.rows.push_back(spot[1] * length[1] * weight / k_pattern_off);
  }
  return kept;
}

// Which smooth side of the surface every corner is on.
class Sides {
public:
  explicit Sides(const Triangles& triangles) {
    for (std::size_t i = 0; i + 2U < triangles.size(); i += 3U) {
      const std::uint32_t a = of(triangles[i]);
      const std::uint32_t b = of(triangles[i + 1U]);
      m_up[std::max(a, b)] = std::min(a, b);
      const std::uint32_t both = of(triangles[i]);
      const std::uint32_t c = of(triangles[i + 2U]);
      m_up[std::max(both, c)] = std::min(both, c);
    }
  }

  [[nodiscard]] auto of(std::uint32_t corner) -> std::uint32_t {
    std::uint32_t at = m_up.try_emplace(corner, corner).first->second;
    while (m_up[at] != at) {
      at = m_up[at];
    }
    m_up[corner] = at;
    return at;
  }

private:
  std::unordered_map<std::uint32_t, std::uint32_t> m_up;
};

// Gives every triangle over places its corners back: all three on the side of the
// surface that faces the way the triangle does.
class CornerFinder {
public:
  CornerFinder(ModelCorners& corners, const Places& places, const Triangles& triangles)
      : m_corners(corners)
      , m_places(places)
      , m_sides(triangles) {}

  auto corners_of(const std::array<std::uint32_t, 3>& numbers)
      -> std::array<std::uint32_t, 3> {
    std::array<std::uint32_t, 3> found{};
    bool single = true;
    for (std::size_t i = 0; i < 3U; ++i) {
      const auto& here = m_places.corners_at(numbers[i]);
      found[i] = here.front();
      single = single && here.size() == 1U;
    }
    if (single && m_sides.of(found[0]) == m_sides.of(found[1]) &&
        m_sides.of(found[1]) == m_sides.of(found[2])) {
      return found;
    }
    const Triple facing = unit(across(
        m_corners, m_places[numbers[0]], m_places[numbers[1]], m_places[numbers[2]]));
    const std::uint32_t lead = facing_best(numbers, facing);
    const std::uint32_t side = m_sides.of(lead);
    const Triple lead_facing = m_corners.facing(lead);
    for (std::size_t i = 0; i < 3U; ++i) {
      float best = k_one_side;
      std::uint32_t chosen = ModelCorners::k_none;
      for (const std::uint32_t corner : m_places.corners_at(numbers[i])) {
        // One on the same side fits however it faces: the side may be round.
        const float fit = m_sides.of(corner) == side
                              ? 2.0F + dot(m_corners.facing(corner), facing)
                              : dot(m_corners.facing(corner), lead_facing);
        if (fit > best) {
          best = fit;
          chosen = corner;
        }
      }
      found[i] = chosen != ModelCorners::k_none ? chosen : made(lead, numbers[i]);
    }
    return found;
  }

private:
  [[nodiscard]] auto facing_best(const std::array<std::uint32_t, 3>& numbers,
                                 const Triple& facing) const -> std::uint32_t {
    std::uint32_t lead = ModelCorners::k_none;
    float best = std::numeric_limits<float>::lowest();
    for (const std::uint32_t number : numbers) {
      for (const std::uint32_t corner : m_places.corners_at(number)) {
        // Some skins are wound the wrong way round all over.
        const float fit = std::abs(dot(m_corners.facing(corner), facing));
        if (fit > best) {
          best = fit;
          lead = corner;
        }
      }
    }
    return lead;
  }

  // A corner of the side `lead` is on, at a place where that side has none.
  auto made(std::uint32_t lead, std::uint32_t number) -> std::uint32_t {
    const auto [found, is_new] = m_made.try_emplace({lead, number}, 0U);
    if (is_new) {
      found->second = m_corners.add_like_at(lead, m_places[number]);
    }
    return found->second;
  }

  ModelCorners& m_corners;
  const Places& m_places;
  Sides m_sides;
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> m_made;
};

// Leaves out triangles until any more would move something by more than `error`, but
// none of the `pinned` places.
auto fewer_triangles(const Places& places,
                     const std::vector<Triple>& positions,
                     const Kept& kept,
                     const std::vector<unsigned char>& pinned,
                     float error) -> Triangles {
  const std::vector<float> weights(kept.values, 1.0F);
  Triangles left(places.indices().size());
  left.resize(meshopt_simplifyWithAttributes(left.data(),
                                             places.indices().data(),
                                             places.indices().size(),
                                             positions.front().data(),
                                             positions.size(),
                                             sizeof(Triple),
                                             kept.rows.data(),
                                             kept.values * sizeof(float),
                                             weights.data(),
                                             weights.size(),
                                             pinned.data(),
                                             0U,
                                             error,
                                             meshopt_SimplifyErrorAbsolute,
                                             nullptr));
  return left;
}

auto simplify_piece(ModelCorners& corners,
                    const Triangles& triangles,
                    float error) -> Triangles {
  const Places places(corners, triangles);
  const Looks looks(corners, places);
  std::vector<unsigned char> pinned(places.count(), 0U);
  // At first only the resting shape counts, to learn how large the triangles may get.
  Triangles left = fewer_triangles(places, looks.resting(), {}, pinned, error);
  bool is_good = left.size() == triangles.size();
  for (int tries = 0; !is_good && tries < k_most_tries; ++tries) {
    const Kept kept = what_to_keep(corners, triangles, places, looks, left, error);
    left = fewer_triangles(places, looks.resting(), kept, pinned, error);
    const Triangles missed = looks.missed(left, k_farthest_off * error);
    for (const std::uint32_t place : missed) {
      pinned[place] = 1U;
    }
    is_good = missed.empty();
  }
  if (!is_good || left.size() == triangles.size()) {
    return triangles;
  }
  CornerFinder finder(corners, places, triangles);
  for (std::size_t i = 0; i + 2U < left.size(); i += 3U) {
    const auto found = finder.corners_of({left[i], left[i + 1U], left[i + 2U]});
    std::copy(
        found.begin(), found.end(), left.begin() + static_cast<std::ptrdiff_t>(i));
  }
  return left;
}

// The parts that touch each other, together. What one of them gives up at a seam the
// other has to give up as well.
auto pieces_of(const ModelCorners& corners,
               const Triangles& triangles) -> std::vector<Triangles> {
  std::unordered_map<std::uint32_t, std::uint32_t> up;
  const auto root = [&up](std::uint32_t part) {
    std::uint32_t at = up.try_emplace(part, part).first->second;
    while (up[at] != at) {
      at = up[at];
    }
    return up[part] = at;
  };
  std::map<Triple, std::uint32_t> part_at;
  for (const std::uint32_t corner : triangles) {
    const std::uint32_t part = root(corners.part(corner));
    const std::uint32_t other =
        root(part_at.try_emplace(corners.at(corner), part).first->second);
    up[std::max(part, other)] = std::min(part, other);
  }
  std::map<std::uint32_t, Triangles> pieces;
  for (std::size_t i = 0; i + 2U < triangles.size(); i += 3U) {
    Triangles& piece = pieces[root(corners.part(triangles[i]))];
    piece.insert(piece.end(), {triangles[i], triangles[i + 1U], triangles[i + 2U]});
  }
  std::vector<Triangles> all;
  all.reserve(pieces.size());
  for (auto& [part, piece] : pieces) {
    all.push_back(std::move(piece));
  }
  return all;
}

} // namespace

auto simplify_moving(ModelCorners& corners,
                     const Triangles& triangles,
                     float error) -> Triangles {
  Triangles left;
  for (const Triangles& piece : pieces_of(corners, triangles)) {
    const Triangles now = simplify_piece(corners, piece, error);
    left.insert(left.end(), now.begin(), now.end());
  }
  return left;
}

} // namespace Render::GL
