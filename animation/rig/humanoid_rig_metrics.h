#pragma once

namespace Animation::PoseFk {

struct HumanoidRigMetrics {
  float pelvis_y{0.975F};
  float neck_rise{0.540F};
  float head_rise{0.140F};
  float shoulder_rise{0.450F};
  float shoulder_half_width{0.252F};
  float hip_half_width{0.100F};
  float hip_drop{0.020F};
  float upper_arm_len{0.320F};
  float fore_arm_len{0.270F};
  float upper_leg_len{0.500F};
  float lower_leg_len{0.470F};
};

} // namespace Animation::PoseFk
