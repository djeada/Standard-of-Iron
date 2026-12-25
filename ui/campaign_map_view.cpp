#include "campaign_map_view.h"

#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QVariantMap>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QtGlobal>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "../game/util/asset_text.h"
#include "../utils/resource_utils.h"
#include "render/backend/campaign_map/campaign_map.h"
#include "render/geom/campaign_map/campaign_map_camera.h"

namespace {

auto point_in_triangle(const QVector2D& p,
                       const QVector2D& a,
                       const QVector2D& b,
                       const QVector2D& c) -> bool {
  const QVector2D v0 = c - a;
  const QVector2D v1 = b - a;
  const QVector2D v2 = p - a;

  const float dot00 = QVector2D::dotProduct(v0, v0);
  const float dot01 = QVector2D::dotProduct(v0, v1);
  const float dot02 = QVector2D::dotProduct(v0, v2);
  const float dot11 = QVector2D::dotProduct(v1, v1);
  const float dot12 = QVector2D::dotProduct(v1, v2);

  const float denom = dot00 * dot11 - dot01 * dot01;
  if (qFuzzyIsNull(denom)) {
    return false;
  }
  const float inv_denom = 1.0F / denom;
  const float u = (dot11 * dot02 - dot01 * dot12) * inv_denom;
  const float v = (dot00 * dot12 - dot01 * dot02) * inv_denom;
  return (u >= 0.0F) && (v >= 0.0F) && (u + v <= 1.0F);
}

constexpr float k_pick_tolerance_px = 16.0F;
constexpr float k_pick_fallback_tolerance_uv = 0.012F;

auto distance_point_segment(const QVector2D& p,
                            const QVector2D& a,
                            const QVector2D& b) -> float {
  const QVector2D ab = b - a;
  const float len_sq = QVector2D::dotProduct(ab, ab);
  if (len_sq <= 1e-12F) {
    return (p - a).length();
  }
  const float t = qBound(0.0F, QVector2D::dotProduct(p - a, ab) / len_sq, 1.0F);
  return (p - (a + ab * t)).length();
}

auto distance_to_triangle(const QVector2D& p,
                          const QVector2D& a,
                          const QVector2D& b,
                          const QVector2D& c) -> float {
  if (point_in_triangle(p, a, b, c)) {
    return 0.0F;
  }
  return qMin(distance_point_segment(p, a, b),
              qMin(distance_point_segment(p, b, c), distance_point_segment(p, c, a)));
}

auto distance_to_bounds(const QVector2D& p,
                        const QVector2D& lo,
                        const QVector2D& hi) -> float {
  const float dx = qMax(qMax(lo.x() - p.x(), p.x() - hi.x()), 0.0F);
  const float dy = qMax(qMax(lo.y() - p.y(), p.y() - hi.y()), 0.0F);
  return std::sqrt(dx * dx + dy * dy);
}

using CampaignMapRender::build_mvp_matrix;

} // namespace

// Qt Quick glue: QQuickFramebufferObject hands this a framebuffer and a chance to
// copy the item's state; the map itself, and every GL call it makes, lives in
// render/backend/campaign_map.
class CampaignMapRenderer : public QQuickFramebufferObject::Renderer {
public:
  void render() override {
    if (m_map.render()) {
      update();
    }
  }

  auto
  createFramebufferObject(const QSize& size) -> QOpenGLFramebufferObject* override {
    m_map.set_target_size(size);
    QOpenGLFramebufferObjectFormat fmt;
    fmt.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);

