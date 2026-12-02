#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QOpenGLShaderProgram>
#include <QOpenGLTexture>
#include <QTextStream>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QtGlobal>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <unordered_map>
#include <utility>
#include <vector>

#include "render/backend/campaign_map/campaign_map_renderer.h"
#include "render/geom/campaign_map/campaign_map_camera.h"
#include "render/geom/campaign_map/campaign_map_film.h"
#include "render/geom/campaign_map/campaign_map_render_utils.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/shader.h"
#include "utils/resource_utils.h"

namespace Render::GL::CampaignMap {

void CampaignMapRenderer::draw_symbol_layer(const CartographicSymbolLayer& layer,
                                            const QMatrix4x4& mvp,
                                            float z_offset) {
  if (!layer.ready || !layer.vao || layer.spans.empty()) {
    return;
  }

  m_line_program.bind();
  m_line_program.setUniformValue("u_mvp", mvp);

  if (layer.show_shadow) {
    m_line_program.setUniformValue("u_z", z_offset);
    m_line_program.setUniformValue("u_color", layer.shadow_color);
    glBindVertexArray(layer.vao.id());
    for (const auto& span : layer.spans) {
      glDrawArrays(GL_LINE_STRIP, span.start, span.count);
    }
    glBindVertexArray(0);
  }

  m_line_program.setUniformValue("u_z", z_offset + 0.001F);
  m_line_program.setUniformValue("u_color", layer.fill_color);
  glBindVertexArray(layer.vao.id());
  for (const auto& span : layer.spans) {
    glDrawArrays(GL_LINE_STRIP, span.start, span.count);
  }
  glBindVertexArray(0);

  m_line_program.setUniformValue("u_z", z_offset + 0.002F);
  m_line_program.setUniformValue("u_color", layer.stroke_color);
  glBindVertexArray(layer.vao.id());
  for (const auto& span : layer.spans) {
    glDrawArrays(GL_LINE_STRIP, span.start, span.count);
  }
  glBindVertexArray(0);

  m_line_program.release();
}

void CampaignMapRenderer::draw_line_layer(const LineLayer& layer,
                                          const QMatrix4x4& mvp,
                                          float z_offset) {
  if (!layer.ready || !layer.vao || layer.spans.empty()) {
    return;
  }

  const bool clipped =
      layer.clip_to_land && m_province_program.isLinked() && m_base_texture != nullptr;
  QOpenGLShaderProgram& program = clipped ? m_province_program : m_line_program;

  program.bind();
  program.setUniformValue("u_mvp", mvp);
  if (clipped) {
    program.setUniformValue("u_base_texture", 0);
    program.setUniformValue("u_use_parchment", false);
    glActiveTexture(GL_TEXTURE0);
    m_base_texture->bind();
  }

  if (layer.double_stroke) {

    glLineWidth(layer.width * layer.outer_width_ratio);
    program.setUniformValue("u_z", z_offset);
    program.setUniformValue("u_color", layer.outer_color);

    glBindVertexArray(layer.vao.id());
    for (const auto& span : layer.spans) {
      glDrawArrays(GL_LINE_STRIP, span.start, span.count);
    }

    glLineWidth(layer.width * layer.inner_width_ratio);
    program.setUniformValue("u_z", z_offset + 0.001F);
    program.setUniformValue("u_color", layer.inner_color);

    for (const auto& span : layer.spans) {
      glDrawArrays(GL_LINE_STRIP, span.start, span.count);
    }
    glBindVertexArray(0);
  } else {

    glLineWidth(layer.width);
    program.setUniformValue("u_z", z_offset);
    program.setUniformValue("u_color", layer.color);

    glBindVertexArray(layer.vao.id());
    for (const auto& span : layer.spans) {
      glDrawArrays(GL_LINE_STRIP, span.start, span.count);
    }
    glBindVertexArray(0);
  }

  if (clipped) {
    m_base_texture->release();
  }
  program.release();
}

auto CampaignMapRenderer::safe_normalized(const QVector2D& v) -> QVector2D {
  const float len = v.length();
  if (len < 1e-5F) {
    return QVector2D(0.0F, 0.0F);
  }
  return v / len;
}

auto CampaignMapRenderer::perp(const QVector2D& v) -> QVector2D {
  return QVector2D(-v.y(), v.x());
}

void CampaignMapRenderer::build_path_strip(const std::vector<QVector2D>& input,
                                           float half_width,
                                           std::vector<QVector2D>& out) const {
  out.clear();
  if (input.size() < 2 || half_width <= 0.0F) {
    return;
  }

  std::vector<QVector2D> points;
  points.reserve(input.size());
  for (const auto& pt : input) {
    if (points.empty()) {
      points.push_back(pt);
      continue;
    }
    const QVector2D delta = pt - points.back();
    if (QVector2D::dotProduct(delta, delta) > 1e-10F) {
      points.push_back(pt);
    }
  }
  if (points.size() < 2) {
    return;
  }

  out.reserve(points.size() * 2);

  for (size_t i = 0; i < points.size(); ++i) {
    QVector2D offset;
    if (i == 0) {
      const QVector2D dir = safe_normalized(points[1] - points[0]);
      offset = perp(dir) * half_width;
    } else if (i + 1 == points.size()) {
      const QVector2D dir = safe_normalized(points[i] - points[i - 1]);
      offset = perp(dir) * half_width;
    } else {
      QVector2D dir0 = safe_normalized(points[i] - points[i - 1]);
      QVector2D dir1 = safe_normalized(points[i + 1] - points[i]);
      if (dir0.isNull()) {
        dir0 = dir1;
      }
      if (dir1.isNull()) {
        dir1 = dir0;
      }

      const QVector2D n0 = perp(dir0);
      const QVector2D n1 = perp(dir1);
      QVector2D miter = safe_normalized(n0 + n1);
      if (miter.isNull()) {
        miter = n1;
      }

      float denom = QVector2D::dotProduct(miter, n1);
      if (std::abs(denom) < 0.2F) {
        denom = (denom >= 0.0F) ? 0.2F : -0.2F;
      }
      float miter_len = half_width / denom;
      const float max_miter = half_width * 3.0F;
      if (std::abs(miter_len) > max_miter) {
        miter_len = (miter_len < 0.0F) ? -max_miter : max_miter;
      }

      offset = miter * miter_len;
    }

    out.push_back(points[i] + offset);
    out.push_back(points[i] - offset);
  }
}

void CampaignMapRenderer::update_path_mesh(StrokeMesh& mesh,
                                           const std::vector<QVector2D>& points,
                                           float width) {
  if (points.size() < 2) {
    mesh.ready = false;
    mesh.vertex_count = 0;
    return;
  }

  if (mesh.ready && qFuzzyCompare(mesh.width, width)) {
    return;
  }

  CampaignMapRender::StrokeMeshConfig config;
  config.width = width;
  config.start_cap = CampaignMapRender::CapStyle::Round;
  config.end_cap = CampaignMapRender::CapStyle::Round;
  config.join_style = CampaignMapRender::JoinStyle::Miter;
  config.cap_segments = 6;
  config.miter_params.max_miter_ratio = 3.0F;

  std::vector<QVector2D> strip = CampaignMapRender::build_stroke_mesh(points, config);

  if (strip.size() < 4) {
    mesh.ready = false;
    mesh.vertex_count = 0;
    return;
  }

  std::vector<float> verts;
  verts.reserve(strip.size() * 2);
  for (const auto& v : strip) {
    verts.push_back(v.x());
    verts.push_back(v.y());
  }

  if (!mesh.vao) {
    mesh.vao = VertexArrayHandle::create();
    mesh.vbo = BufferHandle::create();
  }

  glBindVertexArray(mesh.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
               verts.data(),
               GL_DYNAMIC_DRAW);
  Render::GL::note_buffer_storage(
      static_cast<std::size_t>(verts.size() * sizeof(float)), verts.data() != nullptr);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
  glBindVertexArray(0);

  mesh.vertex_count = static_cast<int>(strip.size());
  mesh.width = width;
  mesh.ready = true;
}

auto CampaignMapRenderer::uv_width_for_pixels(float px) const -> float {
  const float viewport_h = qMax(1.0F, static_cast<float>(m_size.height()));
  const float fov_rad = qDegreesToRadians(45.0F * 0.5F);
  const float view_h = 2.0F * m_orbit_distance * std::tan(fov_rad);
  const float uv_width = px * (view_h / viewport_h);
  return qMax(0.0005F, uv_width);
}

void CampaignMapRenderer::draw_path_mesh(const StrokeMesh& mesh) {
  if (!mesh.ready || !mesh.vao || mesh.vertex_count <= 0) {
    return;
  }
  glBindVertexArray(mesh.vao.id());
  glDrawArrays(GL_TRIANGLE_STRIP, 0, mesh.vertex_count);
  glBindVertexArray(0);
}

void CampaignMapRenderer::draw_progressive_path_layers(PathLayer& layer,
                                                       const QMatrix4x4& mvp,
                                                       float z_offset) {
  if (!layer.ready || layer.lines.empty()) {
    return;
  }

  const int max_mission =
      qBound(0, m_current_mission, static_cast<int>(layer.lines.size()) - 1);

  m_line_program.bind();
  m_line_program.setUniformValue("u_mvp", mvp);

  for (int i = 0; i <= max_mission; ++i) {
    if (i >= static_cast<int>(layer.lines.size())) {
      break;
    }

    auto& line = layer.lines[static_cast<size_t>(i)];

    const int age = max_mission - i;
    auto passes =
        CampaignMapRender::CartographicStyles::get_inked_route_passes(1.0F, age);

    if (!passes.empty()) {
      const auto& border_pass = passes[0];

      float border_width_px = 3.6F * border_pass.width_multiplier;
      if (i != max_mission) {
        border_width_px *= 0.85F;
      }

      m_line_program.setUniformValue("u_z", z_offset + border_pass.z_offset);
      update_path_mesh(line.border, line.points, uv_width_for_pixels(border_width_px));
      m_line_program.setUniformValue("u_color", border_pass.color);
      draw_path_mesh(line.border);
    }
  }

  for (int i = 0; i <= max_mission; ++i) {
    if (i >= static_cast<int>(layer.lines.size())) {
      break;
    }

    auto& line = layer.lines[static_cast<size_t>(i)];

    const int age = max_mission - i;
    auto passes =
        CampaignMapRender::CartographicStyles::get_inked_route_passes(1.0F, age);

    if (passes.size() > 2) {
      const auto& highlight_pass = passes[2];
      float highlight_width_px = 2.5F * highlight_pass.width_multiplier;
      if (i != max_mission) {
        highlight_width_px *= 0.8F;
      }

      m_line_program.setUniformValue("u_z", z_offset + highlight_pass.z_offset);
      update_path_mesh(
          line.highlight, line.points, uv_width_for_pixels(highlight_width_px));
      m_line_program.setUniformValue("u_color", highlight_pass.color);
      draw_path_mesh(line.highlight);
    }
  }

  for (int i = 0; i <= max_mission; ++i) {
    if (i >= static_cast<int>(layer.lines.size())) {
      break;
    }

    auto& line = layer.lines[static_cast<size_t>(i)];

    const int age = max_mission - i;
    auto passes =
        CampaignMapRender::CartographicStyles::get_inked_route_passes(1.0F, age);

    if (passes.size() > 3) {
      const auto& core_pass = passes[3];
      float core_width_px = 1.9F * core_pass.width_multiplier;
      if (i != max_mission) {
        core_width_px *= 0.75F;
      }

      m_line_program.setUniformValue("u_z", z_offset + core_pass.z_offset);
      update_path_mesh(line.core, line.points, uv_width_for_pixels(core_width_px));
      m_line_program.setUniformValue("u_color", core_pass.color);
      draw_path_mesh(line.core);
    }
  }

  m_line_program.release();
}

void CampaignMapRenderer::update_mission_badge_position(MissionBadge& badge,
                                                        const PathLayer& path_layer,
                                                        int mission_index) {
  if (!path_layer.ready || path_layer.lines.empty()) {
    badge.ready = false;
    return;
  }

  const int clamped_mission =
      qBound(0, mission_index, static_cast<int>(path_layer.lines.size()) - 1);
  const auto& line = path_layer.lines[static_cast<size_t>(clamped_mission)];

  if (line.points.empty()) {
    badge.ready = false;
    return;
  }

  badge.position = line.points.back();
  badge.ready = true;
}

void CampaignMapRenderer::build_badge_geometry(MissionBadge& badge) {
  if (!badge.ready) {
    return;
  }

  std::vector<QVector2D> outline =
      CampaignMapRender::generate_shield_badge(QVector2D(0.0F, 0.0F), 1.0F, 16);

  if (outline.size() < 3) {
    badge.ready = false;
    return;
  }

  std::vector<float> verts;
  verts.reserve((outline.size() + 1) * 4);

  verts.push_back(badge.position.x());
  verts.push_back(badge.position.y());
  verts.push_back(0.0F);
  verts.push_back(0.0F);

  for (const auto& pt : outline) {
    verts.push_back(badge.position.x() + pt.x() * badge.size);
    verts.push_back(badge.position.y() + pt.y() * badge.size);
    verts.push_back(pt.x());
    verts.push_back(pt.y());
  }

  if (!badge.vao) {
    badge.vao = VertexArrayHandle::create();
    badge.vbo = BufferHandle::create();
  }

  glBindVertexArray(badge.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, badge.vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
               verts.data(),
               GL_DYNAMIC_DRAW);
  Render::GL::note_buffer_storage(
      static_cast<std::size_t>(verts.size() * sizeof(float)), verts.data() != nullptr);

  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));

  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1,
                        2,
                        GL_FLOAT,
                        GL_FALSE,
                        4 * sizeof(float),
                        reinterpret_cast<void*>(2 * sizeof(float)));

  glBindVertexArray(0);

  badge.vertex_count = static_cast<int>(outline.size() + 1);
}

