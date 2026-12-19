#pragma once

#include <QMatrix4x4>
#include <QPointF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>

#include <array>
#include <cstdint>

#include "app/core/published.h"

namespace App::Core {

struct CameraProjection {
  QMatrix4x4 view_projection;
  int viewport_width = 0;
  int viewport_height = 0;
  float distance = 0.0F;

  [[nodiscard]] auto project(const QVector3D& world, QPointF& out_screen) const -> bool;
};

struct SelectionReadout {
  QSet<QString> selected_types;
  std::uint64_t selected_building_id = 0;
  QVariantMap barracks;
  QVariantMap home;
  QVariantMap temple;
  QVariantMap research;
  QVariantMap builder;
  QVariantMap marketplace;
  QVariantMap farm;
  QVariantMap structure;
  QVariantMap hiring;
};

struct PlacementReadout {
  bool placing_formation = false;
  bool dragging_formation = false;
  bool any_selected_in_formation_mode = false;
  QString formation_intent;
  QStringList formation_intents;
  QVariantList formation_doctrine_options;
  QVariantMap formation_options;
  QVariantMap selected_formation_status;

  bool placing_construction = false;
  bool construction_preview_active = false;
  bool construction_preview_valid = false;
  QString construction_preview_reason;
  bool construction_preview_rotatable = false;
  int construction_preview_segment_count = 0;
  int construction_preview_valid_segment_count = 0;
  QString construction_preview_replacement;
  int construction_preview_total_cost = 0;
  QString pending_builder_construction_type;
  QString pending_building_type;
};

struct OrdersReadout {
  QString command_mode = QStringLiteral("normal");
  bool has_commandable_selection = false;
  std::array<int, 10> control_group_sizes{};
};

} // namespace App::Core
