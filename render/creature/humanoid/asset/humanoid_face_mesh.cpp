#include "render/creature/humanoid/asset/humanoid_face_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "render/creature/humanoid/asset/humanoid_body_primitives.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/geom/mesh.h"

namespace Render::Humanoid {

namespace {

using Render::GL::Vertex;
namespace Parts = humanoid_spec_detail;

constexpr float k_two_pi = 2.0F * std::numbers::pi_v<float>;
constexpr std::uint8_t k_head_bone = static_cast<std::uint8_t>(HumanoidBone::Head);
constexpr std::uint8_t k_skin_role = Parts::Skin;
constexpr float k_eye_rim_lift = 0.0011F;
constexpr float eye_bulge(bool woman) {
  return woman ? 0.00195F : 0.0016F;
}
constexpr float k_catchlight_lift = 0.0008F;
constexpr float k_skin_shade_uv = -5.0F;

auto smooth(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

auto bump(float t) -> float {
  float const w = std::max(0.0F, 1.0F - t * t);
  return w * w;
}

struct HeadFrame {
  QVector3D centre;
  QVector3D radii;
};

constexpr auto frame_of(const Creature::PrimitiveInstance& p) -> HeadFrame {
  return {p.params.head_offset, 2.0F * p.params.half_extents};
}

struct HeadProfile {
  HeadFrame skull;
  HeadFrame jaw;

  constexpr auto top() const -> float { return skull.centre.y() + skull.radii.y(); }
  constexpr auto bottom() const -> float { return jaw.centre.y() - jaw.radii.y(); }
};

auto profile(HumanoidHeadStyle style) -> const HeadProfile& {
  static constexpr HeadProfile woman{frame_of(Parts::make_woman_cranium()),
                                     frame_of(Parts::make_woman_jaw())};
  static constexpr HeadProfile man{frame_of(Parts::make_full_cranium()),
                                   frame_of(Parts::make_full_jaw())};
  return style == HumanoidHeadStyle::Woman ? woman : man;
}

// A rounded forehead flows into the cheeks. Below the ears the back of the
// head recedes faster than the chin. Flatten the front across the eyes so
// the far eye stays visible in a three-quarter view.
struct HeadRing {
  float width;
  float depth;
  float centre_z;
  float flatness;

  auto depth_at(float nx) const -> float { return depth * (1.0F + flatness * nx * nx); }
};

auto head_ring(float y, HumanoidHeadStyle style) noexcept -> HeadRing {
  auto const& head = profile(style);
  float const t = std::clamp(
      2.0F * (head.top() - y) / (head.top() - head.bottom()) - 1.0F, -1.0F, 1.0F);
  float const lower = std::max(t, 0.0F);
  float const radius = std::sqrt(1.0F - t * t);
  float const taper = style == HumanoidHeadStyle::Woman ? 0.221F : 0.217F;
  // Curving into the chin earlier keeps the cheek round in profile.
  float const jaw = style == HumanoidHeadStyle::Woman
                        ? smooth((lower - 0.20F) / 0.64F)
                        : smooth((lower - 0.275F) / 0.52F);
  float const width = std::sqrt(1.0F - t * t + 0.67F * lower * lower * radius * radius);
  return {head.skull.radii.x() * width * (1.0F - taper * jaw),
          head.skull.radii.z() * 0.94F * radius,
          head.skull.centre.z() + 0.067F * lower * lower * lower,
          0.27F * radius};
}

// One continuous surface for the bridge, tip, eye sockets and cheekbones.
// Evaluate the same relief when fitting the features and the beard.
auto relief(float x, float y, HumanoidHeadStyle style) -> float {
  bool const woman = style == HumanoidHeadStyle::Woman;
  float const across = std::abs(x);
  auto oval = [](float u, float v) {
    return std::exp(-(u * u + v * v));
  };
  auto const layout = humanoid_face_layout(style);
  float const eye_y = layout.eye_centre.y();
  float const bridge = oval(x / 0.012F, (y - eye_y + 0.009F) / 0.034F);
  float const tip = oval(x / 0.0135F, (y - eye_y + 0.030F) / 0.0145F);
  float const wing = oval(x / 0.020F, (y - eye_y + 0.035F) / 0.0098F);
  float const eye = bump((across - 0.049F) / 0.046F);
  float const socket = eye * bump((y - eye_y) / 0.033F);
  float const ridge = eye * bump((y - eye_y - 0.036F) / 0.028F);
  float const cheek = oval((across - 0.061F) / 0.036F, (y - eye_y + 0.032F) / 0.022F);
  float const lips = oval(x / 0.049F, (y - layout.mouth_centre.y()) / 0.019F);
  return (woman ? 0.009F : 0.011F) * bridge + (woman ? 0.0105F : 0.0125F) * tip +
         0.0040F * wing - 0.0018F * socket + (woman ? 0.0025F : 0.0040F) * ridge +
         0.0048F * cheek + 0.0035F * lips;
}

auto skin_distance(const QVector3D& p, HumanoidHeadStyle style) -> float {
  auto const ring = head_ring(p.y(), style);
  if (ring.width < 1.e-5F) {
    return 0.0F;
  }
  float const nx = p.x() / ring.width;
  float z = p.z() - ring.centre_z;
  if (z > 0.0F) {
    z -= relief(p.x(), p.y(), style);
  }
  float const nz = z / ring.depth_at(nx);
  return nx * nx + nz * nz - 1.0F;
}

} // namespace

auto humanoid_face_layout(HumanoidHeadStyle style) noexcept -> HumanoidFaceLayout {
  bool const woman = style == HumanoidHeadStyle::Woman;
  return {
      .eye_centre = {woman ? 0.0495F : 0.048F, woman ? -0.016F : -0.027F},
      .eye_extent = woman ? QVector2D{0.0335F, 0.0197F} : QVector2D{0.0315F, 0.0169F},
      .mouth_centre = {0.0F, woman ? -0.088F : -0.103F},
      .mouth_extent = woman ? QVector2D{0.0305F, 0.0059F} : QVector2D{0.030F, 0.0046F},
      .feature_lift = k_eye_rim_lift + eye_bulge(woman) + k_catchlight_lift};
}

auto humanoid_head_normal(const QVector3D& position,
                          HumanoidHeadStyle style) noexcept -> QVector3D {
  constexpr float k_step = 2.0e-4F;
  auto const& head = profile(style);
  if (position.y() >= head.top() - k_step || position.y() <= head.bottom() + k_step) {
    return {0, std::copysign(1.0F, position.y()), 0};
  }
  auto slope = [&](QVector3D delta) {
    return skin_distance(position + delta, style) -
           skin_distance(position - delta, style);
  };
  return QVector3D(slope({k_step, 0, 0}), slope({0, k_step, 0}), slope({0, 0, k_step}))
      .normalized();
}

auto humanoid_head_point(float y,
                         float azimuth,
                         HumanoidHeadStyle style) noexcept -> QVector3D {
  auto const ring = head_ring(y, style);
  float const nx = std::sin(azimuth);
  float const x = nx * ring.width;
  float const nz = std::cos(azimuth);
  float const z = ring.centre_z + ring.depth_at(nx) * nz;
  return {x, y, z + (nz > 0.0F ? relief(x, y, style) : 0.0F)};
}

auto humanoid_face_point(QVector2D xy,
                         HumanoidHeadStyle style) noexcept -> HumanoidFacePoint {
  auto const ring = head_ring(xy.y(), style);
  float const nx = xy.x() / std::max(ring.width, 1.0e-6F);
  float const z =
      ring.centre_z + ring.depth_at(nx) * std::sqrt(std::max(0.0F, 1.0F - nx * nx));
  QVector3D const p(xy.x(), xy.y(), z + relief(xy.x(), xy.y(), style));
  return {p, humanoid_head_normal(p, style)};
}

auto build_humanoid_head_shell_mesh(HumanoidHeadShell shell, HumanoidHeadStyle style)
    -> std::unique_ptr<Render::GL::Mesh> {
  bool const minimal = shell == HumanoidHeadShell::Minimal;
  bool const jaw = shell == HumanoidHeadShell::Jaw;
  auto const& head = profile(style);
  auto const& frame = jaw ? head.jaw : head.skull;
  // Concentrate the rings between the brows and chin and the meridians at
  // the nose. Both pieces share the exact same row at the jaw seam.
  constexpr std::array heights{
      1.0F,    0.978F,  0.920F,  0.815F,  0.68F,   0.52F,   0.37F,   0.23F,
      0.115F,  0.04F,   -0.02F,  -0.08F,  -0.14F,  -0.20F,  -0.26F,  -0.32F,
      -0.365F, -0.392F, -0.416F, -0.442F, -0.468F, -0.495F, -0.535F, -0.58F,
      -0.64F,  -0.70F,  -0.76F,  -0.82F,  -0.88F,  -0.94F,  -0.982F, -1.0F};
  constexpr unsigned seam = 23;
  unsigned const sides = minimal ? 16 : 52;
  unsigned const rows = minimal ? 10 : heights.size() - 1;
  unsigned const first = jaw ? seam : 0;
  unsigned const last = shell == HumanoidHeadShell::Cranium ? seam : rows;
  auto const layout = humanoid_face_layout(style);
  std::vector<Vertex> vertices;
  std::vector<unsigned> indices;
  vertices.reserve((last - first + 1U) * sides);
  indices.reserve((last - first) * sides * 6U);
  for (unsigned row = first; row <= last; ++row) {
    float const t = minimal ? std::cos(row * k_two_pi * 0.5F / rows) : heights[row];
    float const y = std::lerp(head.bottom(), head.top(), 0.5F + 0.5F * t);
    for (unsigned i = 0; i < sides; ++i) {
      float const u = -k_two_pi * static_cast<float>(i) / sides;
      auto const p =
          humanoid_head_point(y, u - (minimal ? 0.32F : 0.69F) * std::sin(u), style);
      // Undo the baker's ellipsoid transform, including inverse normal scale.
      auto const local = (p - frame.centre) / frame.radii;
      auto const n = (humanoid_head_normal(p, style) * frame.radii).normalized();
      float const eye_y = y - layout.eye_centre.y();
      float const blush =
          bump((std::abs(p.x()) - 0.071F) / 0.055F) * bump((eye_y + 0.034F) / 0.032F);
      float const nose = bump(p.x() / 0.021F) * bump((eye_y + 0.035F) / 0.016F);
      float const shadow = bump((std::abs(p.x()) - layout.eye_centre.x()) / 0.052F) *
                           bump((eye_y - 0.010F) / 0.032F);
      float const brow =
          bump((std::abs(p.x()) - 0.049F) / 0.043F) * bump((eye_y - 0.028F) / 0.016F);
      // The planes below the cheekbones turn away from the sky.
      float const hollow =
          bump((std::abs(p.x()) - 0.079F) / 0.041F) * bump((eye_y + 0.066F) / 0.025F);
      float const shade = 0.19F * smooth((y - 0.028F) / 0.040F) + 0.29F * hollow;
      float const warmth = p.z() > 0.05F ? std::max(blush * 0.79F, nose * 0.51F) -
                                               shadow * 0.54F - brow * 0.43F - shade
                                         : 0.0F;
      vertices.push_back(
          {{local.x(), local.y(), local.z()}, {n.x(), n.y(), n.z()}, {-4.0F, warmth}});
      if (row == last) {
        continue;
      }
      unsigned const a = (row - first) * sides + i;
      unsigned const b = (row - first) * sides + (i + 1U) % sides;
      if (row != 0) {
        indices.insert(indices.end(), {a, b, b + sides});
      }
      if (row + 1U != rows) {
        indices.insert(indices.end(), {b + sides, a + sides, a});
      }
    }
  }
  return std::make_unique<GL::Mesh>(vertices, indices);
}

namespace {

class FaceBuilder {
public:
  FaceBuilder(HumanoidHeadStyle style, bool minimal)
      : m_style(style)
      , m_layout(humanoid_face_layout(style))
      , m_minimal(minimal) {}

