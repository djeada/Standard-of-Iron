#include "formation_assignment.h"

#include <algorithm>
#include <cstddef>
#include <limits>

namespace Game::Formation::planning {

namespace {

constexpr float k_inf = std::numeric_limits<float>::max() / 4.0F;

struct HungarianState {
  std::vector<float> u;
  std::vector<float> v;
  std::vector<int> p;
  std::vector<int> way;

  explicit HungarianState(int n)
      : u(static_cast<std::size_t>(n) + 1U, 0.0F)
      , v(static_cast<std::size_t>(n) + 1U, 0.0F)
      , p(static_cast<std::size_t>(n) + 1U, 0)
      , way(static_cast<std::size_t>(n) + 1U, 0) {}
};

struct ColumnSearch {
  std::vector<float> minv;
  std::vector<bool> used;

  explicit ColumnSearch(int n)
      : minv(static_cast<std::size_t>(n) + 1U, k_inf)
      , used(static_cast<std::size_t>(n) + 1U, false) {}
};

auto relax_unused_columns(const std::vector<std::vector<float>>& cost,
                          int n,
                          int j0,
                          HungarianState& state,
                          ColumnSearch& search,
                          int& j1_out) -> float {
  int const i0 = state.p[static_cast<std::size_t>(j0)];
  float delta = k_inf;
  int j1 = 0;
  for (int j = 1; j <= n; ++j) {
    if (search.used[static_cast<std::size_t>(j)]) {
      continue;
    }
    float const cur =
        cost[static_cast<std::size_t>(i0 - 1)][static_cast<std::size_t>(j - 1)] -
        state.u[static_cast<std::size_t>(i0)] - state.v[static_cast<std::size_t>(j)];
    if (cur < search.minv[static_cast<std::size_t>(j)]) {
      search.minv[static_cast<std::size_t>(j)] = cur;
      state.way[static_cast<std::size_t>(j)] = j0;
    }
    if (search.minv[static_cast<std::size_t>(j)] < delta) {
      delta = search.minv[static_cast<std::size_t>(j)];
      j1 = j;
    }
  }
  j1_out = j1;
  return delta;
}

void shift_potentials(int n, float delta, HungarianState& state, ColumnSearch& search) {
  for (int j = 0; j <= n; ++j) {
    if (search.used[static_cast<std::size_t>(j)]) {
      state.u[static_cast<std::size_t>(state.p[static_cast<std::size_t>(j)])] += delta;
      state.v[static_cast<std::size_t>(j)] -= delta;
    } else {
      search.minv[static_cast<std::size_t>(j)] -= delta;
    }
  }
}

void augment_row(const std::vector<std::vector<float>>& cost,
                 int n,
                 int i,
                 HungarianState& state) {
  state.p[0] = i;
  int j0 = 0;
  ColumnSearch search(n);
  do {
    search.used[static_cast<std::size_t>(j0)] = true;
    int j1 = 0;
    float const delta = relax_unused_columns(cost, n, j0, state, search, j1);
    shift_potentials(n, delta, state, search);
    j0 = j1;
  } while (state.p[static_cast<std::size_t>(j0)] != 0);
  do {
    int const j1 = state.way[static_cast<std::size_t>(j0)];
    state.p[static_cast<std::size_t>(j0)] = state.p[static_cast<std::size_t>(j1)];
    j0 = j1;
  } while (j0 != 0);
}

auto bucket_of_kind(const std::vector<std::uint64_t>& kinds,
                    std::size_t first,
                    std::vector<bool>& done) -> std::vector<std::size_t> {
  std::vector<std::size_t> bucket;
  for (std::size_t i = first; i < kinds.size(); ++i) {
    if (!done[i] && kinds[i] == kinds[first]) {
      bucket.push_back(i);
      done[i] = true;
    }
  }
  return bucket;
}

} // namespace

auto min_cost_assignment(const std::vector<std::vector<float>>& cost)
    -> std::vector<int> {
  auto const n = static_cast<int>(cost.size());
  HungarianState state(n);
  for (int i = 1; i <= n; ++i) {
    augment_row(cost, n, i, state);
  }
  std::vector<int> row_to_column(static_cast<std::size_t>(n), -1);
  for (int j = 1; j <= n; ++j) {
    if (state.p[static_cast<std::size_t>(j)] > 0) {
      row_to_column[static_cast<std::size_t>(state.p[static_cast<std::size_t>(j)] -
                                             1)] = j - 1;
    }
  }
  return row_to_column;
}

auto nearest_places(const std::vector<QVector3D>& troops,
                    const std::vector<QVector3D>& places,
                    const std::vector<std::uint64_t>& kinds)
    -> std::vector<std::size_t> {
  std::vector<std::size_t> place_of(troops.size());
  std::vector<bool> done(troops.size(), false);
  for (std::size_t first = 0; first < troops.size(); ++first) {
    if (done[first]) {
      continue;
    }
    auto const kind = bucket_of_kind(kinds, first, done);
    // Squared, so that two troops each take one step over rather than one of them
    // walking past the other.
    std::vector<std::vector<float>> walk(kind.size());
    for (std::size_t row = 0; row < kind.size(); ++row) {
      for (auto const place : kind) {
        float const dx = places[place].x() - troops[kind[row]].x();
        float const dz = places[place].z() - troops[kind[row]].z();
        walk[row].push_back(dx * dx + dz * dz);
      }
    }
    auto const chosen = min_cost_assignment(walk);
    for (std::size_t row = 0; row < kind.size(); ++row) {
      place_of[kind[row]] = kind[static_cast<std::size_t>(chosen[row])];
    }
  }
  return place_of;
}

} // namespace Game::Formation::planning
