#pragma once

#include <QMatrix4x4>

#include <functional>
#include <optional>
#include <vector>

#include "render/creature/horse/horse_spec.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/creature/pipeline/unit_visual_spec.h"

namespace Render::GL {
struct DrawContext;
struct AnimationInputs;
struct HumanoidAnimationContext;
class ISubmitter;
struct HorseVariant;
struct HorseProfile;
struct MountedAttachmentFrame;
struct ReinState;
struct HorseMotionSample;
} // namespace Render::GL

namespace Render::Horse {

using HorsePreparation = Render::Creature::Pipeline::CreaturePreparationResult;

[[nodiscard]] auto
grounded_horse_world(const Render::GL::DrawContext& ctx,
                     const Render::GL::AnimationInputs& anim,
                     const Render::GL::HorseMotionSample& motion,
                     float support_elevation = 0.0F) noexcept -> QMatrix4x4;

void prepare_horse_render(const Render::Creature::Pipeline::UnitVisualSpec& spec,
                          const Render::GL::DrawContext& ctx,
                          const Render::GL::AnimationInputs& anim,
                          const Render::GL::HumanoidAnimationContext& rider_ctx,
                          Render::GL::HorseProfile& profile,
                          const Render::GL::HorseMotionSample* shared_motion,
                          Render::Creature::CreatureLOD lod,
                          HorsePreparation& out,
                          std::optional<std::uint32_t> request_seed = std::nullopt,
                          const QMatrix4x4* shared_grounded_world = nullptr);

} // namespace Render::Horse
