#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "game/map/render_visibility_rules.h"
#include "scene/camera.h"

namespace Render::GL {

enum class SubmissionFogMode : std::uint8_t {
  Ignore,
  VisibleOnly,
  Revealed,
};

enum class FogExtent : std::uint8_t {
  Footprint,
  Anchor,
};

struct SubmissionVisibilityResult {
  bool in_frustum = true;
  bool fog_visible = true;

  [[nodiscard]] auto accepted() const noexcept -> bool {
    return in_frustum && fog_visible;
  }
};

struct LensGapExclusion {
  bool enabled = false;

  std::uint32_t focus_entity_id = 0;

  float eye_x = 0.0F;
  float eye_z = 0.0F;

  float axis_x = 0.0F;
  float axis_z = 0.0F;
  float length = 0.0F;

  float focus_radius = 0.0F;

  float focus_x = 0.0F;
  float focus_y = 0.0F;
  float focus_z = 0.0F;

  static constexpr float k_focus_body_clearance = 0.62F;

  static constexpr float k_hidden_core_fraction = 0.35F;
  static constexpr float k_end_fade_metres = 0.6F;
  static constexpr float k_start_fade_metres = 0.4F;
  // A body is gone only once the lens is inside it.
  static constexpr float k_lens_hidden_metres = 0.0F;
  static constexpr float k_lens_clear_metres = 0.45F;
  // Standing in the way he is seen through, not removed.
  static constexpr float k_in_the_way = 0.18F;
  // Where a wall has drawn the lens in to his back, the man it follows fills the
  // picture. He thins out there, or nobody could see whom he fights.
  static constexpr float k_at_his_back_metres = 0.40F;
  static constexpr float k_clear_of_his_back_metres = 0.80F;
  static constexpr float k_seen_past = 0.30F;

  [[nodiscard]] auto focus_chest() const noexcept -> std::optional<QVector3D> {
    constexpr float k_chest_height = 1.0F;
    return enabled
               ? std::optional(QVector3D(focus_x, focus_y + k_chest_height, focus_z))
               : std::nullopt;
  }

  // Whether something this size stands on the line from the lens to the man.
  [[nodiscard]] auto crosses(const QVector3D& centre,
                             float radius) const noexcept -> bool {
    if (!enabled) {
      return false;
    }
    const float offset_x = centre.x() - eye_x;
    const float offset_z = centre.z() - eye_z;
    const float along =
        std::clamp((offset_x * axis_x) + (offset_z * axis_z), 0.0F, length);
    return std::hypot(offset_x - (axis_x * along), offset_z - (axis_z * along)) <
           radius + focus_radius;
  }

  [[nodiscard]] auto visibility(const QVector3D& point,
                                float body_radius) const noexcept -> float {
    if (!enabled || length <= 0.0F) {
      return 1.0F;
    }
    const float offset_x = point.x() - eye_x;
    const float offset_z = point.z() - eye_z;
    const float lens_clearance =
        std::sqrt((offset_x * offset_x) + (offset_z * offset_z)) - body_radius;
    const float beside_lens =
        ramp(k_lens_hidden_metres, k_lens_clear_metres, lens_clearance);
    const float along = (offset_x * axis_x) + (offset_z * axis_z);
    if (along < 0.0F || along > length) {
      return beside_lens;
    }
    const float perpendicular_x = offset_x - (axis_x * along);
    const float perpendicular_z = offset_z - (axis_z * along);
    const float perpendicular = std::sqrt((perpendicular_x * perpendicular_x) +
                                          (perpendicular_z * perpendicular_z));
    const float limit = body_radius + (focus_radius * (along / length));
    const float across = ramp(limit * k_hidden_core_fraction, limit, perpendicular);
    const float near_end = 1.0F - ramp(0.0F, k_start_fade_metres, along);
    const float far_end = ramp(length - k_end_fade_metres, length, along);
    return std::min(beside_lens, std::max({across, near_end, far_end, k_in_the_way}));
  }

