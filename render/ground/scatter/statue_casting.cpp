#include "render/ground/scatter/statue_casting.h"

#include <QVector2D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <ranges>
#include <span>

#include "game/map/scatter/ground_utils.h"
#include "game/map/terrain_service.h"

namespace Render::Ground::Scatter {

namespace {

using Game::Map::WorldProp;
using Render::GL::SculptedProp;

constexpr float k_burial_reach = 16.0F;
constexpr float k_decay_reach = 13.0F;
constexpr float k_pair_reach = 9.0F;
// The next statue along must be this much further away than the other of a pair.
constexpr float k_pair_isolation = 1.5F;
constexpr float k_neighbour_reach = 14.0F;
// This many others within reach of one statue make a field.
constexpr float k_field_reach = 9.0F;
constexpr std::ptrdiff_t k_field_neighbours = 5;
constexpr float k_road_reach = 20.0F;
constexpr float k_quarter_turn = 1.57079633F;
constexpr std::size_t k_none = std::numeric_limits<std::size_t>::max();

struct Candidate {
  SculptedProp figure;
  float weight;
};

// Whom one people sets up where.
struct Roster {
  std::span<const Candidate> squares;
  std::span<const Candidate> gates;
  std::span<const Candidate> remains;
  std::span<const Candidate> graves;
  std::span<const Candidate> fields;
};

constexpr Candidate k_roman_squares[]{{SculptedProp::StatueOrator, 4.0F},
                                      {SculptedProp::StatueWolf, 3.0F},
                                      {SculptedProp::StatueMinerva, 3.0F},
                                      {SculptedProp::StatueVictory, 3.0F},
                                      {SculptedProp::StatueLion, 1.5F}};
constexpr Candidate k_roman_gates[]{{SculptedProp::StatueLion, 5.0F},
                                    {SculptedProp::StatueVictory, 2.5F},
                                    {SculptedProp::StatueWolf, 2.0F}};
constexpr Candidate k_roman_remains[]{{SculptedProp::StatueColossus, 6.0F},
                                      {SculptedProp::StatueLion, 1.5F},
                                      {SculptedProp::StatueMinerva, 1.0F},
                                      {SculptedProp::StatueOrator, 1.0F}};
constexpr Candidate k_roman_graves[]{{SculptedProp::StatueGuardian, 8.0F},
                                     {SculptedProp::StatueLion, 1.5F}};

constexpr Candidate k_punic_squares[]{{SculptedProp::StatueBaal, 4.0F},
                                      {SculptedProp::StatueTanit, 4.0F},
                                      {SculptedProp::StatueElephant, 3.0F},
                                      {SculptedProp::StatuePriest, 2.5F},
                                      {SculptedProp::StatueLion, 1.5F}};
constexpr Candidate k_punic_gates[]{{SculptedProp::StatueLion, 4.0F},
                                    {SculptedProp::StatueElephant, 3.0F},
                                    {SculptedProp::StatueTanit, 2.0F}};
constexpr Candidate k_punic_remains[]{{SculptedProp::StatueColossus, 6.0F},
                                      {SculptedProp::StatueLion, 1.5F},
                                      {SculptedProp::StatueElephant, 1.0F},
                                      {SculptedProp::StatuePriest, 1.0F}};
constexpr Candidate k_punic_graves[]{{SculptedProp::StatueTanit, 6.0F},
                                     {SculptedProp::StatuePriest, 3.0F}};

constexpr Candidate k_punic_fields[]{{SculptedProp::VotiveStela, 1.0F}};

// Land that both have held keeps the statues of both.
constexpr Candidate k_shared_squares[]{{SculptedProp::StatueLion, 2.0F},
                                       {SculptedProp::StatueMinerva, 2.0F},
                                       {SculptedProp::StatueVictory, 2.0F},
                                       {SculptedProp::StatueOrator, 1.5F},
                                       {SculptedProp::StatueBaal, 2.0F},
                                       {SculptedProp::StatueTanit, 2.0F},
                                       {SculptedProp::StatueElephant, 2.0F}};
constexpr Candidate k_shared_gates[]{{SculptedProp::StatueLion, 5.0F},
                                     {SculptedProp::StatueElephant, 2.0F},
                                     {SculptedProp::StatueVictory, 2.0F}};
constexpr Candidate k_shared_graves[]{{SculptedProp::StatueGuardian, 5.0F},
                                      {SculptedProp::StatueTanit, 3.0F}};

auto roster_of(Game::Map::Heritage heritage) -> Roster {
  switch (heritage) {
  case Game::Map::Heritage::Roman:
    return {k_roman_squares,
            k_roman_gates,
            k_roman_remains,
            k_roman_graves,
            k_roman_squares};
  case Game::Map::Heritage::Punic:
    return {k_punic_squares,
            k_punic_gates,
            k_punic_remains,
            k_punic_graves,
            k_punic_fields};
  case Game::Map::Heritage::Shared:
    break;
  }
  return {k_shared_squares,
          k_shared_gates,
          k_roman_remains,
          k_shared_graves,
          k_shared_squares};
}

struct Site {
  const WorldProp* prop;
  QVector2D at;
  std::size_t twin{k_none};
};

auto place_of(const WorldProp& prop,
              const Game::Map::TerrainService& terrain) -> QVector2D {
  auto const [x, z] = terrain.world_prop_world_xz(prop);
  return {x, z};
}

auto stands_near(const QVector2D& at,
                 std::span<const QVector2D> places,
                 float reach) -> bool {
  return std::any_of(places.begin(), places.end(), [&](const QVector2D& place) {
    return (place - at).lengthSquared() < reach * reach;
  });
}

// Many statues around one of them make a field, and those at its edge belong to
// it.
auto stands_in_a_field(const Site& site, std::span<const Site> sites) -> bool {
  auto const around = [&](const Site& centre) {
    return sites | std::views::filter([&centre](const Site& other) {
             return (other.at - centre.at).lengthSquared() <
                    k_field_reach * k_field_reach;
           });
  };
  return std::ranges::any_of(around(site), [&](const Site& one) {
    return std::ranges::distance(around(one)) > k_field_neighbours;
  });
}

// Two statues each nearest to the other, cut to one size and with nobody else
// close by, were put up together.
void find_twins(std::vector<Site>& sites) {
  struct Nearest {
    std::size_t index{k_none};
    float distance{std::numeric_limits<float>::max()};
    float next{std::numeric_limits<float>::max()};
  };
  std::vector<Nearest> nearest(sites.size());
  for (std::size_t i = 0; i < sites.size(); ++i) {
    for (std::size_t j = 0; j < sites.size(); ++j) {
      if (i == j) {
        continue;
      }
      float const distance = (sites[i].at - sites[j].at).length();
      Nearest& best = nearest[i];
      if (distance < best.distance) {
        best = {.index = j, .distance = distance, .next = best.distance};
      } else {
        best.next = std::min(best.next, distance);
      }
    }
  }
  for (std::size_t i = 0; i < sites.size(); ++i) {
    std::size_t const j = nearest[i].index;
    if (j == k_none || nearest[j].index != i || nearest[i].distance > k_pair_reach) {
      continue;
    }
    bool const alone = std::min(nearest[i].next, nearest[j].next) >
                       nearest[i].distance * k_pair_isolation;
    bool const alike =
        std::abs(sites[i].prop->scale - sites[j].prop->scale) < 0.03F &&
        std::abs(sites[i].prop->rotation - sites[j].prop->rotation) < 0.03F;
    if (alone && alike) {
      sites[i].twin = j;
    }
  }
}

auto pick(std::span<const Candidate> candidates,
          std::span<const SculptedProp> taken,
          float roll) -> SculptedProp {
  auto const free = [&](SculptedProp figure) {
    return std::find(taken.begin(), taken.end(), figure) == taken.end();
  };
  bool const any_free =
      std::any_of(candidates.begin(),
                  candidates.end(),
                  [&](const Candidate& candidate) { return free(candidate.figure); });
  auto const weight_of = [&](const Candidate& candidate) {
    return !any_free || free(candidate.figure) ? candidate.weight : 0.0F;
  };
  float total = 0.0F;
  for (auto const& candidate : candidates) {
    total += weight_of(candidate);
  }
  float left = roll * total;
  SculptedProp chosen = candidates.front().figure;
  for (auto const& candidate : candidates) {
    float const weight = weight_of(candidate);
    if (weight <= 0.0F) {
      continue;
    }
    chosen = candidate.figure;
    left -= weight;
    if (left <= 0.0F) {
      break;
    }
  }
  return chosen;
}

// Which way to look from `at`: across to the nearest road, or along it for
// somebody who stands on it.
auto road_direction(const QVector2D& at, const Game::Map::TerrainService& terrain)
    -> std::optional<QVector2D> {
  std::optional<QVector2D> direction;
  float nearest = k_road_reach;
  for (auto const& road : terrain.road_segments()) {
    QVector2D const start(road.start.x(), road.start.z());
    QVector2D const run = QVector2D(road.end.x(), road.end.z()) - start;
    float const length = run.length();
    if (length < 0.01F) {
      continue;
    }
    float const t = std::clamp(
        QVector2D::dotProduct(at - start, run) / (length * length), 0.0F, 1.0F);
    QVector2D const across = start + (run * t) - at;
    float const gap = across.length();
    if (gap < nearest) {
      nearest = gap;
      direction = gap > road.width * 0.3F ? across / gap : run / length;
    }
  }
  return direction;
}

// The quarter turn that brings +x of a prop closest to `direction`.
auto quarter_turn_towards(const QVector2D& direction) -> float {
  float const wanted = std::atan2(-direction.y(), direction.x());
  return std::round(wanted / k_quarter_turn) * k_quarter_turn;
}

} // namespace

auto cast_statues(const std::vector<WorldProp>& props,
                  const Game::Map::TerrainService& terrain,
                  const Game::Map::BiomeSettings& land) -> std::vector<CastStatue> {
  Roster const roster = roster_of(land.heritage);
  std::vector<Site> sites;
  std::vector<QVector2D> burials;
  std::vector<QVector2D> remains;
  for (auto const& prop : props) {
    switch (prop.type) {
    case WorldProp::Type::Statue:
      sites.push_back({&prop, place_of(prop, terrain)});
      break;
    case WorldProp::Type::Graves:
    case WorldProp::Type::Mausoleum:
      burials.push_back(place_of(prop, terrain));
      break;
    case WorldProp::Type::Ruins:
    case WorldProp::Type::AbandonedHome:
      remains.push_back(place_of(prop, terrain));
      break;
    default:
      break;
    }
  }
  find_twins(sites);

  std::vector<CastStatue> cast(sites.size());
  for (std::size_t i = 0; i < sites.size(); ++i) {
    Site const& site = sites[i];
    CastStatue& statue = cast[i];
    statue.prop = site.prop;
    statue.rotation = site.prop->rotation;
    if (site.twin < i) {
      statue.figure = cast[site.twin].figure;
      statue.seed = cast[site.twin].seed;
      statue.rotation = cast[site.twin].rotation;
      continue;
    }
    bool const paired = site.twin != k_none;
    QVector2D const centre = paired ? (site.at + sites[site.twin].at) * 0.5F : site.at;

    statue.seed = hash_coords(static_cast<int>(std::floor(site.at.x() * 2.0F)),
                              static_cast<int>(std::floor(site.at.y() * 2.0F)),
                              land.seed ^ 0x1D7B4E63U);
    std::uint32_t roll = statue.seed;
    std::vector<SculptedProp> taken;
    for (std::size_t j = 0; j < i; ++j) {
      if ((sites[j].at - site.at).lengthSquared() <
          k_neighbour_reach * k_neighbour_reach) {
        taken.push_back(cast[j].figure);
      }
    }
    std::span<const Candidate> candidates = roster.squares;
    if (stands_in_a_field(site, sites)) {
      candidates = roster.fields;
    } else if (stands_near(site.at, burials, k_burial_reach)) {
      candidates = roster.graves;
    } else if (paired) {
      // A wreck is never one of a pair: nothing falls down twice the same way.
      candidates = roster.gates;
    } else if (stands_near(site.at, remains, k_decay_reach)) {
      candidates = roster.remains;
    }
    statue.figure = pick(candidates, taken, rand_01(roll));

    if (std::abs(site.prop->rotation) < 0.01F) {
      if (auto const direction = road_direction(centre, terrain)) {
        statue.rotation = quarter_turn_towards(*direction);
      }
    }
  }
  return cast;
}

} // namespace Render::Ground::Scatter
