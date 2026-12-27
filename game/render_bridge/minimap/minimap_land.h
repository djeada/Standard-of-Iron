#pragma once

#include <QImage>

#include "../../map/map_definition.h"
#include "minimap_projection.h"

namespace Game::Map {
class TerrainHeightMap;
}

namespace Game::Map::Minimap {

// The ground itself: relief, fields, woods, roads and water. Where the turned map does
// not reach, `image` (ARGB32) is left clear. `ground` may be null, see
// MinimapGenerator::generate.
void paint_land(QImage& image,
                const MapDefinition& map_def,
                const MinimapProjection& projection,
                const TerrainHeightMap* ground);

} // namespace Game::Map::Minimap
