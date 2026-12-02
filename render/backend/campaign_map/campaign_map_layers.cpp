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

#include "game/util/asset_text.h"
#include "render/backend/campaign_map/campaign_map_renderer.h"
#include "render/geom/campaign_map/campaign_map_camera.h"
#include "render/geom/campaign_map/campaign_map_film.h"
#include "render/geom/campaign_map/campaign_map_render_utils.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/shader.h"
#include "utils/resource_utils.h"

namespace Render::GL::CampaignMap {

void CampaignMapRenderer::init_line_layer(LineLayer& layer,
                                          const QString& resource_path,
                                          const QVector4D& color,
                                          float width) {
  const QString path = Utils::Resources::resolve_resource_path(resource_path);
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "CampaignMapRenderer: Failed to open line layer" << path;
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    qWarning() << "CampaignMapRenderer: Line layer JSON invalid" << path;
    return;
  }

  const QJsonArray lines = doc.object().value("lines").toArray();
  std::vector<float> verts;
  verts.reserve(lines.size() * 8);

  std::vector<LineSpan> spans;
  int cursor = 0;

  for (const auto line_val : lines) {
    const QJsonArray line = line_val.toArray();
    if (line.isEmpty()) {
      continue;
    }

    const int start = cursor;
    int count = 0;
    for (const auto pt_val : line) {
      const QJsonArray pt = pt_val.toArray();
      if (pt.size() < 2) {
        continue;
      }
      verts.push_back(static_cast<float>(pt.at(0).toDouble()));
      verts.push_back(static_cast<float>(pt.at(1).toDouble()));
      ++count;
      ++cursor;
    }

    if (count >= 2) {
      spans.push_back({start, count});
    }
  }

  if (verts.empty() || spans.empty()) {
    return;
  }

  layer.vao = VertexArrayHandle::create();
  layer.vbo = BufferHandle::create();

  glBindVertexArray(layer.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, layer.vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
               verts.data(),
               GL_STATIC_DRAW);
  Render::GL::note_buffer_storage(
      static_cast<std::size_t>(verts.size() * sizeof(float)), verts.data() != nullptr);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
  glBindVertexArray(0);

  layer.color = color;
  layer.width = width;
  layer.spans = std::move(spans);
  layer.ready = true;
}

void CampaignMapRenderer::init_province_layer(ProvinceLayer& layer,
                                              const QString& resource_path) {
  const QString path = Utils::Resources::resolve_resource_path(resource_path);
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "CampaignMapRenderer: Failed to open provinces" << path;
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    qWarning() << "CampaignMapRenderer: Provinces JSON invalid" << path;
    return;
  }

  const QJsonArray provinces = doc.object().value("provinces").toArray();
  if (provinces.isEmpty()) {
    return;
  }

  std::vector<float> verts;
  std::vector<ProvinceSpan> spans;
  int cursor = 0;

  for (const auto prov_val : provinces) {
    const QJsonObject prov = prov_val.toObject();
    const QString province_id = prov.value("id").toString();
    const QJsonArray tri = prov.value("triangles").toArray();
    if (tri.isEmpty()) {
      continue;
    }

    const int start = cursor;
    int count = 0;
    for (const auto pt_val : tri) {
      const QJsonArray pt = pt_val.toArray();
      if (pt.size() < 2) {
        continue;
      }
      verts.push_back(static_cast<float>(pt.at(0).toDouble()));
      verts.push_back(static_cast<float>(pt.at(1).toDouble()));
      ++count;
      ++cursor;
    }

    if (count >= 3) {
      QVector4D color(0.0F, 0.0F, 0.0F, 0.0F);
      const QJsonArray color_arr = prov.value("color").toArray();
      if (color_arr.size() >= 4) {
        color = QVector4D(static_cast<float>(color_arr.at(0).toDouble()),
                          static_cast<float>(color_arr.at(1).toDouble()),
                          static_cast<float>(color_arr.at(2).toDouble()),
                          static_cast<float>(color_arr.at(3).toDouble()));
      }
      spans.push_back({start, count, color, color, province_id});
    }
  }

  if (verts.empty() || spans.empty()) {
    return;
  }

  layer.vao = VertexArrayHandle::create();
  layer.vbo = BufferHandle::create();

  glBindVertexArray(layer.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, layer.vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
               verts.data(),
               GL_STATIC_DRAW);
  Render::GL::note_buffer_storage(
      static_cast<std::size_t>(verts.size() * sizeof(float)), verts.data() != nullptr);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
  glBindVertexArray(0);

  layer.spans = std::move(spans);
  layer.ready = true;
}

