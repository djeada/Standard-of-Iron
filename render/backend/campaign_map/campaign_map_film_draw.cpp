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

void CampaignMapRenderer::render_film() {
  glViewport(0, 0, m_size.width(), m_size.height());
  glEnable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  glClearColor(0.157F, 0.267F, 0.361F, 1.0F);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

  if (!m_film_heights_tried) {
    m_film_heights_tried = true;
    m_film_heights.load_default();
  }
  ensure_pixel_program();

  CampaignMapFilm::CameraPose pose = m_film.camera;
  pose.target_height = film_height(pose.target);
  const QMatrix4x4 mvp = CampaignMapFilm::view_projection(
      static_cast<float>(m_size.width()), static_cast<float>(m_size.height()), pose);

  draw_textured_layer(m_water_texture.get(), m_ocean_vao.id(), 6, mvp, 1.0F, -0.01F);
  if (m_terrain_mesh.ready && m_terrain_program.isLinked()) {
    draw_terrain_layer(m_terrain_mesh, mvp);
  } else if (m_land_vertex_count > 0) {
    draw_textured_layer(
        m_base_texture.get(), m_land_vao.id(), m_land_vertex_count, mvp, 1.0F, 0.0F);
  }

  glDisable(GL_DEPTH_TEST);
  if (m_show_province_fills) {
    draw_province_layer(m_province_layer, mvp, 0.002F);
  }
  const std::vector<int> region_offsets = upload_film_regions();
  draw_film_region_fills(mvp, region_offsets);
  if (m_film.show_borders) {
    draw_line_layer(m_province_border_layer, mvp, 0.0045F);
  }
  if (m_film.draped_lines) {
    draw_film_lines(mvp);
  } else {
    draw_line_layer(m_coast_layer, mvp, 0.004F);
    draw_line_layer(m_river_layer, mvp, 0.003F);
  }
  if (m_film.show_game_route) {
    draw_progressive_path_layers(m_path_layer, mvp, 0.006F);
  }
  draw_film_region_rims(mvp, region_offsets);
  if (m_film.show_symbols) {
    draw_symbol_layer(m_symbol_layer, mvp, 0.007F);
  }
  draw_film_route(mvp);
}

auto CampaignMapRenderer::upload_film_regions() -> std::vector<int> {
  std::vector<int> offsets;
  offsets.reserve(m_film.highlights.size() + 1);
  std::vector<float> verts;
  for (const auto& highlight : m_film.highlights) {
    offsets.push_back(static_cast<int>(verts.size() / 2));
    for (const auto& pt : highlight.triangles) {
      verts.push_back(pt.x());
      verts.push_back(pt.y());
    }
  }
  offsets.push_back(static_cast<int>(verts.size() / 2));
  if (!verts.empty() && m_region_vbo.valid()) {
    glBindBuffer(GL_ARRAY_BUFFER, m_region_vbo.id());
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                 verts.data(),
                 GL_STREAM_DRAW);
    Render::GL::note_buffer_storage(verts.size() * sizeof(float), true);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
  }
  return offsets;
}

void CampaignMapRenderer::draw_film_region_pieces(std::size_t index,
                                                  const std::vector<int>& offsets) {
  const auto& highlight = m_film.highlights[index];
  if (m_province_layer.ready && m_province_layer.vao.valid() &&
      !highlight.provinces.empty()) {
    glBindVertexArray(m_province_layer.vao.id());
    for (const auto& span : m_province_layer.spans) {
      if (std::find(highlight.provinces.begin(), highlight.provinces.end(), span.id) !=
          highlight.provinces.end()) {
        glDrawArrays(GL_TRIANGLES, span.start, span.count);
      }
    }
  }
  const int start = offsets[index];
  const int count = offsets[index + 1] - start;
  if (count >= 3 && m_region_vao.valid()) {
    glBindVertexArray(m_region_vao.id());
    glDrawArrays(GL_TRIANGLES, start, count);
  }
  glBindVertexArray(0);
}

