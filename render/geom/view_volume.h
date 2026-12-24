#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <array>
#include <cstddef>

namespace Render::GL {

// What can be seen from one place, as the six planes around it.
class ViewVolume {
public:
  // Everything can be seen.
  ViewVolume() = default;

  ViewVolume(const QMatrix4x4& view_projection, const QVector3D& eye)
      : m_eye(eye)
      , m_limited(true) {
    const QVector4D depth = view_projection.row(3);
    for (int axis = 0; axis < 3; ++axis) {
      const QVector4D across = view_projection.row(axis);
      m_planes[static_cast<std::size_t>(axis) * 2U] = depth + across;
      m_planes[static_cast<std::size_t>(axis) * 2U + 1U] = depth - across;
    }
  }

  // The same view, of something that is drawn with `model`, in its own space.
  [[nodiscard]] static auto of(const QMatrix4x4& view_projection,
                               const QVector3D& eye,
                               const QMatrix4x4& model) -> ViewVolume {
    return model.isIdentity()
               ? ViewVolume(view_projection, eye)
               : ViewVolume(view_projection * model, model.inverted().map(eye));
  }

  [[nodiscard]] auto eye() const noexcept -> const QVector3D& { return m_eye; }

  // Whether any of the box from `low` to `high` may be in view.
  [[nodiscard]] auto shows(const QVector3D& low,
                           const QVector3D& high) const noexcept -> bool {
    if (!m_limited) {
      return true;
    }
    for (const QVector4D& plane : m_planes) {
      const float furthest_in = plane.x() * (plane.x() > 0.0F ? high.x() : low.x()) +
                                plane.y() * (plane.y() > 0.0F ? high.y() : low.y()) +
                                plane.z() * (plane.z() > 0.0F ? high.z() : low.z()) +
                                plane.w();
      if (furthest_in < 0.0F) {
        return false;
      }
    }
    return true;
  }

private:
  std::array<QVector4D, 6> m_planes{};
  QVector3D m_eye;
  bool m_limited{false};
};

} // namespace Render::GL