void CampaignMapRenderer::init_borders_layer(LineLayer& layer,
                                             const QString& resource_path,
                                             const QVector4D& color,
                                             float width) {
  const QString path = Utils::Resources::resolve_resource_path(resource_path);
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "CampaignMapRenderer: Failed to open borders" << path;
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    qWarning() << "CampaignMapRenderer: Borders JSON invalid" << path;
    return;
  }

  const QJsonArray lines = doc.object().value("borders").toArray();
  std::vector<float> verts;
  verts.reserve(lines.size() * 8);

  std::vector<LineSpan> spans;
  int cursor = 0;

  for (const auto line_val : lines) {
    const QJsonArray line = line_val.toArray();
    if (line.isEmpty()) {
      continue;
    }

    const int start = cursor;
    int count = 0;
    for (const auto pt_val : line) {
      const QJsonArray pt = pt_val.toArray();
      if (pt.size() < 2) {
        continue;
      }
      verts.push_back(static_cast<float>(pt.at(0).toDouble()));
      verts.push_back(static_cast<float>(pt.at(1).toDouble()));
      ++count;
      ++cursor;
    }

    if (count >= 2) {
      spans.push_back({start, count});
    }
  }

  if (verts.empty() || spans.empty()) {
    return;
  }

  layer.vao = VertexArrayHandle::create();
  layer.vbo = BufferHandle::create();

  glBindVertexArray(layer.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, layer.vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
               verts.data(),
               GL_STATIC_DRAW);
  Render::GL::note_buffer_storage(
      static_cast<std::size_t>(verts.size() * sizeof(float)), verts.data() != nullptr);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(
      0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));
  glBindVertexArray(0);

  layer.color = color;
  layer.width = width;
  layer.spans = std::move(spans);
  layer.ready = true;
}

void CampaignMapRenderer::init_path_layer(PathLayer& layer,
                                          const QString& resource_path) {
  const QString path = Utils::Resources::resolve_resource_path(resource_path);
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "CampaignMapRenderer: Failed to open path layer" << path;
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    qWarning() << "CampaignMapRenderer: Path layer JSON invalid" << path;
    return;
  }

  const QJsonArray lines = doc.object().value("lines").toArray();
  for (const auto line_val : lines) {
    const QJsonArray line = line_val.toArray();
    if (line.isEmpty()) {
      continue;
    }

    std::vector<QVector2D> raw_points;
    raw_points.reserve(static_cast<size_t>(line.size()));
    for (const auto pt_val : line) {
      const QJsonArray pt = pt_val.toArray();
      if (pt.size() < 2) {
        continue;
      }
      raw_points.emplace_back(static_cast<float>(pt.at(0).toDouble()),
                              static_cast<float>(pt.at(1).toDouble()));
    }

    if (raw_points.size() < 2) {
      continue;
    }

    PathLine entry;

    constexpr int k_spline_samples_per_segment = 8;
    entry.points =
        CampaignMapRender::smooth_catmull_rom(raw_points, k_spline_samples_per_segment);

    if (entry.points.size() >= 2) {
      layer.lines.push_back(std::move(entry));
    }
  }

  layer.ready = !layer.lines.empty();
}

