#include "formation_footprint_claims.h"

#include <algorithm>
#include <ranges>

namespace Game::Formation::planning {

FootprintClaims::FootprintClaims(const FrameAxes& axes, float gap)
    : m_axes(axes)
    , m_gap(gap) {
}

auto FootprintClaims::is_free(const QVector3D& point,
                              float half_width,
                              float half_depth) const -> bool {
  float const across = QVector3D::dotProduct(point, m_axes.lateral);
  float const along = QVector3D::dotProduct(point, m_axes.depth);
  return std::ranges::none_of(m_claims, [&](const Claim& taken) {
    return local_overlap(across - taken.across,
                         along - taken.along,
                         half_width,
                         half_depth,
                         taken.half_width,
                         taken.half_depth,
                         m_gap);
  });
}

void FootprintClaims::claim(const QVector3D& point,
                            float half_width,
                            float half_depth) {
  m_claims.push_back({QVector3D::dotProduct(point, m_axes.lateral),
                      QVector3D::dotProduct(point, m_axes.depth),
                      half_width,
                      half_depth});
}

} // namespace Game::Formation::planning
