#include <QDebug>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QOpenGLShaderProgram>
#include <QOpenGLTexture>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QtGlobal>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "render/backend/campaign_map/campaign_map_renderer.h"
#include "render/geom/campaign_map/campaign_map_camera.h"
#include "render/geom/campaign_map/campaign_map_film.h"
#include "render/geom/campaign_map/campaign_map_render_utils.h"
#include "render/gl/gl_resource_tracking.h"
#include "utils/resource_utils.h"

// The interactive campaign map: one painted ground and one road over it. The
// pictures come from tools/map_pipeline/paint_campaign_map.py.
namespace Render::GL::CampaignMap {

namespace {

const QVector3D k_plaster(0.937F, 0.890F, 0.796F);
const QVector3D k_march_ink(0.392F, 0.106F, 0.322F);
const QVector3D k_sketch(0.490F, 0.173F, 0.118F);
constexpr float k_march_reach_px = 5.0F;
constexpr float k_reference_height = 900.0F;
constexpr int k_owner_slots = 17;
constexpr std::array<const char*, 4> k_samplers = {
    "u_painted", "u_fields", "u_provinces", "u_arrival"};

auto map_picture(const char* name, QImage::Format format) -> QImage {
  const QString path = Utils::Resources::resolve_resource_path(
      QStringLiteral(":/assets/campaign_map/%1").arg(QLatin1String(name)));
  QImage image(path);
  if (image.isNull()) {
    qWarning() << "CampaignMapRenderer: Failed to load" << path;
    return image;
  }
  return image.convertToFormat(format);
}

// The march is recorded as straight legs between stops. A drawn road bends: ease
// every corner except the places where a battle was fought.
template <typename RoadIndex>
void soften_road(std::vector<QVector2D>& road,
                 const QJsonArray& stops,
                 const RoadIndex& road_index) {
  std::vector<bool> fixed(road.size(), false);
  fixed.front() = fixed.back() = true;
  for (const auto stop_value : stops) {
    const QJsonObject stop = stop_value.toObject();
    if (stop.contains("order")) {
      fixed[road_index(stop)] = true;
    }
  }
  constexpr int k_passes = 60;
  for (int pass = 0; pass < k_passes; ++pass) {
    std::vector<QVector2D> eased = road;
    for (std::size_t i = 1; i + 1 < road.size(); ++i) {
      if (!fixed[i]) {
        eased[i] = 0.5F * road[i] + 0.25F * (road[i - 1] + road[i + 1]);
      }
    }
    road.swap(eased);
  }
}

} // namespace

auto CampaignMapRenderer::upload_ground_picture(const QImage& image,
                                                bool numbers) -> TextureHandle {
  if (image.isNull()) {
    return {};
  }
  const bool fine = image.format() == QImage::Format_Grayscale16;
  TextureHandle texture = TextureHandle::create();
  glBindTexture(GL_TEXTURE_2D, texture.id());
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4); // QImage rows are 32-bit aligned
  glTexImage2D(GL_TEXTURE_2D,
               0,
               fine ? GL_R16 : GL_RGB8,
               image.width(),
               image.height(),
               0,
               fine ? GL_RED : GL_RGB,
               fine ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE,
               image.constBits());
  Render::GL::note_texture_storage(static_cast<std::size_t>(image.sizeInBytes()), true);
  // Colours are filtered at every size, the fine field between its texels, and
  // numbers must arrive as they were written.
  const bool colours = !fine && !numbers;
  if (colours) {
    glGenerateMipmap(GL_TEXTURE_2D);
  }
  glTexParameteri(GL_TEXTURE_2D,
                  GL_TEXTURE_MIN_FILTER,
                  colours   ? GL_LINEAR_MIPMAP_LINEAR
                  : numbers ? GL_NEAREST
                            : GL_LINEAR);
  glTexParameteri(
      GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, numbers ? GL_NEAREST : GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);
  return texture;
}