void CampaignMapRenderer::init_symbol_layer(CartographicSymbolLayer& layer,
                                            const QString& resource_path) {
  const QString path = Utils::Resources::resolve_resource_path(resource_path);
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "CampaignMapRenderer: Failed to open symbols source" << path;
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    qWarning() << "CampaignMapRenderer: Symbols JSON invalid" << path;
    return;
  }

  const QJsonArray provinces = doc.object().value("provinces").toArray();
  for (const auto prov_val : provinces) {
    const QJsonObject prov = prov_val.toObject();
    const QJsonArray cities = prov.value("cities").toArray();

    for (const auto city_val : cities) {
      const QJsonObject city = city_val.toObject();
      const QJsonArray uv = city.value("uv").toArray();
      if (uv.size() < 2) {
        continue;
      }

      CartographicSymbolInstance symbol;
      symbol.position = QVector2D(static_cast<float>(uv.at(0).toDouble()),
                                  static_cast<float>(uv.at(1).toDouble()));

      const QString name = city.value("name").toString().toLower();
      const bool is_port = name.contains("port") || name.contains("harbor") ||
                           city.value("is_port").toBool();
      const bool is_capital = city.value("is_capital").toBool();

      if (is_port) {
        symbol.symbol_type = 2;
        symbol.importance = 2;
      } else if (is_capital) {
        symbol.symbol_type = 1;
        symbol.importance = 3;
      } else {
        symbol.symbol_type = 1;
        symbol.importance = 1;
      }

      symbol.size = 0.012F + 0.004F * static_cast<float>(symbol.importance);
      layer.symbols.push_back(symbol);
    }

    const QString terrain = prov.value("terrain_type").toString().toLower();
    if (terrain.contains("mountain") || terrain.contains("alpine")) {
      const QJsonArray label_uv = prov.value("label_uv").toArray();
      if (label_uv.size() >= 2) {
        CartographicSymbolInstance mountain;
        mountain.position = QVector2D(static_cast<float>(label_uv.at(0).toDouble()),
                                      static_cast<float>(label_uv.at(1).toDouble()));
        mountain.symbol_type = 0;
        mountain.importance = 2;
        mountain.size = 0.018F;
        layer.symbols.push_back(mountain);
      }
    }
  }

  if (!layer.symbols.empty()) {
    build_symbol_geometry(layer);
  }
}

void CampaignMapRenderer::build_symbol_geometry(CartographicSymbolLayer& layer) {
  std::vector<float> verts;

  verts.reserve(layer.symbols.size() * 20 * 4);
  layer.spans.clear();

  for (const auto& symbol : layer.symbols) {
    std::vector<QVector2D> outline;

    switch (symbol.symbol_type) {
    case 0:
      outline = CampaignMapRender::generate_mountain_icon(
          QVector2D(0.0F, 0.0F), 1.0F, symbol.importance);
      break;
    case 1:
      outline = CampaignMapRender::generate_city_marker(
          QVector2D(0.0F, 0.0F), 1.0F, symbol.importance);
      break;
    case 2:
      outline = CampaignMapRender::generate_anchor_icon(QVector2D(0.0F, 0.0F), 1.0F);
      break;
    default:
      outline = CampaignMapRender::generate_city_marker(QVector2D(0.0F, 0.0F), 1.0F, 1);
      break;
    }

    if (outline.size() < 2) {
      continue;
    }

    const int start = static_cast<int>(verts.size() / 4);
    const int count = static_cast<int>(outline.size());

    for (const auto& pt : outline) {
      float world_x = symbol.position.x() + pt.x() * symbol.size;
      float world_y = symbol.position.y() + pt.y() * symbol.size;
      verts.push_back(world_x);
      verts.push_back(world_y);
      verts.push_back(pt.x());
      verts.push_back(static_cast<float>(symbol.symbol_type));
    }

    layer.spans.push_back({start, count});
  }

  if (verts.empty() || layer.spans.empty()) {
    layer.ready = false;
    return;
  }

  if (!layer.vao) {
    layer.vao = VertexArrayHandle::create();
    layer.vbo = BufferHandle::create();
  }

  glBindVertexArray(layer.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, layer.vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
               verts.data(),
               GL_STATIC_DRAW);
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

  layer.total_vertices = static_cast<int>(verts.size() / 4);
  layer.ready = true;
}

