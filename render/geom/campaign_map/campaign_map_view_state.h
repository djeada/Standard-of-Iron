#pragma once

#include <QHash>
#include <QRectF>
#include <QString>
#include <QVector2D>
#include <QVector4D>

#include <vector>

#include "render/geom/campaign_map/campaign_route_path.h"

// What the campaign map renderer reads from the Qt Quick item that shows it.
// Plain values: the item fills one on the render thread and the GL renderer in
// render/backend/campaign_map copies it.
namespace Render::GL::CampaignMap {

// How the player has tinted a province (owner colour), keyed by province id.
struct ProvinceVisual {
  QString owner;
  QVector4D color;
  bool has_color = false;
};

// Everything the map reads from its Qt Quick item, copied on the render thread
// while the GUI thread is blocked. The pointers are only read during that copy.
struct CampaignMapViewState {
  float orbit_yaw = 185.0F;
  float orbit_pitch = 52.0F;
  float orbit_distance = 1.35F;
  float pan_u = 0.0F;
  float pan_v = 0.0F;
  QString hover_province_id;
  QString selected_province_id;
  int current_mission = 7;
  // How many missions are won: the land is painted that far.
  int reached_mission = 0;
  // Where names stand, as shares of the view: the ground is quiet under them.
  std::vector<QRectF> quiet_places;
  float terrain_height_scale = 0.15F;
  bool show_province_fills = true;
  CampaignMapFilm::FrameState film_state;
  int film_route_version = 0;
  const std::vector<QVector2D>* film_route_points = nullptr;
  int province_state_version = 0;
  const QHash<QString, ProvinceVisual>* province_overrides = nullptr;
};

} // namespace Render::GL::CampaignMap