    fmt.setSamples(4);
    auto* target = new QOpenGLFramebufferObject(size, fmt);
    if (!target->isValid()) {
      delete target;
      fmt.setSamples(0);
      target = new QOpenGLFramebufferObject(size, fmt);
    }
    return target;
  }

  void synchronize(QQuickFramebufferObject* item) override {
    auto* view = dynamic_cast<CampaignMapView*>(item);
    if (view == nullptr) {
      return;
    }
    Render::GL::CampaignMap::CampaignMapViewState state;
    state.orbit_yaw = view->orbit_yaw();
    state.orbit_pitch = view->orbit_pitch();
    state.orbit_distance = view->orbit_distance();
    state.pan_u = view->pan_u();
    state.pan_v = view->pan_v();
    state.hover_province_id = view->hover_province_id();
    state.selected_province_id = view->selected_province_id();
    state.current_mission = view->current_mission();
    state.reached_mission = view->reached_mission();
    const qreal wide = qMax<qreal>(1.0, view->width());
    const qreal high = qMax<qreal>(1.0, view->height());
    for (const QVariant& place : view->quiet_places()) {
      const QRectF rect = place.toRectF();
      state.quiet_places.emplace_back(
          rect.x() / wide, rect.y() / high, rect.width() / wide, rect.height() / high);
    }
    state.terrain_height_scale = view->terrain_height_scale();
    state.show_province_fills = view->show_province_fills();
    state.film_state = view->film_state();
    state.film_route_version = view->film_route_version();
    state.film_route_points = &view->film_route_points();
    state.province_state_version = view->province_state_version();
    state.province_overrides = &view->province_overrides();
    m_map.synchronize(state);
  }

private:
  Render::GL::CampaignMap::CampaignMap m_map;
};
CampaignMapView::CampaignMapView() {
  setMirrorVertically(true);
}

void CampaignMapView::load_provinces_for_hit_test() {
  if (m_provinces_loaded) {
    return;
  }

  m_provinces_loaded = true;
  m_provinces.clear();

  const QString path = Utils::Resources::resolve_resource_path(
      QStringLiteral(":/assets/campaign_map/provinces.json"));
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    return;
  }

  const QJsonArray provinces = doc.object().value("provinces").toArray();
  for (const auto prov_val : provinces) {
    const QJsonObject prov = prov_val.toObject();
    const QJsonArray tri = prov.value("triangles").toArray();
    if (tri.isEmpty()) {
      continue;
    }

    ProvinceHit province;
    province.id = prov.value("id").toString();
    province.name = prov.value("name").toString();
    province.owner = prov.value("owner").toString();
    province.triangles.reserve(static_cast<size_t>(tri.size()));

    for (const auto pt_val : tri) {
      const QJsonArray pt = pt_val.toArray();
      if (pt.size() < 2) {
        continue;
      }
      province.triangles.emplace_back(static_cast<float>(pt.at(0).toDouble()),
                                      static_cast<float>(pt.at(1).toDouble()));
    }

    if (province.triangles.size() >= 3) {
      QVector2D lo = province.triangles.front();
      QVector2D hi = province.triangles.front();
      for (const auto& pt : province.triangles) {
        lo.setX(qMin(lo.x(), pt.x()));
        lo.setY(qMin(lo.y(), pt.y()));
        hi.setX(qMax(hi.x(), pt.x()));
        hi.setY(qMax(hi.y(), pt.y()));
      }
      province.bounds_min = lo;
      province.bounds_max = hi;

      float area = 0.0F;
      for (size_t i = 0; i + 2 < province.triangles.size(); i += 3) {
        const QVector2D& a = province.triangles[i];
        const QVector2D& b = province.triangles[i + 1];
        const QVector2D& c = province.triangles[i + 2];
        area += std::abs((b.x() - a.x()) * (c.y() - a.y()) -
                         (c.x() - a.x()) * (b.y() - a.y())) *
                0.5F;
      }
      province.area = area;

      m_provinces.push_back(std::move(province));
    }
  }

  if (!m_province_overrides.isEmpty()) {
    for (auto& province : m_provinces) {
      const auto it = m_province_overrides.find(province.id);
      if (it != m_province_overrides.end() && !it->owner.isEmpty()) {
        province.owner = it->owner;
      }
    }
  }
}