void CampaignMapRenderer::draw_mission_badge(MissionBadge& badge,
                                             const QMatrix4x4& mvp,
                                             float z_offset) {
  if (!badge.ready) {
    return;
  }

  update_mission_badge_position(badge, m_path_layer, m_current_mission);
  build_badge_geometry(badge);

  if (!badge.vao || badge.vertex_count < 3) {
    return;
  }

  m_line_program.bind();
  m_line_program.setUniformValue("u_mvp", mvp);

  if (badge.show_shadow) {
    m_line_program.setUniformValue("u_z", z_offset);
    m_line_program.setUniformValue("u_color", badge.shadow_color);
    glBindVertexArray(badge.vao.id());
    glDrawArrays(GL_TRIANGLE_FAN, 0, badge.vertex_count);
    glBindVertexArray(0);
  }

  m_line_program.setUniformValue("u_z", z_offset + 0.001F);
  m_line_program.setUniformValue("u_color", badge.border_color);
  glBindVertexArray(badge.vao.id());
  glDrawArrays(GL_TRIANGLE_FAN, 0, badge.vertex_count);
  glBindVertexArray(0);

  m_line_program.setUniformValue("u_z", z_offset + 0.002F);
  m_line_program.setUniformValue("u_color", badge.primary_color);
  glBindVertexArray(badge.vao.id());
  glDrawArrays(GL_TRIANGLE_FAN, 0, badge.vertex_count);
  glBindVertexArray(0);

  m_line_program.release();
}

