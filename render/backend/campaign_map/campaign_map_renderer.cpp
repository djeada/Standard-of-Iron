#include "render/backend/campaign_map/campaign_map_renderer.h"

#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QOpenGLContext>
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
#include <memory>
#include <numbers>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "render/backend/campaign_map/campaign_map.h"
#include "render/geom/campaign_map/campaign_map_camera.h"
#include "render/geom/campaign_map/campaign_map_film.h"
#include "render/geom/campaign_map/campaign_map_render_utils.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/shader.h"
#include "utils/resource_utils.h"

namespace Render::GL::CampaignMap {

namespace {

auto load_shader_source(const QString& resource_path, QString* out_source) -> bool {
  const QString resolved = Utils::Resources::resolve_resource_path(resource_path);
  QFile file(resolved);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    qWarning() << "CampaignMapRenderer: Failed to open shader" << resolved;
    return false;
  }
  QTextStream stream(&file);
  *out_source = Render::GL::Shader::preprocess_source(stream.readAll());
  return true;
}

// Decoded map images, kept for the life of the process so reopening the
// campaign screen does not decode the PNGs again. CPU only: each renderer
// uploads its own textures and frees them with its context.
auto decoded_map_image(const QString& resource_path) -> const QImage& {
  static std::unordered_map<std::string, QImage> s_images;
  const std::string key = resource_path.toStdString();
  auto it = s_images.find(key);
  if (it != s_images.end()) {
    return it->second;
  }
  const QString path = Utils::Resources::resolve_resource_path(resource_path);
  QImage image(path);
  if (image.isNull()) {
    qWarning() << "CampaignMapRenderer: Failed to load texture" << path;
  } else {
    image = image.convertToFormat(QImage::Format_RGBA8888);
  }
  return s_images.emplace(key, std::move(image)).first->second;
}

auto upload_map_texture(const QString& resource_path)
    -> std::unique_ptr<QOpenGLTexture> {
  const QImage& image = decoded_map_image(resource_path);
  if (image.isNull()) {
    return nullptr;
  }
  auto texture = std::make_unique<QOpenGLTexture>(image);
  texture->setWrapMode(QOpenGLTexture::ClampToEdge);
  texture->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
  return texture;
}

} // namespace

CampaignMap::CampaignMap()
    : m_renderer(std::make_unique<CampaignMapRenderer>()) {
}

CampaignMap::~CampaignMap() = default;

void CampaignMap::set_target_size(const QSize& size) {
  m_renderer->set_target_size(size);
}

auto CampaignMap::render() -> bool {
  return m_renderer->render();
}

void CampaignMap::synchronize(const CampaignMapViewState& view) {
  m_renderer->synchronize(view);
}

CampaignMapRenderer::CampaignMapRenderer() = default;

CampaignMapRenderer::~CampaignMapRenderer() = default;

auto CampaignMapRenderer::render() -> bool {
  m_wants_update = false;
  if (!ensure_initialized()) {
    return false;
  }

  if (m_film.active) {
    render_film();
    return false;
  }

  glViewport(0, 0, m_size.width(), m_size.height());
  glEnable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  glClearColor(0.157F, 0.267F, 0.361F, 1.0F);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

  QMatrix4x4 mvp;
  compute_mvp(mvp);

  draw_textured_layer(m_water_texture.get(), m_ocean_vao.id(), 6, mvp, 1.0F, -0.01F);
  if (m_terrain_mesh.ready && m_terrain_program.isLinked()) {
    draw_terrain_layer(m_terrain_mesh, mvp);
  } else if (m_land_vertex_count > 0) {
    draw_textured_layer(
        m_base_texture.get(), m_land_vao.id(), m_land_vertex_count, mvp, 1.0F, 0.0F);
  } else {
    draw_textured_layer(m_base_texture.get(), m_quad_vao.id(), 6, mvp, 1.0F, 0.0F);
  }

  glDisable(GL_DEPTH_TEST);
  if (m_show_province_fills) {
    draw_province_layer(m_province_layer, mvp, 0.002F);
  }
  draw_line_layer(m_province_border_layer, mvp, 0.0045F);
  draw_line_layer(m_coast_layer, mvp, 0.004F);
  draw_line_layer(m_river_layer, mvp, 0.003F);
  draw_progressive_path_layers(m_path_layer, mvp, 0.006F);

  draw_symbol_layer(m_symbol_layer, mvp, 0.007F);

  draw_mission_badge(m_mission_badge, mvp, 0.008F);

  draw_label_layer(m_label_layer, mvp, 0.009F);

  if (!m_hover_province_id.isEmpty()) {
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_last_update_time >= 16) {
      m_last_update_time = now;
      m_wants_update = true;
    }
  }
  return m_wants_update;
}

