#pragma once

#include <QHash>
#include <QPointF>
#include <QQmlEngine>
#include <QQuickFramebufferObject>
#include <QRectF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector2D>
#include <QVector4D>

#include <vector>

#include "render/geom/campaign_map/campaign_map_camera.h"
#include "render/geom/campaign_map/campaign_map_film.h"
#include "render/geom/campaign_map/campaign_map_view_state.h"
#include "render/geom/campaign_map/campaign_route_path.h"

class CampaignMapView : public QQuickFramebufferObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(
      float orbit_yaw READ orbit_yaw WRITE set_orbit_yaw NOTIFY orbit_yaw_changed)
  Q_PROPERTY(float orbit_pitch READ orbit_pitch WRITE set_orbit_pitch NOTIFY
                 orbit_pitch_changed)
  Q_PROPERTY(float orbit_distance READ orbit_distance WRITE set_orbit_distance NOTIFY
                 orbit_distance_changed)
  Q_PROPERTY(float pan_u READ pan_u WRITE set_pan_u NOTIFY pan_u_changed)
  Q_PROPERTY(float pan_v READ pan_v WRITE set_pan_v NOTIFY pan_v_changed)
  Q_PROPERTY(QString hover_province_id READ hover_province_id WRITE
                 set_hover_province_id NOTIFY hover_province_id_changed)

  Q_PROPERTY(QString selected_province_id READ selected_province_id WRITE
                 set_selected_province_id NOTIFY selected_province_id_changed)
  Q_PROPERTY(
      QVariantList province_labels READ province_labels NOTIFY province_labels_changed)
  Q_PROPERTY(int current_mission READ current_mission WRITE set_current_mission NOTIFY
                 current_mission_changed)
  Q_PROPERTY(QVariantList quiet_places READ quiet_places WRITE set_quiet_places NOTIFY
                 quiet_places_changed)
  Q_PROPERTY(int reached_mission READ reached_mission WRITE set_reached_mission NOTIFY
                 reached_mission_changed)
  Q_PROPERTY(float terrain_height_scale READ terrain_height_scale WRITE
                 set_terrain_height_scale NOTIFY terrain_height_scale_changed)
  Q_PROPERTY(bool show_province_fills READ show_province_fills WRITE
                 set_show_province_fills NOTIFY show_province_fills_changed)
  Q_PROPERTY(float min_orbit_distance READ min_orbit_distance CONSTANT)
  Q_PROPERTY(float max_orbit_distance READ max_orbit_distance CONSTANT)