auto CampaignMapRenderer::bind_film_region_program(const QMatrix4x4& mvp)
    -> QOpenGLShaderProgram* {
  if (!m_province_program.isLinked() || m_base_texture == nullptr) {
    return nullptr;
  }
  m_province_program.bind();
  m_province_program.setUniformValue("u_mvp", mvp);
  m_province_program.setUniformValue("u_z", 0.0025F);
  m_province_program.setUniformValue("u_base_texture", 0);
  m_province_program.setUniformValue("u_parchment_strength", 0.35F);
  m_province_program.setUniformValue("u_parchment_scale", 6.0F);
  m_province_program.setUniformValue("u_use_parchment", true);
  m_province_program.setUniformValue("u_ndc_offset", QVector2D(0.0F, 0.0F));
  glActiveTexture(GL_TEXTURE0);
  m_base_texture->bind();
  return &m_province_program;
}

void CampaignMapRenderer::release_film_region_program(QOpenGLShaderProgram* program) {
  if (program == nullptr) {
    return;
  }
  m_base_texture->release();
  program->release();
}

void CampaignMapRenderer::draw_film_region_fills(const QMatrix4x4& mvp,
                                                 const std::vector<int>& offsets) {
  if (m_film.highlights.empty()) {
    return;
  }
  float dim = 0.0F;
  for (const auto& highlight : m_film.highlights) {
    dim = qMax(dim, highlight.dim_outside * highlight.amount);
  }
  QOpenGLShaderProgram* program = bind_film_region_program(mvp);
  if (program == nullptr) {
    return;
  }

  if (dim > 0.001F && m_pixel_program.isLinked()) {
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xFF);
    glClear(GL_STENCIL_BUFFER_BIT);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    program->setUniformValue("u_color", QVector4D(1.0F, 1.0F, 1.0F, 1.0F));
    for (std::size_t i = 0; i < m_film.highlights.size(); ++i) {
      if (m_film.highlights[i].amount > 0.001F) {
        draw_film_region_pieces(i, offsets);
      }
    }
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    release_film_region_program(program);

    glStencilFunc(GL_EQUAL, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    const float w = static_cast<float>(m_size.width());
    const float h = static_cast<float>(m_size.height());
    draw_pixel_geometry({QVector2D(0.0F, 0.0F),
                         QVector2D(w, 0.0F),
                         QVector2D(0.0F, h),
                         QVector2D(w, h)},
                        GL_TRIANGLE_STRIP,
                        QVector4D(0.05F, 0.04F, 0.03F, qMin(0.85F, dim)));
    glDisable(GL_STENCIL_TEST);
    program = bind_film_region_program(mvp);
    if (program == nullptr) {
      return;
    }
  }

  for (std::size_t i = 0; i < m_film.highlights.size(); ++i) {
    const auto& highlight = m_film.highlights[i];
    const float alpha = highlight.fill.w() * highlight.amount;
    if (alpha <= 0.001F) {
      continue;
    }
    QVector4D color = highlight.fill;
    color.setW(alpha);
    program->setUniformValue("u_color", color);
    draw_film_region_pieces(i, offsets);
  }
  release_film_region_program(program);
}

