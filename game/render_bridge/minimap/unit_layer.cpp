#include "unit_layer.h"

#include <QPainter>
#include <QPen>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <tuple>

#include "minimap_utils.h"

namespace Game::Map::Minimap {

namespace {

constexpr float k_troop_radius = 2.0F;
constexpr float k_troop_rim = 1.0F;
constexpr float k_selected_rim = 1.9F;
constexpr float k_troop_shadow = 0.9F;
// Beyond this many troops their dots shrink, down to the given share.
constexpr float k_crowd = 180.0F;
constexpr float k_crowd_full = 1400.0F;
constexpr float k_crowd_scale = 0.68F;

constexpr float k_capture_ring_radius = k_place_half + 3.0F;
constexpr float k_capture_ring_width = 2.0F;
constexpr int k_arc_units_per_degree = 16;
constexpr int k_arc_top = 90 * k_arc_units_per_degree;
constexpr int k_full_circle_degrees = 360;

constexpr float k_troop_reach = k_troop_radius + k_selected_rim + k_troop_shadow + 3.0F;
constexpr float k_stronghold_reach =
    k_capture_ring_radius + k_capture_ring_width + 2.0F;
// The side of a tile of the building picture, in stroke units.
constexpr float k_tile = 20.0F;

[[nodiscard]] auto mix_signature(std::uint64_t seed,
                                 std::uint64_t value) -> std::uint64_t {
  seed ^= value + 0x9E3779B97F4A7C15ULL + (seed << 6U) + (seed >> 2U);
  return seed;
}

[[nodiscard]] auto pair_of(float first, float second) -> std::uint64_t {
  return (static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(first)) << 32U) |
         std::bit_cast<std::uint32_t>(second);
}

// Own troops are round, allies square, foes stand on their point.
[[nodiscard]] auto
troop_sprite(MarkSide side, float radius, const QColor& color) -> QImage {
  const bool foe = side == MarkSide::Foe;
  const float reach = foe ? radius * 1.3F : radius;
  const int half = static_cast<int>(std::ceil(reach));
  QImage sprite(2 * half + 1, 2 * half + 1, QImage::Format_ARGB32_Premultiplied);
  sprite.fill(Qt::transparent);
  QPainter painter(&sprite);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setPen(Qt::NoPen);
  painter.setBrush(color);
  const QPointF centre(half + 0.5, half + 0.5);
  if (foe) {
    const auto r = static_cast<qreal>(reach);
    const std::array<QPointF, 4> points{centre + QPointF(0.0, -r),
                                        centre + QPointF(r, 0.0),
                                        centre + QPointF(0.0, r),
                                        centre + QPointF(-r, 0.0)};
    painter.drawConvexPolygon(points.data(), static_cast<int>(points.size()));
  } else if (side == MarkSide::Ally) {
    const auto r = static_cast<qreal>(radius) * 0.88;
    painter.drawRect(QRectF(centre.x() - r, centre.y() - r, 2.0 * r, 2.0 * r));
  } else {
    painter.drawEllipse(centre, radius, radius);
  }
  return sprite;
}

} // namespace

void UnitLayer::init(
    int width, int height, float world_width, float world_height, float tile_size) {
  m_width = width;
  m_height = height;
  m_unit = stroke_unit(width);
  m_inv_tile_size = 1.0F / std::max(tile_size, Constants::k_min_tile_size);

  const auto [extent_width, extent_height] =
      rotated_world_bounds(world_width, world_height);
  m_scale_x = static_cast<float>(width) / extent_width;
  m_scale_y = static_cast<float>(height) / extent_height;
  m_offset_x = extent_width * 0.5F;
  m_offset_y = extent_height * 0.5F;

  m_image = QImage(width, height, QImage::Format_ARGB32_Premultiplied);
  m_image.fill(Qt::transparent);
  m_content_rect = QRect();
  m_troop_rect = QRect();
  m_structure_image = m_image.copy();
  m_structure_rect = QRect();
  m_building_reach.fill(0.0F);
  m_all_signatures = 0;

  m_tile_size = std::max(1, static_cast<int>(std::lround(k_tile * m_unit)));
  m_tiles_across = (width + m_tile_size - 1) / m_tile_size;
  m_tiles_down = (height + m_tile_size - 1) / m_tile_size;
  m_tile_signatures.assign(static_cast<std::size_t>(m_tiles_across) *
                               static_cast<std::size_t>(m_tiles_down),
                           0U);
}

