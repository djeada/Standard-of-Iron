#pragma once

#include <optional>

namespace Game::Commander {

struct BodyFacingInput {
  float view_yaw{0.0F};
  bool attack_animation_active{false};
  float action_redirect_authority{1.0F};

  float strike_aim_offset{0.0F};
  bool must_face_view{false};

  bool snap_to_view{false};

  // In a saddle: the way the horse faces. He only turns so far from it.
  std::optional<float> saddle_yaw;
  std::optional<float> travel_yaw;
  float dt{0.0F};
};

class CommanderBodyFacing {
public:
  [[nodiscard]] auto advance(const BodyFacingInput& input) -> float;
  void reset() { m_body_yaw_valid = false; }

private:
  friend class CommanderRuntime;

  float m_body_yaw = 0.0F;
  bool m_body_yaw_valid = false;
};

} // namespace Game::Commander
