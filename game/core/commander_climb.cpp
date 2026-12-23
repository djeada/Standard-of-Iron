#include "commander_climb.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <numbers>

#include "commander_flight.h"
#include "simulation_timing.h"

namespace Engine::Core {
namespace {

using Animation::PoseVec3;
using Animation::traversal_path;
using Animation::traversal_rise;
using Animation::TraversalMove;
using Climb = CommanderClimbComponent;

// What he runs up a face with, from what he ran at it with, and what is left
// of that when his hand takes the hold.
constexpr float k_run_up_share = 0.75F;
constexpr float k_run_up_slowest = 3.0F;
constexpr float k_run_up_fastest = 4.6F;
constexpr float k_run_up_left = 1.0F;

// Hand over hand he gains most in the middle of a pull and least while the
// other hand reaches, when he goes no faster than the run up the wall ended.
constexpr float k_climb_speed = 1.8F;
constexpr float k_surge = 1.0F - (k_run_up_left / k_climb_speed);

constexpr float k_mantle_seconds = 0.62F;
// From here on his chest is over the edge and there is no falling back.
constexpr float k_over_the_edge = 0.34F;
// He crouches on a parapet for a moment before he drops behind it.
constexpr float k_on_the_parapet = 0.80F;
constexpr float k_parapet_drop = 0.25F;
constexpr float k_parapet_hop = 0.9F;

constexpr float k_vault_slowest = 3.2F;
constexpr float k_vault_fastest = 7.0F;
constexpr float k_vault_committed = 0.30F;

// A leap from another wall: farther than his arms reach he jumps for it, and
// comes to it a little higher than he left.
constexpr float k_arms_reach = 0.95F;
constexpr float k_leap_speed = 5.2F;
constexpr float k_leap_gain = 0.35F;
constexpr float k_leap_sink = 0.80F;

// He joins the path of the move from wherever and however fast he came.
constexpr float k_join_seconds = 0.16F;
constexpr float k_last_of_a_leap = 0.02F;

auto eased(float value, float from, float to) -> float {
  float const t = std::clamp((value - from) / (to - from), 0.0F, 1.0F);
  return t * t * (3.0F - (2.0F * t));
}

auto lean_of(const Climb& climb) -> float {
  return std::asin(std::clamp(-climb.into.y(), 0.0F, 1.0F));
}

// A spot given in his own metres from the edge, on a face that leans back.
auto place(const Climb& climb, PoseVec3 at, float scale, float lean) -> QVector3D {
  float const c = std::cos(lean);
  float const s = std::sin(lean);
  return climb.lip + (climb.inward() * (((at.y * s) + (at.z * c)) * scale)) +
         QVector3D(0.0F, ((at.y * c) - (at.z * s)) * scale, 0.0F);
}

// One stretch of the way: a move played from one phase to another. The climb
// goes through as many cycles as it takes and is counted from the last one.
struct Stage {
  TraversalMove move{TraversalMove::None};
  float from{0.0F};
  float to{1.0F};
  float seconds{0.0F};
  // How far below the edge the hold is that the move ends on.
  float below{0.0F};
};

struct Plan {
  std::array<Stage, 5> stages{};
  std::size_t count{0};
  float speed{0.0F};