void CampaignMapView::load_province_labels() {
  if (m_province_labels_loaded) {
    return;
  }

  m_province_labels_loaded = true;
  m_province_labels.clear();

  const QString path = Utils::Resources::resolve_resource_path(
      QStringLiteral(":/assets/campaign_map/provinces.json"));
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    return;
  }

  const QJsonArray provinces = doc.object().value("provinces").toArray();
  for (const auto prov_val : provinces) {
    const QJsonObject prov = prov_val.toObject();
    QVariantMap entry;
    const QString province_name = prov.value("name").toString();
    entry.insert(QStringLiteral("id"), prov.value("id").toString());
    entry.insert(QStringLiteral("name"), province_name);
    entry.insert(
        QStringLiteral("display_name"),
        Game::Util::tr_asset(Game::Util::k_campaign_map_context, province_name));
    entry.insert(QStringLiteral("owner"), prov.value("owner").toString());

    const QJsonArray label_uv = prov.value("label_uv").toArray();
    if (label_uv.size() >= 2) {
      QVariantList label_list;
      label_list.reserve(2);
      label_list.push_back(label_uv.at(0).toDouble());
      label_list.push_back(label_uv.at(1).toDouble());
      entry.insert(QStringLiteral("label_uv"), label_list);
    }

    const QJsonArray cities = prov.value("cities").toArray();
    QVariantList city_list;
    city_list.reserve(cities.size());
    for (const auto city_val : cities) {
      const QJsonObject city = city_val.toObject();
      const QString name = city.value("name").toString();
      const QJsonArray uv = city.value("uv").toArray();
      if (name.isEmpty() || uv.size() < 2) {
        continue;
      }
      QVariantList uv_list;
      uv_list.reserve(2);
      uv_list.push_back(uv.at(0).toDouble());
      uv_list.push_back(uv.at(1).toDouble());

      QVariantMap city_entry;
      city_entry.insert(QStringLiteral("name"), name);
      city_entry.insert(QStringLiteral("display_name"),
                        Game::Util::tr_asset(Game::Util::k_campaign_map_context, name));
      city_entry.insert(QStringLiteral("uv"), uv_list);
      city_list.push_back(city_entry);
    }
    entry.insert(QStringLiteral("cities"), city_list);

    m_province_labels.push_back(entry);
  }

  if (!m_province_overrides.isEmpty()) {
    QVariantList updated;
    updated.reserve(m_province_labels.size());
    for (const auto& entry_val : m_province_labels) {
      QVariantMap entry = entry_val.toMap();
      const QString id = entry.value(QStringLiteral("id")).toString();
      const auto it = m_province_overrides.find(id);
      if (it != m_province_overrides.end() && !it->owner.isEmpty()) {
        entry.insert(QStringLiteral("owner"), it->owner);
      }
      updated.push_back(entry);
    }
    m_province_labels = std::move(updated);
  }

  emit province_labels_changed();
}

QVariantList CampaignMapView::province_labels() {
  load_province_labels();
  return m_province_labels;
}

void CampaignMapView::apply_province_state(const QVariantList& states) {
  QHash<QString, ProvinceVisual> next_overrides;
  next_overrides.reserve(states.size());

  for (const auto& state_val : states) {
    const QVariantMap state = state_val.toMap();
    const QString id = state.value(QStringLiteral("id")).toString();
    if (id.isEmpty()) {
      continue;
    }

    ProvinceVisual visual;
    visual.owner = state.value(QStringLiteral("owner")).toString();

    const QVariantList color_list = state.value(QStringLiteral("color")).toList();
    if (color_list.size() >= 4) {
      visual.color = QVector4D(static_cast<float>(color_list.at(0).toDouble()),
                               static_cast<float>(color_list.at(1).toDouble()),
                               static_cast<float>(color_list.at(2).toDouble()),
                               static_cast<float>(color_list.at(3).toDouble()));
      visual.has_color = true;
    }

    next_overrides.insert(id, visual);
  }

  m_province_overrides = std::move(next_overrides);
  ++m_province_state_version;

  if (m_provinces_loaded) {
    for (auto& province : m_provinces) {
      const auto it = m_province_overrides.find(province.id);
      if (it != m_province_overrides.end() && !it->owner.isEmpty()) {
        province.owner = it->owner;
      }
    }
  }

  if (m_province_labels_loaded) {
    QVariantList updated;
    updated.reserve(m_province_labels.size());
    for (const auto& entry_val : m_province_labels) {
      QVariantMap entry = entry_val.toMap();
      const QString id = entry.value(QStringLiteral("id")).toString();
      const auto it = m_province_overrides.find(id);
      if (it != m_province_overrides.end() && !it->owner.isEmpty()) {
        entry.insert(QStringLiteral("owner"), it->owner);
      }
      updated.push_back(entry);
    }
    m_province_labels = std::move(updated);
    emit province_labels_changed();
  }

  update();
}

