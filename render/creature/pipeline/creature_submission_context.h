#pragma once

#include "render/geom/detail_view.h"

namespace Render::GL {
class ISubmitter;
class RiggedMeshCache;
class Shader;
} // namespace Render::GL

namespace Render::Creature::Pipeline {

class DeferredPoses;

class CreatureSubmissionContext {
public:
  CreatureSubmissionContext(Render::GL::RiggedMeshCache& rigged_meshes,
                            Render::GL::Shader*& current_shader) noexcept
      : m_rigged_meshes(&rigged_meshes)
      , m_current_shader(&current_shader) {}

  CreatureSubmissionContext(const CreatureSubmissionContext&) = delete;
  CreatureSubmissionContext(CreatureSubmissionContext&&) = delete;
  auto
  operator=(const CreatureSubmissionContext&) -> CreatureSubmissionContext& = delete;
  auto operator=(CreatureSubmissionContext&&) -> CreatureSubmissionContext& = delete;
  ~CreatureSubmissionContext() = default;

  [[nodiscard]] auto rigged_meshes() const noexcept -> Render::GL::RiggedMeshCache& {
    return *m_rigged_meshes;
  }
  [[nodiscard]] auto current_shader() const noexcept -> Render::GL::Shader* {
    return *m_current_shader;
  }
  void set_current_shader(Render::GL::Shader* shader) const noexcept {
    *m_current_shader = shader;
  }

  // How far off a body may be where it stands before anybody could tell.
  void set_detail(const Render::GL::DetailView& detail) noexcept { m_detail = detail; }
  [[nodiscard]] auto detail() const noexcept -> const Render::GL::DetailView& {
    return m_detail;
  }

  // While set, blended poses are queued there instead of being composed at once.
  // Whoever sets it must compose them before the submitted commands are drawn.
  void set_deferred_poses(DeferredPoses* poses) noexcept { m_deferred_poses = poses; }
  [[nodiscard]] auto deferred_poses() const noexcept -> DeferredPoses* {
    return m_deferred_poses;
  }

private:
  Render::GL::RiggedMeshCache* m_rigged_meshes;
  Render::GL::Shader** m_current_shader;
  DeferredPoses* m_deferred_poses{nullptr};
  Render::GL::DetailView m_detail;
};

[[nodiscard]] auto resolve_creature_submission(Render::GL::ISubmitter& out) noexcept
    -> CreatureSubmissionContext*;

[[nodiscard]] auto detached_rigged_mesh_cache() -> Render::GL::RiggedMeshCache&;

} // namespace Render::Creature::Pipeline