// Reading the pictures is the slow part of opening the map, so all four are read
// at once, while the renderer prepares everything else.
auto CampaignMapRenderer::read_ground_pictures() -> GroundPictures {
  const auto read = [](const char* name, QImage::Format format) {
    return std::async(std::launch::async, map_picture, name, format);
  };
  return {read("campaign_painted.jpg", QImage::Format_RGB888),
          read("campaign_fields.png", QImage::Format_RGB888),
          read("campaign_provinces.png", QImage::Format_RGB888),
          read("campaign_arrival.png", QImage::Format_Grayscale16)};
}

void CampaignMapRenderer::init_ground(GroundPictures pictures) {
  init_asset_shader(m_ground_program, QStringLiteral("campaign_ground"));
  init_asset_shader(m_march_program, QStringLiteral("campaign_march"));
  constexpr std::size_t k_province_numbers = 2;
  for (std::size_t i = 0; i < pictures.size(); ++i) {
    m_ground_pictures.at(i) =
        upload_ground_picture(pictures.at(i).get(), i == k_province_numbers);
  }
  init_march();
}

void CampaignMapRenderer::init_march() {
  const QString path = Utils::Resources::resolve_resource_path(
      QStringLiteral(":/assets/campaign_map/hannibal_path.json"));
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "CampaignMapRenderer: Failed to open the march" << path;
    return;
  }
  const QJsonObject march =
      QJsonDocument::fromJson(file.readAll()).object().value("march").toObject();
  std::vector<QVector2D> raw;
  for (const auto point : march.value("points").toArray()) {
    raw.emplace_back(static_cast<float>(point.toArray().at(0).toDouble()),
                     static_cast<float>(point.toArray().at(1).toDouble()));
  }
  if (raw.size() < 2) {
    return;
  }
  constexpr int k_samples = 6;
  std::vector<QVector2D> road = CampaignMapRender::smooth_catmull_rom(raw, k_samples);
  const QJsonArray stops = march.value("stops").toArray();
  const auto road_index = [&](const QJsonObject& stop) {
    return std::min(static_cast<std::size_t>(stop.value("index").toInt()) *
                        static_cast<std::size_t>(k_samples),
                    road.size() - 1);
  };
  soften_road(road, stops, road_index);

  const auto true_length = [](const QVector2D& v) {
    return QVector2D(v.x(), v.y() * CampaignMapRender::k_map_height).length();
  };
  std::vector<float> way(road.size(), 0.0F);
  for (std::size_t i = 1; i < road.size(); ++i) {
    way[i] = way[i - 1] + true_length(road[i] - road[i - 1]);
  }

  // Missions count along the road: 0 at the first battle, 1 at the second.
  std::vector<std::pair<float, float>> marks{{0.0F, -1.0F}};
  for (const auto stop_value : stops) {
    const QJsonObject stop = stop_value.toObject();
    if (stop.contains("order")) {
      marks.emplace_back(way[road_index(stop)],
                         static_cast<float>(stop.value("order").toDouble()));
    }
  }

  m_march_missions = static_cast<int>(marks.size()) - 1;

  CampaignMapFilm::TerrainHeightField heights;
  heights.load_default();
  std::vector<float> vertices;
  vertices.reserve(road.size() * 16);
  std::size_t mark = 1;
  for (std::size_t i = 0; i < road.size(); ++i) {
    while (mark + 1 < marks.size() && way[i] > marks[mark].first) {
      ++mark;
    }
    const auto& from =
        marks[std::min(mark, marks.size() - 1) - (marks.size() > 1 ? 1 : 0)];
    const auto& to = marks[std::min(mark, marks.size() - 1)];
    const float share =
        to.first > from.first ? (way[i] - from.first) / (to.first - from.first) : 1.0F;
    const float mission =
        from.second + (to.second - from.second) * std::min(share, 1.0F);
    const QVector2D ahead =
        (road[std::min(i + 1, road.size() - 1)] - road[i > 0 ? i - 1 : 0])
            .normalized() *
        0.002F;
    const float height = heights.smoothed_height_at(road[i], 0.006F);
    for (const float side : {-1.0F, 1.0F}) {
      vertices.insert(vertices.end(),
                      {road[i].x(),
                       road[i].y(),
                       ahead.x(),
                       ahead.y(),
                       side,
                       mission,
                       way[i],
                       height});
    }
  }

  m_march_vao = VertexArrayHandle::create();
  m_march_vbo = BufferHandle::create();
  glBindVertexArray(m_march_vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, m_march_vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
               vertices.data(),
               GL_STATIC_DRAW);
  Render::GL::note_buffer_storage(vertices.size() * sizeof(float), true);
  constexpr GLsizei k_stride = 8 * sizeof(float);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, k_stride, nullptr);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(
      1, 2, GL_FLOAT, GL_FALSE, k_stride, reinterpret_cast<void*>(2 * sizeof(float)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(
      2, 4, GL_FLOAT, GL_FALSE, k_stride, reinterpret_cast<void*>(4 * sizeof(float)));
  glBindVertexArray(0);
  m_march_vertices = static_cast<int>(vertices.size() / 8);
}

void CampaignMapRenderer::draw_ground(const QMatrix4x4& mvp) {
  if (!m_ground_program.isLinked() || !m_terrain_mesh.ready) {
    return;
  }
  std::array<QVector4D, k_owner_slots> owners{};
  int hovered = -1;
  for (std::size_t i = 0; i < m_province_layer.spans.size(); ++i) {
    const auto& span = m_province_layer.spans[i];
    const auto slot = i + 1;
    if (slot < owners.size()) {
      owners.at(slot) = span.color;
    }
    if (!m_hover_province_id.isEmpty() && span.id == m_hover_province_id) {
      hovered = static_cast<int>(slot);
    }
  }

  m_ground_program.bind();
  m_ground_program.setUniformValue("u_mvp", mvp);
  m_ground_program.setUniformValue("u_height_scale", m_terrain_height_scale);
  m_ground_program.setUniformValueArray("u_owner", owners.data(), k_owner_slots);
  m_ground_program.setUniformValue("u_hovered", hovered);
  // The paint stays a little ahead of the last battle won, and when the war is
  // over the whole Mediterranean is painted.
  const bool war_is_over =
      m_march_missions > 0 && m_reached_mission >= m_march_missions;
  m_ground_program.setUniformValue(
      "u_stage", war_is_over ? 1000.0F : static_cast<float>(m_reached_mission) - 0.6F);
  m_ground_program.setUniformValue("u_plaster", k_plaster);
  for (std::size_t unit = 0; unit < k_samplers.size(); ++unit) {
    m_ground_program.setUniformValue(k_samplers.at(unit), static_cast<int>(unit));
  }
  m_ground_program.setUniformValue("u_calm", 0.0F);
  bind_ground_pictures(true);
  glBindVertexArray(m_terrain_mesh.vao.id());
  glDrawArrays(GL_TRIANGLES, 0, m_terrain_mesh.vertex_count);
  glBindVertexArray(0);
  bind_ground_pictures(false);
  m_ground_program.release();
}

void CampaignMapRenderer::bind_ground_pictures(bool bound) {
  for (std::size_t unit = m_ground_pictures.size(); unit-- > 0;) {
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, bound ? m_ground_pictures.at(unit).id() : 0);
  }
}

