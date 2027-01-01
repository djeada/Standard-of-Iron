#pragma once

#include <QMatrix4x4>
#include <QString>
#include <QVector3D>

#include <cstddef>

#include "render/frame/draw_commands.h"
#include "render/frame/mist_volume.h"
#include "render/frame/submission_visibility.h"
#include "render/frame/submitter.h"
#include "render/frame/world_view.h"
#include "scene/environment_lighting.h"

namespace Render::Ground {
struct BuildingGroundSet;
}

namespace Render::GL {

class Backend;
class Buffer;
class Camera;
class Mesh;
class DrawResources;
class Shader;
class Texture;
struct RainBatchParams;

class FrameSubmitter : public ISubmitter {
public:
  [[nodiscard]] virtual auto get_animation_time() const -> float = 0;
  [[nodiscard]] virtual auto camera() const -> Camera* = 0;
  [[nodiscard]] virtual auto
  world_view() const noexcept -> const Render::WorldView& = 0;
  [[nodiscard]] virtual auto
  submission_visibility() const noexcept -> const SubmissionVisibilityPolicy& = 0;
  [[nodiscard]] virtual auto static_world_visibility_filter_enabled() const -> bool = 0;
  [[nodiscard]] virtual auto
  visibility_mask() -> const TerrainSurfaceCmd::VisibilityResources& = 0;
  [[nodiscard]] virtual auto
  order_markers_visible_for_owner(int owner_id) const noexcept -> bool = 0;
  [[nodiscard]] virtual auto
  environment_lighting() const noexcept -> const EnvironmentLightingState& = 0;
  [[nodiscard]] virtual auto
  building_ground() const noexcept -> const Render::Ground::BuildingGroundSet& = 0;

  [[nodiscard]] virtual auto resources() const -> const DrawResources* = 0;
  [[nodiscard]] virtual auto get_mesh_cube() const -> Mesh* = 0;
  [[nodiscard]] virtual auto get_white_texture() const -> Texture* = 0;
  virtual void set_current_shader(Shader* shader) = 0;
  [[nodiscard]] virtual auto get_current_shader() const -> Shader* = 0;

  virtual void terrain_surface(const TerrainSurfaceCmd& cmd) = 0;
  virtual void terrain_feature(const TerrainFeatureCmd& cmd) = 0;
  virtual void terrain_scatter(const TerrainScatterCmd& cmd) = 0;
  virtual void request_scatter_sample(TerrainScatterCmd::Species) {}
  virtual void
  set_terrain_height_resources(const TerrainSurfaceCmd::HeightResources& height) = 0;
  virtual void set_ground_fog(const Render::GroundFogSettings& fog) = 0;
  virtual void fog_batch(const FogInstanceData* instances,
                         std::size_t count,
                         const FogMaskResources& mask = {}) = 0;
  virtual void fog_batch(const InstanceBlock* instance_block,
                         std::size_t count,
                         const FogMaskResources& mask = {}) = 0;
  virtual void rain_batch(const RainBatchParams& params) = 0;
  virtual void burning_flame(const QVector3D& position,
                             const QVector3D& color,
                             float radius,
                             float intensity,
                             float time) = 0;
  virtual void metal_spark(const QVector3D& position,
                           const QVector3D& color,
                           float radius,
                           float intensity,
                           float time,
                           const QVector3D& direction = {}) = 0;
  // What a weapon strikes loose, `time` seconds after it did: splinters or
  // chips. It flies along `way` and falls no further than `height`.
  virtual void spatter(const QVector3D& position,
                       const QVector3D& color,
                       float radius,
                       float intensity,
                       float time,
                       const QVector3D& way,
                       float height) {
    (void)position;
    (void)color;
    (void)radius;
    (void)intensity;
    (void)time;
    (void)way;
    (void)height;
  }
  // A ring running out over the ground, from `time` 0 to 1.
  virtual void shock_ring(const QVector3D& position,
                          const QVector3D& color,
                          float radius,
                          float intensity,
                          float time) = 0;
  // An upright gate `along` the ground, from 0 shut to 1 wide open.
  virtual void dark_portal(const QVector3D& sill,
                           const QVector3D& along,
                           float half_width,
                           float openness,
                           float seed,
                           float time) = 0;
  // One slice of the light behind a moving blade; `color` is what it goes out in.
  virtual void blade_trail(const Render::BladeSlice& slice, const QVector3D& color) = 0;
  // A jagged bolt from `from` to the point it strikes. `width` is the lit
  // thickness in metres; a new `strike` redraws the bolt along another path.
  virtual void lightning(const QVector3D& from,
                         const QVector3D& struck,
                         const QVector3D& color,
                         float width,
                         float intensity,
                         int strike) {
    (void)from;
    (void)struck;
    (void)color;
    (void)width;
    (void)intensity;
    (void)strike;
  }
};

} // namespace Render::GL
