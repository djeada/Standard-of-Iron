#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>
#include <vector>

#include "terrain.h"
#include "terrain_build_internal.h"
#include "terrain_footprint.h"
#include "terrain_landform.h"

namespace Game::Map::terrain_build {

struct EntranceCluster {
  HillShapePoint center;
  float radius{};
  int samples{};
};

struct RampAxis {
  HillShapePoint entrance;
  float dir_x;
  float dir_z;
  float length;
};

struct RampLayout {
  HillShapePoint origin;
  float dir_x;
  float dir_z;
  float span;
  float outward_span;
  float entry_width;

  [[nodiscard]] auto point_at(float along) const -> HillShapePoint {
    return {origin.x + dir_x * along, origin.z + dir_z * along};
  }
};

struct RampCell {
  float across;
  float half_width;
  float edge;
  float progress;
  float climb;
  float center_height;
  bool builds_apron;
};

enum class HillFooting : std::uint8_t {
  Slope,
  Crown,
  Ramp,
};

// Raises one hill, opens its ramps and marks which of its cells can be stood on.
class HillStamp {
public:
  HillStamp(BuildContext& ctx, const TerrainFeature& feature);
  HillStamp(const HillStamp&) = delete;
  auto operator=(const HillStamp&) -> HillStamp& = delete;

  void run();

private:
  [[nodiscard]] auto distances_at(HillShapePoint grid) const -> Landform::HillDistances;
  [[nodiscard]] auto footing_bounds() const -> CellBounds;

  [[nodiscard]] auto resolve_entrances() const -> std::vector<HillShapePoint>;
  [[nodiscard]] auto entrance_outside_hill(HillShapePoint from,
                                           HillShapePoint direction,
                                           float start_reach) const -> HillShapePoint;
  [[nodiscard]] static auto cluster_entrances(
      const std::vector<HillShapePoint>& entrances) -> std::vector<EntranceCluster>;

  void raise_body();
  void carve_entrance(const EntranceCluster& entrance);
  void open_cell(int idx);
  [[nodiscard]] auto
  locate_ramp_axis(HillShapePoint entrance) const -> std::optional<RampAxis>;
  [[nodiscard]] auto steps_to_crown(const RampAxis& axis, int limit) const -> int;
  [[nodiscard]] auto measure_ramp(const RampAxis& axis,
                                  float entrance_radius) const -> RampLayout;
  [[nodiscard]] auto sample_ramp_cell(const RampLayout& ramp, HillShapePoint grid) const
      -> std::optional<RampCell>;
  void apply_ramp_cell(const RampCell& cell, int idx);
  void close_crown_rim();
  void flood_walkable_from_entrances();

  BuildContext& m_ctx;
  GridLayers& m_layers;
  const TerrainFeature& m_feature;
  const bool m_campaign_scale;
  const FootprintCells m_footprint;
  const FeatureFrame m_frame;
  const Landform::HillConfig m_landform;
  const std::vector<float> m_ground_before_hill;
  std::vector<HillFooting> m_footing;
  std::vector<int> m_entrance_cells;
};

} // namespace Game::Map::terrain_build
