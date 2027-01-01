#pragma once

#include <QVector3D>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "render/frame/world_render_mode.h"

class QImage;
class QString;

namespace Render {

struct FrameBudgetConfig;
class FrameTimeTracker;
struct EnvironmentLightingState;
struct MistVolume;
struct GroundFogSettings;

enum class ShaderQuality : std::uint8_t {
  Full = 0,
  Reduced = 1,
  Minimal = 2,
  None = 3
};

} // namespace Render

namespace Render::GL {

class DrawQueue;
class Camera;
class DrawResources;
class Shader;
class Mesh;
class RiggedMesh;
class InstanceBlock;
struct MergedBuildingMesh;
struct PlaybackStats;

// Sources of CPU data the backend can upload ahead of the frame that needs it.
// Each one calls the visitor it is given once per item; the backend decides
// what that item becomes on the GPU.
using MeshSource = std::function<void(const std::function<void(const Mesh&)>&)>;
using InstanceBlockSource =
    std::function<void(const std::function<void(const InstanceBlock&)>&)>;
using RiggedMeshSource =
    std::function<void(const std::function<void(const RiggedMesh&)>&)>;

// Everything the scene layer asks of a backend. Scene code holds only this
// interface: it never names a concrete backend, a GL handle or a GPU table.
// A backend that has no GPU (the software rasteriser) keeps the defaults.
class IRenderBackend {
public:
  virtual ~IRenderBackend() = default;

  [[nodiscard]] virtual auto initialize() -> bool = 0;
  virtual void begin_frame() = 0;
  virtual void execute(const DrawQueue& queue, const Camera& cam) = 0;

  virtual void set_viewport(int w, int h) = 0;
  virtual void set_clear_color(float r, float g, float b, float a) = 0;
  virtual void set_animation_time(float time) noexcept = 0;
  // The man the camera follows, for the scenery that would stand before him.
  virtual void set_lens_focus(std::optional<QVector3D> focus) noexcept = 0;
  virtual void set_frame_budget(const Render::FrameBudgetConfig& config) = 0;

  [[nodiscard]] virtual auto draw_resources() const -> const DrawResources* = 0;
  [[nodiscard]] virtual auto is_ready() const -> bool {
    return draw_resources() != nullptr;
  }
  [[nodiscard]] virtual auto presented_frame() const -> const QImage* {
    return nullptr;
  }
  [[nodiscard]] virtual auto shader(const QString& name) const -> Shader* = 0;
  [[nodiscard]] virtual auto supports_shaders() const -> bool = 0;
  [[nodiscard]] virtual auto shader_quality() const -> ShaderQuality = 0;
  [[nodiscard]] virtual auto
  frame_tracker() const -> const Render::FrameTimeTracker* = 0;

  // Lighting and atmosphere the backend applies to every lit pipeline.
  virtual void
  apply_environment_lighting(const Render::EnvironmentLightingState& /*lighting*/) {}
  // The lighting the backend is drawing with, or null when it draws unlit.
  [[nodiscard]] virtual auto
  lighting_state() const noexcept -> const Render::EnvironmentLightingState* {
    return nullptr;
  }
  virtual void set_world_render_mode(WorldRenderMode /*mode*/) noexcept {}
  virtual void set_local_light_time(float /*seconds*/) noexcept {}
  virtual void reset_local_lights() noexcept {}
  virtual void set_mist_volumes(const std::vector<Render::MistVolume>& /*volumes*/) {}
  virtual void set_ground_fog(const Render::GroundFogSettings& /*fog*/) noexcept {}

  // Returns once the graphics card is no more than one frame behind. To be called
  // before a frame reads the world or the mouse, so that it shows them as they are
  // after the wait.
  virtual void wait_for_graphics_card() {}
  // To be called when all of a frame has been handed over, whatever drew it.
  virtual void frame_handed_over() {}

  // Counters from the last execute(), or null when the backend keeps none.
  [[nodiscard]] virtual auto playback_stats() const noexcept -> const PlaybackStats* {
    return nullptr;
  }

  // Whether frames behind the loading screen still have programs to try out. May be
  // asked on any thread.
  [[nodiscard]] virtual auto has_cold_programs() const noexcept -> bool {
    return false;
  }

  // Upload ahead of time, so the first frame that draws these does not stall.
  // Each returns false while something is still pending.
  virtual auto prewarm_meshes(const MeshSource& /*source*/) -> bool { return true; }
  virtual auto prewarm_instance_blocks(const InstanceBlockSource& /*source*/) -> bool {
    return true;
  }
  virtual auto prewarm_rigged_meshes(const RiggedMeshSource& /*source*/) -> bool {
    return true;
  }
  virtual auto prewarm_static_meshes(
      std::span<const std::shared_ptr<const MergedBuildingMesh>> /*meshes*/) -> bool {
    return true;
  }
};

} // namespace Render::GL
