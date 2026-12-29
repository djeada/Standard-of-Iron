#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <utility>

#include "render/frame/draw_queue.h"
#include "render/frame/material.h"
#include "render/frame/primitive_batch.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"

namespace Render::GL {
class Mesh;
class Texture;
struct Material;
class FrameSubmitter;
} // namespace Render::GL

namespace Render::Creature::Pipeline {
class CreatureSubmissionContext;
} // namespace Render::Creature::Pipeline

namespace Render::GL {

class ISubmitter {
public:
  ISubmitter() = default;
  ISubmitter(const ISubmitter&) = default;
  ISubmitter(ISubmitter&&) = default;
  auto operator=(const ISubmitter&) -> ISubmitter& = default;
  auto operator=(ISubmitter&&) -> ISubmitter& = default;
  virtual ~ISubmitter() = default;
  [[nodiscard]] virtual auto unwrap_submitter() noexcept -> ISubmitter* { return this; }
  [[nodiscard]] virtual auto creature_submission() noexcept
      -> Render::Creature::Pipeline::CreatureSubmissionContext* {
    return nullptr;
  }
  virtual void mesh(Mesh* mesh,
                    const QMatrix4x4& model,
                    const QVector3D& color,
                    Texture* tex = nullptr,
                    float alpha = 1.0F,
                    int material_id = 0) = 0;
  virtual void banner(Mesh* mesh,
                      const QMatrix4x4& model,
                      const QVector3D& color,
                      const QVector3D& trim_color,
                      Texture* tex = nullptr,
                      float alpha = 1.0F,
                      int material_id = 0) {
    (void)trim_color;
    this->mesh(mesh, model, color, tex, alpha, material_id);
  }

  virtual void part(Mesh* mesh,
                    Material* material,
                    const QMatrix4x4& model,
                    const QVector3D& color,
                    Texture* tex = nullptr,
                    float alpha = 1.0F,
                    int material_id = 0) {
    (void)material;
    this->mesh(mesh, model, color, tex, alpha, material_id);
  }

  virtual void render_instance(const RenderInstance& instance) {
    if (!submit_baked_source_parts(*this, instance)) {
      submit_render_instance(*this, instance);
    }
  }

  virtual void rigged(const RiggedCreatureCmd& cmd) { (void)cmd; }
  virtual void rigged(RiggedCreatureCmd&& cmd) { rigged(cmd); }
  virtual void cylinder(const QVector3D& start,
                        const QVector3D& end,
                        float radius,
                        const QVector3D& color,
                        float alpha = 1.0F) = 0;
  virtual void ground_marker(const GroundMarkerCmd& marker) = 0;
  virtual void grid(const QMatrix4x4& model,
                    const QVector3D& color,
                    float cell_size,
                    float thickness,
                    float extent) = 0;
  virtual void selection_smoke(const QMatrix4x4& model,
                               const QVector3D& color,
                               float base_alpha = 0.15F) = 0;
  virtual void healing_beam(const QVector3D& start,
                            const QVector3D& end,
                            const QVector3D& color,
                            float progress,
                            float beam_width,
                            float intensity,
                            float time) = 0;
  virtual void healer_aura(const QVector3D& position,
                           const QVector3D& color,
                           float radius,
                           float intensity,
                           float time) = 0;

  virtual void vessel_wake(const VesselWake&) {}

  virtual void local_light(const Render::LocalLight& light) { (void)light; }