void CampaignMapRenderer::synchronize(const CampaignMapViewState& view) {
  m_orbit_yaw = view.orbit_yaw;
  m_orbit_pitch = view.orbit_pitch;
  m_orbit_distance = view.orbit_distance;
  m_pan_u = view.pan_u;
  m_pan_v = view.pan_v;
  m_terrain_height_scale = view.terrain_height_scale;
  m_show_province_fills = view.show_province_fills;

  if (m_hover_province_id != view.hover_province_id) {
    m_hover_start_time = QDateTime::currentMSecsSinceEpoch();
    m_hover_province_id = view.hover_province_id;
  }
  m_selected_province_id = view.selected_province_id;

  m_current_mission = view.current_mission;

  m_film = view.film_state;
  if (m_film.active) {
    m_terrain_height_scale = m_film.terrain_height_scale;
    m_show_province_fills = m_film.province_fills;
    m_province_fill_alpha = m_film.province_fill_alpha;
    m_hover_province_id.clear();
    m_selected_province_id.clear();
  } else {
    m_province_fill_alpha = 1.0F;
  }
  if (m_film_route_version != view.film_route_version &&
      view.film_route_points != nullptr) {
    m_film_route = CampaignMapFilm::RoutePath(*view.film_route_points);
    m_film_route_version = view.film_route_version;
  }

  if (m_province_state_version != view.province_state_version &&
      m_province_layer.ready && view.province_overrides != nullptr) {
    apply_province_overrides(*view.province_overrides);
    m_province_state_version = view.province_state_version;
  }
}

auto CampaignMapRenderer::ensure_initialized() -> bool {
  if (m_initialized) {
    return true;
  }

  QOpenGLContext* ctx = QOpenGLContext::currentContext();
  if (ctx == nullptr || !ctx->isValid()) {
    qWarning() << "CampaignMapRenderer: No valid OpenGL context";
    return false;
  }

  initializeOpenGLFunctions();

  if (!init_shaders()) {
    return false;
  }

  init_quad();

  m_water_texture =
      upload_map_texture(QStringLiteral(":/assets/campaign_map/campaign_water.png"));
  m_base_texture = upload_map_texture(
      QStringLiteral(":/assets/campaign_map/campaign_base_color.png"));
  init_land_mesh();

  init_line_layer(m_coast_layer,
                  QStringLiteral(":/assets/campaign_map/coastlines_uv.json"),
                  QVector4D(0.12F, 0.10F, 0.08F, 0.95F),
                  2.5F);

  m_coast_layer.double_stroke = true;
  m_coast_layer.outer_color = QVector4D(0.12F, 0.10F, 0.08F, 0.95F);
  m_coast_layer.inner_color = QVector4D(0.55F, 0.50F, 0.42F, 0.75F);

  init_line_layer(m_river_layer,
                  QStringLiteral(":/assets/campaign_map/rivers_uv.json"),
                  QVector4D(0.35F, 0.48F, 0.58F, 0.90F),
                  1.5F);

  init_path_layer(m_path_layer,
                  QStringLiteral(":/assets/campaign_map/hannibal_path.json"));
  init_province_layer(m_province_layer,
                      QStringLiteral(":/assets/campaign_map/provinces.json"));

  init_borders_layer(m_province_border_layer,
                     QStringLiteral(":/assets/campaign_map/provinces.json"),
                     QVector4D(0.25F, 0.22F, 0.20F, 0.65F),
                     1.2F);
  m_province_border_layer.clip_to_land = true;

  m_river_layer.clip_to_land = true;

  init_symbol_layer(m_symbol_layer,
                    QStringLiteral(":/assets/campaign_map/provinces.json"));

  init_terrain_mesh(m_terrain_mesh, 128);

  init_hillshade_layer(m_hillshade, 256, 256);

  init_label_layer(m_label_layer,
                   QStringLiteral(":/assets/campaign_map/provinces.json"));

  m_initialized = true;
  return true;
}

