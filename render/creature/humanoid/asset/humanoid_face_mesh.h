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

[[nodiscard]] auto humanoid_face_layout() noexcept -> HumanoidFaceLayout;

// The skin of the full-detail head under (x, y): the outermost of the cranium
// and the jaw, exactly the surface the baked face features are laid on.
[[nodiscard]] auto humanoid_face_point(QVector2D xy) noexcept -> HumanoidFacePoint;

// The full-detail head is four ellipsoids pushed into one another: cranium,
// jaw, brow ridge and nose. Each lit by its own normals, they read as four
// separate lumps, and the jaw as a pale muzzle with a ragged edge where it
// breaks through the skull. These are the same four shells with the normals of
// one head: across every join the shading follows a single smooth surface, so
// the seams disappear and the face is one form. Positions are untouched.
enum class HumanoidHeadShell : std::uint8_t {
  Cranium = 0,
  Jaw,
  Brow,
  Nose,
};

[[nodiscard]] auto build_humanoid_head_shell_mesh(HumanoidHeadShell shell)
    -> std::unique_ptr<Render::GL::Mesh>;

// The normal of that one smooth head at a point on or near its skin.
[[nodiscard]] auto
humanoid_head_normal(const QVector3D& position) noexcept -> QVector3D;

[[nodiscard]] auto build_humanoid_face_mesh(const QVector3D& cranium_centre,
                                            const QVector3D& cranium_radii,
                                            const QVector3D& jaw_centre,
                                            const QVector3D& jaw_radii)
    -> std::unique_ptr<Render::GL::Mesh>;

} // namespace Render::Humanoid