void CampaignMapRenderer::draw_province_layer(const ProvinceLayer& layer,
                                              const QMatrix4x4& mvp,
                                              float z_offset) {
  if (!layer.ready || !layer.vao || layer.spans.empty()) {
    return;
  }

  const bool use_province_program =
      m_province_program.isLinked() && m_base_texture != nullptr;
  QOpenGLShaderProgram& program =
      use_province_program ? m_province_program : m_line_program;

  program.bind();
  program.setUniformValue("u_mvp", mvp);
  program.setUniformValue("u_z", z_offset);
  if (use_province_program) {
    program.setUniformValue("u_base_texture", 0);
    program.setUniformValue("u_parchment_strength", 0.35F);
    program.setUniformValue("u_parchment_scale", 6.0F);
    program.setUniformValue("u_use_parchment", true);
    glActiveTexture(GL_TEXTURE0);
    m_base_texture->bind();
  }

  if (use_province_program) {
    program.setUniformValue("u_ndc_offset", QVector2D(0.0F, 0.0F));
  }

  glBindVertexArray(layer.vao.id());
  const ProvinceSpan* selected_span = nullptr;
  const ProvinceSpan* hovered_span = nullptr;
  for (const auto& span : layer.spans) {
    if (!m_hover_province_id.isEmpty() && span.id == m_hover_province_id) {
      hovered_span = &span;
      continue;
    }
    if (!m_selected_province_id.isEmpty() && span.id == m_selected_province_id) {
      selected_span = &span;
      continue;
    }
    if (span.color.w() <= 0.0F) {
      continue;
    }
    program.setUniformValue("u_color", province_fill_color(span));
    glDrawArrays(GL_TRIANGLES, span.start, span.count);
  }

  if (selected_span != nullptr) {
    draw_focused_province(program, *selected_span, use_province_program, false);
  }
  if (hovered_span != nullptr) {
    draw_focused_province(program, *hovered_span, use_province_program, true);
  }

  glBindVertexArray(0);
  if (use_province_program) {
    m_base_texture->release();
  }
  program.release();
}