auto CampaignMapView::uv_at_screen(float x, float y, QVector2D* out_uv) const -> bool {
  const float w = static_cast<float>(width());
  const float h = static_cast<float>(height());
  if (w <= 0.0F || h <= 0.0F) {
    return false;
  }

  const float ndc_x = (2.0F * x / w) - 1.0F;
  const float ndc_y = 1.0F - (2.0F * y / h);

  const QMatrix4x4 mvp = build_mvp_matrix(
      w, h, m_orbit_yaw, m_orbit_pitch, m_orbit_distance, m_pan_u, m_pan_v);
  bool inverted = false;
  const QMatrix4x4 inv = mvp.inverted(&inverted);
  if (!inverted) {
    return false;
  }

  const QVector4D near_p = inv * QVector4D(ndc_x, ndc_y, -1.0F, 1.0F);
  const QVector4D far_p = inv * QVector4D(ndc_x, ndc_y, 1.0F, 1.0F);
  if (qFuzzyIsNull(near_p.w()) || qFuzzyIsNull(far_p.w())) {
    return false;
  }
  const QVector3D near_v = QVector3D(near_p.x(), near_p.y(), near_p.z()) / near_p.w();
  const QVector3D far_v = QVector3D(far_p.x(), far_p.y(), far_p.z()) / far_p.w();

  const QVector3D dir = far_v - near_v;
  if (qFuzzyIsNull(dir.y())) {
    return false;
  }

  const float t = -near_v.y() / dir.y();
  if (t < 0.0F) {
    return false;
  }

  const QVector3D hit = near_v + dir * t;
  *out_uv = QVector2D(1.0F - hit.x(), hit.z());
  return true;
}

auto CampaignMapView::pick_province(float x, float y) -> const ProvinceHit* {
  load_provinces_for_hit_test();
  if (m_provinces.empty()) {
    return nullptr;
  }

  QVector2D p;
  if (!uv_at_screen(x, y, &p)) {
    return nullptr;
  }

  const ProvinceHit* best = nullptr;
  for (const auto& province : m_provinces) {
    if (distance_to_bounds(p, province.bounds_min, province.bounds_max) > 0.0F) {
      continue;
    }
    const auto& triangles = province.triangles;
    for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
      if (point_in_triangle(p, triangles[i], triangles[i + 1], triangles[i + 2])) {

        if (best == nullptr || province.area < best->area) {
          best = &province;
        }
        break;
      }
    }
  }
  if (best != nullptr) {
    return best;
  }

  QVector2D nudged;
  float tolerance = k_pick_fallback_tolerance_uv;
  if (uv_at_screen(x + k_pick_tolerance_px, y, &nudged)) {
    tolerance = (nudged - p).length();
  }
  if (tolerance <= 0.0F) {
    return nullptr;
  }

  float best_distance = tolerance;
  for (const auto& province : m_provinces) {
    if (distance_to_bounds(p, province.bounds_min, province.bounds_max) >
        best_distance) {
      continue;
    }
    const auto& triangles = province.triangles;
    for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
      const float distance =
          distance_to_triangle(p, triangles[i], triangles[i + 1], triangles[i + 2]);
      if (distance < best_distance) {
        best_distance = distance;
        best = &province;
      }
    }
  }

  return best;
}

QString CampaignMapView::province_at_screen(float x, float y) {
  const ProvinceHit* province = pick_province(x, y);
  return province != nullptr ? province->id : QString();
}

QVariantMap CampaignMapView::province_info_at_screen(float x, float y) {
  QVariantMap info;
  const ProvinceHit* province = pick_province(x, y);
  if (province == nullptr) {
    return info;
  }
  info.insert(QStringLiteral("id"), province->id);
  info.insert(QStringLiteral("name"),
              Game::Util::tr_asset(Game::Util::k_campaign_map_context, province->name));
  info.insert(QStringLiteral("owner"), province->owner);
  return info;
}

