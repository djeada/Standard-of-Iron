#pragma once

#include <QImage>

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

#include "../../map/visibility_service.h"

namespace Game::Map::Minimap {

// Works on premultiplied pictures, clear where there is no map.
//
// Land in sight shows the picture as it was painted, land that is only remembered
// a thin wash of it, and unknown land bare plaster.
class MinimapFogCompositor {
public:
  void reset();

  [[nodiscard]] auto apply(const QImage& base_image,
                           const VisibilityService::Snapshot& snapshot,
                           QImage& fogged_image) -> bool;

  [[nodiscard]] auto clear(const QImage& base_image, QImage& fogged_image) -> bool;

  // The same knowledge of the land over a new picture of it, of any size.
  void repaint(const QImage& base_image, QImage& fogged_image);

  [[nodiscard]] auto version() const -> std::uint64_t { return m_visibility_version; }

private:
  struct Sample {
    std::array<int, 4> cells{};
    // Nothing but noughts where there is no map.
    std::array<std::uint8_t, 4> weights{};
  };

  [[nodiscard]] auto samples_fit(const QImage& base_image) const -> bool;
  void rebuild_samples(const QImage& base_image);
  void rebuild_remembered(const QImage& base_image);
  void compose_all(const QImage& base_image, QImage& fogged_image) const;
  [[nodiscard]] auto compose_pixel(std::size_t pixel, QRgb painted) const -> QRgb;

  std::uint64_t m_visibility_version = 0;
  std::uint64_t m_snapshot_version = 0;
  // What the player knows, as last drawn.
  std::vector<std::uint8_t> m_cells;
  int m_vis_width = 0;
  int m_vis_height = 0;
  int m_img_width = 0;
  int m_img_height = 0;
  float m_cos = std::numeric_limits<float>::quiet_NaN();
  float m_sin = std::numeric_limits<float>::quiet_NaN();
  int m_edge_gain = 256;
  std::vector<Sample> m_samples;
  std::vector<QRgb> m_remembered;
  std::vector<std::uint32_t> m_reverse_offsets;
  std::vector<std::uint32_t> m_reverse_pixels;
  std::vector<std::uint32_t> m_dirty_pixel_stamps;
  std::vector<std::uint32_t> m_dirty_pixels;
  std::uint32_t m_dirty_generation = 0;
};

} // namespace Game::Map::Minimap