void CampaignMapRenderer::draw_film_region_rims(const QMatrix4x4& mvp,
                                                const std::vector<int>& offsets) {
  if (m_film.highlights.empty()) {
    return;
  }
  QOpenGLShaderProgram* program = bind_film_region_program(mvp);
  if (program == nullptr) {
    return;
  }
  const float width_px = static_cast<float>(qMax(1, m_size.width()));
  const float height_px = static_cast<float>(qMax(1, m_size.height()));
  const float scale = film_pixel_scale();

  glEnable(GL_STENCIL_TEST);
  glStencilMask(0xFF);
  for (std::size_t i = 0; i < m_film.highlights.size(); ++i) {
    const auto& highlight = m_film.highlights[i];
    const float alpha = highlight.rim.w() * highlight.amount;
    if (alpha <= 0.001F || highlight.rim_px <= 0.0F) {
      continue;
    }
    glClear(GL_STENCIL_BUFFER_BIT);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    program->setUniformValue("u_ndc_offset", QVector2D(0.0F, 0.0F));
    draw_film_region_pieces(i, offsets);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    QVector4D color = highlight.rim;
    color.setW(alpha);
    program->setUniformValue("u_color", color);
    glStencilFunc(GL_EQUAL, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    const float radius = highlight.rim_px * scale;
    for (int step = 0; step < k_outline_steps; ++step) {
      const float angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(step) /
                          static_cast<float>(k_outline_steps);
      program->setUniformValue("u_ndc_offset",
                               QVector2D(2.0F * radius * std::cos(angle) / width_px,
                                         2.0F * radius * std::sin(angle) / height_px));
      draw_film_region_pieces(i, offsets);
    }
  }
  program->setUniformValue("u_ndc_offset", QVector2D(0.0F, 0.0F));
  glDisable(GL_STENCIL_TEST);
  release_film_region_program(program);
}

void CampaignMapRenderer::draw_pixel_geometry(const std::vector<QVector2D>& verts,
                                              GLenum mode,
                                              const QVector4D& color) {
  if (verts.empty() || !m_pixel_program.isLinked()) {
    return;
  }
  m_pixel_program.bind();
  m_pixel_program.setUniformValue("u_viewport",
                                  QVector2D(static_cast<float>(m_size.width()),
                                            static_cast<float>(m_size.height())));
  m_pixel_program.setUniformValue("u_color", color);
  glBindVertexArray(m_pixel_vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, m_pixel_vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(QVector2D)),
               verts.data(),
               GL_STREAM_DRAW);
  Render::GL::note_buffer_storage(verts.size() * sizeof(QVector2D), true);
  glDrawArrays(mode, 0, static_cast<GLsizei>(verts.size()));
  glBindVertexArray(0);
  m_pixel_program.release();
}

void CampaignMapRenderer::draw_film_stroke(const std::vector<QVector2D>& pixels,
                                           float width,
                                           const QVector4D& color,
                                           const QVector2D& offset) {
  if (pixels.size() < 2 || width <= 0.0F || color.w() <= 0.0F) {
    return;
  }
  CampaignMapRender::StrokeMeshConfig config;
  config.width = width;
  config.start_cap = CampaignMapRender::CapStyle::Round;
  config.end_cap = CampaignMapRender::CapStyle::Round;
  config.join_style = CampaignMapRender::JoinStyle::Miter;
  config.cap_segments = 10;
  config.miter_params.max_miter_ratio = 2.0F;
  std::vector<QVector2D> strip = CampaignMapRender::build_stroke_mesh(pixels, config);
  if (strip.size() < 4) {
    return;
  }
  if (!offset.isNull()) {
    for (auto& v : strip) {
      v += offset;
    }
  }
  glEnable(GL_STENCIL_TEST);
  glStencilMask(0xFF);
  glClear(GL_STENCIL_BUFFER_BIT);
  glStencilFunc(GL_EQUAL, 0, 0xFF);
  glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
  draw_pixel_geometry(strip, GL_TRIANGLE_STRIP, color);
  glDisable(GL_STENCIL_TEST);
}

void CampaignMapRenderer::ensure_film_lines() {
  if (!m_film_lines_loaded) {
    m_film_lines_loaded = true;
    m_film_coast =
        load_film_polylines(QStringLiteral(":/assets/campaign_map/coastlines_uv.json"));
    m_film_rivers =
        load_film_polylines(QStringLiteral(":/assets/campaign_map/rivers_uv.json"));
  }
  if (qFuzzyCompare(m_film_lines_drape + 1.0F, m_film.drape_radius + 1.0F) &&
      !m_film_coast.empty() && !m_film_coast.front().height.empty()) {
    return;
  }
  m_film_lines_drape = m_film.drape_radius;
  for (auto* set : {&m_film_coast, &m_film_rivers}) {
    for (auto& line : *set) {
      line.height.clear();
      line.height.reserve(line.uv.size());
      for (const auto& p : line.uv) {
        line.height.push_back(
            m_film_heights.smoothed_height_at(p, m_film.drape_radius));
      }
    }
  }
}

