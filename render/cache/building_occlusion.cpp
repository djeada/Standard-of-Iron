#include "render/cache/building_occlusion.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Render::GL {

namespace {

// Boxes authored from shared edges meet to within rounding; anything wider is a
// gap one could see through.
constexpr float k_touch = 2.0e-5F;
constexpr float k_upright = 1.0e-3F;
constexpr float k_min_light_rise = 0.2F;

[[nodiscard]] auto axis_of(const QVector3D& v, int axis) -> float {
  return axis == 0 ? v.x() : (axis == 1 ? v.y() : v.z());
}

void set_axis(QVector3D& v, int axis, float value) {
  if (axis == 0) {
    v.setX(value);
  } else if (axis == 1) {
    v.setY(value);
  } else {
    v.setZ(value);
  }
}

[[nodiscard]] auto volume(const BoundingBox& box) -> float {
  QVector3D const size = box.max - box.min;
  return size.x() * size.y() * size.z();
}

[[nodiscard]] auto contains(const BoundingBox& outer,
                            const BoundingBox& inner) -> bool {
  for (int axis = 0; axis < 3; ++axis) {
    if (axis_of(inner.min, axis) < axis_of(outer.min, axis) - k_touch ||
        axis_of(inner.max, axis) > axis_of(outer.max, axis) + k_touch) {
      return false;
    }
  }
  return true;
}

// True when `box` fills the whole cross-section of `grown` on the two axes
// other than `axis`.
[[nodiscard]] auto
spans_section(const BoundingBox& box, const BoundingBox& grown, int axis) -> bool {
  for (int other = 0; other < 3; ++other) {
    if (other == axis) {
      continue;
    }
    if (axis_of(box.min, other) > axis_of(grown.min, other) + k_touch ||
        axis_of(box.max, other) < axis_of(grown.max, other) - k_touch) {
      return false;
    }
  }
  return true;
}

[[nodiscard]] auto grow(const BoundingBox& seed,
                        std::span<const BoundingBox> boxes) -> RenderArchetypeSolid {
  RenderArchetypeSolid solid{.filled = seed, .shell = seed};
  bool changed = true;
  while (changed) {
    changed = false;
    for (const BoundingBox& box : boxes) {
      for (int axis = 0; axis < 3; ++axis) {
        if (!spans_section(box, solid.filled, axis)) {
          continue;
        }
        float const top = axis_of(solid.filled.max, axis);
        float const bottom = axis_of(solid.filled.min, axis);
        bool grew = false;
        if (axis_of(box.min, axis) <= top + k_touch &&
            axis_of(box.max, axis) > top + k_touch) {
          set_axis(solid.filled.max, axis, axis_of(box.max, axis));
          grew = true;
        } else if (axis_of(box.max, axis) >= bottom - k_touch &&
                   axis_of(box.min, axis) < bottom - k_touch) {
          set_axis(solid.filled.min, axis, axis_of(box.min, axis));
          grew = true;
        }
        if (grew) {
          solid.shell.expand(box.min);
          solid.shell.expand(box.max);
          changed = true;
        }
      }
    }
  }
  return solid;
}

[[nodiscard]] auto cross(float ax, float az, float bx, float bz) -> float {
  return (ax * bz) - (az * bx);
}

} // namespace

auto solids_within(std::span<const BoundingBox> boxes)
    -> std::vector<RenderArchetypeSolid> {
  constexpr std::size_t k_seeds = 24;
  std::vector<BoundingBox> seeds(boxes.begin(), boxes.end());
  std::stable_sort(seeds.begin(), seeds.end(), [](const auto& lhs, const auto& rhs) {
    return volume(lhs) > volume(rhs);
  });
  seeds.resize(std::min(seeds.size(), k_seeds));
  std::vector<RenderArchetypeSolid> grown;
  grown.reserve(seeds.size());
  for (const BoundingBox& seed : seeds) {
    grown.push_back(grow(seed, boxes));
  }
  std::stable_sort(grown.begin(), grown.end(), [](const auto& lhs, const auto& rhs) {
    return volume(lhs.filled) > volume(rhs.filled);
  });

  std::vector<RenderArchetypeSolid> kept;
  for (const RenderArchetypeSolid& candidate : grown) {
    if (kept.size() >= k_solids_per_archetype) {
      break;
    }
    bool const inside_another =
        std::any_of(kept.begin(), kept.end(), [&](const RenderArchetypeSolid& other) {
          return contains(other.filled, candidate.filled);
        });
    if (inside_another) {
      continue;
    }
    RenderArchetypeSolid solid = candidate;
    QVector3D const inset(k_solid_box_inset, k_solid_box_inset, k_solid_box_inset);
    solid.filled.min += inset;
    solid.filled.max -= inset;
    if (solid.filled.is_empty()) {
      continue;
    }
    kept.push_back(solid);
  }
  return kept;
}

