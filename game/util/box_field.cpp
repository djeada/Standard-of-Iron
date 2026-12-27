#include "box_field.h"

#include <compare>
#include <limits>
#include <ranges>
#include <utility>

namespace Game::Systems {

namespace {

// Ends and lines this near each other count as one.
constexpr float k_touching = 1.0e-3F;

// The same box, seen from its next side.
auto quarter_turned(const TurnedBox& box) -> TurnedBox {
  return {.center_x = box.center_x,
          .center_z = box.center_z,
          .half_x = box.half_z,
          .half_z = box.half_x,
          .cosine = box.sine,
          .sine = -box.cosine};
}

// Seen from the one of its four sides that lets boxes of one wall be compared.
auto squared_up(TurnedBox box) -> TurnedBox {
  constexpr int k_other_sides = 3;
  for (int turns = 0;
       turns < k_other_sides && (box.cosine < k_touching || box.sine < -k_touching);
       ++turns) {
    box = quarter_turned(box);
  }
  return box;
}

// Boxes of one lane face alike, stand on one line and are equally broad.
struct Lane {
  long facing{0};
  long line{0};
  long breadth{0};

  auto operator<=>(const Lane&) const = default;
};

struct Stretch {
  Lane lane;
  float start{0.0F};
  float end{0.0F};
};

auto stretch_of(const TurnedBox& box) -> Stretch {
  auto const middle = box.into_body(box.center_x, box.center_z);
  auto const counted = [](float length) {
    return std::lround(length / k_touching);
  };
  return {.lane = {.facing = counted(box.sine),
                   .line = counted(middle.z),
                   .breadth = counted(box.half_z)},
          .start = middle.x - box.half_x,
          .end = middle.x + box.half_x};
}

auto joined_along_x(std::vector<TurnedBox> boxes) -> std::vector<TurnedBox> {
  std::ranges::sort(boxes, {}, [](const TurnedBox& box) {
    auto const stretch = stretch_of(box);
    return std::pair(stretch.lane, stretch.start);
  });
  std::vector<TurnedBox> runs;
  Stretch run;
  for (auto const& box : boxes) {
    auto const next = stretch_of(box);
    if (runs.empty() || run.lane != next.lane || next.start > run.end + k_touching) {
      runs.push_back(box);
      run = next;
      continue;
    }
    float const longer = std::max(0.0F, next.end - run.end) * 0.5F;
    auto const shift = box.out_of_body(longer, 0.0F);
    runs.back().center_x += shift.x;
    runs.back().center_z += shift.z;
    runs.back().half_x += longer;
    run.end = std::max(run.end, next.end);
  }
  return runs;
}

} // namespace

auto joined_end_to_end(std::vector<TurnedBox> boxes) -> std::vector<TurnedBox> {
  std::ranges::transform(boxes, boxes.begin(), squared_up);
  auto runs = joined_along_x(std::move(boxes));
  std::ranges::transform(runs, runs.begin(), quarter_turned);
  return joined_along_x(std::move(runs));
}

auto BoxField::cells_about(PlanarPoint place,
                           float reach_x,
                           float reach_z) const -> Cells {
  auto const cell = [this](float offset) {
    return static_cast<int>(std::floor(offset / m_cell_size));
  };
  return {.first_col = std::max(cell(place.x - reach_x - m_origin.x), 0),
          .last_col = std::min(cell(place.x + reach_x - m_origin.x), m_cols - 1),
          .first_row = std::max(cell(place.z - reach_z - m_origin.z), 0),
          .last_row = std::min(cell(place.z + reach_z - m_origin.z), m_rows - 1)};
}

void BoxField::build(std::vector<TurnedBox> boxes, float cell_size) {
  m_boxes = std::move(boxes);
  m_cell_size = cell_size;
  m_origin = {};
  PlanarPoint end;
  if (!m_boxes.empty()) {
    constexpr float k_far = std::numeric_limits<float>::max();
    m_origin = {.x = k_far, .z = k_far};
    end = {.x = -k_far, .z = -k_far};
  }
  for (auto const& box : m_boxes) {
    m_origin.x = std::min(m_origin.x, box.center_x - box.bounds_half_x());
    m_origin.z = std::min(m_origin.z, box.center_z - box.bounds_half_z());
    end.x = std::max(end.x, box.center_x + box.bounds_half_x());
    end.z = std::max(end.z, box.center_z + box.bounds_half_z());
  }
  // A few boxes far apart need larger cells, not more of them.
  constexpr float k_most_across = 1024.0F;
  m_cell_size = std::max({m_cell_size,
                          (end.x - m_origin.x) / k_most_across,
                          (end.z - m_origin.z) / k_most_across});
  m_cols = static_cast<int>((end.x - m_origin.x) / m_cell_size) + 1;
  m_rows = static_cast<int>((end.z - m_origin.z) / m_cell_size) + 1;

  auto const for_each_cell_of = [this](std::size_t index, auto&& visit) {
    Cells const covered = cells_of(m_boxes[index]);
    for (int row = covered.first_row; row <= covered.last_row; ++row) {
      for (int col = covered.first_col; col <= covered.last_col; ++col) {
        visit(cell_index(col, row));
      }
    }
  };
  // Counted first, so that every cell's boxes lie side by side.
  m_cell_start.assign(cell_index(0, m_rows) + 1U, 0U);
  for (std::size_t index = 0; index < m_boxes.size(); ++index) {
    for_each_cell_of(index, [this](std::size_t cell) { ++m_cell_start[cell + 1U]; });
  }
  for (std::size_t cell = 1; cell < m_cell_start.size(); ++cell) {
    m_cell_start[cell] += m_cell_start[cell - 1U];
  }
  m_refs.resize(m_cell_start.back());
  auto next = m_cell_start;
  for (std::size_t index = 0; index < m_boxes.size(); ++index) {
    for_each_cell_of(index, [&](std::size_t cell) {
      m_refs[next[cell]++] = static_cast<std::uint32_t>(index);
    });
  }
}

void BoxField::gather_near(PlanarPoint place,
                           float reach,
                           std::vector<TurnedBox>& boxes) const {
  thread_local std::vector<std::uint32_t> found;
  found.clear();
  for_each_near(place, reach, [](std::uint32_t index) { found.push_back(index); });
  std::ranges::sort(found);
  for (std::uint32_t const index : found) {
    boxes.push_back(m_boxes[index]);
  }
}

} // namespace Game::Systems