  virtual void hearth_smoke(const QVector3D& position,
                            const QVector3D& color,
                            float radius,
                            float intensity,
                            float time) {
    (void)position;
    (void)color;
    (void)radius;
    (void)intensity;
    (void)time;
  }
  // A ball of fire in the air. It gives no light of its own either.
  virtual void fireball(const QVector3D& position,
                        const QVector3D& color,
                        float radius,
                        float intensity,
                        float time) {
    (void)position;
    (void)color;
    (void)radius;
    (void)intensity;
    (void)time;
  }
  // Upright tongues of fire on a foot this wide. It gives no light of its own. The
  // color says which of the two fires it is, see fire.h.
  virtual void building_flame(const QVector3D& position,
                              const QVector3D& color,
                              float radius,
                              float intensity,
                              float time) {
    (void)position;
    (void)color;
    (void)radius;
    (void)intensity;
    (void)time;
  }
  virtual void combat_dust(const QVector3D& position,
                           const QVector3D& color,
                           float radius,
                           float intensity,
                           float time) = 0;
  virtual void stone_impact(const QVector3D& position,
                            const QVector3D& color,
                            float radius,
                            float intensity,
                            float time) = 0;
  virtual void mode_indicator(const QMatrix4x4& model,
                              int mode_type,
                              const QVector3D& color,
                              float alpha = 1.0F) = 0;
};

class ForwardingSubmitter : public ISubmitter {
public:
  explicit ForwardingSubmitter(ISubmitter& inner)
      : m_inner(inner) {}

  [[nodiscard]] auto unwrap_submitter() noexcept -> ISubmitter* override {
    return m_inner.unwrap_submitter();
  }

  void mesh(Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D& color,
            Texture* tex = nullptr,
            float alpha = 1.0F,
            int material_id = 0) override {
    m_inner.mesh(mesh, model, color, tex, alpha, material_id);
  }
  void banner(Mesh* mesh,
              const QMatrix4x4& model,
              const QVector3D& color,
              const QVector3D& trim_color,
              Texture* tex = nullptr,
              float alpha = 1.0F,
              int material_id = 0) override {
    m_inner.banner(mesh, model, color, trim_color, tex, alpha, material_id);
  }
  void part(Mesh* mesh,
            Material* material,
            const QMatrix4x4& model,
            const QVector3D& color,
            Texture* tex = nullptr,
            float alpha = 1.0F,
            int material_id = 0) override {
    m_inner.part(mesh, material, model, color, tex, alpha, material_id);
  }
  void render_instance(const RenderInstance& instance) override {
    m_inner.render_instance(instance);
  }
  void rigged(const RiggedCreatureCmd& cmd) override { m_inner.rigged(cmd); }
  void rigged(RiggedCreatureCmd&& cmd) override { m_inner.rigged(std::move(cmd)); }
  void cylinder(const QVector3D& start,
                const QVector3D& end,
                float radius,
                const QVector3D& color,
                float alpha = 1.0F) override {
    m_inner.cylinder(start, end, radius, color, alpha);
  }
  void ground_marker(const GroundMarkerCmd& marker) override {
    m_inner.ground_marker(marker);
  }
  void grid(const QMatrix4x4& model,
            const QVector3D& color,
            float cell_size,
            float thickness,
            float extent) override {
    m_inner.grid(model, color, cell_size, thickness, extent);
  }
  void selection_smoke(const QMatrix4x4& model,
                       const QVector3D& color,
                       float base_alpha = 0.15F) override {
    m_inner.selection_smoke(model, color, base_alpha);
  }
  void healing_beam(const QVector3D& start,
                    const QVector3D& end,
                    const QVector3D& color,
                    float progress,
                    float beam_width,
                    float intensity,
                    float time) override {
    m_inner.healing_beam(start, end, color, progress, beam_width, intensity, time);
  }
  void healer_aura(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) override {
    m_inner.healer_aura(position, color, radius, intensity, time);
  }
  void vessel_wake(const VesselWake& wake) override { m_inner.vessel_wake(wake); }
  void local_light(const Render::LocalLight& light) override {
    m_inner.local_light(light);
  }
  void hearth_smoke(const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) override {
    m_inner.hearth_smoke(position, color, radius, intensity, time);
  }
  void building_flame(const QVector3D& position,
                      const QVector3D& color,
                      float radius,
                      float intensity,
                      float time) override {
    m_inner.building_flame(position, color, radius, intensity, time);
  }
  void fireball(const QVector3D& position,
                const QVector3D& color,
                float radius,
                float intensity,
                float time) override {
    m_inner.fireball(position, color, radius, intensity, time);
  }
  void combat_dust(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) override {
    m_inner.combat_dust(position, color, radius, intensity, time);
  }
  void stone_impact(const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) override {
    m_inner.stone_impact(position, color, radius, intensity, time);
  }
  void mode_indicator(const QMatrix4x4& model,
                      int mode_type,
                      const QVector3D& color,
                      float alpha = 1.0F) override {
    m_inner.mode_indicator(model, mode_type, color, alpha);
  }

protected:
  [[nodiscard]] auto inner() noexcept -> ISubmitter& { return m_inner; }

private:
  ISubmitter& m_inner;
};

namespace detail {
inline auto decompose_unit_cylinder(const QMatrix4x4& model,
                                    QVector3D& start,
                                    QVector3D& end,
                                    float& radius) -> bool {
  start = model.map(QVector3D(0.0F, -0.5F, 0.0F));
  end = model.map(QVector3D(0.0F, 0.5F, 0.0F));
  QVector3D const sx = model.mapVector(QVector3D(1.0F, 0.0F, 0.0F));
  QVector3D const sz = model.mapVector(QVector3D(0.0F, 0.0F, 1.0F));
  radius = 0.5F * (sx.length() + sz.length());
  return radius > 0.0F;
}
} // namespace detail

class QueueSubmitter : public ISubmitter {
public:
  explicit QueueSubmitter(DrawQueue* queue)
      : m_queue(queue) {}

