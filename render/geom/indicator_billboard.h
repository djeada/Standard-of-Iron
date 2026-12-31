#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <cmath>

#include "render/geom/mode_indicator.h"

namespace Render::Geom {

struct BillboardBasis {
  QVector3D right{1.0F, 0.0F, 0.0F};
  QVector3D up{0.0F, 1.0F, 0.0F};
  QVector3D forward{0.0F, 0.0F, 1.0F};
};

[[nodiscard]] inline auto
indicator_billboard(const QMatrix4x4& view) -> BillboardBasis {
  BillboardBasis basis;
  basis.right = QVector3D(view(0, 0), view(0, 1), view(0, 2));
  QVector3D const view_up(view(1, 0), view(1, 1), view(1, 2));
  QVector3D const view_forward =
      QVector3D::crossProduct(basis.right, view_up).normalized();
  float const tilt_sin = std::sin(k_indicator_tilt_radians);
  float const tilt_cos = std::cos(k_indicator_tilt_radians);
  basis.up = (view_up * tilt_cos - view_forward * tilt_sin).normalized();
  basis.forward = QVector3D::crossProduct(basis.right, basis.up).normalized();
  return basis;
}

[[nodiscard]] inline auto indicator_model(const BillboardBasis& basis,
                                          const QVector3D& ground_position,
                                          float radius) -> QMatrix4x4 {
  float const scale = indicator_world_size();
  float const height = indicator_height_for_unit(radius, 1.0F);
  QVector3D const anchor(
      ground_position.x(), ground_position.y() + height, ground_position.z());
  QMatrix4x4 model;
  model.setColumn(0, QVector4D(basis.right * scale, 0.0F));
  model.setColumn(1, QVector4D(basis.up * scale, 0.0F));
  model.setColumn(2, QVector4D(basis.forward * scale, 0.0F));
  model.setColumn(3, QVector4D(anchor, 1.0F));
  return model;
}

} // namespace Render::Geom