  void eye(float side) {
    bool const woman = m_style == HumanoidHeadStyle::Woman;
    QVector2D const centre(side * m_layout.eye_centre.x(), m_layout.eye_centre.y());
    QVector2D const extent = m_layout.eye_extent;
    QVector2D const iris =
        woman ? QVector2D{0.0198F, 0.0176F} : QVector2D{0.0177F, 0.0152F};
    QVector2D const pupil = iris * (woman ? 0.64F : 0.68F);
    QVector2D const gaze(0.0F, woman ? 0.0014F : 0.0011F);
    auto point = [&](QVector2D local, FaceFeatureTone tone, float lift = 0.0F) {
      auto unit = local / extent;
      float const bulge =
          eye_bulge(woman) * std::max(0.0F, 1.0F - unit.lengthSquared());
      auto const slope = 2.0F * eye_bulge(woman) * unit / extent;
      // All layers use the same local coordinates. The shader moves the
      // catchlight with the pupil and closes a single lid over the whole eye.
      unit.setY(unit.y() - 0.16F * unit.x() * unit.x());
      // Raise the outside corner, keeping the eyelid and glint on the
      // same surface. Use the unskewed coordinates to drive a full blink.
      float const tilt = side * unit.x() * 0.0028F;
      float const arch = 0.00125F * std::max(0.0F, 1.0F - unit.x() * unit.x());
      float const aperture = 1.0F - 0.34F * unit.x() * unit.x();
      add(centre + QVector2D(local.x(), local.y() * aperture + tilt + arch),
          k_eye_rim_lift + bulge + lift,
          feature_uv(tone, unit),
          k_skin_role,
          slope);
    };
    unsigned const segments = m_minimal ? 8 : 24;
    auto band = [&](QVector2D inner, QVector2D outer, FaceFeatureTone tone) {
      auto const first = size();
      auto const rim = tone == FaceFeatureTone::EyeWhite ? QVector2D{} : gaze;
      for (unsigned i = 0; i < segments; ++i) {
        auto const axis = direction(i, segments);
        point(gaze + inner * axis, tone);
        point(rim + outer * axis, tone);
        quad(first + 2 * i, first + 2 * ((i + 1) % segments));
      }
    };
    // At long range the iris and pupil cover a single pixel together.
    disc(segments, [&](QVector2D d) {
      point(gaze + (m_minimal ? iris : pupil) * d, FaceFeatureTone::Pupil);
    });
    if (!m_minimal) {
      band(pupil, iris, FaceFeatureTone::Iris);
    }
    band(iris, extent, FaceFeatureTone::EyeWhite);
    disc(m_minimal ? 4 : 12, [&](QVector2D d) {
      point(gaze + iris * QVector2D(-0.29F, 0.42F) + (woman ? 0.0038F : 0.0034F) * d,
            FaceFeatureTone::Catchlight,
            k_catchlight_lift);
    });

    if (m_minimal) {
      return;
    }

    // Follow the upper edge of the white, flaring gently at the temple.
    auto const first = size();
    for (unsigned i = 0; i <= 12; ++i) {
      auto const axis = direction(12 - i, segments);
      auto const p = extent * axis;
      float const thickness =
          (woman ? 0.0050F : 0.0031F) *
          (0.95F - 0.40F * axis.x() * axis.x() + 0.25F * side * axis.x());
      point(p + thickness * axis * 0.68F, FaceFeatureTone::Lid, 0.00055F);
      point(p - thickness * axis * 0.32F, FaceFeatureTone::Lid, 0.00055F);
      if (i > 0) {
        quad(first + 2 * i - 2, first + 2 * i);
      }
    }
    if (woman) {
      auto const wing = size();
      point({side * extent.x() * 0.70F, 0.0165F}, FaceFeatureTone::Lid, 0.00086F);
      point({side * extent.x() * 0.86F, 0.0092F}, FaceFeatureTone::Lid, 0.00086F);
      point({side * extent.x() * 1.15F, 0.0085F}, FaceFeatureTone::Lid, 0.00086F);
      if (side > 0) {
        triangle(wing, wing + 1, wing + 2);
      } else {
        triangle(wing, wing + 2, wing + 1);
      }
    }
  }

