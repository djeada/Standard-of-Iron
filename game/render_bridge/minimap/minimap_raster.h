#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace Game::Map::Minimap {

// How much of something there is at every pixel, mostly from 0 to 1.
// A layer costs nothing until something is painted on it.
class Coverage {
public:
  Coverage(int width, int height)
      : m_width(width)
      , m_height(height)
      , m_values(static_cast<std::size_t>(width)) {}

  [[nodiscard]] auto is_blank() const -> bool {
    return m_height > 1 && m_values.size() == static_cast<std::size_t>(m_width);
  }
  [[nodiscard]] auto width() const -> int { return m_width; }
  [[nodiscard]] auto height() const -> int { return m_height; }
  // For painting.
  [[nodiscard]] auto row(int y) -> float* {
    if (is_blank()) {
      m_values.resize(static_cast<std::size_t>(m_width) *
                      static_cast<std::size_t>(m_height));
    }
    return m_values.data() +
           static_cast<std::size_t>(y) * static_cast<std::size_t>(m_width);
  }
  [[nodiscard]] auto row(int y) const -> const float* {
    return m_values.data() + (is_blank() ? 0U
                                         : static_cast<std::size_t>(y) *
                                               static_cast<std::size_t>(m_width));
  }

  // Two passes give a round blur. One is quicker, good enough for a mask, and exact
  // on whole numbers, whatever part of a picture it is given.
  void soften(int radius, int passes = 2);
  // Rounds off corners and leaves one clean edge.
  void round_off(int radius);
  // A stroke with round ends. `strength` is what it leaves behind.
  void
  stroke(float x1, float y1, float x2, float y2, float width, float strength = 1.0F);

private:
  int m_width;
  int m_height;
  // All rows, or one row of noughts as long as the layer is blank.
  std::vector<float> m_values;
};

} // namespace Game::Map::Minimap