void CampaignMapRenderer::append_strip_as_triangles(const std::vector<QVector2D>& strip,
                                                    std::vector<QVector2D>& out) {
  for (std::size_t i = 0; i + 2 < strip.size(); ++i) {
    out.push_back(strip[i]);
    out.push_back(strip[i + 1]);
    out.push_back(strip[i + 2]);
  }
}

void CampaignMapRenderer::draw_film_polyline_set(const QMatrix4x4& mvp,
                                                 const std::vector<FilmPolyline>& lines,
                                                 float width,
                                                 const QVector4D& color) {
  if (lines.empty() || width <= 0.0F || color.w() <= 0.0F) {
    return;
  }
  const float w = static_cast<float>(m_size.width());
  const float h = static_cast<float>(m_size.height());
  const float margin = width * 4.0F;
  CampaignMapRender::StrokeMeshConfig config;
  config.width = width;
  config.start_cap = CampaignMapRender::CapStyle::Round;
  config.end_cap = CampaignMapRender::CapStyle::Round;
  config.join_style = CampaignMapRender::JoinStyle::Miter;
  config.cap_segments = 4;
  config.miter_params.max_miter_ratio = 2.0F;
  std::vector<QVector2D> triangles;
  std::vector<QVector2D> pixels;
  for (const auto& line : lines) {
    pixels.clear();
    bool any_inside = false;
    for (std::size_t i = 0; i < line.uv.size(); ++i) {
      const auto projected = CampaignMapFilm::project(
          mvp,
          CampaignMapFilm::world_point(line.uv[i],
                                       line.height[i] * m_film.terrain_height_scale),
          w,
          h);
      if (!projected.in_front) {
        continue;
      }
      const QVector2D px(static_cast<float>(projected.pixel.x()),
                         h - static_cast<float>(projected.pixel.y()));
      any_inside = any_inside || (px.x() > -margin && px.x() < w + margin &&
                                  px.y() > -margin && px.y() < h + margin);
      pixels.push_back(px);
    }
    if (!any_inside || pixels.size() < 2) {
      continue;
    }
    append_strip_as_triangles(CampaignMapRender::build_stroke_mesh(pixels, config),
                              triangles);
  }
  if (triangles.empty()) {
    return;
  }
  glEnable(GL_STENCIL_TEST);
  glStencilMask(0xFF);
  glClear(GL_STENCIL_BUFFER_BIT);
  glStencilFunc(GL_EQUAL, 0, 0xFF);
  glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
  draw_pixel_geometry(triangles, GL_TRIANGLES, color);
  glDisable(GL_STENCIL_TEST);
}

void CampaignMapRenderer::draw_film_lines(const QMatrix4x4& mvp) {
  ensure_film_lines();
  const float scale = film_pixel_scale();
  draw_film_polyline_set(
      mvp, m_film_rivers, m_film.river_width_px * scale, m_film.river_color);
  draw_film_polyline_set(
      mvp, m_film_coast, m_film.coast_width_px * scale, m_film.coast_color);
}

void CampaignMapRenderer::draw_film_disc(const QVector2D& center,
                                         float radius,
                                         const QVector4D& color) {
  if (radius <= 0.0F || color.w() <= 0.0F) {
    return;
  }
  constexpr int k_segments = 48;
  std::vector<QVector2D> fan;
  fan.reserve(k_segments + 2);
  fan.push_back(center);
  for (int i = 0; i <= k_segments; ++i) {
    const float angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) /
                        static_cast<float>(k_segments);
    fan.emplace_back(center.x() + radius * std::cos(angle),
                     center.y() + radius * std::sin(angle));
  }
  draw_pixel_geometry(fan, GL_TRIANGLE_FAN, color);
}

