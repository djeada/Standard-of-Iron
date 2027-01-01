#include "app/commander/commander_finale.h"

#include <algorithm>
#include <cmath>

namespace App::Core {

namespace {

constexpr float k_degrees_to_radians = 0.017453292519943295F;

constexpr float k_sweep_degrees = 34.0F;
constexpr float k_minimum_start_radius = 2.4F;
constexpr float k_minimum_end_radius = 5.2F;
constexpr float k_radius_growth = 1.45F;

constexpr float k_minimum_end_height = 2.6F;
constexpr float k_fallen_rise = 1.5F;
constexpr float k_standing_rise = 0.5F;

constexpr float k_fallen_focus_height = 0.45F;
constexpr float k_standing_focus_height = 1.25F;

constexpr float k_refocus_share = 0.35F;

auto smoother(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * t * (t * ((t * 6.0F) - 15.0F) + 10.0F);
}

} // namespace

void CommanderFinale::begin(Kind kind,
                            const QVector3D& ground,
                            float scale,
                            const QVector3D& eye,
                            const QVector3D& target) {
  if (kind == Kind::None) {
    end();
    return;
  }
  m_elapsed = 0.0F;
  m_handed_back = false;
  m_aftermath.reset();
  m_scale = scale;
  float const focus_height =
      kind == Kind::Fallen ? k_fallen_focus_height : k_standing_focus_height;
  m_focus = ground + QVector3D(0.0F, focus_height * scale, 0.0F);
  m_start_target = target;

  QVector3D const offset = eye - m_focus;
  m_start_radius =
      std::max(std::hypot(offset.x(), offset.z()), k_minimum_start_radius * scale);
  m_start_height = offset.y();

  m_start_angle = std::hypot(offset.x(), offset.z()) > 1.0e-3F
                      ? std::atan2(offset.x(), offset.z())
                      : 0.0F;
  m_kind.store(kind, std::memory_order_release);
}

void CommanderFinale::advance(float real_seconds) {
  if (!active()) {
    return;
  }
  m_elapsed = std::min(m_elapsed + std::max(real_seconds, 0.0F), duration());
}

void CommanderFinale::look_over_to(const CommanderFinalePose& scene,
                                   float real_seconds) {
  constexpr float k_follows_per_second = 1.6F;
  if (!m_aftermath) {
    m_aftermath = scene;
    return;
  }
  float const share =
      1.0F - std::exp(-k_follows_per_second * std::max(real_seconds, 0.0F));
  m_aftermath->eye += (scene.eye - m_aftermath->eye) * share;
  m_aftermath->target += (scene.target - m_aftermath->target) * share;
}

void CommanderFinale::end() {
  m_elapsed = 0.0F;
  m_handed_back = false;
  m_aftermath.reset();
  m_kind.store(Kind::None, std::memory_order_release);
}

auto CommanderFinale::progress() const -> float {
  return active() ? std::clamp(m_elapsed / k_duration_seconds, 0.0F, 1.0F) : 0.0F;
}

auto CommanderFinale::fallen_time_scale(float progress) -> float {
  // Hold the impact, let the body fall, then ease back to the player's pace.
  float const ramp = smoother((progress - 0.24F) / 0.76F);
  return std::lerp(0.16F, 1.0F, std::clamp(ramp, 0.0F, 1.0F));
}

auto CommanderFinale::time_scale() const -> float {
  if (!active()) {
    return 1.0F;
  }
  return kind() == Kind::Fallen ? fallen_time_scale(progress()) : k_time_scale;
}

auto CommanderFinale::take_hand_back() -> bool {
  if (!expired() || m_handed_back) {
    return false;
  }
  m_handed_back = true;
  return true;
}

auto CommanderFinale::pose() const -> CommanderFinalePose {
  float const t = smoother(progress());
  float const angle = m_start_angle + (k_sweep_degrees * k_degrees_to_radians * t);
  float const end_radius =
      std::max(m_start_radius * k_radius_growth, k_minimum_end_radius * m_scale);
  float const radius = std::lerp(m_start_radius, end_radius, t);
  float const rise = kind() == Kind::Fallen ? k_fallen_rise : k_standing_rise;
  float const end_height =
      std::max(m_start_height + (rise * m_scale), k_minimum_end_height * m_scale);
  float const height = std::lerp(m_start_height, end_height, t);

  CommanderFinalePose pose;
  pose.eye =
      m_focus + QVector3D(std::sin(angle) * radius, height, std::cos(angle) * radius);
  float const refocus = smoother(progress() / k_refocus_share);
  pose.target = m_start_target + ((m_focus - m_start_target) * refocus);
  if (m_aftermath) {
    constexpr float k_leaves_him = 2.4F;
    constexpr float k_goes_over = 2.8F;
    float const over = smoother((m_elapsed - k_leaves_him) / k_goes_over);
    pose.eye += (m_aftermath->eye - pose.eye) * over;
    pose.target += (m_aftermath->target - pose.target) * over;
  }
  return pose;
}

void CommanderEntryDive::begin(const CommanderEntryShot& army_view) {
  m_elapsed = 0.0F;
  m_army_view = army_view;
}

void CommanderEntryDive::advance(float real_seconds) {
  if (!active()) {
    return;
  }
  m_elapsed += std::max(real_seconds, 0.0F);
}

auto CommanderEntryDive::blend(const CommanderEntryShot& chase) const
    -> CommanderEntryShot {
  if (!active()) {
    return chase;
  }

  float const t = std::clamp(m_elapsed / k_duration_seconds, 0.0F, 1.0F);
  float const k = 1.0F - ((1.0F - t) * (1.0F - t) * (1.0F - t));
  return {.eye = m_army_view.eye + ((chase.eye - m_army_view.eye) * k),
          .target = m_army_view.target + ((chase.target - m_army_view.target) * k),
          .fov = std::lerp(m_army_view.fov, chase.fov, k)};
}

} // namespace App::Core
