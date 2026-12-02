#pragma once

#include <atomic>
#include <cstdint>

#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/frame/palette.h"

namespace Render::GL {

struct DrawContext;
struct EquipmentBatch;

class IEquipmentRenderer {
public:
  virtual ~IEquipmentRenderer() = default;

  virtual void render(const DrawContext& ctx,
                      const BodyFrames& frames,
                      const HumanoidPalette& palette,
                      const HumanoidAnimationContext& anim,
                      EquipmentBatch& batch) = 0;
};

} // namespace Render::GL
