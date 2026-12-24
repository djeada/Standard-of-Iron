#pragma once

#include <QVector3D>

#include <compare>
#include <cstddef>
#include <map>
#include <optional>

#include "formation_footprint_claims.h"
#include "formation_frame.h"
#include "formation_ground.h"

namespace Game::Formation::planning {

struct Footprint {
  float half_width{0.5F};
  float half_depth{0.5F};
  bool heavy{false};

  auto operator<=>(const Footprint&) const = default;
};

// Gives one troop after another the ground it stands on. Nobody gets ground that
// is taken, that he cannot walk on, or that lies over a wall from where the army
// was sent.
class SlotTerrainFitter {
public:
  // Without ground every place is as good as it is drawn.
  SlotTerrainFitter(float spacing, float gap, float facing, FormationGround* ground);

  void leave_to_others(const QVector3D& centre, float radius);

  // Whether the troop can stand right there. If so, it does.
  auto stands_at(const QVector3D& place, const Footprint& troop) -> bool;

  // Room beside a place, or else whatever is free nearest on foot to where the
  // army was sent.
  [[nodiscard]] auto room_for(const QVector3D& place,
                              const Footprint& troop) -> std::optional<QVector3D>;

private:
  [[nodiscard]] auto beside(const QVector3D& place,
                            const Footprint& troop) -> std::optional<QVector3D>;
  [[nodiscard]] auto nearest_free(float height,
                                  const Footprint& troop) -> std::optional<QVector3D>;
  [[nodiscard]] auto is_clear(const QVector3D& centre,
                              const Footprint& troop) const -> bool;

  FootprintClaims m_claims;
  FrameAxes m_axes;
  float m_spacing;
  float m_gap;
  FormationGround* m_ground;

  // How much of the ground had no room for a troop of this size. It never gets
  // any roomier, so the next one looks on from there.
  std::map<Footprint, std::size_t> m_searched;
};

} // namespace Game::Formation::planning