  [[nodiscard]] auto focus_visibility() const noexcept -> float {
    float const behind_him = std::hypot(focus_x - eye_x, focus_z - eye_z);
    return focus_entity_id == 0U ? 1.0F
                                 : std::lerp(k_seen_past,
                                             1.0F,
                                             ramp(k_at_his_back_metres,
                                                  k_clear_of_his_back_metres,
                                                  behind_him));
  }

  [[nodiscard]] auto
  focus_body_push(const QVector3D& point) const noexcept -> QVector3D {
    if (!enabled) {
      return {};
    }
    const float offset_x = point.x() - focus_x;
    const float offset_z = point.z() - focus_z;
    const float distance = std::sqrt((offset_x * offset_x) + (offset_z * offset_z));
    if (distance >= k_focus_body_clearance) {
      return {};
    }
    if (distance <= 1.0e-3F) {
      return {axis_x * k_focus_body_clearance, 0.0F, axis_z * k_focus_body_clearance};
    }
    const float depth = (k_focus_body_clearance - distance) / distance;
    return {offset_x * depth, 0.0F, offset_z * depth};
  }

  [[nodiscard]] static auto ramp(float edge0, float edge1, float x) noexcept -> float {
    const float t =
        std::clamp((x - edge0) / std::max(edge1 - edge0, 1.0e-4F), 0.0F, 1.0F);
    return t * t * (3.0F - (2.0F * t));
  }
};

class SubmissionVisibilityPolicy {
public:
  static constexpr float k_frustum_guard_band = 1.5F;

  static constexpr float k_default_body_radius = 0.42F;
  static constexpr float k_mounted_body_radius = 0.95F;

  void reset(const Camera* camera,
             const Game::Map::VisibilityService::Snapshot* snapshot) noexcept {
    m_frustum = camera != nullptr ? std::optional(camera->get_frustum()) : std::nullopt;
    m_snapshot = snapshot;
    m_lens_gap = {};
  }

  void set_lens_gap(const LensGapExclusion& lens_gap) noexcept {
    m_lens_gap = lens_gap;
  }

  [[nodiscard]] auto lens_gap() const noexcept -> const LensGapExclusion& {
    return m_lens_gap;
  }

  [[nodiscard]] auto
  focus_body_push(const QVector3D& body_position,
                  std::uint32_t entity_id) const noexcept -> QVector3D {
    if (entity_id != 0 && entity_id == m_lens_gap.focus_entity_id) {
      return {};
    }
    return m_lens_gap.focus_body_push(body_position);
  }

  [[nodiscard]] auto lens_gap_visibility(
      const QVector3D& body_position,
      std::uint32_t entity_id = 0,
      float body_radius = k_default_body_radius) const noexcept -> float {
    if (entity_id != 0 && entity_id == m_lens_gap.focus_entity_id) {
      return m_lens_gap.focus_visibility();
    }
    return m_lens_gap.visibility(body_position, body_radius);
  }

  [[nodiscard]] auto
  accepts_sphere(const QVector3D& center,
                 float radius,
                 SubmissionFogMode fog_mode = SubmissionFogMode::Ignore,
                 FogExtent fog_extent = FogExtent::Footprint) const -> bool {
    return evaluate_sphere(center, radius, fog_mode, fog_extent).accepted();
  }

  [[nodiscard]] auto evaluate_sphere_with_margin(
      const QVector3D& center,
      float radius,
      SubmissionFogMode fog_mode = SubmissionFogMode::Ignore,
      FogExtent fog_extent = FogExtent::Footprint) const -> SubmissionVisibilityResult {
    SubmissionVisibilityResult result;
    result.in_frustum = is_in_view(center, std::max(radius, 0.1F));
    result.fog_visible = accepts_fog_sphere(
        center, fog_extent == FogExtent::Anchor ? 0.0F : radius, fog_mode);
    return result;
  }

  [[nodiscard]] auto evaluate_sphere(
      const QVector3D& center,
      float radius,
      SubmissionFogMode fog_mode = SubmissionFogMode::Ignore,
      FogExtent fog_extent = FogExtent::Footprint) const -> SubmissionVisibilityResult {
    SubmissionVisibilityResult result;
    result.in_frustum = sphere_in_frustum(center, radius);
    result.fog_visible = accepts_fog_sphere(
        center, fog_extent == FogExtent::Anchor ? 0.0F : radius, fog_mode);
    return result;
  }