auto box_corners(const BoundingBox& box) -> BoxCorners {
  BoxCorners corners;
  for (std::size_t i = 0; i < corners.size(); ++i) {
    corners[i] = QVector3D((i & 1U) != 0U ? box.max.x() : box.min.x(),
                           (i & 4U) != 0U ? box.max.y() : box.min.y(),
                           (i & 2U) != 0U ? box.max.z() : box.min.z());
  }
  return corners;
}

auto with_shadow_reach(const BoxCorners& corners,
                       const QVector3D& to_light,
                       float ground_height) -> std::array<QVector3D, 16> {
  std::array<QVector3D, 16> points;
  float lowest = corners[0].y();
  float highest = corners[0].y();
  for (const QVector3D& corner : corners) {
    lowest = std::min(lowest, corner.y());
    highest = std::max(highest, corner.y());
  }
  // Keep the local margin on level ground. Downhill the shadow can reach
  // a street well below the caster, past the edge of the occluding wall.
  float const floor =
      std::min(ground_height, lowest - (0.5F + (0.25F * (highest - lowest))));
  for (std::size_t i = 0; i < corners.size(); ++i) {
    points[i] = corners[i];
    float const fall =
        (corners[i].y() - floor) / std::max(to_light.y(), k_min_light_rise);
    points[i + corners.size()] = corners[i] - (to_light * fall);
  }
  return points;
}

void BuildingOcclusion::begin(const OcclusionEye& eye) {
  m_eye = eye;
  m_blockers.clear();
  for (auto& sector : m_sectors) {
    sector.clear();
  }
}

void BuildingOcclusion::add_solid(const BoxCorners& filled,
                                  const BoxCorners& shell,
                                  std::uint32_t owner) {
  // box_corners() puts the four lower corners first and each upper corner four
  // places after the one below it.
  float const bottom = filled[0].y();
  float const top = filled[4].y();
  for (std::size_t i = 0; i < 4; ++i) {
    if (std::abs(filled[i].y() - bottom) > k_upright ||
        std::abs(filled[i + 4].y() - top) > k_upright ||
        std::abs(filled[i].x() - filled[i + 4].x()) > k_upright ||
        std::abs(filled[i].z() - filled[i + 4].z()) > k_upright) {
      return;
    }
  }
  if (top - bottom <= k_upright || m_eye.position.y() > top) {
    return;
  }
  float const clear_of_lens = (m_eye.near_plane * 1.02F) + 0.02F;
  for (const QVector3D& corner : shell) {
    if (QVector3D::dotProduct(corner - m_eye.position, m_eye.forward) < clear_of_lens) {
      return;
    }
  }

  std::array<float, 4> rel_x{};
  std::array<float, 4> rel_z{};
  for (std::size_t i = 0; i < 4; ++i) {
    rel_x[i] = filled[i].x() - m_eye.position.x();
    rel_z[i] = filled[i].z() - m_eye.position.z();
  }
  int left = -1;
  int right = -1;
  for (int i = 0; i < 4; ++i) {
    bool is_left = true;
    bool is_right = true;
    for (int k = 0; k < 4; ++k) {
      float const turn = cross(rel_x[i], rel_z[i], rel_x[k], rel_z[k]);
      is_left = is_left && turn >= 0.0F;
      is_right = is_right && turn <= 0.0F;
    }
    if (is_left && left < 0) {
      left = i;
    }
    if (is_right && right < 0) {
      right = i;
    }
  }
  if (left < 0 || right < 0 || left == right) {
    return;
  }

  Blocker blocker;
  blocker.ax = rel_x[left];
  blocker.az = rel_z[left];
  blocker.span_x = rel_x[right] - rel_x[left];
  blocker.span_z = rel_z[right] - rel_z[left];
  float const span_sq =
      (blocker.span_x * blocker.span_x) + (blocker.span_z * blocker.span_z);
  float const sweep = cross(rel_x[left], rel_z[left], rel_x[right], rel_z[right]);
  if (span_sq <= 1.0e-4F || sweep <= 1.0e-4F) {
    return;
  }
  blocker.inverse_span_sq = 1.0F / span_sq;
  float const span = std::sqrt(span_sq);
  blocker.normal_x = -blocker.span_z / span;
  blocker.normal_z = blocker.span_x / span;
  blocker.plane = (blocker.ax * blocker.normal_x) + (blocker.az * blocker.normal_z);
  if (blocker.plane < 0.0F) {
    blocker.normal_x = -blocker.normal_x;
    blocker.normal_z = -blocker.normal_z;
    blocker.plane = -blocker.plane;
  }
  if (blocker.plane <= 1.0e-3F) {
    return;
  }
  blocker.bottom = bottom;
  blocker.top = top;
  float const near_sq =
      std::min((rel_x[left] * rel_x[left]) + (rel_z[left] * rel_z[left]),
               (rel_x[right] * rel_x[right]) + (rel_z[right] * rel_z[right]));
  blocker.weight =
      sweep * (top - bottom) / std::max(near_sq * std::sqrt(near_sq), 1.0e-3F);
  blocker.bearing_from = std::atan2(rel_z[left], rel_x[left]);
  blocker.bearing_to = std::atan2(rel_z[right], rel_x[right]);
  blocker.owner = owner;
  m_blockers.push_back(blocker);
}