  [[nodiscard]] Shader* shader() const { return m_shader; }
  void set_shader(Shader* shader) { m_shader = shader; }

  void mesh(Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D& color,
            Texture* tex = nullptr,
            float alpha = 1.0F,
            int material_id = 0) override {
    if ((m_queue == nullptr) || (mesh == nullptr)) {
      return;
    }

    static Mesh* const unit_cylinder_mesh = get_unit_cylinder();
    if (mesh == unit_cylinder_mesh && (tex == nullptr) && (m_shader == nullptr)) {
      QVector3D start;
      QVector3D end;
      float radius = 0.0F;
      if (detail::decompose_unit_cylinder(model, start, end, radius)) {
        CylinderCmd cyl;
        cyl.start = start;
        cyl.end = end;
        cyl.radius = radius;
        cyl.color = color;
        cyl.alpha = alpha;
        m_queue->submit(std::move(cyl));
        return;
      }
    }
    MeshCmd cmd;
    cmd.mesh = mesh;
    cmd.texture = tex;
    cmd.model = model;
    cmd.color = color;
    cmd.alpha = alpha;
    cmd.material_id = material_id;
    cmd.shader = m_shader;
    m_queue->submit(std::move(cmd));
  }

  void banner(Mesh* mesh,
              const QMatrix4x4& model,
              const QVector3D& color,
              const QVector3D& trim_color,
              Texture* tex = nullptr,
              float alpha = 1.0F,
              int material_id = 0) override {
    if ((m_queue == nullptr) || (mesh == nullptr)) {
      return;
    }

    MeshCmd cmd;
    cmd.mesh = mesh;
    cmd.texture = tex;
    cmd.model = model;
    cmd.color = color;
    cmd.trim_color = trim_color;
    cmd.has_trim_color = true;
    cmd.alpha = alpha;
    cmd.material_id = material_id;
    cmd.shader = m_shader;
    m_queue->submit(std::move(cmd));
  }

  void part(Mesh* mesh,
            Material* material,
            const QMatrix4x4& model,
            const QVector3D& color,
            Texture* tex = nullptr,
            float alpha = 1.0F,
            int material_id = 0) override {
    if ((m_queue == nullptr) || (mesh == nullptr)) {
      return;
    }
    if (material == nullptr) {

      this->mesh(mesh, model, color, tex, alpha, material_id);
      return;
    }
    DrawPartCmd cmd;
    cmd.mesh = mesh;
    cmd.material = material;
    cmd.world = model;
    cmd.color = color;
    cmd.alpha = alpha;
    cmd.texture = tex;
    cmd.material_id = material_id;
    m_queue->submit(std::move(cmd));
  }

