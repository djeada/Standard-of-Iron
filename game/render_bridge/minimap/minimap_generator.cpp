#include "minimap_generator.h"

#include <QPainter>

#include <algorithm>
#include <cmath>
#include <variant>
#include <vector>

#include "minimap_land.h"
#include "minimap_marks.h"
#include "minimap_palette.h"
#include "minimap_utils.h"

namespace Game::Map::Minimap {

namespace {

[[nodiscard]] auto is_place(Game::Units::SpawnType type) -> bool {
  return type == Game::Units::SpawnType::Barracks ||
         type == Game::Units::SpawnType::MercenaryCamp ||
         type == Game::Units::SpawnType::Castra;
}

} // namespace

MinimapGenerator::MinimapGenerator() = default;

MinimapGenerator::MinimapGenerator(const Config& config)
    : m_config(config) {
}

auto MinimapGenerator::generate(const MapDefinition& map_def,
                                const TerrainHeightMap* ground) -> QImage {
  const QSize size = image_size_for(map_def.grid);
  const int finer = std::max(1, m_config.supersampling);
  QImage image(size * finer, QImage::Format_ARGB32);
  const MinimapProjection projection(map_def.grid, image.size());

  paint_land(image, map_def, projection, ground);
  draw_structures(image, map_def, projection);

  return finer == 1
             ? image
             : image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                   .convertToFormat(QImage::Format_ARGB32);
}

auto MinimapGenerator::image_size_for(const GridDefinition& grid) const -> QSize {
  const float longest = static_cast<float>(std::max({grid.width, grid.height, 1}));
  float pixels = longest * std::max(m_config.pixels_per_tile, 0.01F);
  if (m_config.max_image_dimension > 0) {
    pixels = std::min(pixels, static_cast<float>(m_config.max_image_dimension));
  }
  const auto [extent_x, extent_z] = rotated_world_bounds(
      static_cast<float>(grid.width), static_cast<float>(grid.height));
  const float scale = pixels / std::max(extent_x, extent_z);
  return {std::max(1, static_cast<int>(std::lround(extent_x * scale))),
          std::max(1, static_cast<int>(std::lround(extent_z * scale)))};
}

void MinimapGenerator::draw_structures(QImage& image,
                                       const MapDefinition& map_def,
                                       const MinimapProjection& projection) const {
  if (map_def.structures.empty()) {
    return;
  }
  const float unit = stroke_unit(image.width());
  const auto to_pixel = [&](float x, float z) {
    return projection.to_pixel(x, z);
  };
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setPen(Qt::NoPen);

  if (m_config.structure_bake == StructureBake::All) {
    std::vector<Block> blocks;
    for (const auto& structure : map_def.structures) {
      if (is_place(structure.type)) {
        continue;
      }
      if (const auto* point =
              std::get_if<PointStructureGeometry>(&structure.geometry)) {
        blocks.push_back({.world_x = point->position.x(),
                          .world_z = point->position.z(),
                          .rotation_deg = structure.rotation,
                          .type = structure.type});
      } else if (const auto* line =
                     std::get_if<LineStructureGeometry>(&structure.geometry)) {
        const auto [x1, y1] = projection.to_pixel(line->start.x(), line->start.z());
        const auto [x2, y2] = projection.to_pixel(line->end.x(), line->end.z());
        painter.setPen(QPen(Palette::STONE.ink(), 1.4 * unit));
        painter.drawLine(QPointF(x1, y1), QPointF(x2, y2));
        painter.setPen(Qt::NoPen);
      }
    }
    draw_town(painter, blocks, to_pixel, unit, image.rect());
  }

  for (const auto& structure : map_def.structures) {
    const auto* point = std::get_if<PointStructureGeometry>(&structure.geometry);
    if (point == nullptr || !is_place(structure.type)) {
      continue;
    }
    const auto [px, py] = projection.to_pixel(point->position.x(), point->position.z());
    if (m_config.structure_bake == StructureBake::All) {
      draw_place(painter, QPointF(px, py), unit, MarkSide::Neutral, Palette::NEUTRAL);
    } else {
      // Only the ground it stands on. Whoever holds it is drawn over this.
      const qreal half = 2.9 * unit;
      painter.setBrush(Palette::NEUTRAL.under(Palette::SHADOW, 0.25F).ink());
      painter.drawRect(QRectF(px - half, py - half, 2.0 * half, 2.0 * half));
    }
  }
}

} // namespace Game::Map::Minimap
