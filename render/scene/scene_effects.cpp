#include "render/frame/effects_submitter.h"
#include "render/scene/scene_renderer.h"

namespace Render::GL {

void Renderer::healing_beam(const QVector3D& start,
                            const QVector3D& end,
                            const QVector3D& color,
                            float progress,
                            float beam_width,
                            float intensity,
                            float time) {
  if (!m_submission_visibility.accepts_segment(
          start, end, beam_width, SubmissionFogMode::VisibleOnly)) {
    return;
  }
  m_effects_submitter->healing_beam(
      m_active_queue, start, end, color, progress, beam_width, intensity, time);
}

void Renderer::healer_aura(const QVector3D& position,
                           const QVector3D& color,
                           float radius,
                           float intensity,
                           float time) {
  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->healer_aura(
      m_active_queue, position, color, radius, intensity, time);
}

void Renderer::combat_dust(const QVector3D& position,
                           const QVector3D& color,
                           float radius,
                           float intensity,
                           float time) {
  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->combat_dust(
      m_active_queue, position, color, radius, intensity, time);
}

void Renderer::hearth_smoke(const QVector3D& position,
                            const QVector3D& color,
                            float radius,
                            float intensity,
                            float time) {

  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->hearth_smoke(
      m_active_queue, position, color, radius, intensity, time);
}

void Renderer::building_flame(const QVector3D& position,
                              const QVector3D& color,
                              float radius,
                              float intensity,
                              float time) {
  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->building_flame(
      m_active_queue, position, color, radius, intensity, time);
}

void Renderer::burning_flame(const QVector3D& position,
                             const QVector3D& color,
                             float radius,
                             float intensity,
                             float time) {
  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->burning_flame(
      m_active_queue, position, color, radius, intensity, time);
}

void Renderer::fireball(const QVector3D& position,
                        const QVector3D& color,
                        float radius,
                        float intensity,
                        float time) {
  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->fireball(
      m_active_queue, position, color, radius, intensity, time);
}

void Renderer::stone_impact(const QVector3D& position,
                            const QVector3D& color,
                            float radius,
                            float intensity,
                            float time) {
  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->stone_impact(
      m_active_queue, position, color, radius, intensity, time);
}

void Renderer::metal_spark(const QVector3D& position,
                           const QVector3D& color,
                           float radius,
                           float intensity,
                           float time,
                           const QVector3D& direction) {
  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->metal_spark(
      m_active_queue, position, color, radius, intensity, time, direction);
}

void Renderer::spatter(const QVector3D& position,
                       const QVector3D& color,
                       float radius,
                       float intensity,
                       float time,
                       const QVector3D& way,
                       float height) {
  // The small chips fly a good deal further than the large ones.
  constexpr float k_flung = 4.0F;
  if (!m_submission_visibility.accepts_sphere(position,
                                              radius * k_flung,
                                              SubmissionFogMode::VisibleOnly,
                                              FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->spatter(
      m_active_queue, position, color, radius, intensity, time, way, height);
}

void Renderer::shock_ring(const QVector3D& position,
                          const QVector3D& color,
                          float radius,
                          float intensity,
                          float time) {
  if (!m_submission_visibility.accepts_sphere(
          position, radius, SubmissionFogMode::VisibleOnly, FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->shock_ring(
      m_active_queue, position, color, radius, intensity, time);
}

void Renderer::dark_portal(const QVector3D& sill,
                           const QVector3D& along,
                           float half_width,
                           float openness,
                           float seed,
                           float time) {
  QVector3D const middle = sill + QVector3D(0.0F, 1.4F * half_width, 0.0F);
  if (!m_submission_visibility.accepts_sphere(middle,
                                              2.4F * half_width,
                                              SubmissionFogMode::VisibleOnly,
                                              FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->dark_portal(
      m_active_queue, sill, along, half_width, openness, seed, time);
}

void Renderer::blade_trail(const Render::BladeSlice& slice, const QVector3D& color) {
  if (!m_submission_visibility.accepts_sphere(
          slice.to_tip,
          slice.to_tip.distanceToPoint(slice.to_base),
          SubmissionFogMode::VisibleOnly,
          FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->blade_trail(m_active_queue, slice, color);
}

void Renderer::lightning(const QVector3D& from,
                         const QVector3D& struck,
                         const QVector3D& color,
                         float width,
                         float intensity,
                         int strike) {
  // Tested around its middle: the foot of a tall bolt can be out of view.
  if (!m_submission_visibility.accepts_sphere((from + struck) * 0.5F,
                                              (from - struck).length() * 0.55F,
                                              SubmissionFogMode::VisibleOnly,
                                              FogExtent::Anchor)) {
    return;
  }
  m_effects_submitter->lightning(
      m_active_queue, from, struck, color, width, intensity, strike);
}

} // namespace Render::GL
