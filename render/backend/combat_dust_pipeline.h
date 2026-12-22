#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <QtGui/qopengl.h>

#include <array>
#include <cstddef>
#include <vector>

#include "render/backend/mesh_buffers.h"
#include "render/backend/pipeline_draw_context.h"
#include "render/backend/pipeline_interface.h"
#include "render/frame/draw_queue.h"
#include "render/gl/shader.h"

namespace Render::GL {
class ShaderCache;

namespace BackendPipelines {

enum class EffectType {
  Dust = 0,
  Flame = 1,
  StoneImpact = 2,
  Fireball = 3,
  BurningFlame = 4,
  MetalSpark = 5,
  WeaponArc = 6,
  HearthSmoke = 7,
  Lightning = 8
};

class CombatDustPipeline final : public IPipeline {
public:
  explicit CombatDustPipeline(GL::ShaderCache* shader_cache)
      : m_shader_cache(shader_cache) {}
  ~CombatDustPipeline() override { shutdown(); }

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override;

  void set_view_position(const QVector3D& view_position) {
    m_view_position = view_position;
  }

  void draw_dust_effects(const PreparedBatch& prepared, PipelineDrawContext& context);
  void draw_blood_pools(const PreparedBatch& prepared, PipelineDrawContext& context);

private:
  auto create_dust_geometry(StaticMeshBuffers& mesh,
                            int height_levels,
                            int angle_segments) -> bool;
  auto bind_instances(StaticMeshBuffers& mesh, bool blood) -> bool;
  void draw_instances(const StaticMeshBuffers& mesh,
                      const void* instances,
                      std::size_t count,
                      std::size_t stride);
  auto effect_mesh(EffectType type) -> StaticMeshBuffers&;
  auto create_hearth_smoke_geometry() -> bool;
  auto create_fireball_geometry() -> bool;
  auto create_metal_spark_geometry() -> bool;
  auto create_weapon_arc_geometry() -> bool;
  auto create_lightning_geometry() -> bool;
  auto create_blood_geometry() -> bool;
  void release_geometry();

  GL::ShaderCache* m_shader_cache = nullptr;
  GL::Shader* m_dust_shader = nullptr;
  GL::Shader* m_blood_shader = nullptr;

  StaticMeshBuffers m_dust_mesh;
  StaticMeshBuffers m_coarse_dust_mesh;
  StaticMeshBuffers m_hearth_smoke_mesh;
  StaticMeshBuffers m_fireball_mesh;
  StaticMeshBuffers m_metal_spark_mesh;
  StaticMeshBuffers m_weapon_arc_mesh;
  StaticMeshBuffers m_lightning_mesh;
  StaticMeshBuffers m_blood_mesh;

  struct DustUniforms {
    GL::Shader::UniformHandle effect_type{GL::Shader::InvalidUniform};
    GL::Shader::UniformHandle camera_pos{GL::Shader::InvalidUniform};
  };

  // Keep the original CPU-composed MVP for coplanar depth consistency.
  struct DustInstance {
    std::array<float, 16> mvp;
    std::array<float, 16> model;
    std::array<float, 4> center_radius;
    std::array<float, 4> color_time;
    std::array<float, 2> intensity_span;
  };
  struct BloodInstance {
    std::array<float, 16> mvp;
    std::array<float, 4> shape;
    float seed;
  };

  std::vector<DustInstance> m_dust_instances;
  std::vector<BloodInstance> m_blood_instances;

  QVector3D m_view_position;
  DustUniforms m_uniforms;
};

} // namespace BackendPipelines
} // namespace Render::GL
