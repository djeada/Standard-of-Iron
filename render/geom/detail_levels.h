#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Render::GL {

// One version of a model: a stretch of its index list, and how far its surface may be
// off the finest version, in the units the model is made in.
struct DetailLevel {
  std::uint32_t first_index{0};
  std::uint32_t index_count{0};
  // The first so many of them belong to closed shapes, whose backs nobody can see.
  std::uint32_t closed_count{0};
  float error{0.0F};

  auto operator==(const DetailLevel&) const -> bool = default;
};

// Every model carries coarser versions of itself, made together with it. Whoever draws
// it says how far off nobody can tell, and gets the coarsest version that is good
// enough. That works alike for houses, trees and props, in the picture and in the
// shadow maps, so that no kind of object needs a rule of its own.
class DetailLevels {
public:
  static constexpr std::size_t k_most = 9;

  DetailLevels() = default;
  explicit DetailLevels(std::uint32_t index_count) noexcept
      : m_count(1U) {
    m_levels.front().index_count = index_count;
  }
  // The finest first.
  explicit DetailLevels(std::span<const DetailLevel> levels) noexcept {
    for (const DetailLevel& level : levels) {
      add_coarser(level);
    }
  }

  auto operator==(const DetailLevels&) const -> bool = default;

  void add_coarser(const DetailLevel& level) noexcept {
    if (m_count < k_most) {
      m_levels[m_count++] = level;
    }
  }

  [[nodiscard]] auto count() const noexcept -> std::size_t { return m_count; }

  [[nodiscard]] auto
  operator[](std::size_t level) const noexcept -> const DetailLevel& {
    return m_levels[level];
  }

  [[nodiscard]] auto all() const noexcept -> std::span<const DetailLevel> {
    return {m_levels.data(), m_count};
  }

  // The coarsest version that is no further off than `error`.
  [[nodiscard]] auto within(float error) const noexcept -> std::size_t {
    std::size_t level = m_count > 0U ? m_count - 1U : 0U;
    while (level > 0U && !(m_levels[level].error <= error)) {
      --level;
    }
    return level;
  }

private:
  std::array<DetailLevel, k_most> m_levels{};
  std::size_t m_count{0};
};

} // namespace Render::GL