// Names have to be read over mountains, coasts and roads. Under each one the
// ground is drawn once more over the road without its detail, fading out, so it
// keeps the land's colour and the road breaks off where a name crosses it.
void CampaignMapRenderer::draw_quiet_places(const QMatrix4x4& mvp) {
  bool invertible = false;
  const QMatrix4x4 to_map = mvp.inverted(&invertible);
  if (m_quiet_places.empty() || !invertible || !m_ground_program.isLinked()) {
    return;
  }
  const auto map_place = [&](float x, float y) {
    const QVector3D near_point = to_map.map(QVector3D(x, y, -1.0F));
    const QVector3D ray = to_map.map(QVector3D(x, y, 1.0F)) - near_point;
    const float t = std::abs(ray.y()) > 1e-6F ? -near_point.y() / ray.y() : 0.0F;
    const QVector3D hit = near_point + ray * t;
    return QVector2D(1.0F - hit.x(), hit.z());
  };
  constexpr std::array<std::array<float, 2>, 6> k_corners{{{-1.0F, -1.0F},
                                                           {1.0F, -1.0F},
                                                           {1.0F, 1.0F},
                                                           {-1.0F, -1.0F},
                                                           {1.0F, 1.0F},
                                                           {-1.0F, 1.0F}}};
  std::vector<float> vertices;
  vertices.reserve(m_quiet_places.size() * k_corners.size() * 5);
  for (const QRectF& place : m_quiet_places) {
    const auto center = place.center();
    for (const auto& corner : k_corners) {
      const float x = static_cast<float>(center.x() + corner[0] * place.width() * 0.5);
      const float y = static_cast<float>(center.y() + corner[1] * place.height() * 0.5);
      const QVector2D uv = map_place(x * 2.0F - 1.0F, 1.0F - y * 2.0F);
      vertices.insert(vertices.end(), {uv.x(), uv.y(), corner[0], corner[1], 0.0F});
    }
  }
  if (!m_quiet_vao) {
    m_quiet_vao = VertexArrayHandle::create();
    m_quiet_vbo = BufferHandle::create();
  }
  glBindVertexArray(m_quiet_vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, m_quiet_vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
               vertices.data(),
               GL_STREAM_DRAW);
  Render::GL::note_buffer_storage(vertices.size() * sizeof(float), true);
  constexpr GLsizei k_stride = 5 * sizeof(float);
  constexpr std::array<GLint, 3> k_sizes{2, 2, 1};
  std::size_t offset = 0;
  for (GLuint slot = 0; slot < k_sizes.size(); ++slot) {
    glEnableVertexAttribArray(slot);
    glVertexAttribPointer(slot,
                          k_sizes.at(slot),
                          GL_FLOAT,
                          GL_FALSE,
                          k_stride,
                          reinterpret_cast<void*>(offset * sizeof(float)));
    offset += static_cast<std::size_t>(k_sizes.at(slot));
  }
  m_ground_program.bind();
  m_ground_program.setUniformValue("u_calm", 1.0F);
  bind_ground_pictures(true);
  glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 5));
  glBindVertexArray(0);
  bind_ground_pictures(false);
  m_ground_program.release();
}

