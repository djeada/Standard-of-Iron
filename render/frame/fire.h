#pragma once

#include <QVector3D>

// The two fires of the world. Common fire is orange. The soul fire of Carthage and of
// the dead is blue: the same fire with its red and its blue exchanged. Every flame,
// spark and light is told which one it is by its color, here and in fire_surface.glsl.
namespace Render::Fire {

inline constexpr QVector3D k_light{1.00F, 0.58F, 0.26F};

[[nodiscard]] constexpr auto as_soul(const QVector3D& common) -> QVector3D {
  return {common.z(), common.y(), common.x()};
}

inline constexpr QVector3D k_soul_light = as_soul(k_light);

[[nodiscard]] constexpr auto light(bool soul) -> QVector3D {
  return soul ? k_soul_light : k_light;
}

// `common` as it looks in the same kind of fire as `other`.
[[nodiscard]] constexpr auto like(const QVector3D& other,
                                  const QVector3D& common) -> QVector3D {
  return other.z() > other.x() ? as_soul(common) : common;
}

} // namespace Render::Fire