void CampaignMapRenderer::init_terrain_mesh(TerrainMesh& mesh, int resolution) {
  constexpr float k_height_scale = 1.0F;
  std::vector<float> vertices;
  HeightmapData heightmap =
      load_heightmap_data(QStringLiteral(":/assets/campaign_map/terrain_height.png"),
                          QStringLiteral(":/assets/campaign_map/terrain_height.json"));

  if (heightmap.ready) {
    mesh.height_scale = k_height_scale;
    const int grid = qMax(resolution, qMax(heightmap.width, heightmap.height) / 4);
    if (grid > 1) {
      const float step = 1.0F / static_cast<float>(grid - 1);
      const float sample_dist =
          1.0F / static_cast<float>(qMax(heightmap.width, heightmap.height));

      float land_max = 0.0F;
      for (float h : heightmap.samples) {
        if (h > land_max) {
          land_max = h;
        }
      }
      const float land_scale = (land_max > 1e-6F) ? (1.0F / land_max) : 1.0F;
      const float edge_margin = 0.03F;

      auto sample_height_raw = [&](float u, float v) -> float {
        const float cu = qBound(0.0F, u, 1.0F);
        const float cv = qBound(0.0F, v, 1.0F);
        const float x = cu * static_cast<float>(heightmap.width - 1);
        const float y = (1.0F - cv) * static_cast<float>(heightmap.height - 1);

        const int x0 = static_cast<int>(std::floor(x));
        const int y0 = static_cast<int>(std::floor(y));
        const int x1 = qMin(x0 + 1, heightmap.width - 1);
        const int y1 = qMin(y0 + 1, heightmap.height - 1);

        const float fx = x - static_cast<float>(x0);
        const float fy = y - static_cast<float>(y0);

        const float h00 =
            heightmap.samples[static_cast<size_t>(y0 * heightmap.width + x0)];
        const float h10 =
            heightmap.samples[static_cast<size_t>(y0 * heightmap.width + x1)];
        const float h01 =
            heightmap.samples[static_cast<size_t>(y1 * heightmap.width + x0)];
        const float h11 =
            heightmap.samples[static_cast<size_t>(y1 * heightmap.width + x1)];

        const float hx0 = h00 + (h10 - h00) * fx;
        const float hx1 = h01 + (h11 - h01) * fx;
        return hx0 + (hx1 - hx0) * fy;
      };

      auto sample_height = [&](float u, float v) -> float {
        const float h = sample_height_raw(u, v);
        float height = (h >= 0.0F) ? (h * land_scale) : 0.0F;

        const float edge_dist = qMin(qMin(u, 1.0F - u), qMin(v, 1.0F - v));
        if (edge_dist < edge_margin) {
          height *= qMax(0.0F, edge_dist / edge_margin);
        }
        return height;
      };

      auto sample_normal = [&](float u, float v) -> QVector3D {
        const float h_left = sample_height(u - sample_dist, v);
        const float h_right = sample_height(u + sample_dist, v);
        const float h_down = sample_height(u, v - sample_dist);
        const float h_up = sample_height(u, v + sample_dist);

        const float dx = (h_right - h_left) / (2.0F * sample_dist) * mesh.height_scale;
        const float dz = (h_up - h_down) / (2.0F * sample_dist) * mesh.height_scale;

        QVector3D normal(-dx, 1.0F, -dz);
        normal.normalize();
        return normal;
      };

      vertices.reserve(static_cast<size_t>(grid - 1) * static_cast<size_t>(grid - 1) *
                       6 * 8);

      auto add_vertex = [&](float u, float v, float h, const QVector3D& n) {
        vertices.push_back(u);
        vertices.push_back(v);
        vertices.push_back(u);
        vertices.push_back(v);
        vertices.push_back(h);
        vertices.push_back(n.x());
        vertices.push_back(n.y());
        vertices.push_back(n.z());
      };

      for (int y = 0; y < grid - 1; ++y) {
        for (int x = 0; x < grid - 1; ++x) {
          const float u0 = static_cast<float>(x) * step;
          const float v0 = static_cast<float>(y) * step;
          const float u1 = static_cast<float>(x + 1) * step;
          const float v1 = static_cast<float>(y + 1) * step;

          const float h00 = sample_height(u0, v0);
          const float h10 = sample_height(u1, v0);
          const float h01 = sample_height(u0, v1);
          const float h11 = sample_height(u1, v1);

          const QVector3D n00 = sample_normal(u0, v0);
          const QVector3D n10 = sample_normal(u1, v0);
          const QVector3D n01 = sample_normal(u0, v1);
          const QVector3D n11 = sample_normal(u1, v1);

          add_vertex(u0, v0, h00, n00);
          add_vertex(u1, v0, h10, n10);
          add_vertex(u0, v1, h01, n01);

          add_vertex(u1, v0, h10, n10);
          add_vertex(u1, v1, h11, n11);
          add_vertex(u0, v1, h01, n01);
        }
      }
    }
  }

  if (vertices.empty()) {
    mesh.height_scale = k_height_scale;
    vertices = CampaignMapRender::generate_terrain_mesh(resolution, 1.0F);
  }

  if (vertices.empty()) {
    mesh.ready = false;
    return;
  }

  if (!mesh.vao) {
    mesh.vao = VertexArrayHandle::create();
    mesh.vbo = BufferHandle::create();
  }

  glBindVertexArray(mesh.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
               vertices.data(),
               GL_STATIC_DRAW);
  Render::GL::note_buffer_storage(
      static_cast<std::size_t>(vertices.size() * sizeof(float)),
      vertices.data() != nullptr);

  const int stride = 8 * sizeof(float);

  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(0));

  glEnableVertexAttribArray(1);
  glVertexAttribPointer(
      1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(2 * sizeof(float)));

  glEnableVertexAttribArray(2);
  glVertexAttribPointer(
      2, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(4 * sizeof(float)));

  glEnableVertexAttribArray(3);
  glVertexAttribPointer(
      3, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(5 * sizeof(float)));

  glBindVertexArray(0);

  mesh.vertex_count = static_cast<int>(vertices.size() / 8);
  mesh.ready = true;
}