  void brow(float side) {
    bool const woman = m_style == HumanoidHeadStyle::Woman;
    auto const first = size();
    unsigned const steps = m_minimal ? 4 : 14;
    for (unsigned i = 0; i <= steps; ++i) {
      float const x = 2.0F * static_cast<float>(i) / steps - 1.0F;
      float const outward = side * x;
      float const arch = (woman ? 0.0090F : 0.0083F) * (1.0F - x * x);
      float const rise = woman ? 0.039F - 0.0015F * outward : 0.035F + 0.002F * outward;
      float const taper = std::sqrt(std::clamp(2.1F * (1.0F - x * x), 0.018F, 1.0F));
      float const thickness = (woman ? 0.00375F : 0.00525F) * taper *
                              std::min(1.0F, 1.03F - 0.32F * outward);
      for (float edge : {1.0F, -1.0F}) {
        add({side * m_layout.eye_centre.x() + 0.0355F * x,
             m_layout.eye_centre.y() + rise + arch + edge * thickness},
            0.0018F,
            {-6.0F + 0.25F * x, edge},
            Parts::Hair);
      }
      if (i > 0) {
        quad(first + 2 * i - 2, first + 2 * i);
      }
    }
  }

  void lips() {
    bool const woman = m_style == HumanoidHeadStyle::Woman;
    auto const first = size();
    unsigned const steps = m_minimal ? 4 : 16;
    for (unsigned i = 0; i <= steps; ++i) {
      float const x = 2.0F * static_cast<float>(i) / steps - 1.0F;
      float const width = std::sqrt(1.0F - 0.992F * x * x);
      float const bow =
          woman ? (0.94F + 0.24F * bump((std::abs(x) - 0.27F) / 0.30F)) : 1.0F;
      for (float edge : {bow, 0.0F, -1.0F}) {
        QVector2D const unit(x, edge * width);
        auto const p = m_layout.mouth_centre + m_layout.mouth_extent * unit;
        float const curve = (woman ? 0.00225F : 0.00135F) * x * x;
        add(p + QVector2D(0.0F, curve),
            0.0014F + 0.00125F * (1.0F - std::abs(edge)) * width,
            feature_uv(FaceFeatureTone::Mouth, unit));
      }
      if (i > 0) {
        auto const a = first + (i - 1) * 3;
        quad(a, a + 3);
        quad(a + 1, a + 4);
      }
    }
  }

