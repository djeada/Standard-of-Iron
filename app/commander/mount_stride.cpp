#include "app/commander/mount_stride.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

#include "animation/elephant_motion_manifest.h"
#include "animation/horse_gait_manifest.h"
#include "game/core/commander_ride.h"

namespace App::Core {

namespace {

using Engine::Core::Mount;
using Engine::Core::MountKind;

// Where in the stride its feet come down. A walk is even, a canter has three beats and
// a rest, and in a gallop all four follow at once before it flies.
constexpr std::array k_walk{0.0F, 0.25F, 0.50F, 0.75F};
constexpr std::array k_canter{0.0F, 0.19F, 0.38F};
constexpr std::array k_gallop{0.0F, 0.12F, 0.26F, 0.38F};

auto footfalls(MountKind kind, float speed) -> std::span<const float> {
  using Gait = Animation::HorseGaitType;
  auto const gait =
      kind == MountKind::Horse ? Animation::horse_gait_for_speed(speed) : Gait::Walk;
  if (gait == Gait::Gallop) {
    return k_gallop;
  }
  return gait == Gait::Trot || gait == Gait::Canter ? std::span<const float>(k_canter)
                                                    : std::span<const float>(k_walk);
}

} // namespace

auto stride_seconds(const Mount& mount, float speed) -> float {
  return mount.kind == MountKind::Elephant
             ? Animation::elephant_cycle_seconds_for_speed(speed / mount.scale,
                                                           mount.build().runs_at(speed))
             : Animation::horse_cycle_seconds_for_speed(speed);
}

auto MountStride::advance(const Mount& mount, float speed, float dt) -> bool {
  constexpr float k_stands = 0.25F;
  if (speed < k_stands || dt <= 0.0F) {
    halt();
    return false;
  }
  float const from = m_phase;
  float const to = from + (dt / stride_seconds(mount, speed));
  m_phase = to - std::floor(to);
  return std::ranges::any_of(footfalls(mount.kind, speed), [&](float beat) {
    return (beat > from && beat <= to) || beat + 1.0F <= to;
  });
}

auto MountStride::pull(float stroke) -> bool {
  bool const goes_in = stroke < m_phase;
  m_phase = stroke;
  return goes_in;
}

} // namespace App::Core
