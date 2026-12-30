#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "render/frame/role_color_palette.h"
#include "render/geom/packed_pose.h"
#include "render/math/place_table.h"

namespace Render::GL {

// The colors of everybody seen lately, one palette after the other. Nobody changes
// clothes, so the graphics card keeps them and a frame sends only those it shows for
// the first time. For an army they were a fifth of all that a frame had to send.
class KeptColors {
public:
  using Palette = std::shared_ptr<const RoleColorPalette>;

  // Goes on with what is there, unless somebody found no room in the last frame. Then
  // it starts over, with those who are in sight now.
  void begin_frame(std::size_t most_texels);

  // The texel its first color is in, or nothing when there is no room left for it.
  [[nodiscard]] auto
  find_or_add(const Palette& palette) -> std::optional<std::uint32_t>;

  // More are added at the end, until it starts over and the round changes.
  [[nodiscard]] auto texels() const noexcept -> std::span<const PoseTexel> {
    return m_texels;
  }
  [[nodiscard]] auto most_texels() const noexcept -> std::size_t {
    return m_most_texels;
  }
  [[nodiscard]] auto round() const noexcept -> std::uint32_t { return m_round; }

  // Each channel as a share of the brightest one there can be.
  [[nodiscard]] static auto packed(const QVector3D& color) noexcept -> PoseTexel;

private:
  std::vector<PoseTexel> m_texels;
  // Keeps them alive, or a new one could turn up at the address of an old one.
  std::vector<Palette> m_palettes;
  PlaceTable m_places;
  std::size_t m_most_texels{0};
  std::uint32_t m_round{0};
  bool m_ran_out{true};
};

} // namespace Render::GL