void UnitLayer::OwnerColors::start(const PlayerColorFn* player_color_fn) {
  m_player_color_fn = player_color_fn;
  m_known.clear();
}

auto UnitLayer::OwnerColors::of(int owner_id) -> Pigment {
  for (const auto& [known, pigment] : m_known) {
    if (known == owner_id) {
      return pigment;
    }
  }
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
  const bool chosen = m_player_color_fn != nullptr && *m_player_color_fn &&
                      (*m_player_color_fn)(owner_id, r, g, b);
  const Pigment pigment =
      chosen
          ? Pigment{static_cast<float>(r), static_cast<float>(g), static_cast<float>(b)}
          : default_owner_pigment(owner_id);
  m_known.emplace_back(owner_id, pigment);
  return pigment;
}

auto UnitLayer::world_to_pixel(float world_x,
                               float world_z) const -> std::pair<float, float> {
  const float grid_x = world_x * m_inv_tile_size;
  const float grid_z = world_z * m_inv_tile_size;

  const auto& orient = MinimapOrientation::instance();
  const float rotated_x = grid_x * orient.cos_yaw() - grid_z * orient.sin_yaw();
  const float rotated_z = grid_x * orient.sin_yaw() + grid_z * orient.cos_yaw();

  return {(rotated_x + m_offset_x) * m_scale_x, (rotated_z + m_offset_y) * m_scale_y};
}

auto UnitLayer::reach_of(const UnitMarker& marker) -> float {
  switch (marker.marker_class) {
  case MarkerClass::Troop:
    return k_troop_reach * m_unit;
  case MarkerClass::Stronghold:
    return k_stronghold_reach * m_unit;
  case MarkerClass::Building:
    break;
  }
  float& reach = m_building_reach[static_cast<std::uint8_t>(marker.building_type)];
  if (reach == 0.0F) {
    reach =
        std::max(block_reach(marker.building_type, m_scale_x * m_inv_tile_size, m_unit),
                 k_fire_reach * m_unit);
  }
  return reach;
}

void UnitLayer::update(const std::vector<UnitMarker>& markers) {
  update(markers, 0, nullptr, nullptr);
}

void UnitLayer::update(const std::vector<UnitMarker>& markers,
                       int local_owner_id,
                       const VisibilityCheckFn& visibility_check,
                       const PlayerColorFn& player_color_fn) {
  if (m_image.isNull()) {
    return;
  }

  m_owner_colors.start(&player_color_fn);
  m_structures.clear();
  m_troops.clear();
  std::vector<PlacedMarker>& strongholds = m_stronghold_scratch;
  strongholds.clear();

  const QRectF picture(m_image.rect());
  QRectF troops;
  for (const auto& marker : markers) {
    const bool always_charted = marker.marker_class == MarkerClass::Stronghold;
    if (!always_charted && visibility_check && marker.owner_id != local_owner_id &&
        local_owner_id > 0 && !visibility_check(marker.world_x, marker.world_z)) {
      continue;
    }

    const auto [px, py] = world_to_pixel(marker.world_x, marker.world_z);
    const float reach = reach_of(marker);
    const QRectF place(px - reach, py - reach, 2.0F * reach, 2.0F * reach);
    if (!place.intersects(picture)) {
      continue;
    }

    const PlacedMarker placed{px, py, &marker, reach};
    switch (marker.marker_class) {
    case MarkerClass::Building:
      m_structures.push_back(placed);
      break;
    case MarkerClass::Stronghold:
      strongholds.push_back(placed);
      break;
    case MarkerClass::Troop:
      m_troops.push_back(placed);
      troops = troops.united(place);
      break;
    }
  }
  m_first_stronghold = m_structures.size();
  m_structures.insert(m_structures.end(), strongholds.begin(), strongholds.end());
  leave_out_garrisons();

  QPainter painter(&m_image);
  painter.setCompositionMode(QPainter::CompositionMode_Source);
  const auto uncover = [&](const QRect& part) {
    if (!part.isEmpty()) {
      painter.drawImage(part.topLeft(), m_structure_image, part);
    }
  };
  uncover(m_troop_rect);
  refresh_structures();
  for (const QRect& part : m_repainted) {
    uncover(part);
  }
  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
  draw_troops(painter);

  m_troop_rect = troops.toAlignedRect().intersected(m_image.rect());
  m_content_rect = m_structure_rect.united(m_troop_rect);
}