void CampaignMapRenderer::draw_film_route(const QMatrix4x4& mvp) {
  if (!m_film.route_visible || m_film_route.empty() || !m_pixel_program.isLinked()) {
    return;
  }
  const auto& style = m_film.route_style;
  const float scale = film_pixel_scale();
  const float width = style.width_px * scale;

  if (style.ghost_alpha > 0.0F && m_film.route_window_end > m_film.route_to) {
    const auto ghost = film_to_pixels(
        mvp, m_film_route.slice(m_film.route_to, m_film.route_window_end));
    QVector4D ghost_color = style.casing;
    ghost_color.setW(style.ghost_alpha);
    draw_film_stroke(ghost, width * 0.45F, ghost_color);
  }

  const auto pixels =
      film_to_pixels(mvp, m_film_route.slice(m_film.route_from, m_film.route_to));
  if (pixels.size() >= 2) {
    draw_film_stroke(pixels,
                     width * 1.15F,
                     QVector4D(0.0F, 0.0F, 0.0F, style.shadow_alpha),
                     QVector2D(0.9F * scale, -1.4F * scale));
    draw_film_stroke(pixels, width, style.casing);
    draw_film_stroke(pixels, width * 0.68F, style.gold);
    draw_film_stroke(pixels, width * 0.34F, style.core);
  }

  if (!style.head || m_film.route_to <= m_film.route_from) {
    return;
  }
  const auto head_pixels =
      film_to_pixels(mvp, {m_film_route.point_at(m_film.route_to)});
  if (head_pixels.empty()) {
    return;
  }
  const QVector2D head = head_pixels.front();
  const float radius = style.head_radius_px * scale;
  const float pulse =
      0.5F + 0.5F * std::sin(m_film.time * 2.0F * std::numbers::pi_v<float> / 1.6F);
  draw_film_disc(head,
                 radius * (1.9F + 0.45F * pulse),
                 QVector4D(style.gold.x(),
                           style.gold.y(),
                           style.gold.z(),
                           0.10F + 0.10F * (1.0F - pulse)));
  draw_film_disc(head + QVector2D(0.9F * scale, -1.4F * scale),
                 radius * 1.12F,
                 QVector4D(0.0F, 0.0F, 0.0F, style.shadow_alpha));
  draw_film_disc(head, radius * 1.12F, style.casing);
  draw_film_disc(head, radius * 0.86F, style.gold);
  draw_film_disc(head, radius * 0.46F, style.core);
}

[[nodiscard]] auto
CampaignMapRenderer::film_height(const QVector2D& uv) const -> float {
  return m_film_heights.smoothed_height_at(uv, m_film.drape_radius) *
         m_film.terrain_height_scale;
}

[[nodiscard]] auto CampaignMapRenderer::film_pixel_scale() const -> float {
  return static_cast<float>(qMax(1, m_size.height())) /
         qMax(1.0F, m_film.reference_height);
}

[[nodiscard]] auto CampaignMapRenderer::film_to_pixels(
    const QMatrix4x4& mvp,
    const std::vector<QVector2D>& uv_points) const -> std::vector<QVector2D> {
  std::vector<QVector2D> out;
  out.reserve(uv_points.size());
  const float w = static_cast<float>(m_size.width());
  const float h = static_cast<float>(m_size.height());
  for (const auto& uv : uv_points) {
    const float height = film_height(uv);
    const auto projected =
        CampaignMapFilm::project(mvp, CampaignMapFilm::world_point(uv, height), w, h);
    if (!projected.in_front) {
      continue;
    }
    out.emplace_back(static_cast<float>(projected.pixel.x()),
                     h - static_cast<float>(projected.pixel.y()));
  }
  return out;
}

auto CampaignMapRenderer::load_film_polylines(const QString& resource)
    -> std::vector<FilmPolyline> {
  std::vector<FilmPolyline> out;
  QFile file(Utils::Resources::resolve_resource_path(resource));
  if (!file.open(QIODevice::ReadOnly)) {
    return out;
  }
  const QJsonArray lines =
      QJsonDocument::fromJson(file.readAll()).object().value("lines").toArray();
  for (const auto line_val : lines) {
    FilmPolyline line;
    for (const auto pt_val : line_val.toArray()) {
      const QJsonArray pt = pt_val.toArray();
      if (pt.size() >= 2) {
        line.uv.emplace_back(static_cast<float>(pt.at(0).toDouble()),
                             static_cast<float>(pt.at(1).toDouble()));
      }
    }
    if (line.uv.size() < 2) {
      continue;
    }
    out.push_back(std::move(line));
  }
  return out;
}

} // namespace Render::GL::CampaignMap
