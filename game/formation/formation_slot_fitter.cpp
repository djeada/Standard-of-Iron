#include "formation_slot_fitter.h"

#include <algorithm>
#include <cmath>

namespace Game::Formation::planning {

namespace {

// Only the inner half of a squad's ground has to be clear: its outer men find their
// way round a tree. An elephant needs room for its whole body.
constexpr float k_inner_share = 0.5F;
constexpr float k_body_metres = 0.98F;
constexpr int k_max_samples_per_axis = 6;

auto clear_reach(float half) -> float {
  return std::max(half * k_inner_share, std::min(half, 1.0F) * k_body_metres);
}

auto samples_along(float reach, float step) -> int {
  return std::clamp(
      static_cast<int>(std::ceil(reach * 2.0F / step)) + 1, 2, k_max_samples_per_axis);
}

// Troops of one kind differ by a few centimetres. Rounded up they are all one size,
// and one search does for them.
auto rounded_up(const Footprint& troop) -> Footprint {
  constexpr float k_step = 0.25F;
  auto const up = [](float half) {
    return std::ceil(half / k_step) * k_step;
  };
  return {up(troop.half_width), up(troop.half_depth), troop.heavy};
}

} // namespace

SlotTerrainFitter::SlotTerrainFitter(float spacing,
                                     float gap,
                                     float facing,
                                     FormationGround* ground)
    : m_claims(frame_axes(facing), gap)
    , m_axes(frame_axes(facing))
    , m_spacing(spacing)
    , m_gap(gap)
    , m_ground(ground) {
}

void SlotTerrainFitter::leave_to_others(const QVector3D& centre, float radius) {
  m_claims.claim(centre, radius, radius);
}

auto SlotTerrainFitter::stands_at(const QVector3D& place,
                                  const Footprint& troop) -> bool {
  if (m_ground != nullptr &&
      !(is_clear(place, troop) && m_ground->under(troop.heavy).holds(place))) {
    return false;
  }
  m_claims.claim(place, troop.half_width, troop.half_depth);
  return true;
}

auto SlotTerrainFitter::room_for(const QVector3D& place,
                                 const Footprint& troop) -> std::optional<QVector3D> {
  auto room = beside(place, troop);
  if (!room) {
    room = nearest_free(place.y(), rounded_up(troop));
  }
  if (room) {
    m_claims.claim(*room, troop.half_width, troop.half_depth);
  }
  return room;
}

auto SlotTerrainFitter::beside(const QVector3D& place,
                               const Footprint& troop) -> std::optional<QVector3D> {
  constexpr int k_max_rings = 8;
  constexpr int k_samples = 12;
  float const reach =
      std::max(m_spacing, std::max(troop.half_width, troop.half_depth) * 2.0F + m_gap);
  float const step = std::max(
      0.75F, (std::min(troop.half_width, troop.half_depth) * 2.0F + m_gap) * 0.5F);
  int const rings =
      std::clamp(static_cast<int>(std::ceil(reach / step)), 1, k_max_rings);
  auto& ground = m_ground->under(troop.heavy);
  for (int probe = 0; probe < rings * k_samples; ++probe) {
    int const ring = probe / k_samples + 1;
    int const sample = probe % k_samples;
    // Behind first, then alternately further round to either side.
    int const side = (sample % 2 == 0) ? 1 : -1;
    float const turn = static_cast<float>((sample + 1) / 2) * (2.0F * k_pi) /
                       static_cast<float>(k_samples);
    float const angle = k_pi + static_cast<float>(side) * turn;
    float const radius = reach * static_cast<float>(ring) / static_cast<float>(rings);
    QVector3D const spot =
        place +
        (m_axes.depth * std::cos(angle) + m_axes.lateral * std::sin(angle)) * radius;
    if (is_clear(spot, troop) && ground.holds(spot)) {
      return spot;
    }
  }
  return std::nullopt;
}

auto SlotTerrainFitter::nearest_free(float height, const Footprint& troop)
    -> std::optional<QVector3D> {
  auto& ground = m_ground->under(troop.heavy);
  auto& searched = m_searched[troop];
  while (auto const cell = ground.nth(searched)) {
    ++searched;
    QVector3D const place(cell->x(), height, cell->z());
    if (is_clear(place, troop)) {
      return place;
    }
  }
  return std::nullopt;
}

auto SlotTerrainFitter::is_clear(const QVector3D& centre,
                                 const Footprint& troop) const -> bool {
  if (!m_ground->walkable(centre, troop.heavy) ||
      !m_claims.is_free(centre, troop.half_width, troop.half_depth)) {
    return false;
  }
  float const step = std::max(0.75F, m_ground->cell_size());
  float const reach_x = clear_reach(troop.half_width);
  float const reach_z = clear_reach(troop.half_depth);
  int const across = samples_along(reach_x, step);
  int const along = samples_along(reach_z, step);
  for (int probe = 0; probe < across * along; ++probe) {
    float const u = static_cast<float>(probe / along) / static_cast<float>(across - 1);
    float const v = static_cast<float>(probe % along) / static_cast<float>(along - 1);
    QVector3D const point = centre + m_axes.lateral * (reach_x * (2.0F * u - 1.0F)) +
                            m_axes.depth * (reach_z * (2.0F * v - 1.0F));
    if (!m_ground->walkable(point, troop.heavy)) {
      return false;
    }
  }
  return true;
}

} // namespace Game::Formation::planning
