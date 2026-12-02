#include "render/geom/banner_cloth.h"

namespace Render::Geom {

auto BannerCloth::generate_banner_transform(const QVector3D& center,
                                            float half_width,
                                            float half_height,
                                            float depth) -> QMatrix4x4 {
  QMatrix4x4 transform;
  transform.translate(center);
  transform.scale(half_width, half_height, depth);
  return transform;
}

} // namespace Render::Geom