auto UnitLayer::structure_signature(const PlacedMarker& placed) -> std::uint64_t {
  const UnitMarker& marker = *placed.marker;
  std::uint64_t signature = pair_of(placed.px, placed.py);
  signature =
      mix_signature(signature,
                    static_cast<std::uint64_t>(marker.side) |
                        (static_cast<std::uint64_t>(marker.building_type) << 8U) |
                        (static_cast<std::uint64_t>(marker.capture_step) << 16U) |
                        (static_cast<std::uint64_t>(marker.marker_class) << 24U) |
                        (marker.contested ? 1ULL << 32U : 0ULL) |
                        (marker.is_selected ? 1ULL << 33U : 0ULL) |
                        (marker.burning ? 1ULL << 34U : 0ULL));
  signature = mix_signature(
      signature,
      pair_of(marker.rotation_deg,
              std::bit_cast<float>(m_owner_colors.of(marker.owner_id).rgb())));
  if (marker.capture_step > 0) {
    signature =
        mix_signature(signature, m_owner_colors.of(marker.capture_owner_id).rgb());
  }
  return signature;
}

void UnitLayer::refresh_structures() {
  m_repainted.clear();
  std::uint64_t all = 1;
  for (PlacedMarker& placed : m_structures) {
    placed.signature = structure_signature(placed);
    all = mix_signature(all, placed.signature);
  }
  if (all == m_all_signatures) {
    return;
  }
  m_all_signatures = all;

  m_new_tile_signatures.assign(m_tile_signatures.size(), 0U);
  QRectF covered;
  const auto tile_at = [this](float pixel, int count) {
    return std::clamp(static_cast<int>(std::floor(pixel)) / m_tile_size, 0, count - 1);
  };
  for (const PlacedMarker& placed : m_structures) {
    const int left = tile_at(std::max(0.0F, placed.px - placed.reach), m_tiles_across);
    const int right = tile_at(std::max(0.0F, placed.px + placed.reach), m_tiles_across);
    const int top = tile_at(std::max(0.0F, placed.py - placed.reach), m_tiles_down);
    const int bottom = tile_at(std::max(0.0F, placed.py + placed.reach), m_tiles_down);
    for (int row = top; row <= bottom; ++row) {
      for (int column = left; column <= right; ++column) {
        auto& tile = m_new_tile_signatures[static_cast<std::size_t>(
            row * m_tiles_across + column)];
        tile = mix_signature(tile, placed.signature);
      }
    }
    covered = covered.united(QRectF(placed.px - placed.reach,
                                    placed.py - placed.reach,
                                    2.0F * placed.reach,
                                    2.0F * placed.reach));
  }

  const auto differs = [this](int column, int row) {
    const auto tile = static_cast<std::size_t>(row * m_tiles_across + column);
    return m_tile_signatures[tile] != m_new_tile_signatures[tile];
  };
  // Neighbouring tiles are painted in one go.
  for (int row = 0; row < m_tiles_down; ++row) {
    for (int column = 0; column < m_tiles_across; ++column) {
      if (!differs(column, row)) {
        continue;
      }
      int right = column;
      while (right + 1 < m_tiles_across && differs(right + 1, row)) {
        ++right;
      }
      const auto whole_row_differs = [&](int candidate) {
        for (int x = column; x <= right; ++x) {
          if (!differs(x, candidate)) {
            return false;
          }
        }
        return true;
      };
      int bottom = row;
      while (bottom + 1 < m_tiles_down && whole_row_differs(bottom + 1)) {
        ++bottom;
      }
      for (int y = row; y <= bottom; ++y) {
        for (int x = column; x <= right; ++x) {
          const auto tile = static_cast<std::size_t>(y * m_tiles_across + x);
          m_tile_signatures[tile] = m_new_tile_signatures[tile];
        }
      }
      m_repainted.push_back(QRect(column * m_tile_size,
                                  row * m_tile_size,
                                  (right - column + 1) * m_tile_size,
                                  (bottom - row + 1) * m_tile_size)
                                .intersected(m_structure_image.rect()));
    }
  }

  for (const QRect& part : m_repainted) {
    repaint_structures(part);
  }
  if (!m_repainted.empty()) {
    ++m_structure_redraws;
    m_structure_rect = covered.toAlignedRect().intersected(m_structure_image.rect());
  }
}