void CampaignMapRenderer::draw_focused_province(QOpenGLShaderProgram& program,
                                                const ProvinceSpan& span,
                                                bool can_outline,
                                                bool hovered) {
  QVector4D color = province_fill_color(span);

  const QVector3D lamp(0.99F, 0.84F, 0.42F);
  const auto wash = [&color, &lamp](float amount, float min_alpha) {
    color.setX(color.x() + (lamp.x() - color.x()) * amount);
    color.setY(color.y() + (lamp.y() - color.y()) * amount);
    color.setZ(color.z() + (lamp.z() - color.z()) * amount);
    color.setW(qMin(1.0F, qMax(color.w(), min_alpha)));
  };

  float pulse = 0.0F;
  if (hovered) {
    const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - m_hover_start_time;
    const float pulse_cycle = 1400.0F;
    pulse = 0.5F + 0.5F * std::sin(static_cast<float>(elapsed) * 2.0F *
                                   std::numbers::pi_v<float> / pulse_cycle);
    wash(0.72F, 0.44F + 0.08F * pulse);
  } else {
    wash(0.38F, 0.30F);
  }

  if (can_outline) {
    const float radius_px = hovered ? 3.2F + 0.6F * pulse : 2.4F;
    const QVector4D outline = hovered ? QVector4D(1.0F, 0.88F, 0.46F, 0.98F)
                                      : QVector4D(0.99F, 0.66F, 0.20F, 0.95F);
    draw_province_outline(program, span, radius_px, outline);
  }

  program.setUniformValue("u_color", color);
  glDrawArrays(GL_TRIANGLES, span.start, span.count);
}

