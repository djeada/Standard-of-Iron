#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <cmath>

namespace Render::GL::BackendPipelines {

inline constexpr float k_spark_along_stretch = 1.90F;
inline constexpr float k_spark_across_squash = 0.62F;
inline constexpr float k_min_spark_direction_length_squared = 1.0e-6F;

// Its own +X looks along `direction`, or stays as it is when there is none.
[[nodiscard]] inline auto facing_matrix(const QVector3D& position,
                                        const QVector3D& direction) -> QMatrix4x4 {
  QMatrix4x4 model;
  model.setToIdentity();
  model.translate(position);
  if (direction.lengthSquared() <= k_min_spark_direction_length_squared) {
    return model;
  }

  QVector3D const forward = direction.normalized();
  QVector3D reference(0.0F, 1.0F, 0.0F);
  if (std::abs(QVector3D::dotProduct(forward, reference)) > 0.95F) {
    reference = QVector3D(1.0F, 0.0F, 0.0F);
  }
  QVector3D const side = QVector3D::crossProduct(reference, forward).normalized();
  QVector3D const up = QVector3D::crossProduct(forward, side);

  model *= QMatrix4x4(forward.x(),
                      up.x(),
                      side.x(),
                      0.0F,
                      forward.y(),
                      up.y(),
                      side.y(),
                      0.0F,
                      forward.z(),
                      up.z(),
                      side.z(),
                      0.0F,
                      0.0F,
                      0.0F,
                      0.0F,
                      1.0F);
  return model;
}

[[nodiscard]] inline auto spark_model_matrix(const QVector3D& position,
                                             float radius,
                                             const QVector3D& direction) -> QMatrix4x4 {
  auto model = facing_matrix(position, direction);
  if (direction.lengthSquared() <= k_min_spark_direction_length_squared) {
    model.scale(radius);
    return model;
  }
  model.scale(radius * k_spark_along_stretch,
              radius * k_spark_across_squash,
              radius * k_spark_across_squash);
  return model;
}

// Stands the bolt's own +Y from the struck point up to where it came from.
[[nodiscard]] inline auto
lightning_model_matrix(const QVector3D& struck,
                       const QVector3D& to_source) -> QMatrix4x4 {
  float const length = to_source.length();
  QVector3D const along =
      length > 1.0e-4F ? to_source / length : QVector3D(0.0F, 1.0F, 0.0F);
  QVector3D const reference = std::abs(along.y()) > 0.95F ? QVector3D(1.0F, 0.0F, 0.0F)
                                                          : QVector3D(0.0F, 1.0F, 0.0F);
  QVector3D const side = QVector3D::crossProduct(along, reference).normalized();
  QVector3D const front = QVector3D::crossProduct(side, along);
  QMatrix4x4 model;
  model.setColumn(0, QVector4D(side * length, 0.0F));
  model.setColumn(1, QVector4D(along * length, 0.0F));
  model.setColumn(2, QVector4D(front * length, 0.0F));
  model.setColumn(3, QVector4D(struck, 1.0F));
  return model;
}

} // namespace Render::GL::BackendPipelines