void UnitLayer::repaint_structures(const QRect& part) {
  QPainter painter(&m_structure_image);
  painter.setClipRect(part);
  painter.setCompositionMode(QPainter::CompositionMode_Source);
  painter.fillRect(part, Qt::transparent);
  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setPen(Qt::NoPen);

  std::vector<Block> blocks;
  std::vector<const PlacedMarker*> strongholds;
  std::vector<QPointF> fires;
  for (std::size_t i = 0; i < m_structures.size(); ++i) {
    const PlacedMarker& placed = m_structures[i];
    if (placed.px + placed.reach < static_cast<float>(part.left()) ||
        placed.py + placed.reach < static_cast<float>(part.top()) ||
        placed.px - placed.reach > static_cast<float>(part.right() + 1) ||
        placed.py - placed.reach > static_cast<float>(part.bottom() + 1)) {
      continue;
    }
    const UnitMarker& marker = *placed.marker;
    if (marker.burning) {
      fires.emplace_back(placed.px, placed.py);
    }
    if (i >= m_first_stronghold) {
      strongholds.push_back(&placed);
      continue;
    }
    blocks.push_back({.world_x = marker.world_x,
                      .world_z = marker.world_z,
                      .rotation_deg = marker.rotation_deg,
                      .type = marker.building_type,
                      .side = marker.side,
                      .owner = m_owner_colors.of(marker.owner_id),
                      .selected = marker.is_selected});
  }

  draw_town(
      painter,
      blocks,
      [this](float x, float z) { return world_to_pixel(x, z); },
      m_unit,
      part);
  for (const PlacedMarker* placed : strongholds) {
    draw_stronghold(painter, *placed);
  }
  draw_fires(painter, fires, m_unit);
}

void UnitLayer::draw_stronghold(QPainter& painter, const PlacedMarker& placed) {
  const UnitMarker& marker = *placed.marker;
  const QPointF centre(placed.px, placed.py);
  if (marker.is_selected) {
    const qreal half = std::round((k_place_half + 1.6F) * m_unit);
    painter.setBrush(Palette::RIM_SELECTED.ink());
    painter.drawRect(QRectF(std::round(centre.x()) - half,
                            std::round(centre.y()) - half,
                            2.0 * half,
                            2.0 * half));
  }
  draw_place(painter, centre, m_unit, marker.side, m_owner_colors.of(marker.owner_id));
  draw_capture_ring(painter, placed);
}

void UnitLayer::draw_capture_ring(QPainter& painter, const PlacedMarker& placed) {
  const UnitMarker& marker = *placed.marker;
  if (marker.capture_step == 0) {
    return;
  }

  const qreal radius = k_capture_ring_radius * m_unit;
  const QRectF rect(std::round(placed.px) - radius,
                    std::round(placed.py) - radius,
                    radius * 2.0,
                    radius * 2.0);
  const Pigment color = marker.contested ? Palette::CONTESTED
                                         : m_owner_colors.of(marker.capture_owner_id);

  painter.save();
  painter.setBrush(Qt::NoBrush);
  painter.setPen(
      QPen(Palette::RIM_FRIEND.ink(), (k_capture_ring_width + 1.0F) * m_unit));
  painter.drawEllipse(rect);
  QPen progress(color.ink(), k_capture_ring_width * m_unit);
  progress.setCapStyle(Qt::FlatCap);
  painter.setPen(progress);
  const int span_degrees =
      (k_full_circle_degrees * marker.capture_step) / static_cast<int>(k_capture_steps);
  painter.drawArc(rect, k_arc_top, -span_degrees * k_arc_units_per_degree);
  painter.restore();
}

