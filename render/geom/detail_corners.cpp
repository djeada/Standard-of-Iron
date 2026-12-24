#include "render/geom/detail_corners.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <tuple>

namespace Render::GL {

using namespace InSpace;

namespace {

// Corners closer together than this share of the model's size are at one place.
constexpr float k_one_place = 1.0F / 65536.0F;
// Two that face more than this apart, as a cosine, are on the two faces of a sheet.
constexpr float k_two_faces = -0.5F;
// How finely the pull of a bone is told apart.
constexpr float k_pull_steps = 50.0F;

} // namespace

ModelCorners::ModelCorners(const CornerFormat& format,
                           std::vector<std::uint32_t>& rows,
                           std::span<const std::uint32_t> indices)
    : m_format(format)
    , m_rows(rows)
    , m_size(measure(indices)) {
  find_places(indices);
  m_part_of.resize(count());
}

auto ModelCorners::triple(std::uint32_t corner, std::size_t word) const -> Triple {
  Triple value{};
  std::memcpy(value.data(), row(corner) + word, sizeof(value));
  return value;
}

auto ModelCorners::normal(std::uint32_t corner) const -> Triple {
  return triple(corner, m_format.normal);
}

auto ModelCorners::facing(std::uint32_t corner) const -> Triple {
  return unit(normal(corner));
}

auto ModelCorners::across(const std::uint32_t* triangle) const -> Triple {
  const Triple& from = at(triangle[0]);
  return cross(minus(at(triangle[1]), from), minus(at(triangle[2]), from));
}

auto ModelCorners::edge(const std::uint32_t* triangle,
                        std::size_t corner) const -> Edge {
  return std::minmax({place(triangle[corner]), place(triangle[(corner + 1U) % 3U])});
}

auto ModelCorners::is_flat(const std::uint32_t* triangle) const -> bool {
  const Triple facing = across(triangle);
  const float size = length(facing);
  return size > 0.0F && std::all_of(triangle, triangle + 3U, [&](std::uint32_t corner) {
           const Triple along = normal(corner);
           return std::abs(dot(along, facing)) >= 0.999F * size * length(along);
         });
}

auto ModelCorners::kind(std::uint32_t corner) const -> std::uint64_t {
  std::uint64_t h = 1469598103934665603ULL;
  for (const std::size_t word : m_format.kind) {
    h = (h ^ row(corner)[word]) * 1099511628211ULL;
    h ^= h >> 29U;
  }
  return h;
}

auto ModelCorners::pattern(std::uint32_t corner, std::size_t axis) const -> float {
  float value = 0.0F;
  std::memcpy(&value, row(corner) + m_format.moving->tex_coord + axis, sizeof(value));
  return value;
}

auto ModelCorners::pull(std::uint32_t corner, std::size_t which) const -> Pull {
  std::array<std::uint8_t, 4> bones{};
  Pull pull;
  std::memcpy(bones.data(), row(corner) + m_format.moving->bones, sizeof(bones));
  std::memcpy(&pull.weight,
              row(corner) + m_format.moving->weights + which,
              sizeof(pull.weight));
  pull.bone = bones[which];
  return pull;
}

// Which bones pull at a corner and how strongly. Corners that move apart are not at one
// place, even if they are while the model rests.
auto ModelCorners::pulls(std::uint32_t corner) const -> std::uint64_t {
  if (m_format.moving == nullptr) {
    return 0U;
  }
  std::array<std::uint64_t, 4> each{};
  for (std::size_t i = 0; i < each.size(); ++i) {
    const auto [bone, weight] = pull(corner, i);
    const auto steps = static_cast<std::uint64_t>(std::lround(weight * k_pull_steps));
    each[i] = steps != 0U ? ((std::uint64_t{bone} + 1U) << 8U) | steps : 0U;
  }
  std::sort(each.begin(), each.end());
  return (each[0] << 48U) ^ (each[1] << 32U) ^ (each[2] << 16U) ^ each[3];
}

auto ModelCorners::pose_count() const -> std::size_t {
  const MovingCorners* const moving = m_format.moving;
  return moving != nullptr && moving->bone_count > 0U
             ? moving->poses.size() / moving->bone_count
             : 0U;
}

auto ModelCorners::posed(std::uint32_t corner, std::size_t pose) const -> Triple {
  const MovingCorners& moving = *m_format.moving;
  const Triple& from = m_positions[corner];
  Triple to{};
  for (std::size_t i = 0; i < 4U; ++i) {
    const auto [bone, weight] = pull(corner, i);
    if (weight <= 0.0F || bone >= moving.bone_count) {
      continue;
    }
    const float* const m = moving.poses[(pose * moving.bone_count) + bone].constData();
    for (std::size_t axis = 0; axis < 3U; ++axis) {
      to[axis] += weight * ((m[axis] * from[0]) + (m[axis + 4U] * from[1]) +
                            (m[axis + 8U] * from[2]) + m[axis + 12U]);
    }
  }
  return to;
}

auto ModelCorners::measure(std::span<const std::uint32_t> indices) const -> float {
  Triple low;
  Triple high;
  low.fill(std::numeric_limits<float>::max());
  high.fill(std::numeric_limits<float>::lowest());
  for (const std::uint32_t corner : indices) {
    const Triple p = triple(corner, m_format.position);
    for (std::size_t axis = 0; axis < 3U; ++axis) {
      low[axis] = std::min(low[axis], p[axis]);
      high[axis] = std::max(high[axis], p[axis]);
    }
  }
  return std::max(0.5F * length(minus(high, low)), 1.0e-6F);
}

void ModelCorners::find_places(std::span<const std::uint32_t> indices) {
  using Cell = std::array<long, 3>;
  using Spot = std::tuple<std::uint64_t, std::uint64_t, Cell>;
  std::map<Spot, std::vector<std::uint32_t>> known;
  // The skin of something that moves is one, whatever its colors: two of them have to
  // go on meeting where they do.
  std::map<Cell, Triple> meeting;
  m_positions.resize(count());
  m_place_of.assign(count(), k_none);
  for (const std::uint32_t corner : indices) {
    if (m_place_of[corner] != k_none) {
      continue;
    }
    const Triple p = triple(corner, m_format.position);
    const auto snapped = [&](std::size_t axis) {
      return std::lround(p[axis] / (m_size * k_one_place));
    };
    const Cell cell{snapped(0), snapped(1), snapped(2)};
    m_positions[corner] =
        m_format.moving != nullptr ? meeting.try_emplace(cell, p).first->second : p;
    std::vector<std::uint32_t>& here = known[Spot{kind(corner), pulls(corner), cell}];
    const auto same = std::find_if(here.begin(), here.end(), [&](std::uint32_t other) {
      return m_format.moving == nullptr ||
             dot(facing(corner), facing(other)) > k_two_faces;
    });
    if (same != here.end()) {
      m_place_of[corner] = *same;
    } else {
      m_place_of[corner] = corner;
      here.push_back(corner);
    }
  }
  for (std::uint32_t corner = 0; corner < count(); ++corner) {
    if (m_place_of[corner] == k_none) {
      m_place_of[corner] = corner;
      m_positions[corner] = triple(corner, m_format.position);
    } else {
      m_positions[corner] = m_positions[m_place_of[corner]];
    }
  }
}

auto ModelCorners::add_like(std::uint32_t like, const Triple& at) -> std::uint32_t {
  const auto corner = static_cast<std::uint32_t>(count());
  for (std::size_t word = 0; word < m_format.words; ++word) {
    m_rows.push_back(m_rows[(like * m_format.words) + word]);
  }
  std::memcpy(
      &m_rows[(corner * m_format.words) + m_format.position], at.data(), sizeof(at));
  m_positions.push_back(at);
  m_place_of.push_back(corner);
  m_part_of.push_back(m_part_of[like]);
  return corner;
}

auto ModelCorners::add_like_at(std::uint32_t like,
                               std::uint32_t place) -> std::uint32_t {
  const std::uint32_t corner = add_like(like, Triple{m_positions[place]});
  if (m_format.moving != nullptr) {
    std::uint32_t* const to = &m_rows[corner * m_format.words];
    to[m_format.moving->bones] = row(place)[m_format.moving->bones];
    std::copy_n(
        row(place) + m_format.moving->weights, 4U, to + m_format.moving->weights);
  }
  m_place_of[corner] = place;
  return corner;
}

} // namespace Render::GL