auto BuildingOcclusion::sector_of(float bearing) const -> std::size_t {
  constexpr float k_turn = 6.28318530718F;
  float const turns = (bearing / k_turn) + 0.5F;
  auto const sector =
      static_cast<std::ptrdiff_t>(std::floor(turns * static_cast<float>(k_sectors)));
  return static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(
      sector, 0, static_cast<std::ptrdiff_t>(k_sectors) - 1));
}

void BuildingOcclusion::seal() {
  const auto heavier = [](const Blocker& lhs, const Blocker& rhs) {
    return lhs.weight > rhs.weight;
  };
  if (m_blockers.size() > k_blocker_budget) {
    std::nth_element(m_blockers.begin(),
                     m_blockers.begin() + static_cast<std::ptrdiff_t>(k_blocker_budget),
                     m_blockers.end(),
                     heavier);
    m_blockers.resize(k_blocker_budget);
  }
  std::sort(m_blockers.begin(), m_blockers.end(), heavier);
  for (auto& sector : m_sectors) {
    sector.clear();
  }
  // A blocker spans less than half a turn, from its left edge round to its
  // right; the walk below follows it across the seam at the back of the circle.
  for (std::size_t i = 0; i < m_blockers.size(); ++i) {
    std::size_t const last = sector_of(m_blockers[i].bearing_to);
    for (std::size_t sector = sector_of(m_blockers[i].bearing_from);;
         sector = (sector + 1U) % k_sectors) {
      m_sectors[sector].push_back(static_cast<std::uint16_t>(i));
      if (sector == last) {
        break;
      }
    }
  }
}

auto BuildingOcclusion::hides(const Blocker& blocker,
                              std::span<const QVector3D> points) const -> bool {
  for (const QVector3D& point : points) {
    float const dx = point.x() - m_eye.position.x();
    float const dz = point.z() - m_eye.position.z();
    float const depth = (dx * blocker.normal_x) + (dz * blocker.normal_z);
    if (depth <= blocker.plane * 1.0001F) {
      return false;
    }
    float const t = blocker.plane / depth;
    float const along = ((((dx * t) - blocker.ax) * blocker.span_x) +
                         (((dz * t) - blocker.az) * blocker.span_z)) *
                        blocker.inverse_span_sq;
    if (along < 0.0F || along > 1.0F) {
      return false;
    }
    float const height = m_eye.position.y() + ((point.y() - m_eye.position.y()) * t);
    if (height < blocker.bottom || height > blocker.top) {
      return false;
    }
  }
  return !points.empty();
}

auto BuildingOcclusion::hidden_by(std::span<const QVector3D> points,
                                  std::uint32_t owner) const -> int {
  if (points.empty() || m_blockers.empty()) {
    return k_none;
  }
  // Whatever hides every point hides their middle, so only the blockers filed
  // under the middle's bearing can do it.
  QVector3D middle;
  for (const QVector3D& point : points) {
    middle += point;
  }
  middle /= static_cast<float>(points.size());
  float const bearing =
      std::atan2(middle.z() - m_eye.position.z(), middle.x() - m_eye.position.x());
  for (std::uint16_t const index : m_sectors[sector_of(bearing)]) {
    if (m_blockers[index].owner != owner && hides(m_blockers[index], points)) {
      return static_cast<int>(index);
    }
  }
  return k_none;
}

auto BuildingOcclusion::blocker_hides(int blocker,
                                      std::span<const QVector3D> points) const -> bool {
  return blocker >= 0 && static_cast<std::size_t>(blocker) < m_blockers.size() &&
         hides(m_blockers[static_cast<std::size_t>(blocker)], points);
}

} // namespace Render::GL
