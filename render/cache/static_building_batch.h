#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "render/cache/building_occlusion.h"
#include "render/cache/merged_mesh.h"
#include "render/frame/render_archetype.h"
#include "render/geom/detail_levels.h"
#include "render/geom/detail_view.h"

namespace Render::GL {

inline constexpr float k_grain_frame_offset = 4096.0F;
inline constexpr float k_grain_member_stride = 64.0F;
inline constexpr int k_grain_member_count = 16;
inline constexpr float k_grain_round_band = -1.0F;
inline constexpr float k_grain_end_band = -3.0F;
inline constexpr float k_grain_hewn_band = -5.0F;

struct BuildingInstanceGpu {
  float model_col0[4]{1, 0, 0, 0};
  float model_col1[4]{0, 1, 0, 0};
  float model_col2[4]{0, 0, 1, 0};
  float palette0[4]{0, 0, 0, -1};
  float palette1[4]{0, 0, 0, -1};
  float state[4]{0, 0, 0, 0};

  float palette2[4]{0, 0, 0, -1};
  float palette3[4]{0, 0, 0, -1};

  // state[2] is how much of it is drawn: 0 for a solid building, 1 for one that is
  // whole but opens along the lens line, and in between for a ghost.
  [[nodiscard]] auto is_ghost() const -> bool {
    return state[2] > 0.0F && state[2] < 1.0F;
  }
};

struct StaticBatchBounds {
  QVector3D center;
  float radius = 0.0F;
  // How many times the size it is made in the building stands there.
  float scale = 1.0F;
};

struct StaticBatchDraw {
  const MergedBuildingMesh* mesh = nullptr;
  Texture* default_texture = nullptr;
  DetailLevel level;
  std::uint32_t first = 0;
  std::uint32_t count = 0;
  // The first `seen` of the `count` instances can be seen from the camera. The
  // rest are off screen or hidden behind another building, but may still
  // cast a shadow into view.
  std::uint32_t seen = 0;
  bool ghost = false;
};

inline constexpr std::size_t k_merged_building_palette_capacity = 4;

[[nodiscard]] auto
build_merged_building_mesh(const RenderArchetypeSlice& slice) -> MergedBuildingMesh;

// Adds the coarser versions the building is drawn in from further away.
void add_detail_levels(MergedBuildingMesh& mesh);

[[nodiscard]] auto pack_building_instance(const RenderInstance& instance,
                                          float coverage = 0.0F) -> BuildingInstanceGpu;

[[nodiscard]] auto max_axis_scale(const QMatrix4x4& world) -> float;

class StaticBuildingBatch {
public:
  void begin_frame();

  auto place(const RenderInstance& instance, float coverage = 0.0F) -> bool;
  // Keep the baked mesh in the shadow pass without painting it or letting it
  // occlude other buildings in the camera pass.
  auto place_shadow(const RenderInstance& instance) -> bool;

  // Every building is drawn in the coarsest version good enough for `detail`. With an
  // eye, buildings that stand wholly behind a nearer building's solid walls are sorted
  // to the end of their draw and left out of `seen`, and the others go near ones first.
  void finish_frame(const DetailView& detail = {}, const OcclusionEye* eye = nullptr);
  // True when instance `index` is hidden from the eye together with the whole
  // shadow it throws down to `ground_height`, blurred by up to `blur_reach` metres.
  [[nodiscard]] auto shadow_hidden(std::size_t index,
                                   const QVector3D& to_light,
                                   float blur_reach,
                                   float ground_height) const -> bool;
  [[nodiscard]] auto hidden_count() const noexcept -> std::size_t {
    return m_hidden_count;
  }

  [[nodiscard]] auto
  instances() const noexcept -> const std::vector<BuildingInstanceGpu>& {
    return m_instances;
  }
  [[nodiscard]] auto bounds() const noexcept -> const std::vector<StaticBatchBounds>& {
    return m_bounds;
  }
  // Draws of the same building follow each other.
  [[nodiscard]] auto draws() const noexcept -> const std::vector<StaticBatchDraw>& {
    return m_draws;
  }
  // Which of the draws to start with, so that what stands in front covers the rest
  // before any of that is painted. Ghosts come last: one sees through them.
  [[nodiscard]] auto front_to_back() const noexcept -> std::span<const std::uint32_t> {
    return m_front_to_back;
  }

private:
  struct Placed {
    const MergedBuildingMesh* mesh = nullptr;
    Texture* default_texture = nullptr;
    BuildingInstanceGpu record;
    StaticBatchBounds bounds;
    const RenderArchetypeCover* cover = nullptr;
    bool shadow_only = false;
    int hidden_by = BuildingOcclusion::k_none;
    std::uint32_t corners = 0;
    std::uint32_t level = 0;
    // From the eye to the nearest part of it.
    float distance = 0.0F;
  };

  auto place_instance(const RenderInstance& instance,
                      float coverage,
                      bool shadow_only) -> bool;
  void find_hidden(const OcclusionEye& eye);

  std::vector<Placed> m_placed;
  BuildingOcclusion m_occlusion;
  std::vector<BoxCorners> m_corners;
  std::vector<int> m_hidden_by;
  std::vector<std::uint32_t> m_corners_of;
  std::size_t m_hidden_count = 0;
  std::vector<BuildingInstanceGpu> m_instances;
  std::vector<StaticBatchBounds> m_bounds;
  std::vector<StaticBatchDraw> m_draws;
  std::vector<float> m_nearest;
  std::vector<std::uint32_t> m_front_to_back;
};

} // namespace Render::GL