void CampaignMapRenderer::init_hillshade_layer(HillshadeLayer& layer,
                                               int width,
                                               int height) {
  CampaignMapRender::HillshadeConfig config;
  config.light_direction = layer.light_direction;
  config.ambient = layer.ambient;
  config.intensity = layer.intensity;

  std::vector<unsigned char> pixels =
      CampaignMapRender::generate_hillshade_texture(width, height, config);

  if (pixels.empty()) {
    layer.ready = false;
    return;
  }

  if (!layer.texture_id) {
    layer.texture_id = TextureHandle::create();
  }

  glBindTexture(GL_TEXTURE_2D, layer.texture_id.id());
  glTexImage2D(GL_TEXTURE_2D,
               0,
               GL_RGBA,
               width,
               height,
               0,
               GL_RGBA,
               GL_UNSIGNED_BYTE,
               pixels.data());
  Render::GL::note_texture_storage(
      Render::GL::texture_transfer_bytes(
          static_cast<std::size_t>(width), static_cast<std::size_t>(height), 4U),
      true);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);

  layer.width = width;
  layer.height = height;
  layer.ready = true;
}

auto CampaignMapRenderer::load_heightmap_data(
    const QString& image_path, const QString& meta_path) -> HeightmapData {
  HeightmapData data;

  const QString resolved_image = Utils::Resources::resolve_resource_path(image_path);
  QImage image(resolved_image);
  if (image.isNull()) {
    qWarning() << "CampaignMapRenderer: Failed to load heightmap" << resolved_image;
    return data;
  }

  if (image.format() != QImage::Format_Grayscale16) {
    image = image.convertToFormat(QImage::Format_Grayscale16);
  }

  if (image.isNull()) {
    qWarning() << "CampaignMapRenderer: Heightmap conversion failed" << resolved_image;
    return data;
  }

  float min_m = -6000.0F;
  float max_m = 4000.0F;

  const QString resolved_meta = Utils::Resources::resolve_resource_path(meta_path);
  QFile meta_file(resolved_meta);
  if (meta_file.open(QIODevice::ReadOnly)) {
    const QJsonDocument doc = QJsonDocument::fromJson(meta_file.readAll());
    if (doc.isObject()) {
      const QJsonObject obj = doc.object();
      if (obj.contains("min_m")) {
        min_m = static_cast<float>(obj.value("min_m").toDouble());
      }
      if (obj.contains("max_m")) {
        max_m = static_cast<float>(obj.value("max_m").toDouble());
      }
    }
  }

  if (!(min_m < max_m)) {
    qWarning() << "CampaignMapRenderer: Heightmap metadata invalid" << resolved_meta;
    return data;
  }

  const int width = image.width();
  const int height = image.height();
  if (width <= 1 || height <= 1) {
    qWarning() << "CampaignMapRenderer: Heightmap dimensions invalid" << width
               << height;
    return data;
  }

  const float range = max_m - min_m;
  const float max_abs = qMax(std::abs(min_m), std::abs(max_m));
  if (max_abs <= 0.0F) {
    return data;
  }

  data.samples.resize(static_cast<size_t>(width * height));
  for (int y = 0; y < height; ++y) {
    const auto* row = reinterpret_cast<const quint16*>(image.constScanLine(y));
    for (int x = 0; x < width; ++x) {
      const float norm = static_cast<float>(row[x]) / 65535.0F;
      const float height_m = min_m + norm * range;
      data.samples[static_cast<size_t>(y * width + x)] = height_m / max_abs;
    }
  }

  data.width = width;
  data.height = height;
  data.min_m = min_m;
  data.max_m = max_m;
  data.ready = true;
  return data;
}

