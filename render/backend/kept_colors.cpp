#include "render/backend/kept_colors.h"

#include <algorithm>
#include <iterator>
#include <ranges>

namespace Render::GL {

void KeptColors::begin_frame(std::size_t most_texels) {
  // Two megabytes, which is room for some ten thousand people.
  constexpr std::size_t k_enough_texels = std::size_t{1} << 18U;
  m_most_texels = std::min(most_texels, k_enough_texels);
  if (!m_ran_out) {
    return;
  }
  m_ran_out = false;
  ++m_round;
  m_texels.clear();
  m_palettes.clear();
  m_places.forget_all();
}

auto KeptColors::find_or_add(const Palette& palette) -> std::optional<std::uint32_t> {
  const std::uint64_t key = PlaceTable::key_of(palette.get());
  const auto colors = palette->view();
  if (m_texels.size() + colors.size() > m_most_texels) {
    const auto place = m_places.find(key);
    m_ran_out = m_ran_out || !place;
    return place;
  }
  const auto place =
      m_places.find_or_add(key, static_cast<std::uint32_t>(m_texels.size()));
  if (place.is_new) {
    m_palettes.push_back(palette);
    std::ranges::transform(colors, std::back_inserter(m_texels), packed);
  }
  return place.at;
}

auto KeptColors::packed(const QVector3D& color) noexcept -> PoseTexel {
  // It stands in creature_data.glsl as well.
  constexpr float k_brightest_color = 4.0F;
  const auto share = [](float value) {
    return static_cast<std::uint16_t>(
        std::clamp(value / k_brightest_color, 0.0F, 1.0F) * 65535.0F + 0.5F);
  };
  return {share(color.x()), share(color.y()), share(color.z()), 0U};
}

} // namespace Render::GL
