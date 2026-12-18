#pragma once

#include <algorithm>
#include <cstdint>

namespace Render {

// Field expressions, in priority order at the point where a pose is selected.
// Scripted portraits own their expression and leave this channel disabled.
enum class FacialExpression : std::uint8_t {
  None,
  Rest,
  Focus,
  Effort,
  Alarm,
  Flinch,
  Breath,
  Smile,
};

// The third component of a rigged instance's role_meta was a binary team
// highlight. Keep that in bit 0. A float represents all 24 of these bits
// exactly on the uniform, texture-buffer and SSBO paths, without adding an
// instance attribute or a second animation stream. See character_motion.glsl.
class CharacterMotion {
public:
  constexpr CharacterMotion() noexcept = default;

  constexpr CharacterMotion(bool team,
                            FacialExpression expression,
                            float intensity,
                            float stride,
                            float phase) noexcept
      : m_bits(static_cast<std::uint32_t>(team) | (quantize(intensity, 63U) << 1U) |
               (static_cast<std::uint32_t>(expression) << 7U) |
               (quantize(stride, 63U) << 10U) | (quantize(phase, 255U) << 16U)) {}

  [[nodiscard]] constexpr auto packed() const noexcept -> float {
    return static_cast<float>(m_bits);
  }

  [[nodiscard]] constexpr auto expression() const noexcept -> FacialExpression {
    return static_cast<FacialExpression>((m_bits >> 7U) & 7U);
  }

private:
  [[nodiscard]] static constexpr auto
  quantize(float value, std::uint32_t limit) noexcept -> std::uint32_t {
    return value > 0.0F ? static_cast<std::uint32_t>(
                              std::min(value, 1.0F) * static_cast<float>(limit) + 0.5F)
                        : 0U;
  }
  std::uint32_t m_bits{0};
};

static_assert(sizeof(CharacterMotion) == sizeof(float));

} // namespace Render