  void nostril(float side) {
    auto const y = m_layout.eye_centre.y() - 0.037F;
    disc(10, [&](QVector2D d) {
      float const dx = 0.0038F * d.x();
      float const dy = 0.0015F * d.y() + side * 0.14F * dx;
      add({side * 0.010F + dx, y + dy},
          0.0011F,
          {k_skin_shade_uv, 0.29F + 0.25F * d.lengthSquared()});
    });
  }

  void freckles(float side) {
    auto spot = [&](float x, float y, float radius) {
      disc(7, [&](QVector2D d) {
        add({side * x + radius * d.x(), y + radius * d.y()},
            0.0011F,
            {k_skin_shade_uv, 0.48F + 0.22F * d.lengthSquared()});
      });
    };
    spot(0.033F, -0.047F + side * 0.002F, 0.0011F);
    spot(0.050F, -0.044F - side * 0.0008F, 0.00155F);
    spot(0.057F, -0.052F + side * 0.0008F, 0.00125F);
    spot(0.068F, -0.042F - side * 0.0015F, 0.0012F);
    spot(0.078F, -0.048F + side * 0.002F, 0.0010F);
  }

  auto take() -> std::unique_ptr<Render::GL::Mesh> {
    return std::make_unique<GL::Mesh>(m_vertices, m_indices);
  }

private:
  auto size() const -> unsigned { return static_cast<unsigned>(m_vertices.size()); }
  static auto direction(unsigned index, unsigned count) -> QVector2D {
    float const angle = k_two_pi * index / count;
    return {std::cos(angle), std::sin(angle)};
  }
  static auto feature_uv(FaceFeatureTone tone, QVector2D unit) -> QVector2D {
    return {k_face_feature_uv + 0.25F * unit.y(),
            static_cast<float>(tone) + 0.25F * unit.x()};
  }
  void add(QVector2D xy,
           float lift,
           QVector2D uv,
           std::uint8_t role = k_skin_role,
           QVector2D slope = {}) {
    auto const [skin, normal] = humanoid_face_point(xy, m_style);
    auto const p = skin + (lift + (m_minimal ? 0.0014F : 0.0F)) * normal;
    auto const n = (normal + QVector3D(slope, 0.0F)).normalized();
    Vertex v{{p.x(), p.y(), p.z()}, {n.x(), n.y(), n.z()}, {uv.x(), uv.y()}};
    v.color_role = role;
    v.bone_indices = {k_head_bone, 0, 0, 0};
    v.bone_weights = {1.0F, 0, 0, 0};
    m_vertices.push_back(v);
  }
  void triangle(unsigned a, unsigned b, unsigned c) {
    m_indices.insert(m_indices.end(), {a, b, c});
  }
  void quad(unsigned a, unsigned b) {
    triangle(a, a + 1, b + 1);
    triangle(a, b + 1, b);
  }
  template <class Add>
  void disc(unsigned segments, Add sample) {
    auto const centre = size();
    sample(QVector2D{});
    for (unsigned i = 0; i < segments; ++i) {
      sample(direction(i, segments));
      triangle(centre, centre + i + 1, centre + (i + 1) % segments + 1);
    }
  }

  HumanoidHeadStyle m_style;
  HumanoidFaceLayout m_layout;
  bool m_minimal;
  std::vector<Vertex> m_vertices;
  std::vector<unsigned> m_indices;
};
} // namespace

auto build_humanoid_face_mesh(HumanoidHeadStyle style,
                              bool minimal) -> std::unique_ptr<GL::Mesh> {
  FaceBuilder face(style, minimal);
  for (float side : {-1.0F, 1.0F}) {
    face.eye(side);
    face.brow(side);
    if (!minimal) {
      face.nostril(side);
      if (style == HumanoidHeadStyle::Woman) {
        face.freckles(side);
      }
    }
  }
  face.lips();
  return face.take();
}

} // namespace Render::Humanoid
