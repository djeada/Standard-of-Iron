#pragma once

#include <QVector2D>
#include <QVector4D>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>

namespace Render::Creature {

namespace Bpat {
struct LocalBonePose;
}

class BoneMask {
public:
  constexpr BoneMask() noexcept = default;
  constexpr explicit BoneMask(std::uint64_t bits) noexcept
      : m_bits(bits) {}

  [[nodiscard]] constexpr auto contains(std::size_t bone) const noexcept -> bool {
    return bone < 64U && ((m_bits >> bone) & 1ULL) != 0ULL;
  }

  [[nodiscard]] constexpr auto bits() const noexcept -> std::uint64_t { return m_bits; }

  [[nodiscard]] constexpr auto empty() const noexcept -> bool { return m_bits == 0ULL; }

  [[nodiscard]] static constexpr auto
  of(std::initializer_list<std::size_t> bones) -> BoneMask {
    std::uint64_t bits = 0ULL;
    for (const std::size_t bone : bones) {
      if (bone < 64U) {
        bits |= (1ULL << bone);
      }
    }
    return BoneMask{bits};
  }

private:
  std::uint64_t m_bits{0ULL};
};

struct SkeletonBlendProfile {
  BoneMask upper_body{};
  BoneMask arms{};
  BoneMask legs{};
  // A legs-only overlay inherits the action's pelvis. The rig can refit
  // its stride to that pelvis before we blend the local joint rotations.
  void (*fit_stride)(std::span<const Bpat::LocalBonePose> action,
                     std::span<Bpat::LocalBonePose> stride,
                     float ground_delta) noexcept {};
  // The floor in the composed pose's coordinates, with the Y coefficient one.
  void (*fit_feet)(std::span<Bpat::LocalBonePose> pose, QVector4D floor) noexcept {};
  // Bends the trunk over the hips, x to the side and y ahead. Whatever the
  // trunk carries goes with it; the hips and the legs stay.
  void (*bend_trunk)(std::span<Bpat::LocalBonePose> pose,
                     QVector2D degrees) noexcept {};
  // Turns the trunk over the hips about the upright, as a yaw.
  void (*turn_trunk)(std::span<Bpat::LocalBonePose> pose, float degrees) noexcept {};
};

} // namespace Render::Creature