  void add(const Stage& stage) { stages[count++] = stage; }
  [[nodiscard]] auto seconds() const -> float {
    float total = 0.0F;
    for (std::size_t i = 0; i < count; ++i) {
      total += stages[i].seconds;
    }
    return total;
  }
  // It ends together with a tick, so that he runs on without missing a beat.
  void end_on_a_tick() {
    constexpr auto tick = static_cast<float>(Timing::k_tick_seconds);
    float const total = seconds();
    stages[count - 1].seconds += (std::ceil(total / tick) * tick) - total;
  }
};

// Where in the pull-up his feet are `height` below the edge.
auto mantle_phase_at(float height) -> float {
  float low = 0.0F;
  float high = 0.90F;
  for (int i = 0; i < 12; ++i) {
    float const middle = 0.5F * (low + high);
    (traversal_path(TraversalMove::Mantle, middle).y < -height ? low : high) = middle;
  }
  return low;
}

auto run_up_speed(const Plan& plan) -> float {
  return std::clamp(plan.speed, k_run_up_slowest, k_run_up_fastest);
}

auto drop_seconds(float height) -> float {
  constexpr float g = k_commander_fall_gravity_mps2;
  return (k_parapet_hop +
          std::sqrt((k_parapet_hop * k_parapet_hop) + (2.0F * g * height))) /
         g;
}

// How far behind the edge he comes down.
auto room_behind(const Climb& climb) -> float {
  return QVector3D::dotProduct(climb.to - climb.lip, climb.inward());
}

// Behind the edge the swing is as long as there is room for it.
auto vault_path(const Climb& climb, float phase, float scale) -> PoseVec3 {
  auto at = traversal_path(TraversalMove::Vault, phase);
  if (at.z > 0.0F) {
    at.z *= room_behind(climb) / (traversal_path(TraversalMove::Vault, 1.0F).z * scale);
  }
  return at;
}

// He goes over at the pace he came with, however wide the thing is, and never
// quicker than he swings.
auto plan_vault(const Climb& climb, float scale) -> Plan {
  Plan plan;
  float const start = traversal_path(TraversalMove::Vault, 0.0F).z;
  float const end = traversal_path(TraversalMove::Vault, 1.0F).z;
  float const length = end - start;
  float const over = -start / length;
  float const from = std::clamp(
      ((-climb.distance() / scale) - start) / length, 0.0F, k_vault_committed);
  float const pace = std::clamp(QVector3D::dotProduct(climb.arrival, climb.inward()),
                                k_vault_slowest,
                                k_vault_fastest);
  plan.add({.move = TraversalMove::Vault,
            .from = from,
            .to = over,
            .seconds = (over - from) * length * scale / pace});
  plan.add({.move = TraversalMove::Vault,
            .from = over,
            .seconds = std::max(room_behind(climb), end * scale) / pace});
  plan.end_on_a_tick();
  return plan;
}

// A leap if the face is out of reach, a run up it to the first hold, as many
// pulls as are left, always with the same hand last, and over the edge.
auto plan_climb(const Climb& climb, float scale) -> Plan {
  if (climb.is_vault()) {
    return plan_vault(climb, scale);
  }
  Plan plan;
  float const hang = -traversal_path(TraversalMove::Mantle, 0.0F).y;
  float const distance = climb.distance();
  auto const along =
      QVector3D::crossProduct(climb.inward(), QVector3D(0.0F, 1.0F, 0.0F));
  float const flight =
      std::hypot(distance, QVector3D::dotProduct(climb.lip - climb.from, along));
  float drop = climb.lip.y() - climb.from.y();
  plan.speed =
      std::max(k_run_up_share * std::hypot(climb.arrival.x(), climb.arrival.z()),
               climb.arrival.y());
  if (flight > k_arms_reach) {
    float const seconds = std::clamp(flight / k_leap_speed, 0.45F, 1.0F);
    drop = std::clamp(hang * scale, drop - k_leap_gain, drop + k_leap_sink);
    plan.speed = k_run_up_share * distance / seconds;
    plan.add({.move = TraversalMove::Leap, .seconds = seconds});
  }
  float const height = drop / (scale * std::cos(lean_of(climb)));
  float const left = height - hang;
  if (left > 0.0F) {
    float const run = traversal_rise(TraversalMove::WallRun);
    float const cycle = traversal_rise(TraversalMove::Climb);
    // A little over the length of the run is made up as he leaves the ground.
    constexpr float k_stretch = 1.08F;
    float const cycles = std::ceil(std::max(0.0F, (left - (k_stretch * run)) / cycle));
    float const up = std::min(left - (cycles * cycle), run);
    plan.add({.move = TraversalMove::WallRun,
              .from = 1.0F - (up / run),
              .seconds = 2.0F * up * scale / (run_up_speed(plan) + k_run_up_left),
              .below = cycles * cycle});
    if (cycles > 0.0F) {
      plan.add({.move = TraversalMove::Climb,
                .from = -cycles,
                .to = 0.0F,
                .seconds = cycles * cycle * scale / k_climb_speed});
    }
  }
  float const caught = left > 0.0F ? 0.0F : mantle_phase_at(height);
  float const parapet = climb.lip.y() - climb.to.y();
  bool const drops = parapet > k_parapet_drop;
  float const end = drops ? k_on_the_parapet : 1.0F;
  plan.add({.move = TraversalMove::Mantle,
            .from = caught,
            .to = end,
            .seconds = (end - caught) * k_mantle_seconds});
  if (drops) {
    float const crouched = traversal_path(TraversalMove::Mantle, end).y * scale;
    plan.add({.move = TraversalMove::Hop,
              .from = 0.5F,
              .seconds = drop_seconds(parapet + crouched)});
  }
  plan.end_on_a_tick();
  return plan;
}

// How far through a stage he is, by how a body gains height in it.
auto gone(const Plan& plan, const Stage& stage, float t) -> float {
  if (stage.move == TraversalMove::WallRun) {
    float const first = run_up_speed(plan);
    float const share = 2.0F * first / (first + k_run_up_left);
    return (share * t) - ((share - 1.0F) * t * t);
  }
  if (stage.move == TraversalMove::Climb) {
    constexpr float k_turn = 2.0F * std::numbers::pi_v<float>;
    float const pulls = 2.0F * (stage.to - stage.from);
    return t - (k_surge * std::sin(k_turn * pulls * t) / (k_turn * pulls));
  }
  return t;
}

struct Spot {
  TraversalMove move{TraversalMove::None};
  float phase{0.0F};
  QVector3D feet;
  float lean{0.0F};
};

auto spot_in(const Climb& climb,
             const Plan& plan,
             std::size_t index,
             float t,
             float scale) -> Spot {
  auto const& stage = plan.stages[index];
  float const phase =
      std::lerp(stage.from, stage.to, gone(plan, stage, std::clamp(t, 0.0F, 1.0F)));
  Spot spot{.move = stage.move, .phase = phase, .feet = climb.from};
  float const seconds = t * stage.seconds;
  if (stage.move == TraversalMove::Leap) {
    // Thrown so that he meets the wall exactly where he goes on from there.
    auto const caught = spot_in(climb, plan, index + 1, 0.0F, scale).feet;
    constexpr float g = k_commander_gravity_mps2;
    spot.feet = climb.from + ((caught - climb.from) * t) +
                QVector3D(0.0F, 0.5F * g * seconds * (stage.seconds - seconds), 0.0F);
    return spot;
  }
  if (stage.move == TraversalMove::Hop) {
    auto const crouched = spot_in(climb, plan, index - 1, 1.0F, scale).feet;
    spot.feet = crouched + ((climb.to - crouched) * t);
    spot.feet.setY(
        crouched.y() +
        (seconds * (k_parapet_hop - (0.5F * k_commander_fall_gravity_mps2 * seconds))));
    return spot;
  }
  spot.lean = lean_of(climb);
  if (stage.move == TraversalMove::Mantle) {
    spot.lean *= 1.0F - eased(phase, 0.30F, 0.70F);
  }
  bool const vault = stage.move == TraversalMove::Vault;
  auto const path_at = [&](float at) {
    return vault ? vault_path(climb, at, scale) : traversal_path(stage.move, at);
  };
  auto path = path_at(phase);
  path.y -= stage.below;
  spot.feet = place(climb, path, scale, spot.lean);
  if (stage.move == TraversalMove::Climb) {
    spot.phase -= std::floor(spot.phase);
  }
  // What the drawn end of the move is short of his footing is made up between
  // his hands coming free and his weight coming down.
  bool const last = index + 1 == plan.count;
  if (last && (stage.move == TraversalMove::Mantle || vault)) {
    auto const end = place(climb, path_at(1.0F), scale, 0.0F);
    spot.feet += (climb.to - end) *
                 (vault ? eased(phase, 0.52F, 0.85F) : eased(phase, 0.62F, 0.97F));
  }
  return spot;
}

auto spot_at(const Climb& climb, const Plan& plan, float elapsed, float scale) -> Spot {
  std::size_t index = 0;
  while (index + 1 < plan.count && elapsed >= plan.stages[index].seconds) {
    elapsed -= plan.stages[index].seconds;
    ++index;
  }
  float const seconds = std::max(plan.stages[index].seconds, 1.0e-4F);
  return spot_in(climb, plan, index, std::min(elapsed / seconds, 1.0F), scale);
}

// How far he is still from the path of his hands and feet once he came to it
// at `where` with `speed`. His arms and legs take up the difference.
auto off_the_path(const Climb& climb,
                  const Plan& plan,
                  float joined,
                  const QVector3D& where,
                  const QVector3D& speed,
                  float scale) -> QVector3D {
  float const since = climb.elapsed - joined;
  if (since < 0.0F || since >= k_join_seconds) {
    return {};
  }
  constexpr float k_tick = 1.0F / 240.0F;
  auto const start = spot_at(climb, plan, joined, scale).feet;
  auto const pace =
      (spot_at(climb, plan, joined + k_tick, scale).feet - start) / k_tick;
  float const t = since / k_join_seconds;
  float const back = (1.0F - t) * (1.0F - t);
  return ((where - start) * (back * (1.0F + (2.0F * t)))) +
         ((speed - pace) * (since * back));
}

} // namespace

auto ClimbMoment::can_let_go() const -> bool {
  switch (move) {
  case TraversalMove::Leap:
  case TraversalMove::WallRun:
  case TraversalMove::Climb:
    return true;
  case TraversalMove::Mantle:
    return phase < k_over_the_edge;
  case TraversalMove::Vault:
    return phase < k_vault_committed;
  default:
    return false;
  }
}

auto climb_moment(const CommanderClimbComponent& climb, float scale) -> ClimbMoment {
  auto const plan = plan_climb(climb, scale);
  auto const spot = spot_at(climb, plan, climb.elapsed, scale);
  auto const& leap = plan.stages.front();
  bool const leaps = leap.move == TraversalMove::Leap;
  float const hang = -traversal_path(TraversalMove::Mantle, 0.0F).y * scale;
  ClimbMoment now{.move = spot.move,
                  .phase = spot.phase,
                  .feet = spot.feet,
                  .lean = spot.lean * 180.0F / std::numbers::pi_v<float>,
                  .seconds_on = climb.elapsed - (leaps ? leap.seconds : 0.0F),
                  .out_of_reach = std::max(0.0F, climb.lip.y() - spot.feet.y() - hang),
                  .seconds_left = std::max(0.0F, plan.seconds() - climb.elapsed)};
  if (leaps) {
    auto const caught = spot_in(climb, plan, 0, 1.0F, scale).feet;
    auto const speed =
        (caught - spot_in(climb, plan, 0, 1.0F - k_last_of_a_leap, scale).feet) /
        (k_last_of_a_leap * leap.seconds);
    now.feet += off_the_path(climb, plan, leap.seconds, caught, speed, scale);
  } else {
    now.feet += off_the_path(climb, plan, 0.0F, climb.from, climb.arrival, scale);
  }
  return now;
}

auto climb_velocity(const CommanderClimbComponent& climb, float scale) -> QVector3D {
  constexpr float k_tick = 1.0F / 120.0F;
  auto const plan = plan_climb(climb, scale);
  float const now = std::clamp(climb.elapsed, k_tick, plan.seconds());
  return (spot_at(climb, plan, now, scale).feet -
          spot_at(climb, plan, now - k_tick, scale).feet) /
         k_tick;
}

auto climb_reach(TraversalMove move, float scale) -> float {
  return traversal_path(move, 1.0F).z * scale;
}

} // namespace Engine::Core
