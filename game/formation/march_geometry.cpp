#include "march_geometry.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

#include "../util/planar_math.h"
#include "formation_assignment.h"
#include "formation_frame.h"

namespace Game::Formation::March {

namespace {

// A little speed in hand lets a troop that fell behind close up again.
constexpr float k_pace_share = 0.9F;

// The anchor goes at full pace while everyone is this close to his place, and
// only creeps once somebody is as far behind as the second distance.
constexpr float k_close_lag_metres = 1.0F;
constexpr float k_far_lag_metres = 16.0F;
constexpr float k_creep = 0.4F;

constexpr float k_wheel_share = 0.7F;
constexpr float k_settled_degrees = 0.1F;
constexpr float k_settled_metres = 0.02F;

constexpr float k_widest_wheel_degrees = 95.0F;
constexpr float k_disorder_weight = 2.5F;

auto flat(const QVector3D& v) -> QVector3D {
  return {v.x(), 0.0F, v.z()};
}

auto mean_of(const std::vector<QVector3D>& points) -> QVector3D {
  QVector3D sum;
  for (const auto& point : points) {
    sum += point;
  }
  return points.empty() ? sum : sum / static_cast<float>(points.size());
}

auto take_places(const MusterRequest& request,
                 const Frame& frame) -> std::vector<std::size_t> {
  std::vector<std::size_t> own(request.troops.size());
  std::iota(own.begin(), own.end(), 0U);
  if (request.keep_order) {
    return own;
  }
  std::vector<QVector3D> places;
  for (const auto& offset : request.offsets) {
    places.push_back(frame.place(offset));
  }
  return planning::nearest_places(request.troops, places, request.kinds);
}

auto effort_of(const MusterRequest& request, const Muster& muster) -> float {
  float const wheel = std::abs(Game::Systems::signed_yaw_delta(muster.frame.facing,
                                                               request.goal_facing)) *
                      planning::k_deg_to_rad;
  float effort = 0.0F;
  for (std::size_t i = 0; i < request.troops.size(); ++i) {
    auto const& offset = request.offsets[muster.place_of[i]];
    effort += flat(request.troops[i] - muster.frame.place(offset)).length() *
                  k_disorder_weight +
              offset.length() * wheel;
  }
  return effort;
}

} // namespace

auto Frame::place(const QVector3D& offset) const -> QVector3D {
  QVector3D const turned = planning::rotate_offset(offset, facing);
  return {anchor.x() + turned.x(), anchor.y(), anchor.z() + turned.z()};
}

auto frame_under(const std::vector<QVector3D>& troops,
                 const std::vector<QVector3D>& offsets,
                 float facing) -> Frame {
  return {mean_of(troops) - planning::rotate_offset(flat(mean_of(offsets)), facing),
          facing};
}

auto muster(const MusterRequest& request) -> Muster {
  std::vector<float> facings{request.goal_facing};
  if (request.facing_now.has_value()) {
    // Any flank of the present shape can become its front.
    for (float const quarter : {0.0F, 90.0F, 180.0F, 270.0F}) {
      facings.push_back(*request.facing_now + quarter);
    }
  }
  Muster best;
  float least_effort = std::numeric_limits<float>::max();
  for (float const facing : facings) {
    if (std::abs(Game::Systems::signed_yaw_delta(facing, request.goal_facing)) >
        k_widest_wheel_degrees) {
      continue;
    }
    Muster candidate{frame_under(request.troops, request.offsets, facing), {}};
    candidate.place_of = take_places(request, candidate.frame);
    float const effort = effort_of(request, candidate);
    if (effort < least_effort) {
      least_effort = effort;
      best = std::move(candidate);
    }
  }
  return best;
}

auto route_ahead(const QVector3D& anchor,
                 const std::vector<QVector3D>& route) -> Motion {
  Motion motion;
  QVector3D previous = flat(anchor);
  for (const auto& waypoint : route) {
    QVector3D const leg = flat(waypoint) - previous;
    motion.remaining += leg.length();
    if (motion.heading.isNull() && leg.length() > k_settled_metres) {
      motion.heading = leg.normalized();
    }
    previous = flat(waypoint);
  }
  return motion;
}

auto with_pace(Motion motion, const Readiness& readiness) -> Motion {
  float const closed_up = std::clamp((k_far_lag_metres - readiness.worst_lag) /
                                         (k_far_lag_metres - k_close_lag_metres),
                                     k_creep,
                                     1.0F);
  float const pace = readiness.slowest * k_pace_share * closed_up;
  bool const turning = std::abs(readiness.turn_left) > k_settled_degrees;
  bool const marching = motion.remaining > k_settled_metres;
  float const wheel = turning ? (marching ? k_wheel_share : 1.0F) : 0.0F;
  motion.speed = marching ? pace * (1.0F - wheel) : 0.0F;
  motion.turn_rate = k_pace_share * closed_up * wheel /
                     std::max(0.5F, readiness.seconds_per_radian) /
                     planning::k_deg_to_rad;
  return motion;
}

auto after(Course course, const Motion& motion, float seconds) -> Course {
  auto& [frame, route, goal_facing] = course;
  float stride = motion.speed * seconds;
  while (!route.empty()) {
    QVector3D const leg = flat(route.front() - frame.anchor);
    if (leg.length() > std::max(stride, k_settled_metres)) {
      frame.anchor += leg.normalized() * stride;
      break;
    }
    stride = std::max(0.0F, stride - leg.length());
    frame.anchor = route.front();
    route.erase(route.begin());
  }
  frame.facing = Game::Systems::turn_yaw_toward(
      frame.facing, goal_facing, motion.turn_rate * seconds);
  return course;
}

auto waiting_room(const Course& course) -> float {
  float const turn_left =
      Game::Systems::signed_yaw_delta(course.frame.facing, course.goal_facing);
  return std::abs(turn_left) > k_settled_degrees
             ? 0.0F
             : route_ahead(course.frame.anchor, course.route).remaining;
}

auto waiting_place(const QVector3D& place,
                   const QVector3D& troop,
                   const QVector3D& heading,
                   float room) -> QVector3D {
  float const ahead = QVector3D::dotProduct(flat(troop - place), heading);
  return place + heading * std::clamp(ahead, 0.0F, room);
}

} // namespace Game::Formation::March
