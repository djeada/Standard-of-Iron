#pragma once

#include <QVector2D>
#include <QVector3D>

#include <cstdint>
#include <memory>

namespace Render::GL {
class Mesh;
}

namespace Render::Humanoid {

inline constexpr float k_face_feature_uv = -3.0F;

enum class FaceFeatureTone : std::uint8_t {
  EyeWhite = 0,
  Iris,
  Pupil,
  Catchlight,
  Mouth,
  Lid,
};

// Where the baked face sits on the head, in the head bone's frame (metres).
// Anything drawn over the face afterwards - the talking mouth and the blinking
// lids of the commander portrait - places itself from this, so it lands on the
// features the mesh already has instead of beside them.
struct HumanoidFaceLayout {
  QVector2D eye_centre;
  QVector2D eye_extent;
  QVector2D mouth_centre;
  QVector2D mouth_extent;
  float feature_lift;
};

struct HumanoidFacePoint {
  QVector3D position;
  QVector3D normal;
};

enum class HumanoidHeadStyle : std::uint8_t {
  Man = 0,
  Woman,
};

[[nodiscard]] auto humanoid_face_layout(
    HumanoidHeadStyle style = HumanoidHeadStyle::Man) noexcept -> HumanoidFaceLayout;

// The same skin surface used by the face, portrait and facial hair.
[[nodiscard]] auto humanoid_face_point(
    QVector2D xy,
    HumanoidHeadStyle style = HumanoidHeadStyle::Man) noexcept -> HumanoidFacePoint;
[[nodiscard]] auto humanoid_head_point(
    float y,
    float azimuth,
    HumanoidHeadStyle style = HumanoidHeadStyle::Man) noexcept -> QVector3D;

// The two halves share a ring below the eyes. The distant head uses the
// same profile in a single mesh with fewer rings.
enum class HumanoidHeadShell : std::uint8_t {
  Cranium = 0,
  Jaw,
  Minimal,
};

[[nodiscard]] auto
build_humanoid_head_shell_mesh(HumanoidHeadShell shell,
                               HumanoidHeadStyle style = HumanoidHeadStyle::Man)
    -> std::unique_ptr<Render::GL::Mesh>;

// The normal of that one smooth head at a point on or near its skin.
[[nodiscard]] auto humanoid_head_normal(
    const QVector3D& position,
    HumanoidHeadStyle style = HumanoidHeadStyle::Man) noexcept -> QVector3D;

[[nodiscard]] auto
build_humanoid_face_mesh(HumanoidHeadStyle style = HumanoidHeadStyle::Man,
                         bool minimal = false) -> std::unique_ptr<Render::GL::Mesh>;

} // namespace Render::Humanoid