QPointF CampaignMapView::screen_pos_for_uv(float u, float v) {
  const float w = static_cast<float>(width());
  const float h = static_cast<float>(height());
  if (w <= 0.0F || h <= 0.0F) {
    return {};
  }

  const float clamped_u = qBound(0.0F, u, 1.0F);
  const float clamped_v = qBound(0.0F, v, 1.0F);

  const QMatrix4x4 mvp = build_mvp_matrix(
      w, h, m_orbit_yaw, m_orbit_pitch, m_orbit_distance, m_pan_u, m_pan_v);
  if (!m_heights_tried) {
    m_heights_tried = true;
    m_heights.load_default();
  }
  const float height = m_heights.smoothed_height_at({clamped_u, clamped_v}, 0.006F);
  const QVector4D world(
      1.0F - clamped_u, height * m_terrain_height_scale, clamped_v, 1.0F);
  const QVector4D clip = mvp * world;
  if (qFuzzyIsNull(clip.w())) {
    return {};
  }

  const float ndc_x = clip.x() / clip.w();
  const float ndc_y = clip.y() / clip.w();
  const float screen_x = (ndc_x + 1.0F) * 0.5F * w;
  const float screen_y = (1.0F - (ndc_y + 1.0F) * 0.5F) * h;
  return QPointF(screen_x, screen_y);
}

void CampaignMapView::load_hannibal_paths() {
  if (m_hannibal_paths_loaded) {
    return;
  }

  m_hannibal_paths_loaded = true;
  m_hannibal_paths.clear();

  const QString path = Utils::Resources::resolve_resource_path(
      QStringLiteral(":/assets/campaign_map/hannibal_path.json"));
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "Failed to load Hannibal paths from" << path;
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    return;
  }

  const QJsonArray lines = doc.object().value("lines").toArray();
  for (const auto line_val : lines) {
    const QJsonArray line = line_val.toArray();
    std::vector<QVector2D> path;
    path.reserve(static_cast<size_t>(line.size()));

    for (const auto pt_val : line) {
      const QJsonArray pt = pt_val.toArray();
      if (pt.size() < 2) {
        continue;
      }
      path.emplace_back(static_cast<float>(pt.at(0).toDouble()),
                        static_cast<float>(pt.at(1).toDouble()));
    }

    if (!path.empty()) {
      m_hannibal_paths.push_back(std::move(path));
    }
  }
}

QPointF CampaignMapView::hannibal_icon_position() {
  load_hannibal_paths();

  if (m_hannibal_paths.empty()) {
    return {};
  }

  const int mission_idx =
      qBound(0, m_current_mission, static_cast<int>(m_hannibal_paths.size()) - 1);
  const auto& path = m_hannibal_paths[static_cast<size_t>(mission_idx)];

  if (path.empty()) {
    return {};
  }

  const QVector2D& endpoint = path.back();
  return screen_pos_for_uv(endpoint.x(), endpoint.y());
}

namespace {

auto read_march() -> QJsonObject {
  QFile file(Utils::Resources::resolve_resource_path(
      QStringLiteral(":/assets/campaign_map/hannibal_path.json")));
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return QJsonDocument::fromJson(file.readAll()).object().value("march").toObject();
}

} // namespace

QVariantList CampaignMapView::march_battles() {
  QVariantList battles;
  for (const auto stop_value : read_march().value("stops").toArray()) {
    const QJsonObject stop = stop_value.toObject();
    if (stop.contains("order")) {
      battles.push_back(stop.toVariantMap());
    }
  }
  return battles;
}

QVariantList CampaignMapView::road_on_screen() {
  if (m_road.empty()) {
    constexpr float k_step = 0.008F;
    std::optional<QVector2D> before;
    for (const auto point_value : read_march().value("points").toArray()) {
      const QJsonArray point = point_value.toArray();
      const QVector2D here(static_cast<float>(point.at(0).toDouble()),
                           static_cast<float>(point.at(1).toDouble()));
      const QVector2D leg = here - before.value_or(here);
      const int steps = qMax(1, qCeil(leg.length() / k_step));
      for (int step = 1; step <= steps; ++step) {
        m_road.push_back(here - leg * (1.0F - static_cast<float>(step) / steps));
      }
      before = here;
    }
  }
  QVariantList points;
  points.reserve(static_cast<qsizetype>(m_road.size()));
  for (const QVector2D& place : m_road) {
    points.push_back(screen_pos_for_uv(place.x(), place.y()));
  }
  return points;
}

