#include <algorithm>
#include <cmath>
#include <utility>

#include "map_canvas.h"
#include "map_json_keys.h"
#include "wall_geometry.h"

namespace MapEditor {
namespace {

// Small enough for dense towns, large enough to hold several point markers.
// Clamp before narrowing, even for an off-map coordinate from imported JSON.
auto bucket(QPointF at) -> QPoint {
  const auto axis = [](double value) {
    return static_cast<int>(std::clamp(std::floor(value / 16.0), -1.0e8, 1.0e8));
  };
  return {axis(at.x()), axis(at.y())};
}

auto around(QPointF at, double radius) -> QRectF {
  return {at.x() - radius, at.y() - radius, radius * 2, radius * 2};
}

auto footprint_size(const TerrainElement& elem) -> float {
  return std::max({0.0F, elem.width, elem.depth, elem.radius});
}

} // namespace

void MapCanvas::prepare_geometry() const {
  if (m_geometry.ready) {
    return;
  }
  m_geometry = {};
  for (int kind = 0; kind < k_element_kind_count; ++kind) {
    m_geometry.bounds[kind].reserve(m_element_counts[kind]);
  }
  m_geometry.paths.reserve(m_element_counts[LayerLinear]);
  m_geometry.terrain_radii.reserve(m_element_counts[LayerTerrain]);
  m_geometry.terrain_order.reserve(m_element_counts[LayerTerrain]);
  const auto index = [this](ElementRef ref, const QRectF& rect) {
    const QPoint first = bucket(rect.topLeft());
    const QPoint last = bucket(rect.bottomRight());
    // An unusually wide river or large area must not allocate a map-sized grid.
    if (static_cast<qint64>(last.x() - first.x() + 1) * (last.y() - first.y() + 1) >
        64) {
      if (m_geometry.oversized.isEmpty() || m_geometry.oversized.back() != ref) {
        m_geometry.oversized.append(ref);
      }
      return;
    }
    for (int y = first.y(); y <= last.y(); ++y) {
      for (int x = first.x(); x <= last.x(); ++x) {
        auto& refs = m_geometry.buckets[{x, y}];
        if (refs.isEmpty() || refs.back() != ref) {
          refs.append(ref);
        }
      }
    }
  };

  // Index only the document-space part of a hit radius. Screen-space
  // tolerance is applied once at query time, including the minimum zoom.
  const auto point =
      [this, &index](int kind, const auto& elem, float hit_radius, float paint_radius) {
        auto& bounds = m_geometry.bounds[kind];
        const QPointF at(elem.x, elem.z);
        index({kind, static_cast<int>(bounds.size())},
              around(at, std::max(0.0F, hit_radius)));
        // Empty bounds opt out of culling for geometry extending arbitrarily far
        // from its centre, such as a mask made from absolute cell positions.
        bounds.append(around(at, paint_radius));
      };
  for (const auto& elem : m_map_data->world_props()) {
    // At night a fire's glow can reach 7 cells * 2.5 scale * 1.7 intensity.
    point(LayerWorldProp, elem, 0, elem.type == "firecamp" ? 30 : 12);
  }
  for (const auto& elem : m_map_data->structures()) {
    const float span = elem.type == "wall_gate" ? WallGeometry::k_gate_span * 0.5F : 0;
    point(LayerStructure, elem, span, 12);
  }
  for (const auto& elem : m_map_data->troop_spawns()) {
    point(LayerTroopSpawn, elem, 0, 1);
  }
  for (const auto& elem : m_map_data->forests()) {
    point(LayerForest, elem, elem.radius, elem.radius);
  }
  for (const auto& elem : m_map_data->wildlife_areas()) {
    point(LayerWildlifeArea, elem, 0, elem.radius);
  }
  for (const auto& elem : m_map_data->undead_zones()) {
    point(LayerUndeadZone, elem, elem.radius, std::max(elem.radius, elem.leash_radius));
  }
  const auto& terrain = m_map_data->terrain_elements();
  for (const auto& elem : terrain) {
    m_geometry.terrain_order.append(static_cast<int>(m_geometry.terrain_order.size()));
    const auto shape = terrain_shape(elem);
    const auto footprint = terrain_footprint(elem);
    const float radius = shape.is_spine()
                             ? std::max(shape.bound_half_x, shape.bound_half_z)
                             : std::max(footprint.half_width, footprint.half_depth);
    const float reach =
        elem.cells.isEmpty() ? 2 * radius * (1 + footprint.organic_spread) : 0;
    const bool area =
        elem.type == "hill" || elem.type == "mountain" || elem.type == "lake";
    m_geometry.terrain_radii.append(area ? radius : 0.0F);
    point(LayerTerrain, elem, m_geometry.terrain_radii.back(), reach);
    if (!elem.entrances.isEmpty() && reach > 0) {
      // The entrance ramp is drawn along the segment from its mouth to
      // the hill centre. Bound both ends including the gate and marker.
      const auto& grid = m_map_data->grid();
      const float tile = std::max(grid.tile_size, 0.0001F);
      const bool campaign =
          Game::Map::is_campaign_landform_scale(grid.width, grid.height);
      const auto crown =
          Game::Map::hill_crown_cells(footprint, elem.height, tile, campaign);
      auto& bounds = m_geometry.bounds[LayerTerrain].back();
      for (const QJsonValue value : elem.entrances) {
        const auto entrance = value.toObject();
        const QPointF at(entrance.value(MapJsonKeys::x).toDouble(),
                         entrance.value(MapJsonKeys::z).toDouble());
        const float marker =
            static_cast<float>(
                entrance.value(MapJsonKeys::radius)
                    .toDouble(entrance.value(MapJsonKeys::width).toDouble() * 0.5)) /
            tile;
        const float half =
            Game::Map::hill_entry_half_width_cells(crown, marker, campaign);
        const float pad = std::max(
            {marker, 2 * half, Game::Map::hill_entry_mouth_half_width_cells(half)});
        bounds |= around(at, pad);
        bounds |= around({elem.x, elem.z}, pad);
      }
    }
  }
  auto& order = m_geometry.terrain_order;
  std::stable_sort(order.begin(), order.end(), [&terrain](int lhs, int rhs) {
    return footprint_size(terrain[lhs]) > footprint_size(terrain[rhs]);
  });

  const float tile = m_map_data->uses_world_coordinates()
                         ? 1.0F
                         : std::max(m_map_data->grid().tile_size, 0.0001F);
  for (const auto& line : m_map_data->linear_elements()) {
    const int i = static_cast<int>(m_geometry.paths.size());
    if (line.type == QLatin1String("ford") || is_fordable_river(line)) {
      m_geometry.crossings.append(i);
    }
    const auto points = linear_polyline(line);
    const double half = std::max(0.0F, line.width / tile) * 0.5;
    // Index segments, not the bounding rectangle of a winding, map-wide road.
    for (int j = 1; j < points.size(); ++j) {
      index({LayerLinear, i},
            QRectF(points[j - 1], points[j])
                .normalized()
                .adjusted(-half, -half, half, half));
    }
    const double reach = std::max(half, 4.0); // Include palisade shadows and joins.
    m_geometry.bounds[LayerLinear].append(
        QPolygonF(points).boundingRect().adjusted(-reach, -reach, reach, reach));
    m_geometry.paths.append(CachedPath{points, {}, {}});
  }
  m_geometry.ready = true;
}

auto MapCanvas::pick_candidates(const QPoint& pos) const -> Candidates {
  Candidates result;
  const auto collect = [this, &result](const QVector<ElementRef>& refs) {
    for (const auto& ref : refs) {
      if (layer_visible(ref.kind)) {
        result[ref.kind].append(ref.index);
      }
    }
  };
  // Four pixels for the pick halo, two for integer projection and rounding.
  const double pad = (marker_radius_px() + 6.0) / (grid_cell_size * m_zoom);
  const QRectF query = around(map_to_grid(pos), pad);
  const QPoint first = bucket(query.topLeft());
  const QPoint last = bucket(query.bottomRight());
  const auto& buckets = m_geometry.buckets;
  for (int y = first.y(); y <= last.y(); ++y) {
    for (int x = first.x(); x <= last.x(); ++x) {
      const auto it = buckets.constFind({x, y});
      if (it != buckets.cend()) {
        collect(*it);
      }
    }
  }
  collect(m_geometry.oversized);
  for (auto& indices : result) {
    // The original scan visits later document entries first, including ties.
    std::sort(indices.begin(), indices.end(), std::greater<int>());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
  }
  return result;
}

bool MapCanvas::in_paint_region(const ElementRef& ref) const {
  const QRectF& bounds = m_geometry.bounds[ref.kind].at(ref.index);
  if (!bounds.isValid()) {
    return true;
  }
  QRectF visible = bounds;
  if (m_drag_indices.contains(ref)) {
    // A moved endpoint can bend the path into the viewport. Only a whole
    // element move preserves its extent.
    if (m_active_handle != MoveHandle::Whole) {
      return true;
    }
    visible.translate(m_drag_delta);
  }
  if (visible.intersects(m_paint_region)) {
    return true;
  }
  // An authored forest label can extend arbitrarily far horizontally.
  return ref.kind == LayerForest && labels_visible() &&
         visible.center().y() >= m_paint_region.top() &&
         visible.center().y() <= m_paint_region.bottom() &&
         !m_map_data->forests().at(ref.index).id.isEmpty();
}

QPolygonF MapCanvas::linear_polyline_px(int index, const LinearElement& elem) const {
  const auto project = [this](const QVector<QPointF>& points) {
    QPolygonF pixels;
    pixels.reserve(points.size());
    for (const QPointF& point : points) {
      pixels.append(grid_to_widget(point.x(), point.y()));
    }
    return pixels;
  };
  if (m_drag_indices.contains({LayerLinear, index})) {
    return project(linear_polyline(elem));
  }
  auto& path = m_geometry.paths[index];
  if (path.pixels.isEmpty() || path.view.zoom != m_zoom ||
      path.view.pan.x() != m_pan_offset.x() || path.view.pan.y() != m_pan_offset.y()) {
    path.pixels = project(path.points);
    path.view = view_state();
  }
  return path.pixels;
}

} // namespace MapEditor
