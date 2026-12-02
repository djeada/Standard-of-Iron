#pragma once

#include <QMatrix4x4>
#include <QVector3D>

namespace Render::Geom {

class BannerCloth {
public:
  static auto generate_banner_transform(const QVector3D& center,
                                        float half_width,
                                        float half_height,
                                        float depth) -> QMatrix4x4;
};

} // namespace Render::Geom
