#include "minimap_fog_compositor.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "minimap_palette.h"
#include "minimap_utils.h"

namespace Game::Map::Minimap {

namespace {

constexpr int k_full = 256;
constexpr int k_whole = 128;
constexpr QRgb k_unknown = Palette::PLASTER.rgb();

// How a remembered place differs from one in sight.
constexpr float k_wash_grey = 0.05F;
constexpr float k_wash_plaster = 0.58F;
constexpr float k_wash_shade = 0.985F;

[[nodiscard]] auto remembered(QRgb premultiplied) -> QRgb {
  const QRgb painted = qUnpremultiply(premultiplied);
  Pigment wash{static_cast<float>(qRed(painted)),
               static_cast<float>(qGreen(painted)),
               static_cast<float>(qBlue(painted))};
  const float grey = 0.30F * wash.r + 0.59F * wash.g + 0.11F * wash.b;
  wash.lay({grey, grey, grey}, k_wash_grey);
  wash.lay(Palette::PLASTER, k_wash_plaster);
  wash.lay({}, 1.0F - k_wash_shade);
  const QRgb faded = wash.rgb();
  return qPremultiply(
      qRgba(qRed(faded), qGreen(faded), qBlue(faded), qAlpha(premultiplied)));
}

// `amount` of 256 parts of `over`.
[[nodiscard]] auto blend(QRgb under, QRgb over, int amount) -> QRgb {
  const auto part = [amount](int from, int to) {
    return from + ((to - from) * amount) / k_full;
  };
  return qRgba(part(qRed(under), qRed(over)),
               part(qGreen(under), qGreen(over)),
               part(qBlue(under), qBlue(over)),
               qAlpha(over));
}

} // namespace

void MinimapFogCompositor::reset() {
  *this = MinimapFogCompositor{};
}

auto MinimapFogCompositor::apply(const QImage& base_image,
                                 const VisibilityService::Snapshot& snapshot,
                                 QImage& fogged_image) -> bool {
  if (base_image.isNull()) {
    return false;
  }

  const bool valid_dimensions = snapshot.width > 0 && snapshot.height > 0;
  const std::size_t expected_cells = valid_dimensions
                                         ? static_cast<std::size_t>(snapshot.width) *
                                               static_cast<std::size_t>(snapshot.height)
                                         : 0U;
  if (!snapshot.initialized || !valid_dimensions ||
      snapshot.cells.size() != expected_cells) {
    return clear(base_image, fogged_image);
  }

  const bool image_stale = fogged_image.isNull() ||
                           fogged_image.size() != base_image.size() ||
                           fogged_image.format() != base_image.format();
  const bool land_stale =
      m_vis_width != snapshot.width || m_vis_height != snapshot.height;
  if (land_stale || image_stale || m_cells.empty() || !samples_fit(base_image)) {
    m_vis_width = snapshot.width;
    m_vis_height = snapshot.height;
    m_cells = snapshot.cells;
    m_snapshot_version = snapshot.version;
    repaint(base_image, fogged_image);
    return true;
  }
  if (snapshot.version == m_snapshot_version) {
    return false;
  }

  ++m_dirty_generation;
  if (m_dirty_generation == 0U) {
    std::fill(m_dirty_pixel_stamps.begin(), m_dirty_pixel_stamps.end(), 0U);
    m_dirty_generation = 1U;
  }

  m_dirty_pixels.clear();
  for (std::size_t cell = 0; cell < snapshot.cells.size(); ++cell) {
    if (snapshot.cells[cell] == m_cells[cell]) {
      continue;
    }
    for (std::uint32_t cursor = m_reverse_offsets[cell];
         cursor < m_reverse_offsets[cell + 1U];
         ++cursor) {
      const std::uint32_t pixel = m_reverse_pixels[cursor];
      if (m_dirty_pixel_stamps[pixel] != m_dirty_generation) {
        m_dirty_pixel_stamps[pixel] = m_dirty_generation;
        m_dirty_pixels.push_back(pixel);
      }
    }
  }

  m_cells = snapshot.cells;
  m_snapshot_version = snapshot.version;
  if (m_dirty_pixels.empty()) {
    return false;
  }

  if (m_dirty_pixels.size() * 3U >= m_samples.size()) {
    compose_all(base_image, fogged_image);
  } else {
    const auto img_width = static_cast<std::uint32_t>(base_image.width());
    const auto stride = static_cast<std::size_t>(fogged_image.bytesPerLine());
    const uchar* painted = base_image.constBits();
    uchar* fogged = fogged_image.bits();
    const auto base_stride = static_cast<std::size_t>(base_image.bytesPerLine());
    for (const std::uint32_t pixel : m_dirty_pixels) {
      const std::size_t y = pixel / img_width;
      const std::size_t x = pixel % img_width;
      reinterpret_cast<QRgb*>(fogged + y * stride)[x] = compose_pixel(
          pixel, reinterpret_cast<const QRgb*>(painted + y * base_stride)[x]);
    }
  }
  ++m_visibility_version;
  return true;
}

void MinimapFogCompositor::repaint(const QImage& base_image, QImage& fogged_image) {
  fogged_image = base_image.copy();
  if (m_cells.empty()) {
    return;
  }
  if (!samples_fit(base_image)) {
    rebuild_samples(base_image);
  }
  rebuild_remembered(base_image);
  compose_all(base_image, fogged_image);
  ++m_visibility_version;
}

auto MinimapFogCompositor::samples_fit(const QImage& base_image) const -> bool {
  const auto& orientation = MinimapOrientation::instance();
  return m_img_width == base_image.width() && m_img_height == base_image.height() &&
         m_cos == orientation.cos_yaw() && m_sin == orientation.sin_yaw() &&
         m_reverse_offsets.size() == m_cells.size() + 1U;
}

void MinimapFogCompositor::compose_all(const QImage& base_image,
                                       QImage& fogged_image) const {
  std::size_t pixel = 0;
  for (int y = 0; y < base_image.height(); ++y) {
    const auto* painted = reinterpret_cast<const QRgb*>(base_image.constScanLine(y));
    auto* fogged = reinterpret_cast<QRgb*>(fogged_image.scanLine(y));
    for (int x = 0; x < base_image.width(); ++x, ++pixel) {
      fogged[x] = compose_pixel(pixel, painted[x]);
    }
  }
}

auto MinimapFogCompositor::compose_pixel(std::size_t pixel,
                                         QRgb painted) const -> QRgb {
  const Sample& sample = m_samples[pixel];
  if (qAlpha(painted) == 0) {
    return painted;
  }
  // The edge of the map runs through some pixels.
  const QRgb unknown =
      qAlpha(painted) == 255
          ? k_unknown
          : qPremultiply(qRgba(
                qRed(k_unknown), qGreen(k_unknown), qBlue(k_unknown), qAlpha(painted)));

  int known = 0;
  int in_sight = 0;
  for (std::size_t i = 0; i < sample.cells.size(); ++i) {
    const std::uint8_t state = m_cells[static_cast<std::size_t>(sample.cells[i])];
    known += state != static_cast<std::uint8_t>(VisibilityState::Unseen)
                 ? sample.weights[i]
                 : 0;
    in_sight += state == static_cast<std::uint8_t>(VisibilityState::Visible)
                    ? sample.weights[i]
                    : 0;
  }
  if (known == 0) {
    return unknown;
  }

  // The weights add up to a whole. An edge is one pixel wide, however big a cell is.
  const auto sharpen = [this](int cover) {
    return std::clamp(
        ((cover * 2 - k_full / 2) * m_edge_gain) / k_full + k_full / 2, 0, k_full);
  };
  const QRgb seen = blend(m_remembered[pixel], painted, sharpen(in_sight));
  return blend(unknown, seen, sharpen(known));
}

auto MinimapFogCompositor::clear(const QImage& base_image,
                                 QImage& fogged_image) -> bool {
  if (base_image.isNull()) {
    return false;
  }

  if (m_visibility_version == 0 && !fogged_image.isNull() &&
      fogged_image.size() == base_image.size() &&
      fogged_image.format() == base_image.format()) {
    return false;
  }

  fogged_image = base_image.copy();
  m_visibility_version = 0;
  m_snapshot_version = 0;
  m_cells.clear();
  return true;
}

void MinimapFogCompositor::rebuild_remembered(const QImage& base_image) {
  m_remembered.clear();
  m_remembered.reserve(m_samples.size());
  for (int y = 0; y < base_image.height(); ++y) {
    const auto* painted = reinterpret_cast<const QRgb*>(base_image.constScanLine(y));
    for (int x = 0; x < base_image.width(); ++x) {
      m_remembered.push_back(remembered(painted[x]));
    }
  }
}

void MinimapFogCompositor::rebuild_samples(const QImage& base_image) {
  const int img_width = base_image.width();
  const int img_height = base_image.height();
  const int vis_width = m_vis_width;
  const int vis_height = m_vis_height;
  m_img_width = img_width;
  m_img_height = img_height;

  const auto& orientation = MinimapOrientation::instance();
  m_cos = orientation.cos_yaw();
  m_sin = orientation.sin_yaw();

  const auto pixel_count =
      static_cast<std::size_t>(img_width) * static_cast<std::size_t>(img_height);
  m_samples.assign(pixel_count, Sample{});

  const auto [extent_width, extent_height] = rotated_world_bounds(
      static_cast<float>(vis_width), static_cast<float>(vis_height));
  const float scale_x = extent_width / static_cast<float>(img_width);
  const float scale_y = extent_height / static_cast<float>(img_height);
  const float cells_per_pixel = std::max(scale_x, scale_y);

  // Between big cells the four samples are the neighbours of the pixel. Of small
  // cells many share a pixel, and the four are spread over its area.
  const float spread = std::max(1.0F, cells_per_pixel * 0.6F);
  m_edge_gain = static_cast<int>(
      std::lround(std::max(1.0F, 1.0F / cells_per_pixel) * static_cast<float>(k_full)));

  std::size_t index = 0;
  for (int y = 0; y < img_height; ++y) {
    const float rotated_y =
        (static_cast<float>(y) + 0.5F - static_cast<float>(img_height) * 0.5F) *
        scale_y;
    const auto* painted = reinterpret_cast<const QRgb*>(base_image.constScanLine(y));
    for (int x = 0; x < img_width; ++x, ++index) {
      if (qAlpha(painted[x]) == 0) {
        continue;
      }
      const float rotated_x =
          (static_cast<float>(x) + 0.5F - static_cast<float>(img_width) * 0.5F) *
          scale_x;
      const float vis_x =
          rotated_x * m_cos + rotated_y * m_sin + static_cast<float>(vis_width) * 0.5F;
      const float vis_y = -rotated_x * m_sin + rotated_y * m_cos +
                          static_cast<float>(vis_height) * 0.5F;
      Sample& sample = m_samples[index];
      const float left = std::floor((vis_x - 0.5F) / spread) * spread;
      const float top = std::floor((vis_y - 0.5F) / spread) * spread;
      const float fx = (vis_x - 0.5F - left) / spread;
      const float fy = (vis_y - 0.5F - top) / spread;
      const auto cell_at = [&](float cx, float cy) {
        const int column = std::clamp(static_cast<int>(cx), 0, vis_width - 1);
        const int line = std::clamp(static_cast<int>(cy), 0, vis_height - 1);
        return line * vis_width + column;
      };
      sample.cells = {cell_at(left, top),
                      cell_at(left + spread, top),
                      cell_at(left, top + spread),
                      cell_at(left + spread, top + spread)};
      constexpr auto k_weight_sum = static_cast<float>(k_whole);
      const auto right_part = static_cast<int>(std::lround(fx * k_weight_sum));
      const auto lower_part = static_cast<int>(std::lround(fy * k_weight_sum));
      const auto weight = [](int a, int b) {
        return (a * b) / k_whole;
      };
      const int lower_right = weight(right_part, lower_part);
      const int lower_left = lower_part - lower_right;
      const int upper_right = right_part - lower_right;
      sample.weights = {
          static_cast<std::uint8_t>(k_whole - lower_right - lower_left - upper_right),
          static_cast<std::uint8_t>(upper_right),
          static_cast<std::uint8_t>(lower_left),
          static_cast<std::uint8_t>(lower_right)};
    }
  }

  const std::size_t cell_count =
      static_cast<std::size_t>(vis_width) * static_cast<std::size_t>(vis_height);
  const auto for_each_cell = [](const Sample& sample, const auto& visit) {
    if (sample.weights == decltype(sample.weights){}) {
      return;
    }
    for (std::size_t i = 0; i < sample.cells.size(); ++i) {
      if (std::find(sample.cells.begin(),
                    sample.cells.begin() + static_cast<std::ptrdiff_t>(i),
                    sample.cells[i]) ==
          sample.cells.begin() + static_cast<std::ptrdiff_t>(i)) {
        visit(static_cast<std::size_t>(sample.cells[i]));
      }
    }
  };
  m_reverse_offsets.assign(cell_count + 1U, 0U);
  for (const Sample& sample : m_samples) {
    for_each_cell(sample, [&](std::size_t cell) { ++m_reverse_offsets[cell + 1U]; });
  }
  for (std::size_t cell = 1; cell < m_reverse_offsets.size(); ++cell) {
    m_reverse_offsets[cell] += m_reverse_offsets[cell - 1U];
  }
  m_reverse_pixels.resize(m_reverse_offsets.back());
  auto cursors = m_reverse_offsets;
  for (std::size_t pixel = 0; pixel < m_samples.size(); ++pixel) {
    for_each_cell(m_samples[pixel], [&](std::size_t cell) {
      m_reverse_pixels[cursors[cell]++] = static_cast<std::uint32_t>(pixel);
    });
  }
  m_dirty_pixel_stamps.assign(m_samples.size(), 0U);
  m_dirty_generation = 0;
  m_dirty_pixels.clear();
  m_dirty_pixels.reserve(m_samples.size() / 3U);
}

} // namespace Game::Map::Minimap