auto CampaignMapRenderer::init_shaders() -> bool {
  static const char* k_tex_vert = R"(
#version 330 core
layout(location = 0) in vec2 a_pos;

uniform mat4 u_mvp;
uniform float u_z;

out vec2 v_uv;

void main() {
vec3 world = vec3(1.0 - a_pos.x, u_z, a_pos.y);
gl_Position = u_mvp * vec4(world, 1.0);
v_uv = a_pos;
}
)";

  static const char* k_tex_frag = R"(
#version 330 core
in vec2 v_uv;

uniform sampler2D u_tex;
uniform float u_alpha;

out vec4 fragColor;

void main() {
vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
vec4 texel = texture(u_tex, uv);
fragColor = vec4(texel.rgb, texel.a * u_alpha);
}
)";

  static const char* k_line_vert = R"(
#version 330 core
layout(location = 0) in vec2 a_pos;

uniform mat4 u_mvp;
uniform float u_z;

void main() {
vec3 world = vec3(1.0 - a_pos.x, u_z, a_pos.y);
gl_Position = u_mvp * vec4(world, 1.0);
}
)";

  static const char* k_line_frag = R"(
#version 330 core
uniform vec4 u_color;

out vec4 fragColor;

void main() {
fragColor = u_color;
}
)";

  if (!m_texture_program.addShaderFromSourceCode(QOpenGLShader::Vertex, k_tex_vert)) {
    qWarning() << "CampaignMapRenderer: Failed to compile texture vertex shader";
    return false;
  }
  if (!m_texture_program.addShaderFromSourceCode(QOpenGLShader::Fragment, k_tex_frag)) {
    qWarning() << "CampaignMapRenderer: Failed to compile texture fragment shader";
    return false;
  }
  if (!m_texture_program.link()) {
    qWarning() << "CampaignMapRenderer: Failed to link texture shader";
    return false;
  }

  if (!m_line_program.addShaderFromSourceCode(QOpenGLShader::Vertex, k_line_vert)) {
    qWarning() << "CampaignMapRenderer: Failed to compile line vertex shader";
    return false;
  }
  if (!m_line_program.addShaderFromSourceCode(QOpenGLShader::Fragment, k_line_frag)) {
    qWarning() << "CampaignMapRenderer: Failed to compile line fragment shader";
    return false;
  }
  if (!m_line_program.link()) {
    qWarning() << "CampaignMapRenderer: Failed to link line shader";
    return false;
  }

  init_asset_shader(m_terrain_program, QStringLiteral("campaign_terrain"));
  init_asset_shader(m_province_program, QStringLiteral("campaign_province"));
  return true;
}

auto CampaignMapRenderer::ensure_pixel_program() -> bool {
  if (m_pixel_program.isLinked()) {
    return true;
  }
  static const char* k_pixel_vert = R"(
#version 330 core
layout(location = 0) in vec2 a_px;

uniform vec2 u_viewport;

void main() {
gl_Position = vec4(a_px / u_viewport * 2.0 - 1.0, 0.0, 1.0);
}
)";
  static const char* k_pixel_frag = R"(
#version 330 core
uniform vec4 u_color;

out vec4 fragColor;