  void rigged(const RiggedCreatureCmd& cmd) override {
    if (m_queue == nullptr || cmd.mesh == nullptr) {
      return;
    }
    m_queue->submit(cmd);
  }
  void rigged(RiggedCreatureCmd&& cmd) override {
    if (m_queue == nullptr || cmd.mesh == nullptr) {
      return;
    }
    m_queue->submit(std::move(cmd));
  }
  void cylinder(const QVector3D& start,
                const QVector3D& end,
                float radius,
                const QVector3D& color,
                float alpha = 1.0F) override {
    if (m_queue == nullptr) {
      return;
    }
    CylinderCmd cmd;
    cmd.start = start;
    cmd.end = end;
    cmd.radius = radius;
    cmd.color = color;
    cmd.alpha = alpha;
    m_queue->submit(std::move(cmd));
  }
  void ground_marker(const GroundMarkerCmd& marker) override {
    if (m_queue == nullptr) {
      return;
    }
    GroundMarkerCmd cmd = marker;
    m_queue->submit(std::move(cmd));
  }
  void grid(const QMatrix4x4& model,
            const QVector3D& color,
            float cell_size,
            float thickness,
            float extent) override {
    if (m_queue == nullptr) {
      return;
    }
    GridCmd cmd;
    cmd.model = model;
    cmd.color = color;
    cmd.cell_size = cell_size;
    cmd.thickness = thickness;
    cmd.extent = extent;
    m_queue->submit(std::move(cmd));
  }
  void selection_smoke(const QMatrix4x4& model,
                       const QVector3D& color,
                       float base_alpha = 0.15F) override {
    if (m_queue == nullptr) {
      return;
    }
    SelectionSmokeCmd cmd;
    cmd.model = model;
    cmd.color = color;
    cmd.base_alpha = base_alpha;
    m_queue->submit(std::move(cmd));
  }
  void healing_beam(const QVector3D& start,
                    const QVector3D& end,
                    const QVector3D& color,
                    float progress,
                    float beam_width,
                    float intensity,
                    float time) override {
    if (m_queue == nullptr) {
      return;
    }
    EffectBatchCmd cmd;
    cmd.kind = EffectBatchCmd::Kind::HealingBeam;
    cmd.position = start;
    cmd.end_pos = end;
    cmd.color = color;
    cmd.progress = progress;
    cmd.beam_width = beam_width;
    cmd.intensity = intensity;
    cmd.time = time;
    cmd.priority = CommandPriority::High;
    m_queue->submit(std::move(cmd));
  }
  void healer_aura(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) override {
    if (m_queue == nullptr) {
      return;
    }
    EffectBatchCmd cmd;
    cmd.kind = EffectBatchCmd::Kind::HealerAura;
    cmd.position = position;
    cmd.color = color;
    cmd.radius = radius;
    cmd.intensity = intensity;
    cmd.time = time;
    m_queue->submit(std::move(cmd));
  }
  void vessel_wake(const VesselWake& wake) override {
    if (m_queue != nullptr) {
      m_queue->submit_wake(wake);
    }
  }
  void local_light(const Render::LocalLight& light) override {
    if (m_queue == nullptr || light.intensity <= 0.0F || light.radius <= 0.0F) {
      return;
    }
    m_queue->submit_local_light(light);
  }
  void hearth_smoke(const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) override {
    if (m_queue == nullptr) {
      return;
    }
    EffectBatchCmd cmd;
    cmd.kind = EffectBatchCmd::Kind::HearthSmoke;
    cmd.position = position;
    cmd.color = color;
    cmd.radius = radius;
    cmd.intensity = intensity;
    cmd.time = time;
    cmd.priority = CommandPriority::Low;
    m_queue->submit(std::move(cmd));
  }
  void building_flame(const QVector3D& position,
                      const QVector3D& color,
                      float radius,
                      float intensity,
                      float time) override {
    if (m_queue == nullptr) {
      return;
    }
    EffectBatchCmd cmd;
    cmd.kind = EffectBatchCmd::Kind::BuildingFlame;
    cmd.position = position;
    cmd.color = color;
    cmd.radius = radius;
    cmd.intensity = intensity;
    cmd.time = time;
    cmd.priority = CommandPriority::Low;
    m_queue->submit(std::move(cmd));
  }
  void fireball(const QVector3D& position,
                const QVector3D& color,
                float radius,
                float intensity,
                float time) override {
    if (m_queue == nullptr) {
      return;
    }
    EffectBatchCmd cmd;
    cmd.kind = EffectBatchCmd::Kind::Fireball;
    cmd.position = position;
    cmd.color = color;
    cmd.radius = radius;
    cmd.intensity = intensity;
    cmd.time = time;
    cmd.priority = CommandPriority::High;
    m_queue->submit(std::move(cmd));
  }
  void combat_dust(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) override {
    if (m_queue == nullptr) {
      return;
    }
    EffectBatchCmd cmd;
    cmd.kind = EffectBatchCmd::Kind::CombatDust;
    cmd.position = position;
    cmd.color = color;
    cmd.radius = radius;
    cmd.intensity = intensity;
    cmd.time = time;
    cmd.priority = CommandPriority::Low;
    m_queue->submit(std::move(cmd));
  }
  void stone_impact(const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) override {
    if (m_queue == nullptr) {
      return;
    }
    EffectBatchCmd cmd;
    cmd.kind = EffectBatchCmd::Kind::StoneImpact;
    cmd.position = position;
    cmd.color = color;
    cmd.radius = radius;
    cmd.intensity = intensity;
    cmd.time = time;
    cmd.priority = CommandPriority::High;
    m_queue->submit(std::move(cmd));
  }
  void mode_indicator(const QMatrix4x4& model,
                      int mode_type,
                      const QVector3D& color,
                      float alpha = 1.0F) override {
    if (m_queue == nullptr) {
      return;
    }
    ModeIndicatorCmd cmd;
    cmd.model = model;
    cmd.mode_type = mode_type;
    cmd.color = color;
    cmd.alpha = alpha;
    m_queue->submit(std::move(cmd));
  }

private:
  DrawQueue* m_queue = nullptr;
  Shader* m_shader = nullptr;
};

class BatchingSubmitter : public ISubmitter {
public:
  explicit BatchingSubmitter(ISubmitter* fallback, PrimitiveBatcher* batcher = nullptr)
      : m_fallback(fallback)
      , m_batcher(batcher) {}

