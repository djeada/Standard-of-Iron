#pragma once

#include <QVector3D>

#include <algorithm>

namespace Render::GL {

// How far off its finest version a model may be drawn without anybody being able to
// tell. In the picture that is a share of a pixel, which is more metres the further
// away the model stands. In a shadow map it is a share of a texel, the same all over.
class DetailView {
public:
  // Everything in its finest version.
  DetailView() = default;

  [[nodiscard]] static auto from_eye(const QVector3D& eye,
                                     float focal_length_px,
                                     float allowed_px) noexcept -> DetailView {
    DetailView view;
    view.m_eye = eye;
    view.m_per_metre = focal_length_px > 0.0F ? allowed_px / focal_length_px : 0.0F;
    return view;
  }

  [[nodiscard]] static auto everywhere(float allowed_metres) noexcept -> DetailView {
    DetailView view;
    view.m_everywhere = allowed_metres;
    return view;
  }

  // Land nobody has scouted lies there in greys, only to make plans on. What stands on
  // it may be a little further off, and what throws a shadow on it much further.
  [[nodiscard]] auto in_unscouted_land() const noexcept -> DetailView {
    DetailView view = *this;
    view.m_per_metre *= 2.0F;
    view.m_everywhere *= 8.0F;
    return view;
  }

  // For something within `radius` of `center`, drawn `scale` times the size it is
  // made in: the error allowed in the units it is made in.
  [[nodiscard]] auto allowed_error(const QVector3D& center,
                                   float radius,
                                   float scale) const noexcept -> float {
    if (!(scale > 0.0F)) {
      return 0.0F;
    }
    float allowed = m_everywhere;
    if (m_per_metre > 0.0F) {
      allowed += m_per_metre * std::max((center - m_eye).length() - radius, 0.0F);
    }
    return allowed / scale;
  }
  // The error allowed for it wherever it stands, even right in front of the eye.
  [[nodiscard]] auto allowed_error(float scale) const noexcept -> float {
    return scale > 0.0F ? m_everywhere / scale : 0.0F;
  }

private:
  QVector3D m_eye;
  float m_per_metre{0.0F};
  float m_everywhere{0.0F};
};

} // namespace Render::GL
