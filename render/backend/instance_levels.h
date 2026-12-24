#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "render/geom/detail_levels.h"

namespace Render::GL::BackendPipelines {

// Puts the instances of a model that are drawn in the same version of it next to each
// other, so that every version takes one draw.
template <typename Instance>
class InstanceLevels {
public:
  // `level_of` says which version an instance is drawn in. Where the order of the
  // instances matters they all get the finest one any of them needs.
  template <typename LevelOf>
  auto sort(std::span<const Instance> instances,
            const LevelOf& level_of,
            bool keep_order = false) -> std::span<const Instance> {
    m_count.fill(0U);
    m_level.resize(instances.size());
    for (std::size_t i = 0; i < instances.size(); ++i) {
      m_level[i] = static_cast<std::uint8_t>(level_of(instances[i]));
      ++m_count[m_level[i]];
    }
    const auto finest = static_cast<std::size_t>(
        std::find_if(m_count.begin(), m_count.end(), [](auto n) { return n > 0U; }) -
        m_count.begin());
    if (keep_order && finest < m_count.size()) {
      m_count.fill(0U);
      m_count[finest] = instances.size();
    }
    if (finest == m_count.size() || m_count[finest] == instances.size()) {
      return instances;
    }
    std::array<std::size_t, DetailLevels::k_most> next{};
    for (std::size_t level = 1; level < next.size(); ++level) {
      next[level] = next[level - 1U] + m_count[level - 1U];
    }
    m_sorted.resize(instances.size());
    for (std::size_t i = 0; i < instances.size(); ++i) {
      m_sorted[next[m_level[i]]++] = instances[i];
    }
    return m_sorted;
  }

  // Calls `draw(level, first, count)` for every version there are instances of.
  template <typename Draw>
  void each(const Draw& draw) const {
    std::size_t first = 0;
    for (std::size_t level = 0; level < m_count.size(); ++level) {
      if (m_count[level] > 0U) {
        draw(level, first, m_count[level]);
        first += m_count[level];
      }
    }
  }

private:
  std::array<std::size_t, DetailLevels::k_most> m_count{};
  std::vector<std::uint8_t> m_level;
  std::vector<Instance> m_sorted;
};

} // namespace Render::GL::BackendPipelines