  [[nodiscard]] auto unwrap_submitter() noexcept -> ISubmitter* override {
    return m_fallback != nullptr ? m_fallback->unwrap_submitter() : this;
  }

  void set_enabled(bool enabled) { m_enabled = enabled; }

  void mesh(Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D& color,
            Texture* tex = nullptr,
            float alpha = 1.0F,
            int material_id = 0) override {

    if (m_enabled && m_batcher != nullptr && tex == nullptr) {
      static Mesh* const unit_sphere_mesh = get_unit_sphere();
      static Mesh* const unit_cylinder_mesh = get_unit_cylinder();
      static Mesh* const unit_cone_mesh = get_unit_cone();

      if (mesh == unit_sphere_mesh) {
        m_batcher->add_sphere(model, color, alpha);
        return;
      }
      if (mesh == unit_cylinder_mesh) {
        m_batcher->add_cylinder(model, color, alpha);
        return;
      }
      if (mesh == unit_cone_mesh) {
        m_batcher->add_cone(model, color, alpha);
        return;
      }
    }

    if (m_fallback != nullptr) {
      m_fallback->mesh(mesh, model, color, tex, alpha, material_id);
    }
  }

  void banner(Mesh* mesh,
              const QMatrix4x4& model,
              const QVector3D& color,
              const QVector3D& trim_color,
              Texture* tex = nullptr,
              float alpha = 1.0F,
              int material_id = 0) override {
    if (m_fallback != nullptr) {
      m_fallback->banner(mesh, model, color, trim_color, tex, alpha, material_id);
    }
  }

