#pragma once

#include <QImage>
#include <QSize>

#include <cstdint>

#include "../../map/map_definition.h"
#include "minimap_projection.h"

namespace Game::Map {
class TerrainHeightMap;
}

namespace Game::Map::Minimap {

class MinimapGenerator {
public:
  enum class StructureBake : std::uint8_t {
    All,
    LandmarksOnly
  };

  struct Config {
    float pixels_per_tile = 2.0F;
    int max_image_dimension = 512;
    StructureBake structure_bake = StructureBake::All;
    // How much finer than the result the picture is painted before it is reduced.
    int supersampling = 2;

    Config() = default;
  };

  MinimapGenerator();
  explicit MinimapGenerator(const Config& config);

  // `ground` is the land of the running match. Without it the land is worked out
  // from the definition, which is slower.
  [[nodiscard]] auto generate(const MapDefinition& map_def,
                              const TerrainHeightMap* ground = nullptr) -> QImage;

private:
  Config m_config;

  // The longer side of the turned map gets what the longer side of the grid would.
  [[nodiscard]] auto image_size_for(const GridDefinition& grid) const -> QSize;

  void draw_structures(QImage& image,
                       const MapDefinition& map_def,
                       const MinimapProjection& projection) const;
};

} // namespace Game::Map::Minimap
