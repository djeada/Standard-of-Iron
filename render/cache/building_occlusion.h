#pragma once

#include <QVector3D>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "render/frame/render_archetype.h"

namespace Render::GL {

// Authored boxes shrink by this much on every side before they count as solid:
// stone and timber boxes are baked with their edges cut back.
inline constexpr float k_solid_box_inset = 0.02F;
inline constexpr std::size_t k_solids_per_archetype = 3;

// The largest boxes that a set of touching, axis-aligned boxes fills completely.
[[nodiscard]] auto
solids_within(std::span<const BoundingBox> boxes) -> std::vector<RenderArchetypeSolid>;

using BoxCorners = std::array<QVector3D, 8>;

struct OcclusionEye {
  QVector3D position;
  QVector3D forward;
  float near_plane{0.0F};
};

// Decides which buildings cannot be seen because a nearer building's solid
// walls stand in the way. It answers only "certainly hidden": every corner of
// the hidden box has to lie behind one upright rectangle that is inside a
// single solid and wholly in front of the camera's near plane.
class BuildingOcclusion {
public:
  inline constexpr static int k_none = -1;
  inline constexpr static std::size_t k_blocker_budget = 96;
  // Blockers are filed by the compass sectors they span, so a box is tried
  // only against the few that stand in its direction.
  inline constexpr static std::size_t k_sectors = 96;

  void begin(const OcclusionEye& eye);
  // `filled` and `shell` are the eight world-space corners of a solid, ordered
  // as box_corners() orders them.
  void
  add_solid(const BoxCorners& filled, const BoxCorners& shell, std::uint32_t owner);
  void seal();

  [[nodiscard]] auto empty() const noexcept -> bool { return m_blockers.empty(); }
  // The blocker every point lies behind, or k_none.
  [[nodiscard]] auto hidden_by(std::span<const QVector3D> points,
                               std::uint32_t owner) const -> int;
  [[nodiscard]] auto blocker_hides(int blocker,
                                   std::span<const QVector3D> points) const -> bool;

private:
  struct Blocker {
    float ax{0.0F};
    float az{0.0F};
    float span_x{0.0F};
    float span_z{0.0F};
    float inverse_span_sq{0.0F};
    float normal_x{0.0F};
    float normal_z{0.0F};
    float plane{0.0F};
    float bottom{0.0F};
    float top{0.0F};
    float weight{0.0F};
    float bearing_from{0.0F};
    float bearing_to{0.0F};
    std::uint32_t owner{0};
  };

  [[nodiscard]] auto sector_of(float bearing) const -> std::size_t;

  [[nodiscard]] auto hides(const Blocker& blocker,
                           std::span<const QVector3D> points) const -> bool;

  OcclusionEye m_eye;
  std::vector<Blocker> m_blockers;
  std::array<std::vector<std::uint16_t>, k_sectors> m_sectors;
};

[[nodiscard]] auto box_corners(const BoundingBox& box) -> BoxCorners;

// The box and its projection down to at least the lowest receiver in the
// cascade. Whatever hides all sixteen corners hides the shadow as well.
[[nodiscard]] auto with_shadow_reach(const BoxCorners& corners,
                                     const QVector3D& to_light,
                                     float ground_height) -> std::array<QVector3D, 16>;

} // namespace Render::GL
