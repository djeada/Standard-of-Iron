#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// The geometry of a formation on the move. A shape is a set of places around an
// anchor; the army moves by moving the anchor and turning the shape. Nothing
// here remembers anything: where a troop should walk follows from where the
// shape is, where it is going and where the troop stands.
namespace Game::Formation::March {

struct Frame {
  QVector3D anchor;
  float facing{0.0F};

  [[nodiscard]] auto place(const QVector3D& offset) const -> QVector3D;
};

// The shape laid over the troops as they stand.
[[nodiscard]] auto frame_under(const std::vector<QVector3D>& troops,
                               const std::vector<QVector3D>& offsets,
                               float facing) -> Frame;

struct MusterRequest {
  std::vector<QVector3D> troops;
  std::vector<QVector3D> offsets;
  std::vector<std::uint64_t> kinds;
  float goal_facing{0.0F};
  std::optional<float> facing_now;
  bool keep_order{false};
};

struct Muster {
  Frame frame;
  std::vector<std::size_t> place_of;
};

// Who takes which place, and whether the army wheels or re-forms, so that the
// troops walk as little as possible and stay out of each other's way.
[[nodiscard]] auto muster(const MusterRequest& request) -> Muster;

// How the shape moves this moment.
struct Motion {
  QVector3D heading;
  float remaining{0.0F};
  float speed{0.0F};
  float turn_rate{0.0F};
};

[[nodiscard]] auto route_ahead(const QVector3D& anchor,
                               const std::vector<QVector3D>& route) -> Motion;

struct Readiness {
  float slowest{0.0F};
  float worst_lag{0.0F};
  float turn_left{0.0F};
  // The longest any troop needs to walk one radian around the anchor.
  float seconds_per_radian{0.0F};
};

// The anchor waits for the troops that are behind, so the army closes up first
// and then moves as one body at the pace of its slowest troop.
[[nodiscard]] auto with_pace(Motion motion, const Readiness& readiness) -> Motion;

struct Course {
  Frame frame;
  std::vector<QVector3D> route;
  float goal_facing{0.0F};
};

[[nodiscard]] auto after(Course course, const Motion& motion, float seconds) -> Course;

// How far ahead of its place a troop may wait: no further than the shape still has
// to go, and not at all while it turns, because then the places sweep round.
[[nodiscard]] auto waiting_room(const Course& course) -> float;

// A troop ahead of its place waits for the shape to come up instead of walking
// back to it.
[[nodiscard]] auto waiting_place(const QVector3D& place,
                                 const QVector3D& troop,
                                 const QVector3D& heading,
                                 float room) -> QVector3D;

} // namespace Game::Formation::March