void CampaignMapRenderer::draw_province_outline(QOpenGLShaderProgram& program,
                                                const ProvinceSpan& span,
                                                float radius_px,
                                                const QVector4D& color) {
  const float width_px = static_cast<float>(qMax(1, m_size.width()));
  const float height_px = static_cast<float>(qMax(1, m_size.height()));

  glEnable(GL_STENCIL_TEST);
  glStencilMask(0xFF);
  glClear(GL_STENCIL_BUFFER_BIT);

  glStencilFunc(GL_ALWAYS, 1, 0xFF);
  glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
  glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
  program.setUniformValue("u_ndc_offset", QVector2D(0.0F, 0.0F));
  program.setUniformValue("u_color", color);
  glDrawArrays(GL_TRIANGLES, span.start, span.count);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

  glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
  for (int i = 0; i < k_outline_steps; ++i) {
    const float angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) /
                        static_cast<float>(k_outline_steps);
    const QVector2D offset(2.0F * radius_px * std::cos(angle) / width_px,
                           2.0F * radius_px * std::sin(angle) / height_px);
    program.setUniformValue("u_ndc_offset", offset);
    glDrawArrays(GL_TRIANGLES, span.start, span.count);
  }

  program.setUniformValue("u_ndc_offset", QVector2D(0.0F, 0.0F));
  glDisable(GL_STENCIL_TEST);
}

[[nodiscard]] auto
CampaignMapRenderer::province_fill_color(const ProvinceSpan& span) const -> QVector4D {
  QVector4D color = span.color;

  const float parchment_tint = 0.92F;
  color.setX(color.x() * parchment_tint);
  color.setY(color.y() * parchment_tint);
  color.setZ(color.z() * parchment_tint * 0.98F);
  color.setW(color.w() * m_province_fill_alpha);
  if (m_terrain_mesh.ready && m_terrain_height_scale > 0.01F) {
    const float fade = 1.0F / (1.0F + 3.0F * m_terrain_height_scale);
    color.setW(color.w() * fade);
  }
  return color;
}

void CampaignMapRenderer::draw_label_layer(const LabelLayer& layer,
                                           const QMatrix4x4& mvp,
                                           float z_offset) {
  if (!layer.ready || !layer.vao || layer.total_vertices <= 0) {
    return;
  }
  if (!layer.font_texture) {

    return;
  }

  m_line_program.bind();
  m_line_program.setUniformValue("u_mvp", mvp);
  m_line_program.setUniformValue("u_z", z_offset);

  m_line_program.setUniformValue("u_color", QVector4D(0.25F, 0.20F, 0.15F, 0.85F));

  glBindVertexArray(layer.vao.id());
  glDrawArrays(GL_TRIANGLES, 0, layer.total_vertices);
  glBindVertexArray(0);

  m_line_program.release();
}

} // namespace Render::GL::CampaignMap
