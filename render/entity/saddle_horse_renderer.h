#pragma once

#include <QMatrix4x4>

#include <vector>

#include "animation/rig/horse_attachment_frames.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/entity/civilian_actor_prewarm.h"

namespace Render::GL {

struct DrawContext;
class EntityRendererRegistry;

// How a saddle horse stands or goes at one frame's moment. It is drawn like this, and
// whoever sits on it is seated by the same.
struct SaddleHorsePose {
  HorseProfile profile{};
  HumanoidAnimationContext going{};
  HorseMotionSample motion{};
  QMatrix4x4 world;
};

[[nodiscard]] auto pose_saddle_horse(const DrawContext& ctx) -> SaddleHorsePose;

// The bodies it is drawn with, to have them ready when the level starts.
[[nodiscard]] auto saddle_horse_prewarm_targets() -> std::vector<HumanoidPrewarmTarget>;

void register_saddle_horse_renderer(EntityRendererRegistry& registry);

} // namespace Render::GL