void main() {
fragColor = u_color;
}
)";
  if (!m_pixel_program.addShaderFromSourceCode(QOpenGLShader::Vertex, k_pixel_vert) ||
      !m_pixel_program.addShaderFromSourceCode(QOpenGLShader::Fragment, k_pixel_frag) ||
      !m_pixel_program.link()) {
    qWarning() << "CampaignMapRenderer: Failed to build film overlay shader";
    m_pixel_program.removeAllShaders();
    return false;
  }
  m_pixel_vao = VertexArrayHandle::create();
  m_pixel_vbo = BufferHandle::create();
  glBindVertexArray(m_pixel_vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, m_pixel_vbo.id());
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
  glBindVertexArray(0);

  m_region_vao = VertexArrayHandle::create();
  m_region_vbo = BufferHandle::create();
  glBindVertexArray(m_region_vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, m_region_vbo.id());
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
  glBindVertexArray(0);
  return true;
}

void CampaignMapRenderer::init_asset_shader(QOpenGLShaderProgram& program,
                                            const QString& name) {
  const QString vert_path = QStringLiteral(":/assets/shaders/%1.vert").arg(name);
  const QString frag_path = QStringLiteral(":/assets/shaders/%1.frag").arg(name);

  QString vert_source;
  QString frag_source;
  if (!load_shader_source(vert_path, &vert_source) ||
      !load_shader_source(frag_path, &frag_source)) {
    program.removeAllShaders();
    return;
  }

  if (!program.addShaderFromSourceCode(QOpenGLShader::Vertex, vert_source)) {
    qWarning() << "CampaignMapRenderer: Failed to compile vertex" << vert_path;
    program.removeAllShaders();
    return;
  }
  if (!program.addShaderFromSourceCode(QOpenGLShader::Fragment, frag_source)) {
    qWarning() << "CampaignMapRenderer: Failed to compile fragment" << frag_path;
    program.removeAllShaders();
    return;
  }
  if (!program.link()) {
    qWarning() << "CampaignMapRenderer: Failed to link shader" << name;
    program.removeAllShaders();
  }
}

void CampaignMapRenderer::build_quad(VertexArrayHandle& vao,
                                     BufferHandle& vbo,
                                     float min_uv,
                                     float max_uv) {
  const float verts[] = {
      min_uv,
      min_uv,
      max_uv,
      min_uv,
      max_uv,
      max_uv,
      min_uv,
      min_uv,
      max_uv,
      max_uv,
      min_uv,
      max_uv,
  };

  vao = VertexArrayHandle::create();
  vbo = BufferHandle::create();

  glBindVertexArray(vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, vbo.id());
  glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
  Render::GL::note_buffer_storage(static_cast<std::size_t>(sizeof(verts)),
                                  verts != nullptr);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
  glBindVertexArray(0);
}

void CampaignMapRenderer::init_quad() {
  if (m_quad_vao.valid()) {
    return;
  }

  build_quad(m_quad_vao, m_quad_vbo, 0.0F, 1.0F);

  build_quad(m_ocean_vao, m_ocean_vbo, -2.0F, 3.0F);
}

void CampaignMapRenderer::init_land_mesh() {
  const QString path = Utils::Resources::resolve_resource_path(
      QStringLiteral(":/assets/campaign_map/land_mesh.bin"));
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "CampaignMapRenderer: Failed to open land mesh" << path;
    return;
  }

  const QByteArray data = file.readAll();
  if (data.isEmpty() || (data.size() % sizeof(float) != 0)) {
    qWarning() << "CampaignMapRenderer: Land mesh is empty or invalid";
    return;
  }

  const int float_count = data.size() / static_cast<int>(sizeof(float));
  if (float_count % 2 != 0) {
    qWarning() << "CampaignMapRenderer: Land mesh float count is odd";
    return;
  }

  std::vector<float> verts(static_cast<size_t>(float_count));
  memcpy(verts.data(), data.constData(), static_cast<size_t>(data.size()));

  m_land_vertex_count = float_count / 2;
  if (m_land_vertex_count == 0) {
    return;
  }

  m_land_vao = VertexArrayHandle::create();
  m_land_vbo = BufferHandle::create();

  glBindVertexArray(m_land_vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, m_land_vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(data.size()),
               verts.data(),
               GL_STATIC_DRAW);
  Render::GL::note_buffer_storage(static_cast<std::size_t>(data.size()),
                                  verts.data() != nullptr);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
  glBindVertexArray(0);
}