void CampaignMapView::set_quiet_places(const QVariantList& places) {
  if (m_quiet_places == places) {
    return;
  }
  m_quiet_places = places;
  emit quiet_places_changed();
  update();
}

void CampaignMapView::set_reached_mission(int mission) {
  if (m_reached_mission == mission) {
    return;
  }
  m_reached_mission = mission;
  emit reached_mission_changed();
  update();
}

void CampaignMapView::set_orbit_yaw(float yaw) {
  if (qFuzzyCompare(m_orbit_yaw, yaw)) {
    return;
  }
  m_orbit_yaw = yaw;
  emit orbit_yaw_changed();
  update();
}

void CampaignMapView::set_orbit_pitch(float pitch) {
  const float clamped = qBound(5.0F, pitch, 90.0F);
  if (qFuzzyCompare(m_orbit_pitch, clamped)) {
    return;
  }
  m_orbit_pitch = clamped;
  emit orbit_pitch_changed();
  update();
}

void CampaignMapView::set_orbit_distance(float distance) {
  const float clamped = qBound(k_min_orbit_distance, distance, k_max_orbit_distance);
  if (qFuzzyCompare(m_orbit_distance, clamped)) {
    return;
  }
  m_orbit_distance = clamped;
  emit orbit_distance_changed();
  update();
}

void CampaignMapView::set_pan_u(float pan) {
  const float clamped = qBound(-0.5F, pan, 0.5F);
  if (qFuzzyCompare(m_pan_u, clamped)) {
    return;
  }
  m_pan_u = clamped;
  emit pan_u_changed();
  update();
}

void CampaignMapView::set_pan_v(float pan) {
  const float clamped = qBound(-0.5F, pan, 0.5F);
  if (qFuzzyCompare(m_pan_v, clamped)) {
    return;
  }
  m_pan_v = clamped;
  emit pan_v_changed();
  update();
}

void CampaignMapView::set_hover_province_id(const QString& province_id) {
  if (m_hover_province_id == province_id) {
    return;
  }
  m_hover_province_id = province_id;
  emit hover_province_id_changed();
  update();
}

void CampaignMapView::set_selected_province_id(const QString& province_id) {
  if (m_selected_province_id == province_id) {
    return;
  }
  m_selected_province_id = province_id;
  emit selected_province_id_changed();
  update();
}

void CampaignMapView::set_current_mission(int mission) {
  const int clamped = qBound(0, mission, 7);
  if (m_current_mission == clamped) {
    return;
  }
  m_current_mission = clamped;
  emit current_mission_changed();
  update();
}

void CampaignMapView::set_terrain_height_scale(float scale) {
  if (qFuzzyCompare(m_terrain_height_scale, scale)) {
    return;
  }
  m_terrain_height_scale = scale;
  emit terrain_height_scale_changed();
  update();
}

void CampaignMapView::set_show_province_fills(bool show) {
  if (m_show_province_fills == show) {
    return;
  }
  m_show_province_fills = show;
  emit show_province_fills_changed();
  update();
}

void CampaignMapView::set_film_state(const CampaignMapFilm::FrameState& state) {
  m_film_state = state;
  update();
}

void CampaignMapView::set_film_route(const std::vector<QVector2D>& raw_points) {
  m_film_route_raw = raw_points;
  ++m_film_route_version;
  update();
}

auto CampaignMapView::createRenderer() const -> Renderer* {
  QOpenGLContext* ctx = QOpenGLContext::currentContext();
  if ((ctx == nullptr) || !ctx->isValid()) {
    qCritical() << "CampaignMapView::createRenderer() - No valid OpenGL context";
    qCritical() << "Running in software rendering mode - map view not available";
    return nullptr;
  }

  return new CampaignMapRenderer();
}