void CampaignMapRenderer::draw_march(const QMatrix4x4& mvp) {
  if (!m_march_program.isLinked() || m_march_vertices < 4) {
    return;
  }
  const float height = static_cast<float>(qMax(1, m_size.height()));
  const float scale = qBound(0.8F, height / k_reference_height, 2.5F);
  const float view_height =
      2.0F * m_orbit_distance * std::tan(qDegreesToRadians(22.5F));
  m_march_program.bind();
  m_march_program.setUniformValue("u_mvp", mvp);
  m_march_program.setUniformValue(
      "u_viewport", QVector2D(static_cast<float>(m_size.width()), height));
  m_march_program.setUniformValue("u_height_scale", m_terrain_height_scale);
  m_march_program.setUniformValue("u_reach_px", k_march_reach_px * scale);
  m_march_program.setUniformValue("u_scale", scale);
  m_march_program.setUniformValue("u_dots", height / view_height / (7.5F * scale));
  m_march_program.setUniformValue("u_next", static_cast<float>(m_reached_mission));
  m_march_program.setUniformValue("u_ink", k_march_ink);
  m_march_program.setUniformValue("u_sketch", k_sketch);
  m_march_program.setUniformValue("u_plaster", k_plaster);
  glBindVertexArray(m_march_vao.id());
  glDrawArrays(GL_TRIANGLE_STRIP, 0, m_march_vertices);
  glBindVertexArray(0);
  m_march_program.release();
}

} // namespace Render::GL::CampaignMap
