#include "minimap_marks.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "../../systems/building_collision_registry.h"
#include "minimap_raster.h"
#include "minimap_utils.h"

namespace Game::Map::Minimap {

namespace {

using Game::Units::SpawnType;

// Half a wall's length, and a little more to close the joint with the next one.
constexpr float k_wall_overlap = 0.56F;

struct BlockLook {
  float min_half = 0.8F;
  float max_half = 2.6F;
  bool wall = false;
  Pigment friendly;
};

[[nodiscard]] auto look_of(SpawnType type) -> BlockLook {
  switch (type) {
  case SpawnType::WallSegment:
  case SpawnType::WallLadder:
    return {
        .min_half = 0.55F, .max_half = 0.9F, .wall = true, .friendly = Palette::STONE};
  case SpawnType::WallGate:
    return {
        .min_half = 0.8F, .max_half = 1.3F, .wall = true, .friendly = Palette::STONE};
  case SpawnType::DefenseTower:
    return {
        .min_half = 1.2F, .max_half = 1.7F, .wall = true, .friendly = Palette::STONE};
  case SpawnType::Barricade:
    return {
        .min_half = 0.55F, .max_half = 0.9F, .wall = true, .friendly = Palette::ROOF};
  case SpawnType::BurningOil:
    return {.min_half = 0.7F, .max_half = 0.9F, .friendly = Palette::ROOF};
  case SpawnType::Farm:
    return {.min_half = 1.2F, .max_half = 3.2F, .friendly = Palette::FIELD};
  case SpawnType::Home:
    return {.friendly = Palette::ROOF};
  default:
    return {.min_half = 1.3F, .max_half = 3.4F, .friendly = Palette::STONE};
  }
}

[[nodiscard]] auto outline_of(const Block& block,
                              const ToPixel& to_pixel,
                              float unit) -> std::array<QPointF, 4> {
  const auto size =
      Game::Systems::BuildingCollisionRegistry::get_building_size(block.type);
  const BlockLook look = look_of(block.type);
  const float angle = block.rotation_deg * Constants::k_degrees_to_radians;
  const auto [cx, cy] = to_pixel(block.world_x, block.world_z);
  const auto [ex, ey] =
      to_pixel(block.world_x + std::cos(angle), block.world_z - std::sin(angle));
  const float dx = ex - cx;
  const float dy = ey - cy;
  const float scale = std::max(std::hypot(dx, dy), 1.0e-4F);
  const QPointF along(dx / scale, dy / scale);
  const QPointF across(-along.y(), along.x());

  const auto fit = [&](float metres) {
    return std::clamp(
        metres * 0.5F * scale, look.min_half * unit, look.max_half * unit);
  };
  // A wall keeps its full length, or it would fall apart into dots.
  const float half_length =
      look.wall ? std::max(size.width * k_wall_overlap * scale, look.min_half * unit)
                : fit(size.width);
  const float half_depth = fit(size.depth);
  const QPointF centre(cx, cy);
  return {centre - along * half_length - across * half_depth,
          centre + along * half_length - across * half_depth,
          centre + along * half_length + across * half_depth,
          centre - along * half_length + across * half_depth};
}

[[nodiscard]] auto fill_of(const Block& block) -> Pigment {
  if (block.selected) {
    return Palette::RIM_SELECTED;
  }
  const BlockLook look = look_of(block.type);
  switch (block.side) {
  case MarkSide::Foe:
    return look.wall ? Palette::RIM_FOE : Palette::RIM_FOE.under(block.owner, 0.62F);
  case MarkSide::Neutral:
    return look.friendly.under(Palette::NEUTRAL, 0.6F);
  case MarkSide::Own:
  case MarkSide::Ally:
    break;
  }
  return look.friendly;
}

void fill_outline(QPainter& painter,
                  const std::array<QPointF, 4>& points,
                  const QColor& color) {
  painter.setBrush(color);
  painter.drawConvexPolygon(points.data(), static_cast<int>(points.size()));
}

// Around a town: what the merging of houses and their shadow add to it.
[[nodiscard]] auto town_margin(float unit) -> int {
  return static_cast<int>(3.0F * unit) + 3;
}

// The mean colour of the houses around a pixel, premultiplied by how many there are.
[[nodiscard]] auto houses_around(const QImage& town, int x, int y) -> Pigment {
  constexpr int k_reach = 2;
  Pigment sum;
  float built = 0.0F;
  for (int row = std::max(0, y - k_reach);
       row <= std::min(town.height() - 1, y + k_reach);
       ++row) {
    const auto* houses = reinterpret_cast<const QRgb*>(town.constScanLine(row));
    for (int column = std::max(0, x - k_reach);
         column <= std::min(town.width() - 1, x + k_reach);
         ++column) {
      sum.r += static_cast<float>(qRed(houses[column]));
      sum.g += static_cast<float>(qGreen(houses[column]));
      sum.b += static_cast<float>(qBlue(houses[column]));
      built += static_cast<float>(qAlpha(houses[column]));
    }
  }
  const float scale = 255.0F / std::max(built, 1.0F);
  return {sum.r * scale, sum.g * scale, sum.b * scale};
}

// Closes the gaps between houses and lets the whole throw one shadow.
[[nodiscard]] auto merge_houses(const QImage& houses, float unit) -> QImage {
  constexpr float k_solid = 255.0F;
  constexpr float k_dense = 0.32F;
  constexpr float k_edge = 6.0F;
  constexpr float k_alley_shade = 0.09F;
  constexpr float k_shadow = 0.50F;
  const int width = houses.width();
  const int height = houses.height();

  Coverage built(width, height);
  for (int y = 0; y < height; ++y) {
    const auto* from = reinterpret_cast<const QRgb*>(houses.constScanLine(y));
    std::transform(from, from + width, built.row(y), [](QRgb pixel) {
      return static_cast<float>(qAlpha(pixel));
    });
  }
  Coverage mass = built;
  mass.soften(std::max(1, static_cast<int>(std::lround(1.5F * unit))), 1);
  for (int y = 0; y < height; ++y) {
    const float* house = built.row(y);
    float* value = mass.row(y);
    for (int x = 0; x < width; ++x) {
      value[x] = std::max(
          house[x], std::clamp((value[x] - k_dense * k_solid) * k_edge, 0.0F, k_solid));
    }
  }

  QImage town = houses.copy();
  const int thrown = std::max(1, static_cast<int>(std::lround(0.8F * unit)));
  for (int y = 0; y < height; ++y) {
    auto* out = reinterpret_cast<QRgb*>(town.scanLine(y));
    const float* house = built.row(y);
    const float* value = mass.row(y);
    const float* above = mass.row(std::max(0, y - thrown));
    for (int x = 0; x < width; ++x) {
      const float mass_here = value[x] / k_solid;
      const float gap = (value[x] - house[x]) / k_solid;
      const float cast =
          std::max(0.0F, above[std::max(0, x - thrown)] / k_solid - mass_here) *
          k_shadow * (1.0F - mass_here);
      if (gap <= 0.0F && cast <= 0.0F) {
        continue;
      }
      // Premultiplied: the houses as they are, the alleys in the gaps, the shadow in
      // what is left.
      Pigment alley;
      if (gap > 0.0F) {
        alley = houses_around(houses, x, y);
        alley.lay(Palette::SHADOW, k_alley_shade);
      }
      const int alpha = static_cast<int>((mass_here + cast) * k_solid + 0.5F);
      const auto channel = [&](int painted, float filling, float shade) {
        return std::min(
            alpha, painted + static_cast<int>(filling * gap + shade * cast + 0.5F));
      };
      out[x] = qRgba(channel(qRed(out[x]), alley.r, Palette::SHADOW.r),
                     channel(qGreen(out[x]), alley.g, Palette::SHADOW.g),
                     channel(qBlue(out[x]), alley.b, Palette::SHADOW.b),
                     alpha);
    }
  }
  return town;
}

void draw_square(QPainter& painter,
                 const QPointF& centre,
                 qreal half,
                 bool on_its_point,
                 const QColor& color) {
  painter.setBrush(color);
  if (on_its_point) {
    const qreal reach = half * 1.32;
    const std::array<QPointF, 4> points{centre + QPointF(0.0, -reach),
                                        centre + QPointF(reach, 0.0),
                                        centre + QPointF(0.0, reach),
                                        centre + QPointF(-reach, 0.0)};
    painter.drawConvexPolygon(points.data(), static_cast<int>(points.size()));
    return;
  }
  painter.drawRect(
      QRectF(centre.x() - half, centre.y() - half, half * 2.0, half * 2.0));
}

} // namespace

void draw_place(QPainter& painter,
                const QPointF& centre,
                float unit,
                MarkSide side,
                const Pigment& owner) {
  // Squares sit on whole pixels, so that their edges stay crisp.
  const qreal half = std::round(k_place_half * unit);
  const QPointF at(std::round(centre.x()), std::round(centre.y()));
  const bool foe = side == MarkSide::Foe;
  const bool friendly = is_friendly(side);
  painter.setPen(Qt::NoPen);
  draw_square(painter, at, half + unit, foe, Palette::SHADOW.ink(friendly ? 120 : 60));
  draw_square(painter,
              at,
              half,
              foe,
              friendly ? Palette::RIM_FRIEND.ink()
                       : (foe ? Palette::RIM_FOE.ink() : Palette::SHADOW.ink()));
  const qreal rim = std::max(1.0F, std::round((friendly ? 1.5F : 1.0F) * unit));
  draw_square(painter,
              at,
              half - rim,
              foe,
              side == MarkSide::Neutral ? Palette::NEUTRAL.ink() : owner.ink());
}

void draw_town(QPainter& painter,
               const std::vector<Block>& blocks,
               const ToPixel& to_pixel,
               float unit,
               const QRect& part) {
  struct Outline {
    std::array<QPointF, 4> points;
    QColor color;
  };
  std::vector<Outline> walls;
  const int margin = town_margin(unit);
  const QRect canvas = part.adjusted(-margin, -margin, margin, margin);
  QImage houses(canvas.size(), QImage::Format_ARGB32_Premultiplied);
  houses.fill(Qt::transparent);
  bool any_house = false;
  {
    QPainter house_painter(&houses);
    house_painter.setRenderHint(QPainter::Antialiasing, true);
    house_painter.setPen(Qt::NoPen);
    house_painter.translate(-canvas.topLeft());
    for (const Block& block : blocks) {
      const Outline outline{outline_of(block, to_pixel, unit), fill_of(block).ink()};
      if (look_of(block.type).wall) {
        walls.push_back(outline);
        continue;
      }
      fill_outline(house_painter, outline.points, outline.color);
      any_house = true;
    }
  }
  if (any_house) {
    painter.drawImage(
        part.topLeft(), merge_houses(houses, unit), part.translated(-canvas.topLeft()));
  }

  painter.setPen(Qt::NoPen);
  for (Outline wall : walls) {
    for (QPointF& point : wall.points) {
      point += QPointF(0.6 * unit, 0.7 * unit);
    }
    fill_outline(painter, wall.points, Palette::SHADOW.ink(110));
  }
  for (const Outline& wall : walls) {
    fill_outline(painter, wall.points, wall.color);
  }
}

auto block_reach(SpawnType type, float pixels_per_metre, float unit) -> float {
  const auto size = Game::Systems::BuildingCollisionRegistry::get_building_size(type);
  const BlockLook look = look_of(type);
  const float along = look.wall
                          ? std::max(size.width * k_wall_overlap * pixels_per_metre,
                                     look.min_half * unit)
                          : look.max_half * unit;
  return std::hypot(along, look.max_half * unit) +
         static_cast<float>(town_margin(unit));
}

void draw_fires(QPainter& painter, const std::vector<QPointF>& places, float unit) {
  const auto flame = [&](const QPointF& foot, qreal size) {
    // A drop with its point up, a little bent by the wind.
    QPainterPath path(foot + QPointF(0.25 * size, -1.55 * size));
    path.cubicTo(foot + QPointF(0.35 * size, -0.95 * size),
                 foot + QPointF(0.95 * size, -0.70 * size),
                 foot + QPointF(0.85 * size, 0.05 * size));
    path.cubicTo(foot + QPointF(0.70 * size, 0.95 * size),
                 foot + QPointF(-0.70 * size, 0.95 * size),
                 foot + QPointF(-0.85 * size, 0.05 * size));
    path.cubicTo(foot + QPointF(-0.95 * size, -0.65 * size),
                 foot + QPointF(-0.10 * size, -0.80 * size),
                 foot + QPointF(0.25 * size, -1.55 * size));
    painter.drawPath(path);
  };
  painter.setPen(Qt::NoPen);
  struct Tongue {
    qreal size;
    Pigment color;
  };
  for (const Tongue& tongue : {Tongue{4.4, Palette::FIRE_EDGE},
                               Tongue{3.3, Palette::FIRE},
                               Tongue{1.6, Palette::FIRE_HEART}}) {
    painter.setBrush(tongue.color.ink());
    for (const QPointF& place : places) {
      flame(place + QPointF(0.0, 0.35 * unit), tongue.size * unit);
    }
  }
}

} // namespace Game::Map::Minimap
