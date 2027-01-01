#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <numbers>

#include "render/frame/frame_submitter.h"
#include "render/geom/arrow.h"

namespace Render::GL::ArrowDrawing {

inline constexpr float k_rad_to_deg = 180.0F / std::numbers::pi_v<float>;
inline constexpr float k_streak_xy_scale = 0.62F;

[[nodiscard]] inline auto scaled_color(const QVector3D& color,
                                       float scale) -> QVector3D {
  return {std::clamp(color.x() * scale, 0.0F, 1.0F),
          std::clamp(color.y() * scale, 0.0F, 1.0F),
          std::clamp(color.z() * scale, 0.0F, 1.0F)};
}

inline void draw_arrow_glow(FrameSubmitter* renderer,
                            GL::Mesh* shaft,
                            GL::Mesh* tip,
                            const QMatrix4x4& model,
                            const QVector3D& glow,
                            float alpha_scale) {
  using Geom::Arrow;

  QMatrix4x4 sheath = model;
  sheath.scale(Arrow::k_shaft_glow_xy_scale, Arrow::k_shaft_glow_xy_scale, 1.0F);
  renderer->mesh(shaft, sheath, glow, nullptr, Arrow::k_shaft_glow_alpha * alpha_scale);

  QMatrix4x4 head = model;
  head.translate(0.0F, 0.0F, Arrow::k_head_center_z);
  head.scale(Arrow::k_head_glow_xy_scale,
             Arrow::k_head_glow_xy_scale,
             Arrow::k_head_glow_z_scale);
  head.translate(0.0F, 0.0F, -Arrow::k_head_center_z);
  renderer->mesh(tip, head, glow, nullptr, Arrow::k_head_glow_alpha * alpha_scale);
}

inline void scale_arrow(QMatrix4x4& model, float scale, float length_scale) {
  using Geom::Arrow;
  model.translate(
      0.0F, 0.0F, -Arrow::k_arrow_z_scale * Arrow::k_arrow_z_translate_factor);
  model.scale(Arrow::k_arrow_xy_scale * scale,
              Arrow::k_arrow_xy_scale * scale,
              Arrow::k_arrow_z_scale * scale * length_scale);
}

inline void draw_fletching(FrameSubmitter* renderer,
                           Mesh* mesh,
                           const QMatrix4x4& model,
                           const QVector3D& color,
                           float alpha) {
  using Geom::Arrow;
  QMatrix4x4 fletching = model;
  fletching.translate(
      0.0F, 0.0F, -Arrow::k_arrow_z_scale * Arrow::k_fletch_z_offset_factor);
  fletching.scale(
      Arrow::k_fletch_xy_scale, Arrow::k_fletch_xy_scale, Arrow::k_fletch_z_scale);
  renderer->mesh(mesh, fletching, color, nullptr, alpha);
}

} // namespace Render::GL::ArrowDrawing
