#include "game/commander/commander_body_facing.h"

#include <algorithm>
#include <cmath>

#include "game/commander/commander_heading.h"
#include "game/util/planar_math.h"

namespace Game::Commander {

namespace {

constexpr float k_strike_redirect_turn_rate_degrees = 900.0F;

constexpr float k_travel_turn_rate_degrees = 720.0F;

constexpr float k_face_view_turn_rate_degrees = 1080.0F;

// How far round a man gets his shoulders without leaving the saddle.
constexpr float k_saddle_turn_degrees = 75.0F;

auto turned_in_saddle(const std::optional<float>& saddle_yaw, float yaw) -> float {
  if (!saddle_yaw) {
    return yaw;
  }
  float const turn = Game::Systems::signed_yaw_delta(*saddle_yaw, yaw);
  return wrap_angle_degrees(
      *saddle_yaw + std::clamp(turn, -k_saddle_turn_degrees, k_saddle_turn_degrees));
}

auto turn_toward(float& body_yaw, float view_yaw, float step) -> bool {
  if (step <= 0.0F) {
    return false;
  }
  float const offset = Game::Systems::signed_yaw_delta(body_yaw, view_yaw);
  if (std::abs(offset) <= step) {
    body_yaw = view_yaw;
    return true;
  }
  body_yaw = wrap_angle_degrees(body_yaw + std::copysign(step, offset));
  return false;
}

} // namespace

auto CommanderBodyFacing::advance(const BodyFacingInput& input) -> float {
  const float view_yaw = turned_in_saddle(
      input.saddle_yaw,
      input.attack_animation_active
          ? wrap_angle_degrees(input.view_yaw + input.strike_aim_offset)
          : input.view_yaw);
  const float dt = input.dt;
  if (!m_body_yaw_valid) {
    m_body_yaw = view_yaw;
    m_body_yaw_valid = true;
  }
  m_body_yaw = turned_in_saddle(input.saddle_yaw, m_body_yaw);

  if (input.attack_animation_active && input.action_redirect_authority < 1.0F) {
    float const step = k_strike_redirect_turn_rate_degrees *
                       input.action_redirect_authority * std::max(0.0F, dt);
    static_cast<void>(turn_toward(m_body_yaw, view_yaw, step));
    return m_body_yaw;
  }
  // A planted swing can line up immediately. While travelling, use the
  // same bounded turn as guard so a backpedal cannot flip in one frame.
  if (input.snap_to_view && !input.travel_yaw.has_value()) {
    m_body_yaw = view_yaw;
    return m_body_yaw;
  }
  if (input.must_face_view) {
    static_cast<void>(turn_toward(
        m_body_yaw, view_yaw, k_face_view_turn_rate_degrees * std::max(0.0F, dt)));
    return m_body_yaw;
  }
  if (input.travel_yaw.has_value()) {
    static_cast<void>(turn_toward(m_body_yaw,
                                  wrap_angle_degrees(*input.travel_yaw),
                                  k_travel_turn_rate_degrees * std::max(0.0F, dt)));
  }
  return m_body_yaw;
}

} // namespace Game::Commander