void CampaignMapRenderer::compute_mvp(QMatrix4x4& out_mvp) const {
  out_mvp = CampaignMapRender::build_mvp_matrix(static_cast<float>(m_size.width()),
                                                static_cast<float>(m_size.height()),
                                                m_orbit_yaw,
                                                m_orbit_pitch,
                                                m_orbit_distance,
                                                m_pan_u,
                                                m_pan_v);
}

void CampaignMapRenderer::draw_textured_layer(QOpenGLTexture* texture,
                                              BorrowedGlName vao,
                                              int vertex_count,
                                              const QMatrix4x4& mvp,
                                              float alpha,
                                              float z_offset) {
  if (texture == nullptr || !vao || vertex_count <= 0) {
    return;
  }

  m_texture_program.bind();
  m_texture_program.setUniformValue("u_mvp", mvp);
  m_texture_program.setUniformValue("u_z", z_offset);
  m_texture_program.setUniformValue("u_alpha", alpha);
  m_texture_program.setUniformValue("u_tex", 0);

  glActiveTexture(GL_TEXTURE0);
  texture->bind();
  glBindVertexArray(vao);
  glDrawArrays(GL_TRIANGLES, 0, vertex_count);
  glBindVertexArray(0);
  texture->release();
  m_texture_program.release();
}

void CampaignMapRenderer::draw_terrain_layer(const TerrainMesh& mesh,
                                             const QMatrix4x4& mvp) {
  if (!mesh.ready || !mesh.vao || mesh.vertex_count <= 0 || m_base_texture == nullptr ||
      !m_terrain_program.isLinked()) {
    return;
  }

  m_terrain_program.bind();
  m_terrain_program.setUniformValue("u_mvp", mvp);
  m_terrain_program.setUniformValue("u_height_scale",
                                    mesh.height_scale * m_terrain_height_scale);
  m_terrain_program.setUniformValue("u_z_base", mesh.z_base);

  m_terrain_program.setUniformValue("u_light_direction",
                                    QVector3D(-0.45F, 0.78F, -0.44F));

  m_terrain_program.setUniformValue("u_ambient_strength", 0.62F);
  m_terrain_program.setUniformValue("u_hillshade_strength", 0.5F);
  m_terrain_program.setUniformValue("u_ao_strength", 0.12F);
  m_terrain_program.setUniformValue("u_use_hillshade", true);
  m_terrain_program.setUniformValue("u_use_parchment", true);
  m_terrain_program.setUniformValue("u_use_lighting", false);
  m_terrain_program.setUniformValue("u_water_deep_color",
                                    QVector3D(0.10F, 0.22F, 0.30F));
  m_terrain_program.setUniformValue("u_water_shallow_color",
                                    QVector3D(0.26F, 0.42F, 0.52F));

  m_terrain_program.setUniformValue("u_lowland_tint", QVector3D(1.0F, 0.99F, 0.97F));
  m_terrain_program.setUniformValue("u_highland_tint", QVector3D(0.99F, 0.94F, 0.83F));
  m_terrain_program.setUniformValue("u_mountain_tint", QVector3D(0.93F, 0.82F, 0.66F));

  m_terrain_program.setUniformValue("u_elevation_scale", 1.6F);

  m_terrain_program.setUniformValue("u_base_texture", 0);
  glActiveTexture(GL_TEXTURE0);
  m_base_texture->bind();

  glBindVertexArray(mesh.vao.id());
  glDrawArrays(GL_TRIANGLES, 0, mesh.vertex_count);
  glBindVertexArray(0);

  m_base_texture->release();
  m_terrain_program.release();
}

void CampaignMapRenderer::apply_province_overrides(
    const QHash<QString, ProvinceVisual>& overrides) {
  if (!m_province_layer.ready || m_province_layer.spans.empty()) {
    return;
  }

  for (auto& span : m_province_layer.spans) {
    const auto it = overrides.find(span.id);
    if (it != overrides.end() && it->has_color) {
      span.color = it->color;
    } else {
      span.color = span.base_color;
    }
  }
}

} // namespace Render::GL::CampaignMap