void CampaignMapRenderer::init_label_layer(LabelLayer& layer,
                                           const QString& resource_path) {
  const QString path = Utils::Resources::resolve_resource_path(resource_path);
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "CampaignMapRenderer: Failed to open labels source" << path;
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    qWarning() << "CampaignMapRenderer: Labels JSON invalid" << path;
    return;
  }

  const QJsonArray provinces = doc.object().value("provinces").toArray();
  for (const auto prov_val : provinces) {
    const QJsonObject prov = prov_val.toObject();
    const QString name = prov.value("name").toString();
    const QJsonArray label_uv = prov.value("label_uv").toArray();

    if (name.isEmpty() || label_uv.size() < 2) {
      continue;
    }

    ProvinceLabel label;
    label.text = Game::Util::tr_asset(Game::Util::k_campaign_map_context, name);
    label.position = QVector2D(static_cast<float>(label_uv.at(0).toDouble()),
                               static_cast<float>(label_uv.at(1).toDouble()));

    const QString id = prov.value("id").toString().toLower();
    if (id.contains("core") || id.contains("capital")) {
      label.importance = 3;
    } else if (id.contains("major") || prov.value("cities").toArray().size() > 2) {
      label.importance = 2;
    } else {
      label.importance = 1;
    }

    label.is_sea =
        id.contains("sea") || id.contains("mare") || id.contains("mediterranean");

    layer.labels.push_back(label);
  }

  build_label_geometry(layer);
}

void CampaignMapRenderer::build_label_geometry(LabelLayer& layer) {
  std::vector<float> verts;

  for (const auto& label : layer.labels) {

    CampaignMapRender::LabelStyle style;
    if (label.is_sea) {
      style = CampaignMapRender::LabelStyles::sea_label();
    } else if (label.importance >= 3) {
      style = CampaignMapRender::LabelStyles::region_label();
    } else if (label.importance >= 2) {
      style = CampaignMapRender::LabelStyles::province_label();
    } else {
      style = CampaignMapRender::LabelStyles::city_label();
    }

    std::vector<float> label_verts = CampaignMapRender::generate_label_quads(
        label.position, label.text.toStdString(), style);

    verts.insert(verts.end(), label_verts.begin(), label_verts.end());
  }

  if (verts.empty()) {
    layer.ready = false;
    return;
  }

  if (!layer.vao) {
    layer.vao = VertexArrayHandle::create();
    layer.vbo = BufferHandle::create();
  }

  glBindVertexArray(layer.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, layer.vbo.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
               verts.data(),
               GL_STATIC_DRAW);
  Render::GL::note_buffer_storage(
      static_cast<std::size_t>(verts.size() * sizeof(float)), verts.data() != nullptr);

  const int stride = 6 * sizeof(float);

  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(0));

  glEnableVertexAttribArray(1);
  glVertexAttribPointer(
      1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(2 * sizeof(float)));

  glEnableVertexAttribArray(2);
  glVertexAttribPointer(
      2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(4 * sizeof(float)));

  glBindVertexArray(0);

  layer.total_vertices = static_cast<int>(verts.size() / 6);
  layer.ready = true;
}

} // namespace Render::GL::CampaignMap
