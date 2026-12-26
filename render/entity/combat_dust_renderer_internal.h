#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "render/entity/building_collapse.h"
#include "render/entity/combat_dust_renderer.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/combat_dust_defaults.h"
#include "render/frame/frame_submitter.h"

namespace Render::GL::combat_dust_detail {

constexpr float k_visibility_check_radius = 3.0F;
constexpr float k_blood_y_offset = 0.02F;

inline auto blood_alpha_scale(float elapsed_time, float lifetime) -> float {
  if (lifetime <= 0.0F) {
    return 0.0F;
  }

  float const fade_window = std::max(1.0F, lifetime * 0.25F);
  float const remaining_time = lifetime - elapsed_time;
  if (remaining_time >= fade_window) {
    return 1.0F;
  }
  return std::clamp(remaining_time / fade_window, 0.0F, 1.0F);
}

// Where an effect may be drawn: on what the camera sees and no fog hides.
class EffectSight {
public:
  explicit EffectSight(const FrameSubmitter& renderer);

  [[nodiscard]] auto reaches(float world_x,
                             float world_z,
                             float radius = k_visibility_check_radius) const -> bool;

private:
  CameraVisibility m_camera;
  Game::Map::VisibilityService::SnapshotPtr m_fog;
};

// The colour of the ground when it is kicked up, and how much of it flies.
struct GroundDustAppearance {
  QVector3D color{0.64F, 0.54F, 0.39F};

  float intensity_scale{1.0F};
};

// The light behind a commander's weapon, and the bursts where his blows landed or
// he did.
void render_commander_strikes(FrameSubmitter& renderer,
                              Engine::Core::World& world,
                              const EffectSight& sight,
                              const GroundDustAppearance& dust,
                              float animation_time);

void render_gathered_fire(FrameSubmitter& renderer,
                          std::uint32_t caster_id,
                          const QVector3D& fallback,
                          float scale,
                          float charge,
                          bool reduced_motion);

void render_gathered_lightning(FrameSubmitter* renderer,
                               std::uint32_t caster_id,
                               float size_scale,
                               float action,
                               float animation_time,
                               bool reduced_motion);

} // namespace Render::GL::combat_dust_detail
