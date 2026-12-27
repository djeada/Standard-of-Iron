#include "minimap_raster.h"

namespace Game::Map::Minimap {

namespace {

// The sum of the values within `radius` of each place in a line.
void running_sum(const float* from, float* to, int count, int radius) {
  const auto at = [&](int i) {
    return from[std::clamp(i, 0, count - 1)];
  };
  float sum = 0.0F;
  for (int i = -radius; i <= radius; ++i) {
    sum += at(i);
  }
  for (int i = 0; i < count; ++i) {
    to[i] = sum;
    sum += at(i + radius + 1) - at(i - radius);
  }
}

} // namespace

void Coverage::soften(int radius, int passes) {
  if (radius < 1 || is_blank()) {
    return;
  }
  const auto side = static_cast<float>(2 * radius + 1);
  const float share = 1.0F / (side * side);
  std::vector<float> rows(m_values.size());
  std::vector<float> sums(static_cast<std::size_t>(m_width));
  const auto summed_row = [&](int y) {
    return rows.data() + static_cast<std::size_t>(std::clamp(y, 0, m_height - 1)) *
                             static_cast<std::size_t>(m_width);
  };
  for (int pass = 0; pass < passes; ++pass) {
    for (int y = 0; y < m_height; ++y) {
      running_sum(row(y), summed_row(y), m_width, radius);
    }
    // Columns, by keeping the running sums of a whole row at a time.
    std::fill(sums.begin(), sums.end(), 0.0F);
    for (int y = -radius; y <= radius; ++y) {
      const float* values = summed_row(y);
      for (int x = 0; x < m_width; ++x) {
        sums[static_cast<std::size_t>(x)] += values[x];
      }
    }
    for (int y = 0; y < m_height; ++y) {
      float* out = row(y);
      const float* entering = summed_row(y + radius + 1);
      const float* leaving = summed_row(y - radius);
      for (int x = 0; x < m_width; ++x) {
        float& sum = sums[static_cast<std::size_t>(x)];
        out[x] = sum * share;
        sum += entering[x] - leaving[x];
      }
    }
  }
}

void Coverage::round_off(int radius) {
  if (is_blank()) {
    return;
  }
  soften(radius);
  const float sharpness = std::max(1.5F, static_cast<float>(radius) * 1.6F);
  for (float& value : m_values) {
    value = std::clamp((value - 0.5F) * sharpness + 0.5F, 0.0F, 1.0F);
  }
}

void Coverage::stroke(
    float x1, float y1, float x2, float y2, float width, float strength) {
  const float dx = x2 - x1;
  const float dy = y2 - y1;
  const float length_sq = dx * dx + dy * dy;
  const float length = std::sqrt(length_sq);
  const float half = width * 0.5F;
  const float reach = half + 1.0F;
  const int top = std::max(0, static_cast<int>(std::floor(std::min(y1, y2) - reach)));
  const int bottom =
      std::min(m_height - 1, static_cast<int>(std::ceil(std::max(y1, y2) + reach)));
  const bool steep_enough = std::abs(dy) > 0.01F;
  const float side = steep_enough ? reach * length / std::abs(dy) : 0.0F;

  for (int y = top; y <= bottom; ++y) {
    const float py = static_cast<float>(y) + 0.5F;
    float from = std::min(x1, x2) - reach;
    float to = std::max(x1, x2) + reach;
    if (steep_enough) {
      const float centre = x1 + (py - y1) * dx / dy;
      from = std::max(from, centre - side - reach);
      to = std::min(to, centre + side + reach);
    }
    const int left = std::max(0, static_cast<int>(std::floor(from)));
    const int right = std::min(m_width - 1, static_cast<int>(std::ceil(to)));
    float* out = row(y);
    for (int x = left; x <= right; ++x) {
      const float px = static_cast<float>(x) + 0.5F;
      const float along =
          length_sq > 1.0e-6F
              ? std::clamp(((px - x1) * dx + (py - y1) * dy) / length_sq, 0.0F, 1.0F)
              : 0.0F;
      const float distance = std::hypot(px - x1 - dx * along, py - y1 - dy * along);
      const float cover = std::clamp(half + 0.5F - distance, 0.0F, 1.0F) * strength;
      out[x] = std::max(out[x], cover);
    }
  }
}

} // namespace Game::Map::Minimap