public:
  static constexpr float k_min_orbit_distance = CampaignMapRender::k_min_orbit_distance;
  static constexpr float k_max_orbit_distance = CampaignMapRender::k_max_orbit_distance;

  using ProvinceVisual = Render::GL::CampaignMap::ProvinceVisual;

  CampaignMapView();

  [[nodiscard]] auto createRenderer() const -> Renderer* override;

  Q_INVOKABLE QString province_at_screen(float x, float y);
  Q_INVOKABLE QVariantMap province_info_at_screen(float x, float y);
  Q_INVOKABLE QPointF screen_pos_for_uv(float u, float v);
  Q_INVOKABLE QVariantList province_labels();
  Q_INVOKABLE void apply_province_state(const QVariantList& states);
  Q_INVOKABLE QPointF hannibal_icon_position();
  // The battles on Hannibal's road: mission, name, date, uv.
  Q_INVOKABLE QVariantList march_battles();
  // Points along the whole road in item coordinates, for names that avoid it.
  Q_INVOKABLE QVariantList road_on_screen();

  [[nodiscard]] auto province_state_version() const -> int {
    return m_province_state_version;
  }
  [[nodiscard]] auto
  province_overrides() const -> const QHash<QString, ProvinceVisual>& {
    return m_province_overrides;
  }

  [[nodiscard]] auto orbit_yaw() const -> float { return m_orbit_yaw; }
  void set_orbit_yaw(float yaw);

  [[nodiscard]] auto orbit_pitch() const -> float { return m_orbit_pitch; }
  void set_orbit_pitch(float pitch);

  [[nodiscard]] auto orbit_distance() const -> float { return m_orbit_distance; }
  void set_orbit_distance(float distance);

  [[nodiscard]] auto min_orbit_distance() const -> float {
    return k_min_orbit_distance;
  }
  [[nodiscard]] auto max_orbit_distance() const -> float {
    return k_max_orbit_distance;
  }

  [[nodiscard]] auto pan_u() const -> float { return m_pan_u; }
  void set_pan_u(float pan);

  [[nodiscard]] auto pan_v() const -> float { return m_pan_v; }
  void set_pan_v(float pan);

  [[nodiscard]] auto hover_province_id() const -> QString {
    return m_hover_province_id;
  }
  void set_hover_province_id(const QString& province_id);
  [[nodiscard]] auto selected_province_id() const -> QString {
    return m_selected_province_id;
  }
  void set_selected_province_id(const QString& province_id);

  [[nodiscard]] auto current_mission() const -> int { return m_current_mission; }
  void set_current_mission(int mission);

  // Rectangles of the item under which the ground is drawn without detail.
  [[nodiscard]] auto quiet_places() const -> QVariantList { return m_quiet_places; }
  void set_quiet_places(const QVariantList& places);

  [[nodiscard]] auto reached_mission() const -> int { return m_reached_mission; }
  void set_reached_mission(int mission);

  [[nodiscard]] auto terrain_height_scale() const -> float {
    return m_terrain_height_scale;
  }
  void set_terrain_height_scale(float scale);

  [[nodiscard]] auto show_province_fills() const -> bool {
    return m_show_province_fills;
  }
  void set_show_province_fills(bool show);

  void set_film_state(const CampaignMapFilm::FrameState& state);
  void set_film_route(const std::vector<QVector2D>& raw_points);
  [[nodiscard]] auto film_state() const -> const CampaignMapFilm::FrameState& {
    return m_film_state;
  }
  [[nodiscard]] auto film_route_points() const -> const std::vector<QVector2D>& {
    return m_film_route_raw;
  }
  [[nodiscard]] auto film_route_version() const -> int { return m_film_route_version; }

signals:
  void orbit_yaw_changed();
  void orbit_pitch_changed();
  void orbit_distance_changed();
  void pan_u_changed();
  void pan_v_changed();
  void hover_province_id_changed();
  void selected_province_id_changed();
  void province_labels_changed();
  void current_mission_changed();
  void reached_mission_changed();
  void quiet_places_changed();
  void terrain_height_scale_changed();
  void show_province_fills_changed();

private:
  float m_orbit_yaw = 185.0F;
  float m_orbit_pitch = 52.0F;
  float m_orbit_distance = 1.35F;
  float m_pan_u = 0.0F;
  float m_pan_v = 0.0F;
  QString m_hover_province_id;
  QString m_selected_province_id;
  int m_current_mission = 7;
  int m_reached_mission = 0;
  QVariantList m_quiet_places;
  std::vector<QVector2D> m_road;
  CampaignMapFilm::TerrainHeightField m_heights;
  bool m_heights_tried = false;
  float m_terrain_height_scale = 0.15F;
  bool m_show_province_fills = true;

  struct ProvinceHit {
    QString id;
    QString name;
    QString owner;
    std::vector<QVector2D> triangles;
    QVector2D bounds_min;
    QVector2D bounds_max;
    float area = 0.0F;
  };

  bool m_provinces_loaded = false;
  std::vector<ProvinceHit> m_provinces;

  void load_provinces_for_hit_test();

  [[nodiscard]] auto uv_at_screen(float x, float y, QVector2D* out_uv) const -> bool;
  auto pick_province(float x, float y) -> const ProvinceHit*;

  bool m_province_labels_loaded = false;
  QVariantList m_province_labels;
  void load_province_labels();

  bool m_hannibal_paths_loaded = false;
  std::vector<std::vector<QVector2D>> m_hannibal_paths;
  void load_hannibal_paths();

  QHash<QString, ProvinceVisual> m_province_overrides;
  int m_province_state_version = 0;

  CampaignMapFilm::FrameState m_film_state;
  std::vector<QVector2D> m_film_route_raw;
  int m_film_route_version = 0;
};