void UnitLayer::leave_out_garrisons() {
  const float inside = k_place_half * m_unit;
  std::erase_if(m_troops, [&](const PlacedMarker& troop) {
    return !troop.marker->is_selected &&
           std::any_of(m_structures.begin() +
                           static_cast<std::ptrdiff_t>(m_first_stronghold),
                       m_structures.end(),
                       [&](const PlacedMarker& place) {
                         return place.marker->owner_id == troop.marker->owner_id &&
                                std::abs(place.px - troop.px) <= inside &&
                                std::abs(place.py - troop.py) <= inside;
                       });
  });
}

// All edges go down before any colour, so that a body of troops becomes one shape
// with one edge instead of a heap of rings.
void UnitLayer::draw_troops(QPainter& painter) {
  if (m_troops.empty()) {
    return;
  }

  const auto rank = [](const PlacedMarker& placed) {
    const UnitMarker& marker = *placed.marker;
    const int side =
        marker.side == MarkSide::Own ? 3 : (is_friendly(marker.side) ? 2 : 1);
    return std::tuple(marker.is_selected, side, marker.owner_id, marker.sheltered);
  };
  std::sort(m_troops.begin(),
            m_troops.end(),
            [&rank](const PlacedMarker& lhs, const PlacedMarker& rhs) {
              return rank(lhs) < rank(rhs);
            });

  const float crowd = std::clamp(
      (static_cast<float>(m_troops.size()) - k_crowd) / k_crowd_full, 0.0F, 1.0F);
  const float scale = m_unit * (1.0F - (1.0F - k_crowd_scale) * crowd);
  const float radius = k_troop_radius * scale;

  const auto blit = [&painter](const QImage& sprite, const PlacedMarker& placed) {
    const int half = sprite.width() / 2;
    painter.drawImage(QPoint(static_cast<int>(std::floor(placed.px)) - half,
                             static_cast<int>(std::floor(placed.py)) - half),
                      sprite);
  };

  for (std::size_t first = 0; first < m_troops.size();) {
    const UnitMarker& kind = *m_troops[first].marker;
    std::size_t last = first;
    while (last < m_troops.size() && m_troops[last].marker->side == kind.side &&
           m_troops[last].marker->is_selected == kind.is_selected) {
      ++last;
    }

    const bool friendly = is_friendly(kind.side) || kind.side == MarkSide::Neutral;
    const float rim =
        radius + (kind.is_selected ? k_selected_rim : k_troop_rim) * scale;
    if (friendly) {
      const QImage shadow = troop_sprite(
          kind.side, rim + k_troop_shadow * scale, Palette::SHADOW.ink(110));
      for (std::size_t i = first; i < last; ++i) {
        blit(shadow, m_troops[i]);
      }
    }
    const QImage edge = troop_sprite(
        kind.side,
        rim,
        (kind.is_selected ? Palette::RIM_SELECTED
                          : (friendly ? Palette::RIM_FRIEND : Palette::RIM_FOE))
            .ink());
    const QImage cover_edge = troop_sprite(kind.side, rim, Palette::RIM_COVER.ink());
    for (std::size_t i = first; i < last; ++i) {
      blit(m_troops[i].marker->sheltered ? cover_edge : edge, m_troops[i]);
    }

    QImage core;
    int core_owner = 0;
    for (std::size_t i = first; i < last; ++i) {
      const int owner = m_troops[i].marker->owner_id;
      if (core.isNull() || owner != core_owner) {
        core_owner = owner;
        core = troop_sprite(kind.side, radius, m_owner_colors.of(owner).ink());
      }
      blit(core, m_troops[i]);
    }
    first = last;
  }
}

} // namespace Game::Map::Minimap