  // The frustum half of evaluate_sphere on its own, for callers that can drop
  // an off-screen body before they pay for anything else about it.
  [[nodiscard]] auto sphere_in_frustum(const QVector3D& center,
                                       float radius) const -> bool {
    return is_in_view(center, std::max(radius, 0.1F) + k_frustum_guard_band);
  }

  [[nodiscard]] auto accepts_segment(
      const QVector3D& start,
      const QVector3D& end,
      float radius,
      SubmissionFogMode fog_mode = SubmissionFogMode::Ignore) const -> bool {
    const QVector3D center = (start + end) * 0.5F;
    const float bounds_radius = (end - center).length() + std::max(radius, 0.1F);
    if (!is_in_view(center, bounds_radius + k_frustum_guard_band)) {
      return false;
    }
    return accepts_fog_sphere(center, bounds_radius, fog_mode);
  }

  [[nodiscard]] auto
  snapshot() const noexcept -> const Game::Map::VisibilityService::Snapshot* {
    return m_snapshot;
  }

private:
  // Without a camera everything is in view.
  [[nodiscard]] auto is_in_view(const QVector3D& center, float radius) const -> bool {
    return !m_frustum.has_value() || m_frustum->shows(center, radius);
  }

  [[nodiscard]] static auto state_matches(Game::Map::VisibilityState state,
                                          SubmissionFogMode mode) noexcept -> bool {
    return mode == SubmissionFogMode::VisibleOnly
               ? state == Game::Map::VisibilityState::Visible
               : state != Game::Map::VisibilityState::Unseen;
  }

  [[nodiscard]] auto accepts_fog_sphere(const QVector3D& center,
                                        float radius,
                                        SubmissionFogMode mode) const -> bool {
    if (mode == SubmissionFogMode::Ignore || m_snapshot == nullptr ||
        !m_snapshot->initialized) {
      return true;
    }

    const auto& snapshot = *m_snapshot;
    if (snapshot.width <= 0 || snapshot.height <= 0 || snapshot.tile_size <= 0.0F ||
        snapshot.cells.empty()) {
      return false;
    }

    const float safe_radius = std::max(radius, 0.1F);
    const auto world_to_grid = [&snapshot](float world, float half) {
      const float grid = world / snapshot.tile_size + half;
      return static_cast<int>(std::floor(grid + 0.5F));
    };
    const int unclamped_min_x =
        world_to_grid(center.x() - safe_radius, snapshot.half_width);
    const int unclamped_max_x =
        world_to_grid(center.x() + safe_radius, snapshot.half_width);
    const int unclamped_min_z =
        world_to_grid(center.z() - safe_radius, snapshot.half_height);
    const int unclamped_max_z =
        world_to_grid(center.z() + safe_radius, snapshot.half_height);
    if (unclamped_max_x < 0 || unclamped_min_x >= snapshot.width ||
        unclamped_max_z < 0 || unclamped_min_z >= snapshot.height) {
      return false;
    }

    const int min_x = std::clamp(unclamped_min_x, 0, snapshot.width - 1);
    const int max_x = std::clamp(unclamped_max_x, 0, snapshot.width - 1);
    const int min_z = std::clamp(unclamped_min_z, 0, snapshot.height - 1);
    const int max_z = std::clamp(unclamped_max_z, 0, snapshot.height - 1);
    for (int grid_z = min_z; grid_z <= max_z; ++grid_z) {
      for (int grid_x = min_x; grid_x <= max_x; ++grid_x) {
        if (state_matches(snapshot.state_at(grid_x, grid_z), mode)) {
          return true;
        }
      }
    }
    return false;
  }

  // Of this frame, taken once. Every thread that prepares soldiers asks it.
  std::optional<Frustum> m_frustum;
  const Game::Map::VisibilityService::Snapshot* m_snapshot = nullptr;
  LensGapExclusion m_lens_gap;
};

} // namespace Render::GL