  void render_instance(const RenderInstance& instance) override {
    if (m_fallback != nullptr && instance.default_texture != nullptr) {
      m_fallback->render_instance(instance);
      return;
    }
    submit_render_instance(*this, instance);
  }

  void cylinder(const QVector3D& start,
                const QVector3D& end,
                float radius,
                const QVector3D& color,
                float alpha = 1.0F) override {

    if (m_fallback != nullptr) {
      m_fallback->cylinder(start, end, radius, color, alpha);
    }
  }

  void ground_marker(const GroundMarkerCmd& marker) override {
    if (m_fallback != nullptr) {
      m_fallback->ground_marker(marker);
    }
  }

  void grid(const QMatrix4x4& model,
            const QVector3D& color,
            float cell_size,
            float thickness,
            float extent) override {
    if (m_fallback != nullptr) {
      m_fallback->grid(model, color, cell_size, thickness, extent);
    }
  }

  void selection_smoke(const QMatrix4x4& model,
                       const QVector3D& color,
                       float base_alpha = 0.15F) override {
    if (m_fallback != nullptr) {
      m_fallback->selection_smoke(model, color, base_alpha);
    }
  }

  void healing_beam(const QVector3D& start,
                    const QVector3D& end,
                    const QVector3D& color,
                    float progress,
                    float beam_width,
                    float intensity,
                    float time) override {
    if (m_fallback != nullptr) {
      m_fallback->healing_beam(
          start, end, color, progress, beam_width, intensity, time);
    }
  }

  void healer_aura(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) override {
    if (m_fallback != nullptr) {
      m_fallback->healer_aura(position, color, radius, intensity, time);
    }
  }

  void vessel_wake(const VesselWake& wake) override {
    if (m_fallback != nullptr) {
      m_fallback->vessel_wake(wake);
    }
  }

  void local_light(const Render::LocalLight& light) override {
    if (m_fallback != nullptr) {
      m_fallback->local_light(light);
    }
  }

  void hearth_smoke(const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) override {
    if (m_fallback != nullptr) {
      m_fallback->hearth_smoke(position, color, radius, intensity, time);
    }
  }

  void building_flame(const QVector3D& position,
                      const QVector3D& color,
                      float radius,
                      float intensity,
                      float time) override {
    if (m_fallback != nullptr) {
      m_fallback->building_flame(position, color, radius, intensity, time);
    }
  }

  void fireball(const QVector3D& position,
                const QVector3D& color,
                float radius,
                float intensity,
                float time) override {
    if (m_fallback != nullptr) {
      m_fallback->fireball(position, color, radius, intensity, time);
    }
  }

  void combat_dust(const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) override {
    if (m_fallback != nullptr) {
      m_fallback->combat_dust(position, color, radius, intensity, time);
    }
  }

  void stone_impact(const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) override {
    if (m_fallback != nullptr) {
      m_fallback->stone_impact(position, color, radius, intensity, time);
    }
  }

  void mode_indicator(const QMatrix4x4& model,
                      int mode_type,
                      const QVector3D& color,
                      float alpha = 1.0F) override {
    if (m_fallback != nullptr) {
      m_fallback->mode_indicator(model, mode_type, color, alpha);
    }
  }

  void rigged(const RiggedCreatureCmd& cmd) override {
    if (m_fallback != nullptr) {
      m_fallback->rigged(cmd);
    }
  }
  void rigged(RiggedCreatureCmd&& cmd) override {
    if (m_fallback != nullptr) {
      m_fallback->rigged(std::move(cmd));
    }
  }

private:
  ISubmitter* m_fallback = nullptr;
  PrimitiveBatcher* m_batcher = nullptr;
  bool m_enabled = true;
};

} // namespace Render::GL
